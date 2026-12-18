package com.ccandroid;

import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.media.SoundPool;

import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The game's sound for the native loop (audio_android.c calls these through JNI): sound effects
 * through SoundPool, music through MediaPlayer. The files are the player's MP3s from the data
 * folder. Volumes are 0..1; the Settings' music and sound levels multiply the calls' volumes.
 */
final class AudioBridge {
    private static final int MAX_STREAMS = 12;

    private static final class Play {
        int sample;          // SoundPool sample id
        int stream;          // SoundPool stream id, 0 until it starts
        float left, right;
        boolean loop;
        boolean wanted;      // waiting for the sample to load
    }

    private static SoundPool pool;
    private static final Map<String, Integer> samples = new HashMap<>();   // file -> sample id
    private static final List<Integer> loaded = new ArrayList<>();
    private static final Map<Integer, Play> plays = new HashMap<>();       // handle -> play
    private static int nextHandle = 1;

    private static MediaPlayer music;
    private static boolean musicWasPlaying;
    private static float musicVolume = 1f, sfxVolume = 1f;

    private AudioBridge() {}

    private static float clamp(float v, float lo, float hi) {
        return v < lo ? lo : v > hi ? hi : v;
    }

    private static SoundPool pool() {
        if (pool == null) {
            AudioAttributes attrs = new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                    .build();
            pool = new SoundPool.Builder().setMaxStreams(MAX_STREAMS).setAudioAttributes(attrs).build();
            pool.setOnLoadCompleteListener((p, sampleId, status) -> onLoaded(sampleId, status));
        }
        return pool;
    }

    /** Plays a sound effect. Returns a handle for sfxStop, or 0 when the file can't be played. */
    static synchronized int sfxPlay(String path, float volume, float pan, boolean loop) {
        Integer sample = samples.get(path);
        if (sample == null) {
            int id = pool().load(path, 1);
            if (id == 0) return 0;
            samples.put(path, id);
            sample = id;
        }
        Play p = new Play();
        float v = clamp(volume, 0f, 1f) * sfxVolume;
        float pn = clamp(pan, -1f, 1f);
        p.sample = sample;
        p.left = v * (pn > 0 ? 1f - pn : 1f);
        p.right = v * (pn < 0 ? 1f + pn : 1f);
        p.loop = loop;
        int handle = nextHandle++;
        plays.put(handle, p);
        if (loaded.contains(sample)) {
            start(p);
        } else {
            p.wanted = true;   // onLoaded starts it
        }
        return handle;
    }

    private static void start(Play p) {
        p.stream = pool().play(p.sample, p.left, p.right, 1, p.loop ? -1 : 0, 1f);
        p.wanted = false;
    }

    private static synchronized void onLoaded(int sampleId, int status) {
        if (status != 0) return;
        loaded.add(sampleId);
        for (Play p : plays.values()) {
            if (p.wanted && p.sample == sampleId) start(p);
        }
    }

    static synchronized void sfxStop(int handle) {
        Play p = plays.remove(handle);
        if (p != null && p.stream != 0 && pool != null) pool.stop(p.stream);
    }

    static synchronized void stopAll() {
        if (pool != null) {
            for (Play p : plays.values()) if (p.stream != 0) pool.stop(p.stream);
        }
        plays.clear();
    }

    static synchronized void musicPlay(String path, boolean loop) {
        musicStop();
        MediaPlayer mp = new MediaPlayer();
        try {
            mp.setDataSource(path);
            mp.setLooping(loop);
            mp.setVolume(musicVolume, musicVolume);
            mp.prepare();   // the music files are short loops; this is quick enough on the game thread
            mp.start();
            music = mp;
        } catch (IOException | IllegalStateException e) {
            mp.release();
        }
    }

    static synchronized void musicStop() {
        if (music != null) {
            music.release();
            music = null;
        }
        musicWasPlaying = false;
    }

    static synchronized void setVolume(float music, float sfx) {
        musicVolume = clamp(music, 0f, 1f);
        sfxVolume = clamp(sfx, 0f, 1f);
        if (AudioBridge.music != null) AudioBridge.music.setVolume(musicVolume, musicVolume);
    }

    /** The activity went to the background: the music and the effects stop. */
    static synchronized void pauseAll() {
        if (music != null && music.isPlaying()) {
            music.pause();
            musicWasPlaying = true;
        }
        if (pool != null) pool.autoPause();
    }

    /** The activity came back. */
    static synchronized void resumeAll() {
        if (music != null && musicWasPlaying) music.start();
        musicWasPlaying = false;
        if (pool != null) pool.autoResume();
    }
}
