/* JNI glue between the Android app (com.ccandroid) and the game loop in game.c. */
#include <jni.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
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
Java_com_ccandroid_NativeCore_gameStart(JNIEnv *env, jclass cls, jstring dataDir, jstring saveDir,
                                        jint viewMode, jfloat surfW, jfloat surfH) {
    (void)cls;
    GamePaths p;
    jstr(env, dataDir, p.data_dir, sizeof p.data_dir);
    jstr(env, saveDir, p.save_dir, sizeof p.save_dir);
    return game_start(&p, (ViewMode)viewMode, surfW, surfH) ? JNI_TRUE : JNI_FALSE;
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

JNIEXPORT void JNICALL
Java_com_ccandroid_NativeCore_gameStop(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    game_stop();
}
