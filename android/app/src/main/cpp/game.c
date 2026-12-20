#include <GLES3/gl3.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "game.h"
#include "as.h"
#include "audio.h"
#include "pause_flow.h"
#include "pause_menu.h"
#include "settings_store.h"
#include "touch_editor.h"
#include "as_render.h"
#include "cc_host.h"
#include "gl_draw.h"
#include "hostfont.h"
#include "paint_jr.h"
#include "platform_log.h"
#include "render.h"
#include "strtab.h"
#include "swf.h"
#include "view_fit.h"
#include "touch_assets.h"
#include "touch_layout.h"
#include "touch_overlay.h"

#include <math.h>
#include <pthread.h>
#include <dirent.h>
#include <stdarg.h>

// CCB_* in cc_host.h are bit numbers (0, 1, 2...); the button masks (1 << n) are what cc holds.
#define BIT(x) (1u << (x))
#define TICKS_PER_SECOND 30
#define MAX_TICKS_PER_FRAME 2
#define MAX_MOVIES 64
#define SAVE_EVERY_SECONDS 10

typedef struct {
    char name[64];
    Movie *m;
} CachedMovie;

static GamePaths g_paths;
static CachedMovie g_movies[MAX_MOVIES];
static int g_nmovies;
static AsVm *g_vm;
static Movie *g_start;
static DrawList g_vb;
static ViewMode g_mode = VIEW_DEVICE;
static float g_surf_w, g_surf_h;
static volatile uint32_t g_buttons;
static double g_last_time, g_acc, g_since_save;
static int g_ready;

// Touch controls: the layout and the fingers. The UI thread writes fingers, the GL thread reads them.
static TouchLayout g_touch_layout;
static TouchInput g_touch;
static pthread_mutex_t g_touch_lock = PTHREAD_MUTEX_INITIALIZER;
static DrawList g_overlay;
static TouchQuad g_quads[TOUCH_MAX_QUADS];
static int g_nquads;
static Movie *g_pause_mv;

// The pause flow (pause_flow.c) and the game's Settings (settings_store.c). The menu opens with
// Start in a level, on the map or at character select, as the Vita does; the game stands still
// under it.
static Settings g_settings;
static PauseFlow g_pf;
static PauseFlow g_hf;   // Help & Options on the title: the pause menu's own help and settings flow
static char g_settings_path[1024], g_touch_path[1024];
static unsigned g_prev_pf;          // last frame's menu buttons (PF_*), for the presses
static uint32_t g_prev_cc;          // last frame's CCB_* buttons, for the Start / Select presses
static int g_pause_select;          // opened at character select: no state for the scripts
static DrawList g_pause_ui;
static unsigned g_white;            // 1x1 white texture, for the editor's highlight

static void apply_settings(void) {
    as_render_hud_scale = hb_hud_scale[g_settings.hud_size];
    pause_menu_text_scale = hb_text_scale[g_settings.text_size];
    audio_set_volume(g_settings.volume[0] / (float)HB_VOLUME_STEPS, g_settings.volume[1] / (float)HB_VOLUME_STEPS);
    g_mode = (ViewMode)g_settings.screen_mode;
    if (g_vm) cc_set_auto_potion(g_vm, g_settings.auto_potion);
    if (g_settings.has_buttons) memcpy(cc_bind, g_settings.buttons, sizeof cc_bind);
}

static void save_settings(void) {
    if (!settings_save(&g_settings, g_settings_path)) LOGE_("could not write settings.txt\n");
}

// Sound effects and music for the game's scripts (audio_android.c plays them).
static void snd_start(AsVm *vm, const char *linkage, float volume, float pan, int loops, const void *owner) {
    (void)vm;
    audio_sfx_play(linkage, volume, pan, loops, owner);
}

static void snd_stop(AsVm *vm, const void *owner) {
    (void)vm;
    audio_sfx_stop(owner);
}

static Movie *find_movie(const char *file) {
    for (int i = 0; i < g_nmovies; i++)
        if (strcasecmp(g_movies[i].name, file) == 0) return g_movies[i].m;
    return NULL;
}

// Where the game is, as the Vita's main loop asks (main.c's in_level, in_map, in_select).
static int in_level(AsVm *vm) {
    int found;
    AsVal g = as_resolve_path(vm, vm->root, "loader.game.game", &found);
    return found && g.t == V_OBJ && g.o->type == OBJ_MC;
}

static int in_loader(AsVm *vm, const char *file) {
    int found;
    AsVal l = as_resolve_path(vm, vm->root, "loader", &found);
    Movie *m = find_movie(file);
    return found && m && l.t == V_OBJ && l.o->type == OBJ_MC && ((AsMc *)l.o)->movie == m;
}

static int in_select(AsVm *vm) {
    int found;
    AsVal s = as_resolve_path(vm, vm->root, "loader.selectscreen", &found);
    return found && s.t == V_OBJ && s.o->type == OBJ_MC;
}

// The pad's buttons (CCB_*) as the menus read them: directions, Cross or Start to accept,
// Circle to go back, L2 / L1 and R2 to turn pages or switch, Triangle and Square to resize.
static unsigned menu_bits(uint32_t cc) {
    unsigned b = 0;
    if (cc & (BIT(CCB_UP) | BIT(CCB_WALK_UP))) b |= PF_UP;
    if (cc & (BIT(CCB_DOWN) | BIT(CCB_WALK_DOWN))) b |= PF_DOWN;
    if (cc & (BIT(CCB_LEFT) | BIT(CCB_WALK_LEFT))) b |= PF_LEFT;
    if (cc & (BIT(CCB_RIGHT) | BIT(CCB_WALK_RIGHT))) b |= PF_RIGHT;
    if (cc & (BIT(CCB_L2) | BIT(CCB_SHIELD))) b |= PF_PREV;
    if (cc & BIT(CCB_R2)) b |= PF_NEXT;
    if (cc & BIT(CCB_BACK)) b |= PF_BACK;
    if (cc & (BIT(CCB_ACCEPT) | BIT(CCB_START))) b |= PF_ACCEPT;
    if (cc & BIT(CCB_PUNCH2)) b |= PF_BIGGER;
    if (cc & BIT(CCB_PUNCH1)) b |= PF_SMALLER;
    return b;
}

// Pulls a shape list up or down by dx, dy surface pixels (the menu centred on the surface).
static void shift_list(DrawList *dl, float dx, float dy) {
    for (int i = 0; i < dl->n; i++) {
        dl->items[i].m.tx += dx;
        dl->items[i].m.ty += dy;
    }
}

// The pause menu, its book and the editor's highlight over the frozen game. The menu is drawn at
// the largest scale that fits the 848x480 stage, centred.
// The touch editor's two buttons, in stage pixels (848x480): Back leaves the layout as it was when the
// editor opened, Save keeps it. Their words come from the game's font (as_render_set_font).
#define ED_BTN_W 180.0f
#define ED_BTN_H 50.0f
#define ED_BTN_Y 36.0f
static const float ED_BTN_X[3] = {212.0f, 424.0f, 636.0f};   // centres: 0 Back, 1 Reset, 2 Save
static const char *ED_BTN_LABEL[3] = {"Back", "Reset", "Save"};

// The two sliders, drawn with the Settings' volume bar (help_book_bar, the game's art from PAUSE.swf):
// 0 size (scale 0.5..1.6), 1 opacity (alpha 0.2..1). Drag along a bar with a finger to set it.
#define ED_BAR_X 424.0f
#define ED_BAR_W 260.0f
#define ED_BAR_Y0 186.0f
#define ED_BAR_Y1 236.0f
static const char *ED_BAR_LABEL[2] = {"Size", "Opacity"};
static const float ED_BAR_YS[2] = {ED_BAR_Y0, ED_BAR_Y1};
// the Y, A and DEF buttons do nothing while the editor is open: sizes come from the bars, and Back
// and Save are the way out
#define ED_IGNORED (PF_BIGGER | PF_SMALLER | PF_BACK)

static int editing_sel(void);

static int editor_level(int bar) {
    const TouchElem *e = &g_touch_layout.el[editing_sel()];
    float v = bar == 0 ? (e->scale - 0.5f) / 1.1f : (e->alpha - 0.2f) / 0.8f;
    int level = (int)lroundf(v * 10);
    return level < 0 ? 0 : level > 10 ? 10 : level;
}

static void editor_to_stage(float x, float y, float sw, float sh, float *sx, float *sy) {
    float k = fminf(sw / 848.0f, sh / 480.0f);
    *sx = (x - (sw - 848.0f * k) / 2) / k;
    *sy = (y - (sh - 480.0f * k) / 2) / k;
}

static int editor_bar_at(float sx, float sy) {
    for (int i = 0; i < 2; i++) {
        if (sx >= ED_BAR_X - ED_BAR_W / 2 - 10 && sx <= ED_BAR_X + ED_BAR_W / 2 + 10 &&
            sy >= ED_BAR_YS[i] - 16 && sy <= ED_BAR_YS[i] + 16)
            return i;
    }
    return -1;
}

static void editor_button_rect(int i, float r[4]) {
    r[0] = ED_BTN_X[i] - ED_BTN_W / 2;
    r[1] = ED_BTN_Y;
    r[2] = ED_BTN_X[i] + ED_BTN_W / 2;
    r[3] = ED_BTN_Y + ED_BTN_H;
}

// Draws the buttons' words into g_pause_ui at the stage's scale k (the same way pause_menu.c writes its words).
static void draw_editor_buttons(float k) {
    Mat m = {k, 0, 0, k, 0, 0};
    CXform shadow = {{0, 0, 0, 1}, {0, 0, 0, 0}};
    CXform white = {{1, 1, 1, 1}, {0, 0, 0, 0}};
    for (int i = 0; i < 3; i++) {
        as_render_host_text(ED_BTN_LABEL[i], ED_BTN_X[i] - 1, ED_BTN_Y + ED_BTN_H / 2 + 1, 0.9f, 0.9f, 2, m, shadow, &g_pause_ui);
        as_render_host_text(ED_BTN_LABEL[i], ED_BTN_X[i], ED_BTN_Y + ED_BTN_H / 2, 0.9f, 0.9f, 2, m, white, &g_pause_ui);
    }
    for (int i = 0; i < 2; i++) {
        as_render_host_text(ED_BAR_LABEL[i], ED_BAR_X - ED_BAR_W / 2 - 12, ED_BAR_YS[i] + 6, 0.8f, 0.8f, 0, m, white, &g_pause_ui);
        if (g_pause_mv) help_book_bar(g_pause_mv, k, ED_BAR_X, ED_BAR_YS[i], ED_BAR_W, editor_level(i), 1.0f, &g_pause_ui);
    }
}

// The touch editor's Back and Save, read from the finger like the title's buttons: a tap that starts
// and ends on one of them chooses it.
static int g_ed_active, g_ed_press = -1, g_bar_drag = -1;
static int g_el_drag = -1;          // the control under the finger, while it is dragged (-1 none)
static float g_el_x, g_el_y;        // where the finger was, for the drag

// The control under a point of the surface (the nearest, within reach), or -1.
static int element_at(float x, float y, float sw, float sh) {
    int best = -1;
    float best_d = 1e30f;
    for (int e = 0; e < TL_COUNT; e++) {
        float cx, cy, r;
        touch_geometry(&g_touch_layout, (int)sw, (int)sh, e, &cx, &cy, &r);
        float d = hypotf(x - cx, y - cy);
        if (d <= r * 1.2f && d < best_d) { best = e; best_d = d; }
    }
    return best;
}
static float g_ed_x, g_ed_y;
static int g_was_editing;
static TouchLayout g_layout_before;   // the layout when the editor opened (Back restores it)

static int editing_sel(void) {
    PauseFlow *f = g_pf.editing ? &g_pf : g_hf.editing ? &g_hf : NULL;
    return f ? f->ed.sel : 0;
}

static int editor_button_at(float x, float y, float sw, float sh) {
    float k = fminf(sw / 848.0f, sh / 480.0f);
    float ox = (sw - 848.0f * k) / 2, oy = (sh - 480.0f * k) / 2;
    float sx = (x - ox) / k, sy = (y - oy) / k;
    for (int i = 0; i < 3; i++) {
        float r[4];
        editor_button_rect(i, r);
        if (sx >= r[0] && sx <= r[2] && sy >= r[1] && sy <= r[3]) return i;
    }
    return -1;
}

static PauseFlow *editing_flow(void) { return g_pf.editing ? &g_pf : g_hf.editing ? &g_hf : NULL; }

// A finger on a bar sets the chosen control: its size (scale) or its opacity (alpha), by where it is.
static void set_from_bar(PauseFlow *f, int bar, float sx) {
    float frac = (sx - (ED_BAR_X - ED_BAR_W / 2)) / ED_BAR_W;
    frac = frac < 0 ? 0 : frac > 1 ? 1 : frac;
    int level = (int)lroundf(frac * 10);
    TouchElem *e = &g_touch_layout.el[f->ed.sel];
    if (bar == 0) e->scale = 0.5f + level / 10.0f * 1.1f;
    else e->alpha = 0.2f + level / 10.0f * 0.8f;
    f->ed.changed = 1;
}

static void editor_touch(void) {
    PauseFlow *f = editing_flow();
    if (f && !g_was_editing) g_layout_before = g_touch_layout;   // the editor just opened
    g_was_editing = f != NULL;
    if (!f) { g_ed_active = 0; g_ed_press = -1; return; }
    pthread_mutex_lock(&g_touch_lock);
    TouchPointer q = {0};
    int found = 0;
    for (int i = 0; i < TOUCH_MAX_POINTERS; i++) {
        if (g_touch.p[i].active) { q = g_touch.p[i]; found = 1; break; }
    }
    pthread_mutex_unlock(&g_touch_lock);
    if (found) {
        g_ed_x = q.x;
        g_ed_y = q.y;
        float sx, sy;
        editor_to_stage(q.x, q.y, g_surf_w, g_surf_h, &sx, &sy);
        if (!g_ed_active) {
            g_ed_active = 1;
            g_bar_drag = editor_bar_at(sx, sy);
            g_ed_press = g_bar_drag >= 0 ? -1 : editor_button_at(q.x, q.y, g_surf_w, g_surf_h);
            g_el_drag = g_bar_drag < 0 && g_ed_press < 0 ? element_at(q.x, q.y, g_surf_w, g_surf_h) : -1;
            g_el_x = q.x;
            g_el_y = q.y;
        }
        if (g_bar_drag >= 0) set_from_bar(f, g_bar_drag, sx);
        if (g_el_drag >= 0) {   // the touched control is the chosen one, and follows the finger
            f->ed.sel = g_el_drag;
            float dx = q.x - g_el_x, dy = q.y - g_el_y;
            if (dx != 0 || dy != 0) {
                touch_edit_move(&g_touch_layout, (int)g_surf_w, (int)g_surf_h, g_el_drag, dx, dy);
                f->ed.changed = 1;
            }
            g_el_x = q.x;
            g_el_y = q.y;
        }
    } else if (g_ed_active) {
        g_ed_active = 0;
        g_bar_drag = -1;
        g_el_drag = -1;
        int rel = editor_button_at(g_ed_x, g_ed_y, g_surf_w, g_surf_h);
        if (rel >= 0 && rel == g_ed_press) {
            if (rel == 0) {   // Back: the layout as it was when the editor opened, nothing saved
                g_touch_layout = g_layout_before;
                f->ed.changed = 0;
                f->ed.open = 0;   // the editor closes; pause_flow_update takes it from here
            } else if (rel == 1) {   // Reset: the default layout; the editor stays open, Save keeps it
                touch_layout_default(&g_touch_layout);
                f->ed.changed = 1;
            } else {                 // Save: the editor closes and the layout is kept
                f->ed.open = 0;
            }
        }
        g_ed_press = -1;
    }
}

// The touch editor, drawn over the book's backdrop from PAUSE.swf: its two buttons, then the control
// being moved. f is the flow that opened it (the pause menu's, or Help & Options' on the title).
static void draw_editor(const PauseFlow *f, float sw, float sh) {
    float k = fminf(sw / 848.0f, sh / 480.0f);
    float ox = (sw - 848.0f * k) / 2, oy = (sh - 480.0f * k) / 2;
    render_begin(&g_pause_ui);
    g_pause_ui.view[2] = sw;
    g_pause_ui.view[3] = sh;
    if (g_pause_mv) pause_menu_build(&f->m, g_pause_mv, k, &g_pause_ui);
    draw_editor_buttons(k);
    shift_list(&g_pause_ui, ox, oy);
    gl_draw_list(&g_pause_ui, sw, sh);
    float cx, cy, r;
    touch_geometry(&g_touch_layout, (int)sw, (int)sh, f->ed.sel, &cx, &cy, &r);
    gl_draw_quad(g_white, cx - r, cy - r, 2 * r, 2 * r, 0.35f, sw, sh);
}

static void draw_pause(float sw, float sh) {
    if (g_pf.editing) {
        draw_editor(&g_pf, sw, sh);
        return;
    }
    if (!g_pause_mv) return;
    float k = fminf(sw / 848.0f, sh / 480.0f);
    float ox = (sw - 848.0f * k) / 2, oy = (sh - 480.0f * k) / 2;
    render_begin(&g_pause_ui);
    g_pause_ui.view[2] = sw;
    g_pause_ui.view[3] = sh;
    pause_menu_build(&g_pf.m, g_pause_mv, k, &g_pause_ui);
    if (g_pf.m.page == PG_BOOK && !g_pf.m.book_new) help_book_build(&g_pf.hb, g_pause_mv, k, &g_pause_ui);
    shift_list(&g_pause_ui, ox, oy);
    gl_draw_list(&g_pause_ui, sw, sh);
}

// The game log: game_log.txt in the save folder, rewritten at each start, one line flushed at a time
// so it survives a crash. Pull it with: adb shell run-as <package> cat files/saves/game_log.txt
static FILE *g_log;
static int g_ticks;
static uint32_t g_last_logged_buttons;
static double g_next_heartbeat;

static void glog(const char *fmt, ...) {
    if (!g_log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

// Item icon discovery: on each level start the game's own HUD and player clips are written to
// game_log.txt (names, frame counts) with the equipped item (equippeditem) of each. The icon for
// the touch bubble comes from the player's own copy of the game, and these names say where its clip is.
static int g_item_dumped;

static AsMc *mc_at(AsVm *vm, const char *path) {
    int found;
    AsVal v = as_resolve_path(vm, vm->root, path, &found);
    return found && v.t == V_OBJ && v.o->type == OBJ_MC ? (AsMc *)v.o : NULL;
}

static void dump_clips(AsMc *mc, int depth, int max_depth) {
    if (!mc || depth >= max_depth) return;
    for (int i = 0; i < mc->ndisp; i++) {
        AsMc *c = mc->disp[i].mc;
        if (mc->disp[i].kind != DISP_MC || !c) continue;
        glog("%*s- %s frames=%d frame=%d visible=%d", depth * 2, "", c->name ? c->name->s : "(unnamed)",
             c->def ? (int)c->def->nframes : -1, c->frame, (int)c->visible);
        dump_clips(c, depth + 1, max_depth);
    }
}

static void dump_equipped(AsVm *vm) {
    static const char *HOLDERS[] = {"hud1", "hud2", "loader.game.game.p1", "loader.game.game.p2",
                                    "loader.game.game.p3", "loader.game.game.p4"};
    for (int i = 0; i < (int)(sizeof HOLDERS / sizeof *HOLDERS); i++) {
        int found;
        AsVal v = as_resolve_path(vm, vm->root, HOLDERS[i], &found);
        if (!found || v.t != V_OBJ) continue;
        AsVal e = as_get(vm, v, as_atom(vm, "equippeditem"));
        if (e.t == V_NUM) glog("equipped: %s.equippeditem = %g", HOLDERS[i], e.n);
        else glog("equipped: %s.equippeditem not a number (type %d)", HOLDERS[i], (int)e.t);
    }
}

static double now_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

// Frame timing: each stage of game_frame reports itself in game_log.txt only when it took longer than
// 200 ms, so a stall shows which stage holds the frame.
static double g_stage_t;
static void stage_start(void) { g_stage_t = now_seconds(); }
static void stage_mark(const char *what) {
    double t = now_seconds(), d = t - g_stage_t;
    if (d > 0.2) glog("slow frame: %s took %.0f ms", what, d * 1000);
    g_stage_t = t;
}

static void warn_cb(AsVm *vm, const char *msg) {
    (void)vm;
    LOGI_("AS warning: %s\n", msg);
    // AS_CALLS (set in game_start) reports every script call as "call NAME()": kept for the first
    // 400 ticks only (about 13 seconds), which covers the start-up sequence, so the log stays short.
    int is_call = strncmp(msg, "call ", 5) == 0 && strncmp(msg, "call to", 7) != 0 &&
                  strncmp(msg, "call depth", 10) != 0;
    if (is_call && g_ticks > 400) return;
    glog("script warning: %s", msg);
}

static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static void join(char *out, size_t n, const char *dir, const char *rel) {
    snprintf(out, n, "%s/%s", dir, rel);
}

// The Vita's file system ignores case, so the scripts' "sounds.swf" is the player's "SOUNDS.swf"
// there. Android's does not: find the name in the folder whatever its capitals are.
// Returns 1 and the full path when found.
static int find_in_dir(const char *data_dir, const char *sub, const char *base, char *out, size_t n) {
    char dir[1024];
    join(dir, sizeof dir, data_dir, sub);
    join(out, n, dir, base);
    if (file_exists(out)) return 1;
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    int ok = 0;
    while ((e = readdir(d)) != NULL) {
        if (strcasecmp(e->d_name, base) == 0) {
            join(out, n, dir, e->d_name);
            ok = 1;
            break;
        }
    }
    closedir(d);
    return ok;
}

// The loader for ActionScript loadMovie and the game's own files: finds the SWF by its base
// name in game/ or levels/, parses and tessellates it once, and keeps it for the session.
static Movie *load_movie(AsVm *vm, const char *url) {
    (void)vm;
    const char *base = strrchr(url, '/');
    base = base ? base + 1 : url;
    base = cc_level_file(base);   // Paint Jr.'s castle

    for (int i = 0; i < g_nmovies; i++)
        if (strcasecmp(g_movies[i].name, base) == 0) return g_movies[i].m;
    if (g_nmovies == MAX_MOVIES) return NULL;

    // The scripts load "../sounds/x.swf" and "../lobby/x.swf" as well as game/ and levels/.
    static const char *DIRS[] = {"game", "levels", "sounds", "lobby"};
    char path[1024];
    int is_level = 0;
    int found = 0;
    for (int d = 0; d < 4 && !found; d++) {
        found = find_in_dir(g_paths.data_dir, DIRS[d], base, path, sizeof path);
        is_level = d == 1;
    }
    if (!found) {
        LOGE_("missing %s\n", base);
        glog("MISSING %s (looked in game, levels, sounds, lobby)", base);
        return NULL;
    }
    glog("load %s from %s", base, path);

    char err[256] = {0};
    Movie *m = swf_load(path, err, sizeof err);
    if (!m) {
        LOGE_("load %s failed: %s\n", path, err);
        return NULL;
    }
    m->is_level = is_level;
    cc_repair_level(m);
    render_tessellate_all(m);

    snprintf(g_movies[g_nmovies].name, sizeof g_movies[g_nmovies].name, "%s", base);
    g_movies[g_nmovies].m = m;
    g_nmovies++;
    return m;
}

static void clear_surface(void) {
    glDisable(GL_SCISSOR_TEST);
    glStencilMask(0xFF);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

// ---- Scenes: the title comes first. MENU.swf is the title (its root, its own buttons panel and cursor).
// Up and down move the cursor, accept chooses it. Local Game opens the mode menu; Castle Crashers
// starts MAIN.swf, and from there the scripts take over (the character select).
enum { SCENE_TITLE, SCENE_MODES, SCENE_HELP, SCENE_GAME };
static int g_scene = SCENE_GAME;
static int g_quit_request;  // Quit chosen on the title: the activity closes
static Movie *g_menu;            // MENU.swf, the title
static AsMc *g_panel, *g_modes;  // the title's buttons panel, and the mode menu while it is up
static int g_title_item;         // the cursor: CC_MENU_PLAY, CC_MENU_OPTIONS or CC_MENU_QUIT
static int g_mode_item;          // the mode menu's hand: 0 Castle Crashers, 1 Arena, 2 All You Can Quaff, 3 Volleyball
static const int MODE_OF_ITEM[CC_MODE_ITEMS] = {CC_MODE_STORY, CC_MODE_ARENA, CC_MODE_QUAFF, CC_MODE_VOLLEYBALL};

// Every scene is drawn on the game's stage: MENU.swf is laid out for it, and its own stage size
// scaled the title off to one side.
static Movie *scene_movie(void) { return g_start; }

static void title_highlight(int item) {
    g_title_item = item;
    if (g_panel) cc_menu_highlight(g_vm, g_panel, item);
}

static void title_show(void) {
    g_scene = SCENE_TITLE;
    cc_game_mode = CC_MODE_STORY;   // back on the title: no mode is chosen
    g_modes = NULL;
    g_vm->root = as_mc_new(g_vm, g_menu, &g_menu->root, NULL, 0);
    cc_native_root_functions(g_vm, &g_vm->root->obj);
    g_panel = cc_menu_attach(g_vm, 0, 0);
    title_highlight(CC_MENU_PLAY);
    glog("title: panel %s", g_panel ? "up" : "missing (buttonchoices not in MENU.swf)");
}

static void game_begin(void) {
    g_scene = SCENE_GAME;
    g_panel = NULL;
    g_modes = NULL;
    g_vm->root = as_mc_new(g_vm, g_start, &g_start->root, NULL, 0);
    cc_loading_attach(g_vm);
    glog("scene: MAIN.swf started");
}

static void open_modes(void) {
    // the mode menu's book is centred on (x, y): the middle of the game's stage, not its corner
    g_modes = cc_modemenu_attach(g_vm, g_start->stage_w / 2.0f, g_start->stage_h / 2.0f);
    g_mode_item = 0;
    g_scene = SCENE_MODES;
    glog("title: Local Game -> mode menu %s", g_modes ? "up" : "missing (modemenu not in MENU.swf)");
}

// The mode menu after Local Game (1: shown; 0: Local Game starts Castle Crashers directly).
#define CC_TITLE_MODE_MENU 1

static void open_help(void);

// A title button chosen.
static void title_press(int item) {
    if (g_scene == SCENE_TITLE) {
        if (item == CC_MENU_PLAY) {
            if (CC_TITLE_MODE_MENU) open_modes();
            else { cc_game_mode = CC_MODE_STORY; game_begin(); }
        } else if (item == CC_MENU_OPTIONS) {
            open_help();
        } else if (item == CC_MENU_QUIT) {
            glog("title: Quit");
            g_quit_request = 1;
        }
    } else if (g_scene == SCENE_MODES) {
        if (item < 0 || item >= CC_MODE_ITEMS) return;
        cc_game_mode = MODE_OF_ITEM[item];   // the scripts read this (GetGameMode)
        glog("mode: %d", cc_game_mode);
        game_begin();
    }
}

// Help & Options: the pause menu's Help & Options page (How to Play, Controls, Settings), on the title.
static void open_help(void) {
    pause_flow_open(&g_hf, &g_settings, 0);
    pause_menu_open_help(&g_hf.m);
    g_scene = SCENE_HELP;
    glog("title: Help & Options");
}

static void draw_help(float sw, float sh) {
    if (g_hf.editing) {
        draw_editor(&g_hf, sw, sh);
        return;
    }
    if (!g_pause_mv) return;
    float k = fminf(sw / 848.0f, sh / 480.0f);
    float ox = (sw - 848.0f * k) / 2, oy = (sh - 480.0f * k) / 2;
    render_begin(&g_pause_ui);
    g_pause_ui.view[2] = sw;
    g_pause_ui.view[3] = sh;
    pause_menu_build(&g_hf.m, g_pause_mv, k, &g_pause_ui);
    if (g_hf.m.page == PG_BOOK && !g_hf.m.book_new) help_book_build(&g_hf.hb, g_pause_mv, k, &g_pause_ui);
    shift_list(&g_pause_ui, ox, oy);
    gl_draw_list(&g_pause_ui, sw, sh);
}

// The keys and the pad: up/down move the cursor, accept chooses, back goes back.
static void title_input(unsigned pressed) {
    if (g_scene == SCENE_HELP) {
        pause_flow_update(&g_hf, &g_touch_layout, (int)g_surf_w, (int)g_surf_h, 0,
                          pressed & ~(g_hf.editing ? ED_IGNORED : 0), 1.0f / 30.0f);
        if (g_hf.sound >= 0) {
            audio_sfx_play(g_hf.sound == 0 ? "sound_toggle_b.wav" : "sound_player_select.wav", 1, 0, 0, &g_pf);
            g_hf.sound = -1;
        }
        if (g_hf.settings_changed) {
            g_hf.settings_changed = 0;
            apply_settings();
            save_settings();
        }
        if (g_hf.layout_changed) {
            g_hf.layout_changed = 0;
            if (!touch_layout_save(&g_touch_layout, g_touch_path)) LOGE_("could not write touch.txt\n");
        }
        if (!g_hf.open) {
            g_scene = SCENE_TITLE;   // back to the title's buttons, cursor where it was
            glog("title: back from Help & Options");
        }
        return;
    }
    if (g_scene == SCENE_TITLE) {
        if (pressed & PF_UP) title_highlight((g_title_item + 2) % 3);
        if (pressed & PF_DOWN) title_highlight((g_title_item + 1) % 3);
        if (pressed & PF_ACCEPT) title_press(g_title_item);
    } else if (g_scene == SCENE_MODES) {
        if (g_modes) cc_modemenu_tick(g_vm, g_modes);   // the hand's easing, every frame
        if (pressed & PF_BACK) {
            title_show();   // a fresh title: the mode menu goes with its root
            return;
        }
        int from = g_mode_item;
        if (pressed & PF_UP) g_mode_item = (g_mode_item + CC_MODE_ITEMS - 1) % CC_MODE_ITEMS;
        if (pressed & PF_DOWN) g_mode_item = (g_mode_item + 1) % CC_MODE_ITEMS;
        if (g_modes && g_mode_item != from) cc_modemenu_point(g_vm, g_modes, from, g_mode_item);
        if (pressed & PF_ACCEPT) title_press(g_mode_item);
    }
}

int game_start(const GamePaths *paths, ViewMode mode, float surf_w, float surf_h) {
    g_paths = *paths;
    setenv("AS_CALLS", "1", 1);   // trace the script calls (see warn_cb); must be set before the VM reads it
    {
        char lp[1024];
        join(lp, sizeof lp, g_paths.save_dir, "game_log.txt");
        g_log = fopen(lp, "w");
    }
    glog("start: data=%s save=%s view=%d surface=%.0fx%.0f", g_paths.data_dir, g_paths.save_dir, (int)mode,
         surf_w, surf_h);
    g_mode = mode;
    g_surf_w = surf_w;
    g_surf_h = surf_h;

    if (!gl_draw_init()) {
        LOGE_("GL renderer init failed\n");
        return 0;
    }
    swf_bitmap_loaded = gl_bitmap_loaded;
    touch_assets_load();
    {
        static const unsigned char white[4] = {255, 255, 255, 255};
        g_white = gl_texture_create(1, 1, white);
    }

    // Settings: the screen the player last chose wins over the one the app passed in.
    settings_defaults(&g_settings);     // screen: ultrawide (HB_SCREEN_DEVICE) unless the player chose another
    (void)mode;                         // the app's preference is not used; the default is ultrawide
    join(g_settings_path, sizeof g_settings_path, g_paths.save_dir, "settings.txt");
    settings_load(&g_settings, g_settings_path);
    memset(&g_pf, 0, sizeof g_pf);
    g_prev_pf = 0;
    g_prev_cc = 0;
    g_pause_select = 0;
    if (!audio_init(g_paths.data_dir)) LOGE_("no audio output, the game runs silent\n");
    cc_music_play = audio_music_play;
    cc_music_stop = audio_music_stop;

    // The game's text table and font. Text is left out without them, as on the Vita.
    char path[1024];
    join(path, sizeof path, g_paths.data_dir, "strings_en.txt");
    if (!strtab_load(path)) LOGE_("no strings_en.txt, menus will be empty\n");

    join(path, sizeof path, g_paths.data_dir, "fonts/synjUnicode_20.fnt");
    char dds[1024];
    join(dds, sizeof dds, g_paths.data_dir, "fonts/synjUnicode_20_0.dds");
    char ferr[256] = {0};
    HostFont *font = hostfont_load(path, dds, ferr, sizeof ferr);
    if (font) {
        gl_bitmap_loaded(&font->atlas);
        as_render_set_font(font);
    } else {
        LOGE_("font: %s\n", ferr);
    }

    g_start = load_movie(NULL, "MAIN.swf");
    if (!g_start) {
        LOGE_("MAIN.swf is missing or unreadable\n");
        return 0;
    }

    // The button clips for the touch controls come from the game's own pause movie.
    g_pause_mv = load_movie(NULL, "PAUSE.swf");
    touch_overlay_init(g_pause_mv);

    // The title's file: its exported symbols (the menu's clips and buttons), for the title work.
    g_menu = load_movie(NULL, "MENU.swf");
    if (g_menu) {
        glog("MENU.swf exports:");
        for (int c = 0; c < 65536; c++) {
            if (g_menu->chars[c].export && g_menu->names[g_menu->chars[c].export])
                glog("  export %s type=%d", g_menu->names[g_menu->chars[c].export], (int)g_menu->chars[c].type);
        }
    } else {
        glog("MENU.swf missing (the title needs it): going straight to MAIN.swf");
    }

    touch_layout_default(&g_touch_layout);
    join(g_touch_path, sizeof g_touch_path, g_paths.save_dir, "touch.txt");
    touch_layout_load(&g_touch_layout, g_touch_path);
    touch_input_reset(&g_touch);

    g_vm = as_new(load_movie);
    g_vm->rand_state = (uint32_t)time(NULL) ^ 0x9E3779B9u;
    g_vm->warn = warn_cb;
    g_vm->sound_start = snd_start;
    g_vm->sound_stop = snd_stop;
    cc_host_init(g_vm);
    as_render_init(g_vm);
    cc_fresh_set(0);
    apply_settings();

    join(path, sizeof path, g_paths.save_dir, "save.dat");
    cc_storage_load(path);
    join(path, sizeof path, g_paths.save_dir, "achievements.dat");
    cc_achievements_load(path);

    if (g_menu) {
        title_show();
    } else {
        g_scene = SCENE_GAME;
        g_vm->root = as_mc_new(g_vm, g_start, &g_start->root, NULL, 0);
        cc_loading_attach(g_vm);
    }

    g_last_time = now_seconds();
    g_acc = 0;
    g_since_save = 0;
    g_ready = 1;
    LOGI_("game started: stage %dx%d\n", g_start->stage_w, g_start->stage_h);
    glog("started: MAIN.swf stage %dx%d", g_start->stage_w, g_start->stage_h);
    g_next_heartbeat = 0;
    return 1;
}

void game_resize(float surf_w, float surf_h) {
    g_surf_w = surf_w;
    g_surf_h = surf_h;
}

void game_set_view(ViewMode mode) { g_mode = mode; }

void game_set_buttons(uint32_t bits) {
    g_buttons = bits;
    if (bits != g_last_logged_buttons) {   // a change of button state, not every frame
        g_last_logged_buttons = bits;
        glog("buttons 0x%x", (unsigned)bits);
    }
}

void game_touch_down(int id, float x, float y) {
    pthread_mutex_lock(&g_touch_lock);
    touch_input_down(&g_touch, &g_touch_layout, (int)g_surf_w, (int)g_surf_h, id, x, y);
    pthread_mutex_unlock(&g_touch_lock);
}

void game_touch_move(int id, float x, float y) {
    pthread_mutex_lock(&g_touch_lock);
    touch_input_move(&g_touch, &g_touch_layout, (int)g_surf_w, (int)g_surf_h, id, x, y);
    pthread_mutex_unlock(&g_touch_lock);
}

void game_touch_up(int id) {
    pthread_mutex_lock(&g_touch_lock);
    touch_input_up(&g_touch, id);
    pthread_mutex_unlock(&g_touch_lock);
}

// Quit was chosen on the title: the activity closes (polled by the activity).
int game_quit_requested(void) { return g_quit_request; }

void game_frame(void) {
    stage_start();
    if (!g_ready) {
        clear_surface();
        return;
    }

    double now = now_seconds();
    double tick = 1.0 / TICKS_PER_SECOND;
    float frame_dt = (float)(now - g_last_time);   // real time since the last frame, for the menus
    if (frame_dt > 0.1f) frame_dt = 0.1f;
    g_acc += now - g_last_time;
    g_last_time = now;
    if (g_acc > MAX_TICKS_PER_FRAME * tick) g_acc = MAX_TICKS_PER_FRAME * tick;   // after a stall, don't run a burst

    // The pad state for this pass: the gamepad's buttons plus the fingers on the touch controls.
    pthread_mutex_lock(&g_touch_lock);
    uint32_t touch_bits = touch_input_bits(&g_touch, &g_touch_layout, (int)g_surf_w, (int)g_surf_h);
    pthread_mutex_unlock(&g_touch_lock);
    uint32_t cc = g_buttons | touch_bits;
    static uint32_t last_touch_bits;     // log each change of the touch buttons, as game_set_buttons does
    if (touch_bits != last_touch_bits) {
        last_touch_bits = touch_bits;
        glog("touch 0x%x (paused=%d)", (unsigned)touch_bits, g_pf.open);
    }
    unsigned pf = menu_bits(cc);
    unsigned pf_pressed = pf & ~g_prev_pf;
    g_prev_pf = pf;
    if (g_scene != SCENE_GAME) title_input(pf_pressed);

    // Start (the pause button) and Select (the map button) open the pause menu on the press, once
    // per press: the edge, not the hold. In a level the menu offers Exit To Map, and the map button
    // opens it with that line chosen. g_bNoPause is the scripts' own switch for the menu.
    int just_opened = 0;
    uint32_t edge = cc & ~g_prev_cc;
    g_prev_cc = cc;
    if (g_scene == SCENE_GAME && (edge & (BIT(CCB_START) | BIT(CCB_SELECT)))) {
        glog("press start=%d select=%d paused=%d level=%d map=%d select_screen=%d nopause=%d",
             (edge & BIT(CCB_START)) != 0, (edge & BIT(CCB_SELECT)) != 0, g_pf.open, in_level(g_vm),
             in_loader(g_vm, "MAP.swf"), in_select(g_vm),
             as_tobool(g_vm, cc_flash_global(g_vm, "g_bNoPause")));
    }
    if (g_scene == SCENE_GAME && !g_pf.open && (edge & (BIT(CCB_START) | BIT(CCB_SELECT))) &&
        !as_tobool(g_vm, cc_flash_global(g_vm, "g_bNoPause"))) {
        int level = in_level(g_vm);
        int on_map = !level && in_loader(g_vm, "MAP.swf");
        int select = !level && !on_map && in_select(g_vm);
        g_pause_select = select;
        pause_flow_open(&g_pf, &g_settings, !level);   // Exit To Map only in a level
        if (level && (edge & BIT(CCB_SELECT)) && !(edge & BIT(CCB_START))) g_pf.m.sel = 3;   // the Exit To Map line
        if (!select) cc_set_flash_global(g_vm, "g_nPort1State", as_num(2));
        glog("pause opened: level=%d map=%d select=%d edge=0x%x", level, on_map, select, (unsigned)edge);
        just_opened = 1;
    }
    // Start and Select are the menu's while it's open (game_bits = 0 then). When the scripts block the
    // pause (g_bNoPause), Start goes to the game, as on the Vita: at character select it may be how a
    // player joins.
    uint32_t game_bits = cc & ~BIT(CCB_SELECT);
    if (g_pf.open) game_bits = 0;
    memset(cc_keys, 0, sizeof cc_keys);
    cc_port_keys(1, game_bits);

    // The menu takes this frame's presses; closing it sets the game's state as the Vita does.
    editor_touch();
    if (g_pf.open && !just_opened) {
        pause_flow_update(&g_pf, &g_touch_layout, (int)g_surf_w, (int)g_surf_h, pf & ~(g_pf.editing ? ED_IGNORED : 0),
                          pf_pressed & ~(g_pf.editing ? ED_IGNORED : 0), frame_dt);
        if (g_pf.settings_changed) {
            g_pf.settings_changed = 0;
            apply_settings();
            save_settings();
        }
        if (g_pf.layout_changed) {
            g_pf.layout_changed = 0;
            if (!touch_layout_save(&g_touch_layout, g_touch_path)) LOGE_("could not write touch.txt\n");
        }
        if (g_pf.sound >= 0)
            audio_sfx_play(g_pf.sound == 0 ? "sound_toggle_b.wav" : "sound_player_select.wav", 1, 0, 0, &g_pf);
        if (!g_pf.open) {
            if (g_pf.result == PFR_TO_TITLE) {
                // Back to the title, as at start (MENU.swf); MAIN.swf starts again from Local Game.
                if (g_menu) title_show();
                else { g_vm->root = as_mc_new(g_vm, g_start, &g_start->root, NULL, 0); cc_loading_attach(g_vm); }
            } else if (!g_pause_select) {   // at character select the scripts aren't told
                cc_set_flash_global(g_vm, "g_nPort1State",
                                    as_num(g_pf.result == PFR_TO_MAP ? 3 : 1));   // 3: back to the map
            }
        }
    }
    stage_mark("input and menus");
    if (g_pf.open) g_acc = 0;   // the game stands still under the menu, with no burst after it

    {
        static int last_nopause = -1, last_level = -1;
        int np = as_tobool(g_vm, cc_flash_global(g_vm, "g_bNoPause"));
        int lv = in_level(g_vm);
        if (np != last_nopause) { glog("nopause changed to %d (level=%d)", np, lv); last_nopause = np; }
        if (lv != last_level) { glog("level changed to %d", lv); last_level = lv; }
    }

    // Once per level start: the HUD and player clips, for the item icon (see dump_clips).
    if (in_level(g_vm)) {
        if (!g_item_dumped) {
            g_item_dumped = 1;
            glog("--- level start: HUD and player clips ---");
            dump_clips(mc_at(g_vm, "hud1"), 0, 3);
            dump_clips(mc_at(g_vm, "loader.game.game"), 0, 2);
            dump_equipped(g_vm);
        }
    } else {
        g_item_dumped = 0;
    }

    // Every two seconds: where the game is and what it is waiting for.
    if (now >= g_next_heartbeat) {
        g_next_heartbeat = now + 2.0;
        int lvl = in_level(g_vm), mp = in_loader(g_vm, "MAP.swf"), sel = in_select(g_vm);
        int nopause = as_tobool(g_vm, cc_flash_global(g_vm, "g_bNoPause"));
        if (lvl) dump_equipped(g_vm);
        glog("heartbeat: ticks=%d buttons=0x%x touch=0x%x paused=%d level=%d map=%d select=%d nopause=%d root=%p",
             g_ticks, (unsigned)g_buttons, (unsigned)touch_bits, g_pf.open, lvl, mp, sel, nopause, (void *)g_vm->root);
    }

    int ticked = 0;
    while (g_acc >= tick) {
        g_ticks++;
        cc_volleyball_tick(g_vm);
        as_tick(g_vm);
        as_gc(g_vm);
        g_acc -= tick;
        pthread_mutex_lock(&g_touch_lock);
        touch_input_tick(&g_touch);
        pthread_mutex_unlock(&g_touch_lock);
        ticked = 1;
    }

    if (ticked) {
        g_since_save += tick;
        if (cc_save_requested) {
            cc_save_requested = 0;
            char path[1024];
            join(path, sizeof path, g_paths.save_dir, "save.dat");
            if (!cc_storage_save(path)) LOGE_("could not write save.dat\n");
        } else if (g_since_save >= SAVE_EVERY_SECONDS) {
            g_since_save = 0;
            char path[1024];
            join(path, sizeof path, g_paths.save_dir, "save.dat");
            cc_storage_save(path);
        }
    }

    stage_mark("game ticks");
    // The stage fills the view's height and keeps its proportions (view_fit.h).
    Movie *sm = scene_movie();
    ViewFit v = view_fit(g_surf_w, g_surf_h, (float)sm->stage_w, (float)sm->stage_h, g_mode);
    clear_surface();

    // Draw only inside the game's box, so a 16:9 or 4:3 frame keeps black bars around it.
    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint)v.box_x, (GLint)(g_surf_h - v.box_y - v.box_h), (GLsizei)v.box_w, (GLsizei)v.box_h);
    glClearColor(sm->bg[0] / 255.0f, sm->bg[1] / 255.0f, sm->bg[2] / 255.0f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    // Twips (20 per pixel) to surface pixels: scale, then the stage origin.
    float s = v.scale / 20.0f;
    Mat screen = {s, 0, 0, s, v.ox, v.oy};
    render_begin(&g_vb);
    as_render_mc(g_vm->root, screen, CX_IDENTITY, &g_vb);
    gl_draw_list(&g_vb, g_surf_w, g_surf_h);
    glDisable(GL_SCISSOR_TEST);
    stage_mark("stage draw");

    // The menu over the frozen game, then the touch controls over the whole surface.
    // The title's glow (the power button for Quit, lit when chosen): cc_menu_power_button's triangles.
    if (g_scene == SCENE_TITLE && g_panel) {
        static CcVert glow[1200];
        int gn = cc_menu_power_button(g_panel, screen, glow, 1200);
        gl_draw_tris(glow, gn, g_surf_w, g_surf_h);
    }
    if (g_scene == SCENE_HELP) draw_help(g_surf_w, g_surf_h);
    if (g_scene == SCENE_GAME && g_pf.open) draw_pause(g_surf_w, g_surf_h);
    stage_mark("menu draw");
    pthread_mutex_lock(&g_touch_lock);
    touch_overlay_build(&g_touch_layout, &g_touch, (int)g_surf_w, (int)g_surf_h, &g_overlay, g_quads, &g_nquads);
    pthread_mutex_unlock(&g_touch_lock);
    gl_draw_list(&g_overlay, g_surf_w, g_surf_h);
    for (int i = 0; i < g_nquads; i++) {
        const TouchQuad *q = &g_quads[i];
        gl_draw_quad(q->tex, q->x, q->y, q->w, q->h, q->alpha, g_surf_w, g_surf_h);
    }
    stage_mark("touch controls");
}

void game_stop(void) {
    if (!g_ready) return;
    glog("stop after %d ticks", g_ticks);
    if (g_log) fclose(g_log);
    g_log = NULL;
    audio_shutdown();
    char path[1024];
    join(path, sizeof path, g_paths.save_dir, "save.dat");
    cc_storage_save(path);   // achievements are written as they unlock (cc_achievements_load's path)
    g_ready = 0;
    gl_draw_shutdown();
}
