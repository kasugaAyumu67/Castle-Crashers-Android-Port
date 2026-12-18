// Logging that goes to logcat on Android and to stderr elsewhere (host checks).
#ifndef CC_PLATFORM_LOG_H
#define CC_PLATFORM_LOG_H

#ifdef __ANDROID__
#include <android/log.h>
#define LOGI_(...) __android_log_print(ANDROID_LOG_INFO, "CCAndroid", __VA_ARGS__)
#define LOGE_(...) __android_log_print(ANDROID_LOG_ERROR, "CCAndroid", __VA_ARGS__)
#else
#include <stdio.h>
#define LOGI_(...) fprintf(stderr, __VA_ARGS__)
#define LOGE_(...) fprintf(stderr, __VA_ARGS__)
#endif

#endif
