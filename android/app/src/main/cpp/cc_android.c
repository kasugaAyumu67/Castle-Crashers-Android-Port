/* JNI glue between the Android app and the portable core. */
#include <jni.h>
#include <android/log.h>
#include <string.h>

#include "swf.h"

#define LOG_TAG "CCAndroid"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

JNIEXPORT jintArray JNICALL
Java_com_ccandroid_NativeCore_probeStage(JNIEnv *env, jclass cls, jstring jpath) {
    (void)cls;
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    if (!path) {
        return NULL;
    }

    char err[256];
    memset(err, 0, sizeof err);
    Movie *m = swf_load(path, err, (int)sizeof err);
    (*env)->ReleaseStringUTFChars(env, jpath, path);

    if (!m) {
        LOGE("swf_load failed: %s", err);
        return NULL;
    }

    jint size[2] = { (jint)m->stage_w, (jint)m->stage_h };
    swf_free(m);

    jintArray out = (*env)->NewIntArray(env, 2);
    if (out) {
        (*env)->SetIntArrayRegion(env, out, 0, 2, size);
    }
    LOGI("stage %dx%d", size[0], size[1]);
    return out;
}
