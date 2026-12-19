// The game's sound on Android: the audio.h interface, played by AudioBridge.java (SoundPool for
// the sound effects, MediaPlayer for the music) through JNI. The files are the player's MP3s in
// the data folder: sfx/<linkage>.mp3 and music/<name>.mp3, as the Vita reads them.
#include <jni.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio.h"
#include "platform_log.h"

#define MAX_OWNED 64   // sound effects a script started with an owner, kept so it can stop them

static JavaVM *g_jvm;
static jclass g_bridge;
static jmethodID m_sfx_play, m_sfx_stop, m_stop_all, m_music_play, m_music_stop, m_volume;
static char g_data[1024];
static struct {
    const void *owner;
    int handle;
} g_owned[MAX_OWNED];
static int g_next_owned;

JNIEXPORT jint JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)reserved;
    JNIEnv *env;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    jclass c = (*env)->FindClass(env, "com/ccandroid/AudioBridge");
    if (!c) {
        (*env)->ExceptionClear(env);
        LOGE_("AudioBridge class missing: no sound\n");
        return JNI_VERSION_1_6;   // the game still runs, silent
    }
    g_jvm = vm;
    g_bridge = (*env)->NewGlobalRef(env, c);
    m_sfx_play = (*env)->GetStaticMethodID(env, g_bridge, "sfxPlay", "(Ljava/lang/String;FFZ)I");
    m_sfx_stop = (*env)->GetStaticMethodID(env, g_bridge, "sfxStop", "(I)V");
    m_stop_all = (*env)->GetStaticMethodID(env, g_bridge, "stopAll", "()V");
    m_music_play = (*env)->GetStaticMethodID(env, g_bridge, "musicPlay", "(Ljava/lang/String;Z)V");
    m_music_stop = (*env)->GetStaticMethodID(env, g_bridge, "musicStop", "()V");
    m_volume = (*env)->GetStaticMethodID(env, g_bridge, "setVolume", "(FF)V");
    if (!m_sfx_play || !m_sfx_stop || !m_stop_all || !m_music_play || !m_music_stop || !m_volume) {
        (*env)->ExceptionClear(env);
        LOGE_("AudioBridge methods missing: no sound\n");
        g_bridge = NULL;
    }
    return JNI_VERSION_1_6;
}

// The calls come from the GL thread, which the VM knows; attach only if it doesn't.
static JNIEnv *env_get(int *attached) {
    JNIEnv *env = NULL;
    *attached = 0;
    if (!g_jvm || !g_bridge) return NULL;
    if ((*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
        if ((*g_jvm)->AttachCurrentThread(g_jvm, (void **)&env, NULL) != JNI_OK) return NULL;
        *attached = 1;
    }
    return env;
}

static void env_done(int attached) {
    if (attached) (*g_jvm)->DetachCurrentThread(g_jvm);
}

// The file for a linkage ("sound_toggle_b.wav") or a music name, in <dir>/<sub>/, as .mp3.
static int data_file(char *out, size_t n, const char *sub, const char *name) {
    char base[256];
    snprintf(base, sizeof base, "%s", name);
    char *dot = strrchr(base, '.');
    if (dot) *dot = 0;
    snprintf(out, n, "%s/%s/%s.mp3", g_data, sub, base);
    return access(out, R_OK) == 0;
}

int audio_init(const char *data_dir) {
    snprintf(g_data, sizeof g_data, "%s", data_dir);
    return g_bridge != NULL;
}

void audio_shutdown(void) {
    int attached;
    JNIEnv *env = env_get(&attached);
    if (env) {
        (*env)->CallStaticVoidMethod(env, g_bridge, m_stop_all);
        (*env)->CallStaticVoidMethod(env, g_bridge, m_music_stop);
    }
    env_done(attached);
    memset(g_owned, 0, sizeof g_owned);
}

void audio_sfx_play(const char *linkage, float volume, float pan, int loops, const void *owner) {
    char path[1024];
    if (!data_file(path, sizeof path, "sfx", linkage)) return;   // a sound the player's copy doesn't have
    int attached;
    JNIEnv *env = env_get(&attached);
    if (!env) {
        env_done(attached);
        return;
    }
    jstring js = (*env)->NewStringUTF(env, path);
    int handle = (*env)->CallStaticIntMethod(env, g_bridge, m_sfx_play, js, volume, pan, loops != 0);
    (*env)->DeleteLocalRef(env, js);
    if (owner && handle) {   // remember it, so the script can stop it later (the oldest is dropped when full)
        g_owned[g_next_owned].owner = owner;
        g_owned[g_next_owned].handle = handle;
        g_next_owned = (g_next_owned + 1) % MAX_OWNED;
    }
    env_done(attached);
}

int audio_sfx_pending(void) { return 0; }   // SoundPool loads without blocking the game

void audio_sfx_stop(const void *owner) {
    int attached;
    JNIEnv *env = env_get(&attached);
    if (env) {
        for (int i = 0; i < MAX_OWNED; i++) {
            if (!g_owned[i].handle || (owner && g_owned[i].owner != owner)) continue;
            (*env)->CallStaticVoidMethod(env, g_bridge, m_sfx_stop, g_owned[i].handle);
            g_owned[i].handle = 0;
            g_owned[i].owner = NULL;
        }
        if (!owner) (*env)->CallStaticVoidMethod(env, g_bridge, m_stop_all);   // NULL: everything
    }
    env_done(attached);
}

void audio_music_play(const char *name, int loop) {
    char path[1024];
    if (!data_file(path, sizeof path, "music", name)) return;
    int attached;
    JNIEnv *env = env_get(&attached);
    if (env) {
        jstring js = (*env)->NewStringUTF(env, path);
        (*env)->CallStaticVoidMethod(env, g_bridge, m_music_play, js, loop != 0);
        (*env)->DeleteLocalRef(env, js);
    }
    env_done(attached);
}

void audio_music_stop(void) {
    int attached;
    JNIEnv *env = env_get(&attached);
    if (env) (*env)->CallStaticVoidMethod(env, g_bridge, m_music_stop);
    env_done(attached);
}

void audio_set_volume(float music, float sfx) {
    // Only when the levels change. The call into Java waits for AudioBridge's lock, which the sound
    // effects also take, and it runs on the drawing thread: an unchanged level must not cost it.
    static float last_music = -1, last_sfx = -1;
    if (music == last_music && sfx == last_sfx) return;
    last_music = music;
    last_sfx = sfx;
    int attached;
    JNIEnv *env = env_get(&attached);
    if (env) (*env)->CallStaticVoidMethod(env, g_bridge, m_volume, music, sfx);
    env_done(attached);
}
