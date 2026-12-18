// Draws the touch controls over the game: the face buttons with the game's own button clips
// (PAUSE.swf, as the controls page does), the joystick, the item bar, the map and the pause with
// the player's art. Positions and sizes come from touch_layout.h.
#ifndef CC_TOUCH_OVERLAY_H
#define CC_TOUCH_OVERLAY_H

#include "render.h"
#include "swf.h"
#include "touch_layout.h"

typedef struct {
    unsigned tex;
    float x, y, w, h;   // surface pixels
    float alpha;
} TouchQuad;

#define TOUCH_MAX_QUADS 8

// Finds the face-button clips in PAUSE.swf. Call once, after the movie is loaded.
void touch_overlay_init(const Movie *pause_mv);

// The frame's overlay: face buttons into clips (a DrawList to draw with gl_draw_list), the art
// into quads (draw each with gl_draw_quad, after the clips).
void touch_overlay_build(const TouchLayout *L, const TouchInput *in, int surf_w, int surf_h,
                         DrawList *clips, TouchQuad *quads, int *nquads);

#endif
