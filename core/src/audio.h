// The game's sound: sound effects and music as MP3 files (from the user's own copy). The Vita
// decodes them with mpg123 (audio.c, in cc-vita); Android plays them with SoundPool and
// MediaPlayer through JNI (android/app/src/main/cpp/audio_android.c). Same interface on both.
//   sound effects: <dir>/sfx/<linkage without extension>.mp3, decoded on first use and kept (LRU)
//   music:         <dir>/music/<name>.mp3, streamed
#ifndef CC_AUDIO_H
#define CC_AUDIO_H

int audio_init(const char *data_dir);   // 0 if there's no audio output
void audio_shutdown(void);

void audio_sfx_play(const char *linkage, float volume, float pan, int loops, const void *owner);
int audio_sfx_pending(void);   // sound effects still to be decoded
void audio_sfx_stop(const void *owner);   // what owner started; NULL: everything
void audio_music_play(const char *name, int loop);
void audio_music_stop(void);
void audio_set_volume(float music, float sfx);   // 0..1 each (Help & Options' Settings)

#endif
