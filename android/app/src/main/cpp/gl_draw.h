// Draws a DrawList (core/src/render.h) with OpenGL ES 3.0. Mirrors the Vita's draw_list_range:
// the same stencil commands for masks, the same choice of vertex positions and colours,
// bitmap fills as tinted textures.
#ifndef CC_GL_DRAW_H
#define CC_GL_DRAW_H

#include "render.h"
#include "swf.h"

// Compiles the shaders and creates the buffers. Needs a current GL context.
int gl_draw_init(void);
void gl_draw_shutdown(void);

// Set as swf_bitmap_loaded: turns a decoded bitmap into a GL texture (on the GL thread).
void gl_bitmap_loaded(Bitmap *bm);

// A texture from straight RGBA pixels (0 on failure). Used for the touch controls' art.
unsigned gl_texture_create(int w, int h, const unsigned char *rgba);

// A textured rectangle in surface pixels, multiplied by alpha. For the overlay, not the stage.
void gl_draw_quad(unsigned tex, float x, float y, float w, float h, float alpha, float surf_w, float surf_h);

// Triangles in surface pixels with a colour per vertex (CcVert from cc_host.h: x, y, rgba). n at most 1200.
void gl_draw_tris(const void *verts, int n, float surf_w, float surf_h);

// Draws every command of the list into a surface of surf_w x surf_h pixels. Item matrices are
// in surface pixels already (the caller folds the stage transform into them).
void gl_draw_list(const DrawList *dl, float surf_w, float surf_h);

#endif
