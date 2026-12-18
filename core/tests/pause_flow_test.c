// Host test for the pause flow and Settings' store (no device). Links with core/src (see the
// README's test section): Start is the app's, these drive the menu from its buttons.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pause_flow.h"
#include "settings_store.h"
#include "touch_layout.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { fails++; printf("FAIL: %s\n", msg); } } while (0)

#define SW 2520
#define SH 1080

// One button press, then idle frames so the menu's fades and actions finish.
static int press(PauseFlow *f, TouchLayout *L, unsigned bits) {
    int open = pause_flow_update(f, L, SW, SH, bits, bits, 0.016f);
    for (int i = 0; i < 60 && open; i++) open = pause_flow_update(f, L, SW, SH, 0, 0, 0.05f);
    return open;
}

static void test_settings_store(void) {
    const char *path = "/tmp/settings_store_test.txt";
    Settings a, b;
    settings_defaults(&a);
    CHECK(a.screen_mode == HB_SCREEN_DEVICE, "default: the screen is ultrawide");
    CHECK(!settings_load(&b, "/tmp/definitely_missing_settings.txt"), "store: a missing file loads nothing");
    a.volume[0] = 4;
    a.volume[1] = 7;
    a.auto_potion = 1;
    a.screen_mode = HB_SCREEN_4_3;
    a.hud_size = 2;
    a.text_size = 1;
    a.item_switch = HB_SWITCH_BOTH;
    a.buttons[0] = 3; a.buttons[1] = 0; a.buttons[2] = 1; a.buttons[3] = 2; a.buttons[4] = 5; a.buttons[5] = 4;
    CHECK(settings_save(&a, path), "store: saves");
    settings_defaults(&b);
    CHECK(settings_load(&b, path), "store: the file loads");
    CHECK(b.volume[0] == 4 && b.volume[1] == 7 && b.auto_potion == 1 && b.screen_mode == HB_SCREEN_4_3 &&
              b.hud_size == 2 && b.text_size == 1 && b.item_switch == HB_SWITCH_BOTH,
          "store: values come back");
    CHECK(b.has_buttons && b.buttons[0] == 3 && b.buttons[5] == 4, "store: the button layout comes back");

    // Bad values are ignored, not clamped: volume 99, screen 7, and a layout that presses one button twice.
    FILE *f = fopen(path, "w");
    fprintf(f, "music = 99\nscreen = 7\nbuttons = 0 0 1 2 3 4\n");
    fclose(f);
    settings_defaults(&b);
    settings_load(&b, path);
    CHECK(b.volume[0] == HB_VOLUME_STEPS && b.screen_mode == HB_SCREEN_DEVICE, "store: out-of-range values ignored");
    CHECK(!b.has_buttons, "store: a button layout with a repeat is ignored");
    remove(path);
}

static void test_flow(void) {
    Settings s;
    PauseFlow f;
    TouchLayout L;
    touch_layout_default(&L);
    settings_defaults(&s);
    pause_flow_open(&f, &s, 0);
    CHECK(f.open && !f.editing, "open: the menu is up, not the editor");
    for (int i = 0; i < 60; i++) pause_flow_update(&f, &L, SW, SH, 0, 0, 0.05f);   // the menu fades in first

    // Main list: Help & Options is the second line.
    press(&f, &L, PF_DOWN);
    CHECK(f.open && f.m.page == PG_MAIN, "menu: still on the list after Down");
    press(&f, &L, PF_ACCEPT);
    CHECK(f.m.page == PG_HELP, "menu: Help & Options opens the Help list");

    // Help list: Settings is the third line, and it opens the Settings book.
    press(&f, &L, PF_DOWN);
    press(&f, &L, PF_DOWN);
    press(&f, &L, PF_ACCEPT);
    press(&f, &L, 0);   // the book opens on the next frame
    CHECK(f.m.page == PG_BOOK && f.m.book == HB_SETTINGS, "settings: the book opens");

    // Screen row: four Downs from Music, then right: 16:9, saved as a change.
    for (int i = 0; i < HB_ROW_SCREEN; i++) press(&f, &L, PF_DOWN);
    CHECK(f.hb.row == HB_ROW_SCREEN, "settings: Down reaches the Screen row");
    press(&f, &L, PF_RIGHT);
    CHECK(s.screen_mode == HB_SCREEN_16_9 && f.settings_changed, "screen: right moves Settings to 16:9 and flags a save");

    // Touch Controls row: Cross opens the editor.
    press(&f, &L, PF_DOWN);
    CHECK(f.hb.row == HB_ROW_TOUCH, "settings: Down reaches Touch Controls");
    press(&f, &L, PF_ACCEPT);
    CHECK(f.editing && f.open, "touch: Cross on the row opens the editor");

    // The editor moves and resizes the layout, then Circle closes it back to the row.
    float cx0, cy0, r0, cx1, cy1, r1;
    touch_geometry(&L, SW, SH, TL_JOY, &cx0, &cy0, &r0);
    f.ed.sel = TL_JOY;
    pause_flow_update(&f, &L, SW, SH, PF_RIGHT, 0, 0.1f);
    touch_geometry(&L, SW, SH, TL_JOY, &cx1, &cy1, &r1);
    CHECK(cx1 > cx0, "editor: held right moves the control");
    press(&f, &L, PF_BIGGER);
    CHECK(L.el[TL_JOY].scale > 1.0f, "editor: Triangle makes it bigger");
    press(&f, &L, PF_BACK);
    CHECK(!f.editing && f.layout_changed, "editor: Circle closes it and flags the layout save");
    press(&f, &L, 0);
    CHECK(f.m.page == PG_BOOK && f.hb.row == HB_ROW_TOUCH, "settings: back on the Touch Controls row after the editor");

    // Back out to the menu, then resume.
    press(&f, &L, PF_BACK);
    CHECK(f.m.page == PG_HELP, "settings: Circle returns to the Help list");
    press(&f, &L, PF_BACK);
    CHECK(f.m.page == PG_MAIN, "help: Circle returns to the menu list");
    int open = press(&f, &L, PF_BACK);
    CHECK(!open && f.result == PFR_RESUME, "menu: Circle on the list resumes the game");
}

int main(void) {
    test_settings_store();
    test_flow();
    if (fails) {
        printf("pause_flow: %d check(s) failed\n", fails);
        return 1;
    }
    printf("pause_flow: all checks passed\n");
    return 0;
}
