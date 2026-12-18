#include "touch_assets.h"

#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "gl_draw.h"
#include "platform_log.h"
#include "stb_image.h"   // implementation lives in core/src/custom_char.c

static AAssetManager *g_mgr;
static unsigned g_tex[TA_COUNT];

static const char *FILES[TA_COUNT] = {
    "touch/joystick-base.png",
    "touch/joystick-perilla.png",
    "touch/objetos.png",
    "touch/map.png",
    "touch/pausa.png",
    "touch/def.png",
    "touch/mag.png",
};

void touch_assets_set_manager(AAssetManager *m) { g_mgr = m; }

static unsigned load_one(const char *name) {
    if (!g_mgr) return 0;
    AAsset *a = AAssetManager_open(g_mgr, name, AASSET_MODE_BUFFER);
    if (!a) {
        LOGE_("touch asset missing: %s\n", name);
        return 0;
    }
    off_t len = AAsset_getLength(a);
    const void *buf = AAsset_getBuffer(a);
    int w = 0, h = 0, comp = 0;
    unsigned tex = 0;
    if (buf && len > 0) {
        unsigned char *px = stbi_load_from_memory((const unsigned char *)buf, (int)len, &w, &h, &comp, 4);
        if (px) {
            tex = gl_texture_create(w, h, px);
            stbi_image_free(px);
        } else {
            LOGE_("touch asset not a PNG: %s\n", name);
        }
    }
    AAsset_close(a);
    return tex;
}

int touch_assets_load(void) {
    int ok = 1;
    for (int i = 0; i < TA_COUNT; i++) {
        g_tex[i] = load_one(FILES[i]);
        if (!g_tex[i]) ok = 0;
    }
    return ok;
}

void touch_assets_unload(void) {
    memset(g_tex, 0, sizeof g_tex);   // GL objects go with the context
}

unsigned touch_asset_tex(int which) {
    return which >= 0 && which < TA_COUNT ? g_tex[which] : 0;
}
