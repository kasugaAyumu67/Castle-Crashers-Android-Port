#include <GLES3/gl3.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "game.h"
#include "as.h"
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

#include <pthread.h>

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

static double now_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void warn_cb(AsVm *vm, const char *msg) {
    (void)vm;
    LOGI_("AS warning: %s\n", msg);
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

    char path[1024];
    int is_level = 0;
    join(path, sizeof path, g_paths.data_dir, "game");
    strncat(path, "/", sizeof path - strlen(path) - 1);
    strncat(path, base, sizeof path - strlen(path) - 1);
    if (!file_exists(path)) {
        join(path, sizeof path, g_paths.data_dir, "levels");
        strncat(path, "/", sizeof path - strlen(path) - 1);
        strncat(path, base, sizeof path - strlen(path) - 1);
        is_level = 1;
        if (!file_exists(path)) {
            LOGE_("missing %s\n", base);
            return NULL;
        }
    }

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

int game_start(const GamePaths *paths, ViewMode mode, float surf_w, float surf_h) {
    g_paths = *paths;
    g_mode = mode;
    g_surf_w = surf_w;
    g_surf_h = surf_h;

    if (!gl_draw_init()) {
        LOGE_("GL renderer init failed\n");
        return 0;
    }
    swf_bitmap_loaded = gl_bitmap_loaded;
    touch_assets_load();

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

    touch_layout_default(&g_touch_layout);
    join(path, sizeof path, g_paths.save_dir, "touch.txt");
    touch_layout_load(&g_touch_layout, path);
    touch_input_reset(&g_touch);

    g_vm = as_new(load_movie);
    g_vm->rand_state = (uint32_t)time(NULL) ^ 0x9E3779B9u;
    g_vm->warn = warn_cb;
    cc_host_init(g_vm);
    as_render_init(g_vm);
    cc_set_auto_potion(g_vm, 0);
    cc_fresh_set(0);

    join(path, sizeof path, g_paths.save_dir, "save.dat");
    cc_storage_load(path);
    join(path, sizeof path, g_paths.save_dir, "achievements.dat");
    cc_achievements_load(path);

    g_vm->root = as_mc_new(g_vm, g_start, &g_start->root, NULL, 0);
    cc_loading_attach(g_vm);

    g_last_time = now_seconds();
    g_acc = 0;
    g_since_save = 0;
    g_ready = 1;
    LOGI_("game started: stage %dx%d\n", g_start->stage_w, g_start->stage_h);
    return 1;
}

void game_resize(float surf_w, float surf_h) {
    g_surf_w = surf_w;
    g_surf_h = surf_h;
}

void game_set_view(ViewMode mode) { g_mode = mode; }

void game_set_buttons(uint32_t bits) { g_buttons = bits; }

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

void game_frame(void) {
    if (!g_ready) {
        clear_surface();
        return;
    }

    double now = now_seconds();
    double tick = 1.0 / TICKS_PER_SECOND;
    g_acc += now - g_last_time;
    g_last_time = now;
    if (g_acc > MAX_TICKS_PER_FRAME * tick) g_acc = MAX_TICKS_PER_FRAME * tick;   // after a stall, don't run a burst

    // The pad state for this pass: the gamepad's buttons plus the fingers on the touch controls.
    pthread_mutex_lock(&g_touch_lock);
    uint32_t touch_bits = touch_input_bits(&g_touch, &g_touch_layout, (int)g_surf_w, (int)g_surf_h);
    pthread_mutex_unlock(&g_touch_lock);
    memset(cc_keys, 0, sizeof cc_keys);
    cc_port_keys(1, g_buttons | touch_bits);

    int ticked = 0;
    while (g_acc >= tick) {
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

    // The stage fills the view's height and keeps its proportions (view_fit.h).
    ViewFit v = view_fit(g_surf_w, g_surf_h, (float)g_start->stage_w, (float)g_start->stage_h, g_mode);
    clear_surface();

    // Draw only inside the game's box, so a 16:9 or 4:3 frame keeps black bars around it.
    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint)v.box_x, (GLint)(g_surf_h - v.box_y - v.box_h), (GLsizei)v.box_w, (GLsizei)v.box_h);
    glClearColor(g_start->bg[0] / 255.0f, g_start->bg[1] / 255.0f, g_start->bg[2] / 255.0f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    // Twips (20 per pixel) to surface pixels: scale, then the stage origin.
    float s = v.scale / 20.0f;
    Mat screen = {s, 0, 0, s, v.ox, v.oy};
    render_begin(&g_vb);
    as_render_mc(g_vm->root, screen, CX_IDENTITY, &g_vb);
    gl_draw_list(&g_vb, g_surf_w, g_surf_h);
    glDisable(GL_SCISSOR_TEST);

    // The touch controls over the whole surface, not clipped to the game's box.
    pthread_mutex_lock(&g_touch_lock);
    touch_overlay_build(&g_touch_layout, &g_touch, (int)g_surf_w, (int)g_surf_h, &g_overlay, g_quads, &g_nquads);
    pthread_mutex_unlock(&g_touch_lock);
    gl_draw_list(&g_overlay, g_surf_w, g_surf_h);
    for (int i = 0; i < g_nquads; i++) {
        const TouchQuad *q = &g_quads[i];
        gl_draw_quad(q->tex, q->x, q->y, q->w, q->h, q->alpha, g_surf_w, g_surf_h);
    }
}

void game_stop(void) {
    if (!g_ready) return;
    char path[1024];
    join(path, sizeof path, g_paths.save_dir, "save.dat");
    cc_storage_save(path);   // achievements are written as they unlock (cc_achievements_load's path)
    g_ready = 0;
    gl_draw_shutdown();
}
