// The pause flow as the Vita's main loop runs it: Start opens the pause menu (pause_menu.c),
// its Help & Options opens the Settings book (help_book.c), and Settings' Touch Controls row
// opens the touch editor (touch_editor.c); closing the editor returns to Settings. Platform-free:
// the app maps its buttons to PF_* bits, calls pause_flow_update each frame and applies what
// changed (Settings, the touch layout, the screen mode, sounds).
#ifndef CC_PAUSE_FLOW_H
#define CC_PAUSE_FLOW_H

#include "help_book.h"
#include "pause_menu.h"
#include "settings_store.h"
#include "touch_editor.h"
#include "touch_layout.h"

// Buttons for pause_flow_update. Directions share the HB_/TE_ values so they can be passed on.
enum {
    PF_UP = 1, PF_DOWN = 2, PF_LEFT = 4, PF_RIGHT = 8,
    PF_PREV = 16,        // L2 / L1: previous item or less opacity
    PF_NEXT = 32,        // R2: next item or more opacity
    PF_BACK = 64,        // Circle
    PF_ACCEPT = 128,     // Cross, Start in the menus
    PF_BIGGER = 256,     // Triangle
    PF_SMALLER = 512,    // Square
};

// What the menu asked for when it closed (pause_flow_update's result).
enum { PFR_NONE, PFR_RESUME, PFR_TO_MAP, PFR_TO_TITLE, PFR_START_GAME };   // START_GAME: the title's Castle Crashers

typedef struct {
    int open;
    int editing;                 // the touch editor is up (the book and menu are not)
    int result;                  // PFR_* once it closes
    int sound;                   // -1 none, 0 the move sound, 1 the select one (this frame)
    int settings_changed;        // Settings moved: save and apply them
    int layout_changed;          // the touch layout moved: save it
    int want_row;                // the Settings row to show when the book next opens; -1 none
    PauseMenu m;
    HelpBook hb;
    TouchEditor ed;
    Settings *s;                 // the app's Settings (not owned)
} PauseFlow;

// Opens the menu over the frozen game. on_map: opened on the world map (no Exit To Map line).
void pause_flow_open(PauseFlow *f, Settings *s, int on_map);
// The title screen with the same flow: Local Game, Help & Options (and their books), Quit.
void pause_flow_open_title(PauseFlow *f, Settings *s);

// One frame, dt seconds. held: the buttons held now; pressed: the ones pressed this frame.
// Directions in the editor move the control while held. touch_layout is the touch controls'
// layout (the editor changes it). Returns 1 while the flow is open, 0 once it closed (result set).
int pause_flow_update(PauseFlow *f, TouchLayout *L, int surf_w, int surf_h,
                      unsigned held, unsigned pressed, float dt);

#endif
