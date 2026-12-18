#include "view_fit.h"

// The largest box of aspect a (w/h) inside surf_w x surf_h, centred.
static void fit_aspect(float surf_w, float surf_h, float a, float *x, float *y, float *w, float *h) {
    if (surf_w / surf_h > a) {       // surface is wider: fill the height
        *h = surf_h;
        *w = surf_h * a;
    } else {                         // surface is narrower: fill the width
        *w = surf_w;
        *h = surf_w / a;
    }
    *x = (surf_w - *w) / 2;
    *y = (surf_h - *h) / 2;
}

ViewFit view_fit(float surf_w, float surf_h, float stage_w, float stage_h, ViewMode mode) {
    ViewFit v;
    switch (mode) {
    case VIEW_16_9: fit_aspect(surf_w, surf_h, 16.0f / 9.0f, &v.box_x, &v.box_y, &v.box_w, &v.box_h); break;
    case VIEW_4_3:  fit_aspect(surf_w, surf_h, 4.0f / 3.0f, &v.box_x, &v.box_y, &v.box_w, &v.box_h); break;
    case VIEW_DEVICE:
    default:
        v.box_x = 0; v.box_y = 0; v.box_w = surf_w; v.box_h = surf_h;
        break;
    }

    // The stage always fills the box's height; width follows the same scale, so nothing is stretched.
    // On a wider box the extra width is centred and shows whatever the level draws there.
    v.scale = stage_h > 0 ? v.box_h / stage_h : 1.0f;
    v.ox = v.box_x + (v.box_w - stage_w * v.scale) / 2;
    v.oy = v.box_y;
    return v;
}

void view_surface_to_stage(const ViewFit *v, float sx, float sy, float *stage_x, float *stage_y) {
    float s = v->scale > 0 ? v->scale : 1.0f;
    *stage_x = (sx - v->ox) / s;
    *stage_y = (sy - v->oy) / s;
}
