// The game's Settings as kept in a plain text file (the Vita's settings.txt, same keys):
// "music = N", "sfx = N", "autopotion = 0/1", "itemswitch = 0..3", "screen = 0..2",
// "hudsize = 0..3", "textsize = 0..2", and "buttons = a b c d e f" (cc_bind's six numbers).
// Platform-free: the app reads and writes the file, and copies these values into the game.
#ifndef CC_SETTINGS_STORE_H
#define CC_SETTINGS_STORE_H

#include "cc_host.h"
#include "help_book.h"

typedef struct {
    int volume[2];                  // music, sfx: 0..HB_VOLUME_STEPS
    int auto_potion;                // 0 / 1
    int item_switch;                // HB_SWITCH_*
    int screen_mode;                // HB_SCREEN_* (view_fit.h's ViewMode values)
    int hud_size;                   // 0..HB_HUD_N-1
    int text_size;                  // 0..HB_TEXT_N-1
    int buttons[CC_ACTIONS];        // cc_bind
    int has_buttons;                // 1 when the file had a valid buttons line
} Settings;

void settings_defaults(Settings *s);
// Reads the file over the defaults. Returns 1 when the file exists (its keys win), 0 otherwise.
int settings_load(Settings *s, const char *path);
// Writes every key. Returns 1 on success.
int settings_save(const Settings *s, const char *path);

#endif
