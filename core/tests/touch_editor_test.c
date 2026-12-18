// Host test for the touch editor and Settings' Screen / Touch Controls rows (no device).
// Build: see the command in the README's test section; it links the whole core/src.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "help_book.h"
#include "touch_editor.h"
#include "touch_layout.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { fails++; printf("FAIL: %s\n", msg); } } while (0)
#define NEAR(a, b, tol) (fabsf((float)(a) - (float)(b)) <= (tol))

#define SW 2520
#define SH 1080

static void test_editor(void) {
    TouchLayout L;
    TouchEditor ed;
    touch_layout_default(&L);
    touch_editor_open(&ed);
    CHECK(ed.open && ed.sel == TL_JOY && !ed.changed, "open: the joystick is selected, nothing changed");

    // Cross cycles through every control and back to the first.
    for (int i = 0; i < TL_COUNT; i++) touch_editor_update(&ed, &L, SW, SH, 0, TE_SELECT, 0.016f);
    CHECK(ed.sel == TL_JOY && !ed.changed, "select: cycles through all controls and wraps");

    // Held right moves a right-pinned control to the right; held left moves a left-pinned one left.
    touch_editor_open(&ed);
    ed.sel = TL_A;
    float cx0, cy0, r0, cx1, cy1, r1;
    touch_geometry(&L, SW, SH, TL_A, &cx0, &cy0, &r0);
    touch_editor_update(&ed, &L, SW, SH, TE_LEFT, 0, 0.1f);   // held left for 0.1 s
    touch_geometry(&L, SW, SH, TL_A, &cx1, &cy1, &r1);
    CHECK(cx1 < cx0 && NEAR(cx0 - cx1, 0.35f * SH * 0.1f, 0.5f), "move: held left shifts A left by speed*dt");
    CHECK(ed.changed, "move: marks the layout changed");

    ed.sel = TL_JOY;
    touch_geometry(&L, SW, SH, TL_JOY, &cx0, &cy0, &r0);   // before the move
    touch_editor_update(&ed, &L, SW, SH, TE_DOWN, 0, 0.1f);
    touch_geometry(&L, SW, SH, TL_JOY, &cx1, &cy1, &r1);
    CHECK(NEAR(cy1 - cy0, 0.35f * SH * 0.1f, 0.5f), "move: held down moves the joystick down by speed*dt");

    // Size: Triangle bigger, Square smaller, and never past the limits.
    ed.sel = TL_X;
    touch_editor_update(&ed, &L, SW, SH, 0, TE_BIGGER, 0);
    CHECK(NEAR(L.el[TL_X].scale, 1.08f, 0.001f), "size: Triangle makes it bigger");
    touch_editor_update(&ed, &L, SW, SH, 0, TE_SMALLER, 0);
    touch_editor_update(&ed, &L, SW, SH, 0, TE_SMALLER, 0);
    // 1.08 -> 1.00 -> 0.926 after two Squares.
    CHECK(NEAR(L.el[TL_X].scale, 1.0f / 1.08f, 0.001f), "size: Square makes it smaller");
    for (int i = 0; i < 40; i++) touch_editor_update(&ed, &L, SW, SH, 0, TE_BIGGER, 0);
    CHECK(L.el[TL_X].scale <= 1.6f + 1e-4f, "size: capped at 1.6");
    for (int i = 0; i < 80; i++) touch_editor_update(&ed, &L, SW, SH, 0, TE_SMALLER, 0);
    CHECK(L.el[TL_X].scale >= 0.5f - 1e-4f, "size: floored at 0.5");

    // Opacity: the shoulders, clamped to 0.2..1.
    ed.sel = TL_A;
    for (int i = 0; i < 20; i++) touch_editor_update(&ed, &L, SW, SH, 0, TE_NEXT, 0);
    CHECK(NEAR(L.el[TL_A].alpha, 1.0f, 0.001f), "opacity: R1 tops out at 1");
    for (int i = 0; i < 20; i++) touch_editor_update(&ed, &L, SW, SH, 0, TE_PREV, 0);
    CHECK(NEAR(L.el[TL_A].alpha, 0.2f, 0.001f), "opacity: L1 bottoms out at 0.2");

    // Circle closes it; a closed editor ignores buttons.
    int still = touch_editor_update(&ed, &L, SW, SH, 0, TE_BACK, 0);
    CHECK(still == 0 && !ed.open, "close: Circle ends the editor");
    CHECK(touch_editor_update(&ed, &L, SW, SH, 0, TE_BIGGER, 0) == 0, "close: no edits after it closed");
}

static void test_layout_roundtrip(void) {
    TouchLayout a, b;
    touch_layout_default(&a);
    TouchEditor ed;
    touch_editor_open(&ed);
    ed.sel = TL_MAG;
    touch_editor_update(&ed, &a, SW, SH, TE_RIGHT, 0, 0.2f);
    touch_editor_update(&ed, &a, SW, SH, 0, TE_BIGGER, 0);
    touch_editor_update(&ed, &a, SW, SH, 0, TE_PREV, 0);
    const char *path = "/tmp/touch_editor_test.txt";
    CHECK(touch_layout_save(&a, path), "save: writes the file");
    touch_layout_default(&b);
    touch_layout_load(&b, path);
    CHECK(NEAR(b.el[TL_MAG].dx, a.el[TL_MAG].dx, 1e-4f) && NEAR(b.el[TL_MAG].scale, a.el[TL_MAG].scale, 1e-3f) &&
              NEAR(b.el[TL_MAG].alpha, a.el[TL_MAG].alpha, 1e-3f),
          "save/load: the edits come back");
    remove(path);
}

static void test_settings_rows(void) {
    HelpBook hb;
    // Without FRESH (no files): the rows are Music..Touch..Text, and the Settings book closes on Cross at Touch.
    help_book_open(&hb, HB_SETTINGS, 10, 10, 0, -1);
    CHECK(hb.row == HB_ROW_MUSIC, "settings: opens on Music");
    unsigned down = HB_DOWN;
    int sound = -1;
    for (int i = 0; i < HB_ROW_TOUCH; i++) help_book_update(&hb, down, 0.016f, &sound);
    CHECK(hb.row == HB_ROW_TOUCH, "settings: Down reaches Touch Controls");

    int open = help_book_update(&hb, HB_SELECT, 0.016f, &sound);
    CHECK(open == 0 && hb.touch_edit == 1, "touch: Cross closes the book and asks the app for the editor");

    // Screen row: left and right go through device, 16:9, 4:3 and stop at the ends.
    help_book_open(&hb, HB_SETTINGS, 10, 10, 0, -1);
    hb.row = HB_ROW_SCREEN;
    CHECK(hb.screen_mode == HB_SCREEN_DEVICE, "screen: starts on Ultrawide");
    help_book_update(&hb, HB_RIGHT, 0.016f, &sound);
    CHECK(hb.screen_mode == HB_SCREEN_16_9 && hb.changed, "screen: right goes to 16:9 and marks a change");
    help_book_update(&hb, HB_RIGHT, 0.016f, &sound);
    help_book_update(&hb, HB_RIGHT, 0.016f, &sound);
    CHECK(hb.screen_mode == HB_SCREEN_4_3, "screen: stops at 4:3");
    help_book_update(&hb, HB_LEFT, 0.016f, &sound);
    CHECK(hb.screen_mode == HB_SCREEN_16_9, "screen: left goes back to 16:9");

    // Touch row ignores left / right, so it can't reach the volume arrays.
    help_book_open(&hb, HB_SETTINGS, 10, 10, 0, 0);
    hb.row = HB_ROW_TOUCH;
    help_book_update(&hb, HB_LEFT | HB_RIGHT, 0.016f, &sound);
    CHECK(hb.volume[0] == 10 && hb.volume[1] == 10 && hb.touch_edit == 0, "touch: left / right do nothing there");
}

int main(void) {
    test_editor();
    test_layout_roundtrip();
    test_settings_rows();
    if (fails) {
        printf("touch_editor: %d check(s) failed\n", fails);
        return 1;
    }
    printf("touch_editor: all checks passed\n");
    return 0;
}
