// The game's boot and frame loop on Android. Follows the Vita's main.c: load MAIN.swf, run the
// ActionScript at 30 ticks a second, render each display frame.
#ifndef CC_GAME_H
#define CC_GAME_H

#include <stdint.h>

#include "view_fit.h"

typedef struct {
    char data_dir[512];   // the player's copy: game/, levels/, fonts/, strings_en.txt
    char save_dir[512];   // saves live outside the data folder, so re-importing keeps them
} GamePaths;

// Call on the GL thread with a current context. Returns 1 when the game is running.
int game_start(const GamePaths *paths, ViewMode mode, float surf_w, float surf_h);
void game_resize(float surf_w, float surf_h);
void game_set_view(ViewMode mode);

// The player's buttons as a CCB_* bit mask (cc_host.h). Set from the UI thread.
void game_set_buttons(uint32_t bits);

// Touch: a finger down, moved or lifted (surface pixels, the platform's pointer id). Any thread.
void game_touch_down(int id, float x, float y);
void game_touch_move(int id, float x, float y);
void game_touch_up(int id);

// One display frame: runs the due game ticks, then draws. Call on the GL thread.
void game_frame(void);

// Saves progress and releases the game. Call on the GL thread.
void game_stop(void);

// 1 once Quit was chosen on the title: the activity closes.
int game_quit_requested(void);

#endif
