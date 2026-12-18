#include "touch_editor.h"

// How fast the directions move a control, in screen heights a second, and the steps of size
// (each press) and opacity (each press of a shoulder).
#define MOVE_SPEED 0.35f
#define SIZE_STEP 1.08f
#define ALPHA_STEP 0.1f

void touch_editor_open(TouchEditor *ed) {
    ed->sel = TL_JOY;
    ed->changed = 0;
    ed->open = 1;
}

int touch_editor_update(TouchEditor *ed, TouchLayout *L, int surf_w, int surf_h,
                        unsigned held, unsigned pressed, float dt) {
    if (!ed->open) return 0;

    if (pressed & TE_BACK) {
        ed->open = 0;
        return 0;
    }
    if (pressed & TE_SELECT) ed->sel = (ed->sel + 1) % TL_COUNT;

    // Held directions move the control: the speed is a share of the screen height, so the
    // same gesture covers the same distance on any screen.
    float step = MOVE_SPEED * (float)surf_h * dt;
    float dpx = ((held & TE_RIGHT) ? step : 0) - ((held & TE_LEFT) ? step : 0);
    float dpy = ((held & TE_DOWN) ? step : 0) - ((held & TE_UP) ? step : 0);
    if (dpx != 0 || dpy != 0) {
        touch_edit_move(L, surf_w, surf_h, ed->sel, dpx, dpy);
        ed->changed = 1;
    }

    if (pressed & TE_BIGGER) {
        touch_edit_scale(L, ed->sel, SIZE_STEP);
        ed->changed = 1;
    }
    if (pressed & TE_SMALLER) {
        touch_edit_scale(L, ed->sel, 1.0f / SIZE_STEP);
        ed->changed = 1;
    }
    if (pressed & TE_NEXT) {
        touch_edit_alpha(L, ed->sel, L->el[ed->sel].alpha + ALPHA_STEP);
        ed->changed = 1;
    }
    if (pressed & TE_PREV) {
        touch_edit_alpha(L, ed->sel, L->el[ed->sel].alpha - ALPHA_STEP);
        ed->changed = 1;
    }
    return 1;
}
