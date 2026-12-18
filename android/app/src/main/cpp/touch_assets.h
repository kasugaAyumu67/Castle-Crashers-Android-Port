// The player's layout art for the touch controls (android/app/src/main/assets/touch): joystick,
// item bar, map and pause. The face buttons come from the game's own PAUSE.swf (touch_overlay.h).
#ifndef CC_TOUCH_ASSETS_H
#define CC_TOUCH_ASSETS_H

#include <android/asset_manager.h>

enum { TA_JOY_BASE, TA_JOY_KNOB, TA_OBJ, TA_MAP, TA_PAUSE, TA_DEF, TA_MAG, TA_COUNT };

// Called from JNI before the game starts. The manager must stay valid (a global reference).
void touch_assets_set_manager(AAssetManager *m);

// Decodes the PNGs into GL textures. Needs the GL thread and a context. 1 when all loaded.
int touch_assets_load(void);
void touch_assets_unload(void);

unsigned touch_asset_tex(int which);   // 0 when not loaded

#endif
