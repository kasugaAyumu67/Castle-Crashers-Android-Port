// The touch controls' editor, opened from Settings' Touch Controls row. Platform-free like
// help_book.c: the app feeds it the buttons each frame and draws the selected control.
// Controls: the directions move the selected control, Cross picks the next one, the shoulders
// set its opacity, Triangle and Square make it bigger and smaller, Circle closes the editor.
#ifndef CC_TOUCH_EDITOR_H
#define CC_TOUCH_EDITOR_H

#include "touch_layout.h"

enum {
    TE_UP = 1, TE_DOWN = 2, TE_LEFT = 4, TE_RIGHT = 8,
    TE_PREV = 16,      // L1: less opacity
    TE_NEXT = 32,      // R1: more opacity
    TE_BACK = 64,      // Circle: close
    TE_SELECT = 128,   // Cross: next control
    TE_BIGGER = 256,   // Triangle
    TE_SMALLER = 512,  // Square
};

typedef struct {
    int sel;           // TL_* of the control being edited
    int changed;       // the layout moved, resized or changed opacity since it opened
    int open;
} TouchEditor;

void touch_editor_open(TouchEditor *ed);

// One frame. held: the directions held now (they move the control at a steady speed, so the
// move is scaled by dt). pressed: the buttons pressed this frame. Returns 1 while open, 0 once
// Circle closes it; the caller saves the layout then if changed is set.
int touch_editor_update(TouchEditor *ed, TouchLayout *L, int surf_w, int surf_h,
                        unsigned held, unsigned pressed, float dt);

#endif
