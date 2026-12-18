// Host test for the touch controls (no device): gcc -std=gnu11 -Icore/src core/tests/touch_layout_test.c core/src/touch_layout.c -lm
#include <math.h>
#include <stdio.h>
#include "cc_host.h"
#include "touch_layout.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { fails++; printf("FAIL: %s\n", msg); } } while (0)
#define NEAR(a, b, tol) (fabsf((a) - (b)) <= (tol))

static uint32_t has(uint32_t bits, uint32_t want) { return (bits & want) == want; }

int main(void) {
    TouchLayout L;
    touch_layout_default(&L);

    // A sits on the right, 0.1102 screen heights from the right edge, 0.6516 from the top.
    float cx, cy, r;
    touch_geometry(&L, 2520, 1080, TL_A, &cx, &cy, &r);
    CHECK(NEAR(2520 - cx, 0.1102f * 1080, 0.5f), "A: pinned to the right edge");
    CHECK(NEAR(cy, 0.6516f * 1080, 0.5f), "A: height from the top");

    // Ultrawide: the right group keeps its distance to the right edge at any width.
    touch_geometry(&L, 1920, 1080, TL_A, &cx, &cy, &r);
    CHECK(NEAR(1920 - cx, 0.1102f * 1080, 0.5f), "A: same distance from the right at a narrower width");
    // The left group keeps its distance to the left edge.
    touch_geometry(&L, 2520, 1080, TL_JOY, &cx, &cy, &r);
    CHECK(NEAR(cx, 0.2484f * 1080, 0.5f), "joystick: pinned to the left");

    // Hit test: the centre of A is A; the joystick centre is the joystick; empty space is none.
    touch_geometry(&L, 2520, 1080, TL_A, &cx, &cy, &r);
    CHECK(touch_hit(&L, 2520, 1080, cx, cy) == TL_A, "hit: A centre");
    touch_geometry(&L, 2520, 1080, TL_JOY, &cx, &cy, &r);
    CHECK(touch_hit(&L, 2520, 1080, cx, cy) == TL_JOY, "hit: joystick centre");
    CHECK(touch_hit(&L, 2520, 1080, 1260, 540) == -1, "hit: middle of the screen is empty");

    // A press on A presses the light attack; lifting the finger releases it.
    TouchInput in;
    touch_input_reset(&in);
    touch_geometry(&L, 2520, 1080, TL_A, &cx, &cy, &r);
    touch_input_down(&in, &L, 2520, 1080, 1, cx, cy);
    uint32_t b = touch_input_bits(&in, &L, 2520, 1080);
    CHECK(has(b, 1u << CCB_PUNCH1), "A: light attack");
    CHECK(touch_input_pressed(&in, TL_A), "A: drawn pressed");
    touch_input_up(&in, 1);
    CHECK(touch_input_bits(&in, &L, 2520, 1080) == 0, "A: released");

    // Two fingers: A and X together (jump and attack in one press).
    touch_geometry(&L, 2520, 1080, TL_X, &cx, &cy, &r);
    float xx = cx, xy = cy;
    touch_geometry(&L, 2520, 1080, TL_A, &cx, &cy, &r);
    touch_input_down(&in, &L, 2520, 1080, 1, cx, cy);
    touch_input_down(&in, &L, 2520, 1080, 2, xx, xy);
    b = touch_input_bits(&in, &L, 2520, 1080);
    CHECK(has(b, (1u << CCB_PUNCH1) | (1u << CCB_JUMP) | (1u << CCB_ACCEPT)), "two fingers: A and X");
    touch_input_reset(&in);

    // Joystick: full tilt to the right runs, a light tilt walks.
    touch_geometry(&L, 2520, 1080, TL_JOY, &cx, &cy, &r);
    float travel = r * 0.6f;
    touch_input_down(&in, &L, 2520, 1080, 3, cx, cy);
    touch_input_move(&in, &L, 2520, 1080, 3, cx + travel, cy);
    b = touch_input_bits(&in, &L, 2520, 1080);
    CHECK(has(b, 1u << CCB_RIGHT), "stick: full tilt right runs");
    touch_input_move(&in, &L, 2520, 1080, 3, cx + travel * 0.4f, cy);
    b = touch_input_bits(&in, &L, 2520, 1080);
    CHECK(has(b, 1u << CCB_WALK_RIGHT) && !has(b, 1u << CCB_RIGHT), "stick: light tilt walks");
    touch_input_move(&in, &L, 2520, 1080, 3, cx, cy - travel);
    b = touch_input_bits(&in, &L, 2520, 1080);
    CHECK(has(b, 1u << CCB_UP), "stick: full tilt up");
    touch_input_reset(&in);

    // Item bar: a swipe to the right switches one item (R2) for two ticks, to the left the other way.
    touch_geometry(&L, 2520, 1080, TL_OBJ, &cx, &cy, &r);
    touch_input_down(&in, &L, 2520, 1080, 4, cx, cy);
    touch_input_move(&in, &L, 2520, 1080, 4, cx + 0.05f * 1080, cy);
    b = touch_input_bits(&in, &L, 2520, 1080);
    CHECK(has(b, 1u << CCB_R2), "item bar: swipe right gives R2");
    touch_input_tick(&in);
    CHECK(has(touch_input_bits(&in, &L, 2520, 1080), 1u << CCB_R2), "item bar: pulse holds for two ticks");
    touch_input_tick(&in);
    CHECK(!has(touch_input_bits(&in, &L, 2520, 1080), 1u << CCB_R2), "item bar: pulse ends");
    touch_input_move(&in, &L, 2520, 1080, 4, cx - 0.05f * 1080 + 0.05f * 1080 - 0.05f * 1080 * 2, cy);
    CHECK(has(touch_input_bits(&in, &L, 2520, 1080), 1u << CCB_L2), "item bar: swipe left gives L2");
    touch_input_reset(&in);

    // Edits: moving keeps the element on screen; scale and opacity are clamped.
    TouchLayout E;
    touch_layout_default(&E);
    touch_geometry(&E, 2520, 1080, TL_A, &cx, &cy, &r);
    touch_edit_move(&E, 2520, 1080, TL_A, -60, 0);    // 60 px towards the centre of the screen
    float nx;
    touch_geometry(&E, 2520, 1080, TL_A, &nx, &cy, &r);
    CHECK(NEAR(nx - cx, -60, 0.5f), "edit: moved by the drag");
    touch_edit_move(&E, 2520, 1080, TL_A, 100000, 0);  // far off the edge: clamped
    touch_geometry(&E, 2520, 1080, TL_A, &nx, &cy, &r);
    CHECK(nx <= 2520 + 0.5f && nx >= 0, "edit: stays on screen");
    touch_edit_scale(&E, TL_A, 10);
    CHECK(NEAR(E.el[TL_A].scale, 1.6f, 1e-4f), "edit: scale clamped at 1.6");
    touch_edit_alpha(&E, TL_A, 0.05f);
    CHECK(NEAR(E.el[TL_A].alpha, 0.2f, 1e-4f), "edit: opacity clamped at 0.2");

    // Save and load give back the same layout.
    const char *path = "/tmp/touch_layout_test.txt";
    CHECK(touch_layout_save(&E, path), "save");
    TouchLayout F;
    touch_layout_default(&F);
    CHECK(touch_layout_load(&F, path), "load");
    CHECK(NEAR(F.el[TL_A].dx, E.el[TL_A].dx, 1e-4f) && NEAR(F.el[TL_A].scale, E.el[TL_A].scale, 1e-4f) &&
              NEAR(F.el[TL_A].alpha, E.el[TL_A].alpha, 1e-4f), "round trip keeps the edits");

    if (fails == 0) printf("touch_layout: all checks passed\n");
    return fails ? 1 : 0;
}
