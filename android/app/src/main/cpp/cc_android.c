/* JNI glue between the Android app (com.ccandroid) and the game loop in game.c. */
#include <android/asset_manager_jni.h>
#include <jni.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "touch_assets.h"
#include "platform_log.h"

static const char *jstr(JNIEnv *env, jstring s, char *buf, size_t n) {
    buf[0] = 0;
    if (!s) return buf;
    const char *c = (*env)->GetStringUTFChars(env, s, NULL);
    if (!c) return buf;
    snprintf(buf, n, "%s", c);
    (*env)->ReleaseStringUTFChars(env, s, c);
    return buf;
}

JNIEXPORT jboolean JNICALL
Java_com_ccandroid_NativeCore_gameStart(JNIEnv *env, jclass cls, jstring dataDir, jstring saveDir, jobject assets,
                                        jint viewMode, jfloat surfW, jfloat surfH) {
    (void)cls;
    GamePaths p;
    jstr(env, dataDir, p.data_dir, sizeof p.data_dir);
    jstr(env, saveDir, p.save_dir, sizeof p.save_dir);
    // The asset manager outlives this call: keep a global reference to it.
    static jobject g_assets_ref;
    if (assets && !g_assets_ref) g_assets_ref = (*env)->NewGlobalRef(env, assets);
    if (g_assets_ref) touch_assets_set_manager(AAssetManager_fromJava(env, g_assets_ref));
    return game_start(&p, (ViewMode)viewMode, surfW, surfH) ? JNI_TRUE : JNI_FALSE;
}

// action: 0 down, 1 move, 2 up. Called from the UI thread, once per pointer.
JNIEXPORT void JNICALL
Java_com_ccandroid_NativeCore_gameTouch(JNIEnv *env, jclass cls, jint action, jint id, jfloat x, jfloat y) {
    (void)env; (void)cls;
    if (action == 0) game_touch_down(id, x, y);
    else if (action == 1) game_touch_move(id, x, y);
    else game_touch_up(id);
}

JNIEXPORT void JNICALL
Java_com_ccandroid_NativeCore_gameResize(JNIEnv *env, jclass cls, jfloat surfW, jfloat surfH) {
    (void)env; (void)cls;
    game_resize(surfW, surfH);
}

JNIEXPORT void JNICALL
Java_com_ccandroid_NativeCore_gameSetView(JNIEnv *env, jclass cls, jint viewMode) {
    (void)env; (void)cls;
    game_set_view((ViewMode)viewMode);
}

JNIEXPORT void JNICALL
Java_com_ccandroid_NativeCore_gameSetButtons(JNIEnv *env, jclass cls, jint bits) {
    (void)env; (void)cls;
    game_set_buttons((uint32_t)bits);
}

JNIEXPORT void JNICALL
Java_com_ccandroid_NativeCore_gameFrame(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    game_frame();
}

JNIEXPORT jboolean JNICALL
Java_com_ccandroid_NativeCore_gameQuitRequested(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    return game_quit_requested() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_ccandroid_NativeCore_gameStop(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    game_stop();
}
