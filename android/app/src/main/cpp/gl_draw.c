#include <GLES3/gl3.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "gl_draw.h"
#include "cc_host.h"
#include "platform_log.h"

// One vertex as the shaders read it: position (surface pixels), colour bytes RGBA, texture coords.
typedef struct {
    float x, y;
    uint8_t c[4];
    float u, v;
} GlVert;

static const char *VS_SRC =
    "#version 300 es\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec4 aColor;\n"
    "layout(location = 2) in vec2 aUv;\n"
    "uniform mat4 uWvp;\n"
    "out vec4 vColor;\n"
    "out vec2 vUv;\n"
    "void main() {\n"
    "    gl_Position = uWvp * vec4(aPos, 0.0, 1.0);\n"
    "    vColor = aColor;\n"
    "    vUv = aUv;\n"
    "}\n";

static const char *FS_COLOR_SRC =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec4 vColor;\n"
    "out vec4 outColor;\n"
    "void main() { outColor = vColor; }\n";

static const char *FS_TEX_SRC =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec4 uTint;\n"
    "in vec4 vColor;\n"
    "in vec2 vUv;\n"
    "out vec4 outColor;\n"
    "void main() { outColor = texture(uTex, vUv) * uTint; }\n";

static GLuint g_prog_color, g_prog_tex;
static GLint g_loc_color_wvp, g_loc_tex_wvp, g_loc_tex_sampler, g_loc_tex_tint;
static GLuint g_vbo;
static GlVert *g_scratch;
static size_t g_scratch_cap;
static int g_ready;

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = {0};
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        LOGE_("shader compile failed: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link_program(const char *fs_src) {
    GLuint vs = compile(GL_VERTEX_SHADER, VS_SRC);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fs_src);
    if (!vs || !fs) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    // Fixed locations so both programs read the same vertex layout.
    glBindAttribLocation(p, 0, "aPos");
    glBindAttribLocation(p, 1, "aColor");
    glBindAttribLocation(p, 2, "aUv");
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok) {
        char log[512] = {0};
        glGetProgramInfoLog(p, sizeof log, NULL, log);
        LOGE_("program link failed: %s\n", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

int gl_draw_init(void) {
    g_prog_color = link_program(FS_COLOR_SRC);
    g_prog_tex = link_program(FS_TEX_SRC);
    if (!g_prog_color || !g_prog_tex) return 0;

    g_loc_color_wvp = glGetUniformLocation(g_prog_color, "uWvp");
    g_loc_tex_wvp = glGetUniformLocation(g_prog_tex, "uWvp");
    g_loc_tex_sampler = glGetUniformLocation(g_prog_tex, "uTex");
    g_loc_tex_tint = glGetUniformLocation(g_prog_tex, "uTint");

    glGenBuffers(1, &g_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);

    g_ready = 1;
    return 1;
}

void gl_draw_shutdown(void) {
    if (g_vbo) glDeleteBuffers(1, &g_vbo);
    if (g_prog_color) glDeleteProgram(g_prog_color);
    if (g_prog_tex) glDeleteProgram(g_prog_tex);
    free(g_scratch);
    g_scratch = NULL;
    g_scratch_cap = 0;
    g_vbo = g_prog_color = g_prog_tex = 0;
    g_ready = 0;
}

void gl_bitmap_loaded(Bitmap *bm) {
    if (!bm || !bm->rgba || bm->tex || bm->w <= 0 || bm->h <= 0) return;
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, bm->w, bm->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, bm->rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    bm->tex = (void *)(uintptr_t)t;
}

// Column-major mat4 for: surface pixels -> clip space, after the item matrix m (pixels in, pixels out).
static void wvp_for(const Mat *m, float surf_w, float surf_h, float out[16]) {
    float ox = 2.0f / surf_w, oy = -2.0f / surf_h;
    float otx = -1.0f, oty = 1.0f;
    out[0] = ox * m->a;  out[1] = oy * m->b;  out[2] = 0; out[3] = 0;
    out[4] = ox * m->c;  out[5] = oy * m->d;  out[6] = 0; out[7] = 0;
    out[8] = 0;          out[9] = 0;          out[10] = 1; out[11] = 0;
    out[12] = ox * m->tx + otx;  out[13] = oy * m->ty + oty;  out[14] = 0; out[15] = 1;
}

static int ensure_scratch(size_t n) {
    if (n <= g_scratch_cap) return 1;
    GlVert *p = realloc(g_scratch, n * sizeof(GlVert));
    if (!p) return 0;
    g_scratch = p;
    g_scratch_cap = n;
    return 1;
}

static void upload_and_draw(const GlVert *v, int n) {
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(GlVert)), v, GL_STREAM_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(GlVert), (const void *)0);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlVert), (const void *)8);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(GlVert), (const void *)12);
    glDrawArrays(GL_TRIANGLES, 0, n);
}

static void draw_colour_item(const DrawList *dl, const DrawItem *it, float sw, float sh) {
    const Mesh *mesh = it->mesh;
    if (!mesh || mesh->nverts <= 0) return;
    int n = mesh->nverts;
    const uint32_t *colours = it->col ? it->col : (it->cv >= 0 && dl->cv ? dl->cv + it->cv : NULL);
    if (!it->vp && !mesh->xy) return;
    if (!ensure_scratch((size_t)n)) return;

    for (int i = 0; i < n; i++) {
        GlVert *d = &g_scratch[i];
        const uint8_t *src;
        if (it->vp) {
            d->x = it->vp[i].x;
            d->y = it->vp[i].y;
            src = colours ? (const uint8_t *)&colours[i] : (const uint8_t *)&it->vp[i].color;
        } else {
            d->x = mesh->xy[i * 2];
            d->y = mesh->xy[i * 2 + 1];
            src = colours ? (const uint8_t *)&colours[i] : (mesh->rgba ? mesh->rgba + i * 4 : NULL);
        }
        if (src) memcpy(d->c, src, 4);
        else memset(d->c, 255, 4);
        d->u = d->v = 0;
    }

    float wvp[16];
    wvp_for(&it->m, sw, sh, wvp);
    glUseProgram(g_prog_color);
    glUniformMatrix4fv(g_loc_color_wvp, 1, GL_FALSE, wvp);
    upload_and_draw(g_scratch, n);
}

static void draw_bitmap_item(const DrawItem *it, float sw, float sh) {
    const Mesh *mesh = it->mesh;
    const Bitmap *bm = it->bf ? it->bf->bitmap : NULL;
    if (!mesh || !bm || !bm->tex || !mesh->xy || !mesh->uv || mesh->nverts <= 0) return;
    int n = mesh->nverts;
    if (!ensure_scratch((size_t)n)) return;

    for (int i = 0; i < n; i++) {
        GlVert *d = &g_scratch[i];
        d->x = mesh->xy[i * 2];
        d->y = mesh->xy[i * 2 + 1];
        d->c[0] = d->c[1] = d->c[2] = d->c[3] = 255;   // the tint is a uniform
        d->u = mesh->uv[i * 2];
        d->v = mesh->uv[i * 2 + 1];
    }

    GLuint tex = (GLuint)(uintptr_t)bm->tex;
    int clip = it->bf->clip, smooth = it->bf->smooth;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clip ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clip ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    GLint filter = smooth ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);

    float wvp[16];
    wvp_for(&it->m, sw, sh, wvp);
    glUseProgram(g_prog_tex);
    glUniformMatrix4fv(g_loc_tex_wvp, 1, GL_FALSE, wvp);
    glUniform1i(g_loc_tex_sampler, 0);
    glUniform4fv(g_loc_tex_tint, 1, it->tint);
    upload_and_draw(g_scratch, n);
}

void gl_draw_list(const DrawList *dl, float surf_w, float surf_h) {
    if (!g_ready || !dl) return;

    static const GLenum stencil_op[] = {GL_KEEP, GL_INCR, GL_DECR};
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_STENCIL_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glViewport(0, 0, (GLsizei)surf_w, (GLsizei)surf_h);

    for (int c = 0; c < dl->ncmd; c++) {
        const DrawCmd *cmd = &dl->cmd[c];
        if (!cmd->count) continue;
        int k0 = cmd->start < 0 ? 0 : cmd->start;
        int k1 = cmd->start + cmd->count > dl->n ? dl->n : cmd->start + cmd->count;
        if (k0 >= k1) continue;

        // Items drawn where stored == ref; the pixels that pass get op applied.
        glStencilFunc(GL_EQUAL, cmd->ref, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, stencil_op[cmd->op > 2 ? 0 : cmd->op]);

        for (int k = k0; k < k1; k++) {
            const DrawItem *it = &dl->items[k];
            if (it->bf) draw_bitmap_item(it, surf_w, surf_h);
            else draw_colour_item(dl, it, surf_w, surf_h);
        }
    }

    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
}

unsigned gl_texture_create(int w, int h, const unsigned char *rgba) {
    if (!g_ready || !rgba || w <= 0 || h <= 0) return 0;
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return (unsigned)t;
}

void gl_draw_tris(const void *verts, int n, float surf_w, float surf_h) {
    static GlVert buf[1200];
    const CcVert *cv = verts;
    if (!g_ready || !cv || n <= 0 || n > 1200) return;
    for (int i = 0; i < n; i++) {
        buf[i].x = cv[i].x;
        buf[i].y = cv[i].y;
        memcpy(buf[i].c, cv[i].rgba, 4);
        buf[i].u = buf[i].v = 0;
    }
    float wvp[16];
    Mat id = {1, 0, 0, 1, 0, 0};
    wvp_for(&id, surf_w, surf_h, wvp);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, (GLsizei)surf_w, (GLsizei)surf_h);
    glUseProgram(g_prog_color);
    glUniformMatrix4fv(g_loc_color_wvp, 1, GL_FALSE, wvp);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    upload_and_draw(buf, n);
    glEnable(GL_STENCIL_TEST);
}

void gl_draw_quad(unsigned tex, float x, float y, float w, float h, float alpha, float surf_w, float surf_h) {
    if (!g_ready || !tex || w <= 0 || h <= 0) return;
    GlVert q[4] = {
        {x,     y,     {255, 255, 255, 255}, 0, 0},
        {x + w, y,     {255, 255, 255, 255}, 1, 0},
        {x,     y + h, {255, 255, 255, 255}, 0, 1},
        {x + w, y + h, {255, 255, 255, 255}, 1, 1},
    };
    // Same triangle list as the stage draws: two triangles from the four corners.
    GlVert tri[6] = {q[0], q[1], q[2], q[1], q[3], q[2]};
    Mat id = {1, 0, 0, 1, 0, 0};
    float wvp[16];
    wvp_for(&id, surf_w, surf_h, wvp);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, (GLsizei)surf_w, (GLsizei)surf_h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
    glUseProgram(g_prog_tex);
    glUniformMatrix4fv(g_loc_tex_wvp, 1, GL_FALSE, wvp);
    glUniform1i(g_loc_tex_sampler, 0);
    float tint[4] = {1, 1, 1, alpha};
    glUniform4fv(g_loc_tex_tint, 1, tint);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    upload_and_draw(tri, 6);
    glEnable(GL_STENCIL_TEST);
}
