#include "touch_overlay.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "as_render.h"
#include "touch_assets.h"

// The face buttons as the game draws them: the clip names in PAUSE.swf, by control.
static const char *FACE_CLIP[TL_COUNT] = {
    0, 0,
    "Bbutton",    // DEF = circle (red)
    "Rtrigger",   // MAG = R trigger
    "Abutton",    // A = green
    "Ybutton",    // Y = yellow
    "Xbutton",    // X = blue
    0, 0,
};

static const Movie *g_pause;
static int g_cid[TL_COUNT];
static float g_bounds[TL_COUNT][4];   // stage pixels, the clip's own box

static int find_export(const Movie *mv, const char *name) {
    for (int c = 0; c < 65536; c++)
        if (mv->chars[c].export && mv->names[mv->chars[c].export] && !strcmp(mv->names[mv->chars[c].export], name))
            return c;
    return -1;
}

// The clip's box at identity, in stage pixels, from its tessellated meshes (twips / 20).
static void clip_box(const Movie *mv, int cid, float b[4]) {
    b[0] = b[1] = 1e30f;
    b[2] = b[3] = -1e30f;
    DrawList dl = {0};
    render_begin(&dl);
    render_char((Movie *)mv, cid, MAT_IDENTITY, CX_IDENTITY, 0, &dl);
    for (int k = 0; k < dl.n; k++) {
        const DrawItem *it = &dl.items[k];
        if (!it->mesh) continue;
        const float *mb = it->mesh->bounds;
        float xs[2] = {mb[0], mb[2]}, ys[2] = {mb[1], mb[3]};
        for (int i = 0; i < 2; i++)
            for (int j = 0; j < 2; j++) {
                float x = it->m.a * xs[i] + it->m.c * ys[j] + it->m.tx;
                float y = it->m.b * xs[i] + it->m.d * ys[j] + it->m.ty;
                if (x < b[0]) b[0] = x;
                if (y < b[1]) b[1] = y;
                if (x > b[2]) b[2] = x;
                if (y > b[3]) b[3] = y;
            }
    }
    for (int i = 0; i < 4; i++) b[i] /= 20;
    free(dl.items);
    free(dl.cmd);
    free(dl.cv);
}

void touch_overlay_init(const Movie *pause_mv) {
    g_pause = pause_mv;
    for (int e = 0; e < TL_COUNT; e++) {
        g_cid[e] = -1;
        memset(g_bounds[e], 0, sizeof g_bounds[e]);
        if (!g_pause || !FACE_CLIP[e]) continue;
        g_cid[e] = find_export(g_pause, FACE_CLIP[e]);
        if (g_cid[e] >= 0 && g_pause->chars[g_cid[e]].type == CHAR_SPRITE) clip_box(g_pause, g_cid[e], g_bounds[e]);
        else g_cid[e] = -1;
    }
}

// A clip centred at (x, y) with diameter d, in surface pixels. Same maths as the controls page's buttons.
static void face_clip(DrawList *out, int e, float x, float y, float d, float alpha) {
    float *b = g_bounds[e];
    float w = fmaxf(b[2] - b[0], b[3] - b[1]);
    if (w <= 0) return;
    float s = d / w;                       // surface pixels per stage pixel
    float bcx = (b[0] + b[2]) / 2, bcy = (b[1] + b[3]) / 2;
    Mat m = {s / 20, 0, 0, s / 20, x - bcx * s, y - bcy * s};
    CXform cx = {{1, 1, 1, alpha}, {0, 0, 0, 0}};
    render_char((Movie *)g_pause, g_cid[e], m, cx, 0, out);
}

static void add_quad(TouchQuad *q, int *n, unsigned tex, float x, float y, float w, float h, float alpha) {
    if (!tex || *n >= TOUCH_MAX_QUADS) return;
    q[*n] = (TouchQuad){tex, x, y, w, h, alpha};
    (*n)++;
}

void touch_overlay_build(const TouchLayout *L, const TouchInput *in, int surf_w, int surf_h,
                         DrawList *clips, TouchQuad *quads, int *nquads) {
    *nquads = 0;
    render_begin(clips);

    for (int e = TL_DEF; e <= TL_X; e++) {
        if (g_cid[e] < 0 || e == TL_MAP || e == TL_PAUSE || e == TL_DEF || e == TL_MAG) continue;
        float cx, cy, r;
        touch_geometry(L, surf_w, surf_h, e, &cx, &cy, &r);
        float alpha = L->el[e].alpha * (touch_input_pressed(in, e) ? 1.0f : 0.9f);
        face_clip(clips, e, cx, cy, 2 * r, alpha);
    }

    // Joystick: the base, and the knob at the finger (held within its travel).
    float cx, cy, r;
    touch_geometry(L, surf_w, surf_h, TL_JOY, &cx, &cy, &r);
    float a = L->el[TL_JOY].alpha;
    add_quad(quads, nquads, touch_asset_tex(TA_JOY_BASE), cx - r, cy - r, 2 * r, 2 * r, a);
    float kx = cx, ky = cy;
    for (int i = 0; i < TOUCH_MAX_POINTERS; i++) {
        const TouchPointer *p = &in->p[i];
        if (p->active && p->el == TL_JOY) {
            float dx = p->x - cx, dy = p->y - cy;
            float travel = r * 0.6f, len = hypotf(dx, dy);
            if (len > travel && len > 0) {
                dx = dx / len * travel;
                dy = dy / len * travel;
            }
            kx = cx + dx;
            ky = cy + dy;
        }
    }
    float kr = r * 0.45f;
    add_quad(quads, nquads, touch_asset_tex(TA_JOY_KNOB), kx - kr, ky - kr, 2 * kr, 2 * kr, a);

    // Item bar, map and pause: the player's art at their positions.
    touch_geometry(L, surf_w, surf_h, TL_OBJ, &cx, &cy, &r);
    add_quad(quads, nquads, touch_asset_tex(TA_OBJ), cx - r, cy - r, 2 * r, 2 * r, L->el[TL_OBJ].alpha);

    touch_geometry(L, surf_w, surf_h, TL_MAP, &cx, &cy, &r);
    add_quad(quads, nquads, touch_asset_tex(TA_MAP), cx - r * 1.17f, cy - r, 2 * r * 1.17f, 2 * r,
             L->el[TL_MAP].alpha);

    touch_geometry(L, surf_w, surf_h, TL_PAUSE, &cx, &cy, &r);
    add_quad(quads, nquads, touch_asset_tex(TA_PAUSE), cx - r, cy - r, 2 * r, 2 * r, L->el[TL_PAUSE].alpha);

    // DEF and MAG: the player's own button art, lit while a finger is on them.
    for (int e = TL_DEF; e <= TL_MAG; e += TL_MAG - TL_DEF) {
        touch_geometry(L, surf_w, surf_h, e, &cx, &cy, &r);
        float a = L->el[e].alpha * (touch_input_pressed(in, e) ? 1.0f : 0.9f);
        add_quad(quads, nquads, touch_asset_tex(e == TL_DEF ? TA_DEF : TA_MAG), cx - r, cy - r, 2 * r, 2 * r, a);
    }
}
