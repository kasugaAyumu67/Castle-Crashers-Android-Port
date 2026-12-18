// On-screen controls for a phone, placed by the layout the player drew (reference 2772x1280).
// Positions are in units of the screen height, so the layout keeps its proportions on any screen.
// The right-hand group is pinned to the right edge and the left-hand group to the left, so a
// wider screen only adds space between them: the ultrawide case.
#ifndef CC_TOUCH_LAYOUT_H
#define CC_TOUCH_LAYOUT_H

#include <stdint.h>

enum { TL_JOY, TL_OBJ, TL_DEF, TL_MAG, TL_A, TL_Y, TL_X, TL_MAP, TL_PAUSE, TL_COUNT };

typedef struct {
    int right;          // pinned to the right edge (else to the left)
    float x, y;         // centre, in screen-height units: x from the pinned edge, y from the top
    float r;            // radius of the touch area, in screen-height units
    float dx, dy;       // moved by the player, same units
    float scale;        // the player's size multiplier, 0.5..1.6
    float alpha;        // the player's opacity, 0.2..1
} TouchElem;

typedef struct {
    TouchElem el[TL_COUNT];
} TouchLayout;

void touch_layout_default(TouchLayout *L);

// Centre and radius of an element on a surface of surf_w x surf_h pixels.
void touch_geometry(const TouchLayout *L, int surf_w, int surf_h, int e, float *cx, float *cy, float *r);

// The element under (px, py), or -1. The joystick and the item bar count their whole area.
int touch_hit(const TouchLayout *L, int surf_w, int surf_h, float px, float py);

// Editor edits. Moves are in surface pixels; the layout keeps the values clamped to sane ranges.
void touch_edit_move(TouchLayout *L, int surf_w, int surf_h, int e, float dpx, float dpy);
void touch_edit_scale(TouchLayout *L, int e, float factor);
void touch_edit_alpha(TouchLayout *L, int e, float alpha);

// Plain text, one line per element: name=dx,dy,scale,alpha. 1 on success.
int touch_layout_save(const TouchLayout *L, const char *path);
// Reads a saved layout over the defaults. Missing file: the defaults stay, returns 0.
int touch_layout_load(TouchLayout *L, const char *path);

// ---- input -------------------------------------------------------------------------------

#define TOUCH_MAX_POINTERS 10

typedef struct {
    int active;
    int id;             // the platform's pointer id
    int el;             // element this finger started on, or -1
    float x, y;         // current position, surface pixels
    float swipe_x;      // item bar: where the last switch step was counted
} TouchPointer;

typedef struct {
    TouchPointer p[TOUCH_MAX_POINTERS];
    int pulse_l2, pulse_r2;   // game ticks left to hold an item-switch press
} TouchInput;

void touch_input_reset(TouchInput *t);
void touch_input_down(TouchInput *t, const TouchLayout *L, int surf_w, int surf_h, int id, float x, float y);
void touch_input_move(TouchInput *t, const TouchLayout *L, int surf_w, int surf_h, int id, float x, float y);
void touch_input_up(TouchInput *t, int id);

// The CCB_* button bits this input presses now (cc_host.h).
uint32_t touch_input_bits(const TouchInput *t, const TouchLayout *L, int surf_w, int surf_h);
// Once per game tick: counts the item-switch pulses down.
void touch_input_tick(TouchInput *t);
// Whether a finger is on element e (drawn pressed).
int touch_input_pressed(const TouchInput *t, int e);

#endif
