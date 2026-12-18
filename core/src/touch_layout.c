#include "touch_layout.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cc_host.h"

// Reference layout: the player's drawing, 2772x1280. Positions measured from its colour blobs.
#define REF_H 1280.0f
#define REF_W 2772.0f

static const char *NAMES[TL_COUNT] = {"joy", "obj", "def", "mag", "a", "y", "x", "map", "pause"};

// The bits each button presses (cc_host.h). The item bar is a swipe, not a button.
static const uint32_t BITS[TL_COUNT] = {
    0,                                                        // joystick: directions, see touch_input_bits
    0,                                                        // item bar: swipes
    (1u << CCB_PROJECTILE) | (1u << CCB_BACK),                // DEF = circle
    (1u << CCB_MAGIC),                                        // MAG = R trigger
    (1u << CCB_PUNCH1),                                       // A = square (light attack)
    (1u << CCB_PUNCH2),                                       // Y = triangle (heavy attack)
    (1u << CCB_JUMP) | (1u << CCB_ACCEPT),                    // X = cross
    (1u << CCB_SELECT),                                       // MAP
    (1u << CCB_START),                                        // pause
};

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void touch_layout_default(TouchLayout *L) {
    // Each entry: right side?, centre x, centre y (reference px), radius (reference px).
    static const struct { int right; float x, y, r; } REF[TL_COUNT] = {
        {0, 318, 1002, 221.5f},   // joystick octagon, 443 wide
        {0, 138, 607, 105.5f},    // item bar, 211 wide
        {1, 2176, 784, 101.5f},   // DEF
        {1, 2402, 814, 100.5f},   // MAG
        {1, 2631, 834, 99.0f},    // A
        {1, 2257, 1002, 98.0f},   // Y
        {1, 2503, 1051, 129.0f},  // X, the largest of the face buttons in the drawing
        {1, 2454, 116, 92.0f},    // MAP
        {1, 2652, 124, 84.0f},    // pause
    };
    for (int e = 0; e < TL_COUNT; e++) {
        TouchElem *t = &L->el[e];
        t->right = REF[e].right;
        t->x = (t->right ? (REF_W - REF[e].x) : REF[e].x) / REF_H;
        t->y = REF[e].y / REF_H;
        t->r = REF[e].r / REF_H;
        t->dx = t->dy = 0;
        t->scale = 1;
        t->alpha = 0.7f;   // the layout asks for a little less opacity than full
    }
}

void touch_geometry(const TouchLayout *L, int surf_w, int surf_h, int e, float *cx, float *cy, float *r) {
    const TouchElem *t = &L->el[e];
    float unit = (float)surf_h;             // one screen-height unit, in pixels
    float x = t->x + t->dx;                 // dx, dy are stored in screen-height units
    float y = t->y + t->dy;
    *cx = t->right ? surf_w - x * unit : x * unit;
    *cy = y * unit;
    *r = t->r * unit * t->scale;
}

int touch_hit(const TouchLayout *L, int surf_w, int surf_h, float px, float py) {
    int best = -1;
    float best_d = 1e30f;
    for (int e = 0; e < TL_COUNT; e++) {
        float cx, cy, r;
        touch_geometry(L, surf_w, surf_h, e, &cx, &cy, &r);
        float d = hypotf(px - cx, py - cy);
        // The joystick and the item bar are big targets: their whole area counts, the buttons a little more than their art.
        float slop = (e == TL_JOY || e == TL_OBJ) ? 1.0f : 1.15f;
        if (d <= r * slop && d < best_d) {
            best = e;
            best_d = d;
        }
    }
    return best;
}

// dx/dy are kept in screen-height units so they scale with the screen like everything else.
void touch_edit_move(TouchLayout *L, int surf_w, int surf_h, int e, float dpx, float dpy) {
    TouchElem *t = &L->el[e];
    float unit = (float)surf_h;
    t->dx += (t->right ? -dpx : dpx) / unit;
    t->dy += dpy / unit;
    // Keep the element on screen: its centre stays within the surface.
    float cx, cy, r;
    touch_geometry(L, surf_w, surf_h, e, &cx, &cy, &r);
    float nx = clampf(cx, r * 0.5f, surf_w - r * 0.5f);
    float ny = clampf(cy, r * 0.5f, surf_h - r * 0.5f);
    float ox = nx - cx, oy = ny - cy;
    t->dx += (t->right ? -ox : ox) / unit;
    t->dy += oy / unit;
}

void touch_edit_scale(TouchLayout *L, int e, float factor) {
    L->el[e].scale = clampf(L->el[e].scale * factor, 0.5f, 1.6f);
}

void touch_edit_alpha(TouchLayout *L, int e, float alpha) {
    L->el[e].alpha = clampf(alpha, 0.2f, 1.0f);
}

int touch_layout_save(const TouchLayout *L, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    for (int e = 0; e < TL_COUNT; e++) {
        const TouchElem *t = &L->el[e];
        fprintf(f, "%s=%.5f,%.5f,%.4f,%.3f\n", NAMES[e], t->dx, t->dy, t->scale, t->alpha);
    }
    fclose(f);
    return 1;
}

int touch_layout_load(TouchLayout *L, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[160];
    while (fgets(line, sizeof line, f)) {
        char name[32];
        float dx, dy, scale, alpha;
        if (sscanf(line, "%31[^=]=%f,%f,%f,%f", name, &dx, &dy, &scale, &alpha) != 5) continue;
        for (int e = 0; e < TL_COUNT; e++) {
            if (strcmp(name, NAMES[e]) == 0) {
                TouchElem *t = &L->el[e];
                t->dx = dx;
                t->dy = dy;
                t->scale = clampf(scale, 0.5f, 1.6f);
                t->alpha = clampf(alpha, 0.2f, 1.0f);
            }
        }
    }
    fclose(f);
    return 1;
}

// ---- input -------------------------------------------------------------------------------

// Stick travel: a light tilt walks, a full tilt runs (the Vita's rule, main.c pad_buttons).
#define STICK_WALK 0.25f
#define STICK_RUN 0.7f
#define SWIPE_PULSE_TICKS 2

void touch_input_reset(TouchInput *t) { memset(t, 0, sizeof *t); }

static TouchPointer *find(TouchInput *t, int id) {
    for (int i = 0; i < TOUCH_MAX_POINTERS; i++)
        if (t->p[i].active && t->p[i].id == id) return &t->p[i];
    return NULL;
}

void touch_input_down(TouchInput *t, const TouchLayout *L, int surf_w, int surf_h, int id, float x, float y) {
    TouchPointer *p = NULL;
    for (int i = 0; i < TOUCH_MAX_POINTERS && !p; i++)
        if (!t->p[i].active) p = &t->p[i];
    if (!p) return;
    p->active = 1;
    p->id = id;
    p->x = x;
    p->y = y;
    p->el = touch_hit(L, surf_w, surf_h, x, y);
    p->swipe_x = x;
}

void touch_input_move(TouchInput *t, const TouchLayout *L, int surf_w, int surf_h, int id, float x, float y) {
    (void)surf_w;
    TouchPointer *p = find(t, id);
    if (!p) return;
    p->x = x;
    p->y = y;
    // The item bar: each step of a swipe switches one item, as a flick of the right stick does on the Vita.
    if (p->el == TL_OBJ) {
        float step = surf_h * 0.04f;
        if (x - p->swipe_x > step) {
            t->pulse_r2 = SWIPE_PULSE_TICKS;
            p->swipe_x = x;
        } else if (p->swipe_x - x > step) {
            t->pulse_l2 = SWIPE_PULSE_TICKS;
            p->swipe_x = x;
        }
    }
    (void)L;
}

void touch_input_up(TouchInput *t, int id) {
    TouchPointer *p = find(t, id);
    if (p) memset(p, 0, sizeof *p);
}

// Joystick: the knob follows the finger from the joystick's centre. Each axis: light walks, full runs.
static uint32_t stick_bits(const TouchLayout *L, int surf_w, int surf_h, const TouchPointer *p) {
    float cx, cy, r;
    touch_geometry(L, surf_w, surf_h, TL_JOY, &cx, &cy, &r);
    float travel = r * 0.6f;
    float vx = clampf((p->x - cx) / travel, -1.0f, 1.0f);
    float vy = clampf((p->y - cy) / travel, -1.0f, 1.0f);
    uint32_t k = 0;
    if (vx <= -STICK_RUN) k |= 1u << CCB_LEFT;
    else if (vx <= -STICK_WALK) k |= 1u << CCB_WALK_LEFT;
    if (vx >= STICK_RUN) k |= 1u << CCB_RIGHT;
    else if (vx >= STICK_WALK) k |= 1u << CCB_WALK_RIGHT;
    if (vy <= -STICK_RUN) k |= 1u << CCB_UP;
    else if (vy <= -STICK_WALK) k |= 1u << CCB_WALK_UP;
    if (vy >= STICK_RUN) k |= 1u << CCB_DOWN;
    else if (vy >= STICK_WALK) k |= 1u << CCB_WALK_DOWN;
    return k;
}

uint32_t touch_input_bits(const TouchInput *t, const TouchLayout *L, int surf_w, int surf_h) {
    uint32_t k = 0;
    for (int i = 0; i < TOUCH_MAX_POINTERS; i++) {
        const TouchPointer *p = &t->p[i];
        if (!p->active || p->el < 0) continue;
        if (p->el == TL_JOY) k |= stick_bits(L, surf_w, surf_h, p);
        else k |= BITS[p->el];
    }
    if (t->pulse_l2 > 0) k |= 1u << CCB_L2;
    if (t->pulse_r2 > 0) k |= 1u << CCB_R2;
    return k;
}

void touch_input_tick(TouchInput *t) {
    if (t->pulse_l2 > 0) t->pulse_l2--;
    if (t->pulse_r2 > 0) t->pulse_r2--;
}

int touch_input_pressed(const TouchInput *t, int e) {
    for (int i = 0; i < TOUCH_MAX_POINTERS; i++)
        if (t->p[i].active && t->p[i].el == e) return 1;
    return 0;
}
