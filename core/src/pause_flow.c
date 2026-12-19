#include "pause_flow.h"

#include <string.h>

static void settings_to_book(PauseFlow *f) {
    const Settings *s = f->s;
    help_book_open(&f->hb, f->m.book, s->volume[0], s->volume[1], s->auto_potion, -1);   // no FRESH row here
    f->hb.item_switch = s->item_switch;
    f->hb.screen_mode = s->screen_mode;
    f->hb.hud_size = s->hud_size;
    f->hb.text_size = s->text_size;
    if (f->want_row >= 0) {   // back from the editor: its row is the one to show
        f->hb.row = f->want_row;
        f->want_row = -1;
    }
}

static void book_to_settings(PauseFlow *f) {
    Settings *s = f->s;
    if (f->hb.volume[0] != s->volume[0] || f->hb.volume[1] != s->volume[1] || f->hb.hud_size != s->hud_size ||
        f->hb.text_size != s->text_size || f->hb.screen_mode != s->screen_mode ||
        f->hb.auto_potion != s->auto_potion || f->hb.item_switch != s->item_switch) {
        s->volume[0] = f->hb.volume[0];
        s->volume[1] = f->hb.volume[1];
        s->hud_size = f->hb.hud_size;
        s->text_size = f->hb.text_size;
        s->screen_mode = f->hb.screen_mode;
        s->auto_potion = f->hb.auto_potion;
        s->item_switch = f->hb.item_switch;
        f->settings_changed = 1;   // heard and seen straight away: the app applies Settings each frame
    }
}

void pause_flow_open_title(PauseFlow *f, Settings *s) {
    memset(f, 0, sizeof *f);
    f->s = s;
    f->open = 1;
    f->sound = -1;
    f->want_row = -1;
    pause_menu_open_title(&f->m);
}

void pause_flow_open(PauseFlow *f, Settings *s, int on_map) {
    memset(f, 0, sizeof *f);
    f->s = s;
    f->open = 1;
    f->sound = -1;
    f->want_row = -1;
    pause_menu_open(&f->m, on_map);
}

// Editor buttons from the flow's: the directions are shared, the rest by name.
static unsigned to_te(unsigned b) {
    unsigned t = b & (PF_UP | PF_DOWN | PF_LEFT | PF_RIGHT);
    if (b & PF_PREV) t |= TE_PREV;
    if (b & PF_NEXT) t |= TE_NEXT;
    if (b & PF_BACK) t |= TE_BACK;
    if (b & PF_ACCEPT) t |= TE_SELECT;
    if (b & PF_BIGGER) t |= TE_BIGGER;
    if (b & PF_SMALLER) t |= TE_SMALLER;
    return t;
}

// The book's buttons from the flow's.
static unsigned to_hb(unsigned b) {
    unsigned h = b & (PF_UP | PF_DOWN | PF_LEFT | PF_RIGHT);
    if (b & PF_PREV) h |= HB_PREV;
    if (b & PF_NEXT) h |= HB_NEXT;
    if (b & PF_BACK) h |= HB_BACK;
    if (b & PF_ACCEPT) h |= HB_SELECT;   // Cross picks the Touch Controls row
    if (b & PF_BIGGER) h |= HB_RESET;    // Triangle puts the Controls page back, as on the Vita
    return h;
}

// The pause menu's buttons from the flow's.
static unsigned to_pm(unsigned b) {
    unsigned p = 0;
    if (b & PF_UP) p |= PM_UP;
    if (b & PF_DOWN) p |= PM_DOWN;
    if (b & PF_ACCEPT) p |= PM_ACCEPT;
    if (b & PF_BACK) p |= PM_BACK;
    return p;
}

int pause_flow_update(PauseFlow *f, TouchLayout *L, int surf_w, int surf_h,
                      unsigned held, unsigned pressed, float dt) {
    f->sound = -1;
    if (!f->open) return 0;

    // The editor: its own screen, back to Settings' Touch Controls row when it closes.
    if (f->editing) {
        if (!touch_editor_update(&f->ed, L, surf_w, surf_h, to_te(held), to_te(pressed), dt)) {
            f->editing = 0;
            if (f->ed.changed) f->layout_changed = 1;
            f->m.book = HB_SETTINGS;
            f->m.book_new = 1;          // the book opens again below, on its Touch Controls row
            f->m.page = PG_BOOK;
            f->want_row = HB_ROW_TOUCH; // applied when the book opens (settings_to_book)
            f->sound = 1;
        }
        return 1;
    }

    // Settings: its own book; Back closes it to the menu's list.
    if (f->m.page == PG_BOOK) {
        if (f->m.book_new) {
            settings_to_book(f);
            f->m.book_new = 0;
        }
        int sound = -1;
        int still = help_book_update(&f->hb, to_hb(pressed), dt, &sound);
        if (sound >= 0) f->sound = sound;
        book_to_settings(f);
        if (f->hb.touch_edit) {
            f->hb.touch_edit = 0;
            f->editing = 1;
            touch_editor_open(&f->ed);
            return 1;
        }
        if (f->hb.changed) {   // Settings or the Controls page: the layout is kept with them
            f->settings_changed = 1;
            f->hb.changed = 0;
            memcpy(f->s->buttons, cc_bind, sizeof cc_bind);
            f->s->has_buttons = 1;
        }
        pause_menu_update(&f->m, 0, dt, &sound);   // the backdrop keeps drifting
        if (still) return 1;
        pause_menu_book_closed(&f->m);
        return 1;
    }

    // The menu's list.
    int sound = -1;
    int r = pause_menu_update(&f->m, to_pm(pressed), dt, &sound);
    if (sound >= 0) f->sound = sound;
    if (r == PM_OPEN) return 1;
    f->open = 0;
    f->result = r == PM_RESUME ? PFR_RESUME : r == PM_TO_MAP ? PFR_TO_MAP : r == PM_TO_TITLE ? PFR_TO_TITLE
              : r == PM_START_GAME ? PFR_START_GAME : PFR_NONE;
    return 0;
}
