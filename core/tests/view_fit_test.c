// Host test for view_fit (no device needed): run with `make -C core test` or by hand.
#include <math.h>
#include <stdio.h>
#include "view_fit.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { fails++; printf("FAIL: %s\n", msg); } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 0.01f)

int main(void) {
    // 21:9 phone (2520x1080), stage 800x600: height fills, scale 1.8, width 1440 centred.
    ViewFit d = view_fit(2520, 1080, 800, 600, VIEW_DEVICE);
    CHECK(NEAR(d.scale, 1.8f), "device scale = h/stage_h");
    CHECK(NEAR(d.ox, 540), "device: 540 px of extra scenery on each side");
    CHECK(NEAR(d.box_w, 2520) && NEAR(d.box_h, 1080), "device box is the whole surface");

    // Same screen, 16:9 mode: box 1920x1080 centred (x = 300), stage still height-fit.
    ViewFit w = view_fit(2520, 1080, 800, 600, VIEW_16_9);
    CHECK(NEAR(w.box_x, 300) && NEAR(w.box_w, 1920) && NEAR(w.box_h, 1080), "16:9 box fits and centres");
    CHECK(NEAR(w.ox, 540), "16:9: stage 1440 px centred in the box, so 540 from the surface edge");

    // 4:3 mode on a 16:9 phone (1920x1080): box 1440x1080 centred (x = 240).
    ViewFit f = view_fit(1920, 1080, 800, 600, VIEW_4_3);
    CHECK(NEAR(f.box_x, 240) && NEAR(f.box_w, 1440), "4:3 box fits and centres");
    CHECK(NEAR(f.scale, 1.8f), "4:3 keeps the stage height");

    // Touch round trip: a surface point maps back to the same stage point.
    float sx, sy;
    view_surface_to_stage(&d, 540, 0, &sx, &sy);
    CHECK(NEAR(sx, 0) && NEAR(sy, 0), "stage origin maps back");
    view_surface_to_stage(&d, 540 + 800 * 1.8f, 600 * 1.8f, &sx, &sy);
    CHECK(NEAR(sx, 800) && NEAR(sy, 600), "stage corner maps back");

    if (fails == 0) printf("view_fit: all checks passed\n");
    return fails ? 1 : 0;
}
