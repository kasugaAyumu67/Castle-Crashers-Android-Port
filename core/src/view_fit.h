// Where the game's stage sits on the screen. The stage is never stretched: it keeps its
// height and scales uniformly, and a wider screen shows more of the level on each side.
#ifndef CC_VIEW_FIT_H
#define CC_VIEW_FIT_H

typedef enum {
    VIEW_DEVICE,   // the whole surface (ultrawide shows more scenery)
    VIEW_16_9,     // the largest 16:9 box that fits, centred; black outside it
    VIEW_4_3,      // the largest 4:3 box that fits, centred; black outside it
} ViewMode;

typedef struct {
    float box_x, box_y, box_w, box_h;   // the game's box on the surface, in pixels
    float scale;                        // stage pixels -> surface pixels (uniform)
    float ox, oy;                       // surface position of the stage's top-left corner
} ViewFit;

// surf_w/surf_h: the surface in pixels. stage_w/stage_h: the SWF stage in pixels (e.g. 800x600).
ViewFit view_fit(float surf_w, float surf_h, float stage_w, float stage_h, ViewMode mode);

// Surface pixels -> stage pixels, for touch input.
void view_surface_to_stage(const ViewFit *v, float sx, float sy, float *stage_x, float *stage_y);

#endif
