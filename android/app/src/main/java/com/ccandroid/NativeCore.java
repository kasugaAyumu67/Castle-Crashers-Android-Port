package com.ccandroid;

/** JNI bridge to the game loop (android/app/src/main/cpp/game.c). Frame calls run on the GL thread; buttons and touch come from the UI thread. */
final class NativeCore {
    static {
        System.loadLibrary("ccandroid");
    }

    /** Screen modes, as core/src/view_fit.h: DEVICE (ultrawide shows more), 16:9, 4:3. */
    static final int VIEW_DEVICE = 0;
    static final int VIEW_16_9 = 1;
    static final int VIEW_4_3 = 2;

    // Button bits, as CCB_* in core/src/cc_host.h.
    static final int CCB_START = 1 << 0;
    static final int CCB_ACCEPT = 1 << 1;
    static final int CCB_BACK = 1 << 2;
    static final int CCB_SELECT = 1 << 3;
    static final int CCB_LEFT = 1 << 4;
    static final int CCB_UP = 1 << 5;
    static final int CCB_RIGHT = 1 << 6;
    static final int CCB_DOWN = 1 << 7;
    static final int CCB_WALK_LEFT = 1 << 8;
    static final int CCB_WALK_UP = 1 << 9;
    static final int CCB_WALK_RIGHT = 1 << 10;
    static final int CCB_WALK_DOWN = 1 << 11;
    static final int CCB_PUNCH1 = 1 << 12;
    static final int CCB_PUNCH2 = 1 << 13;
    static final int CCB_JUMP = 1 << 14;
    static final int CCB_PROJECTILE = 1 << 15;
    static final int CCB_SHIELD = 1 << 16;
    static final int CCB_MAGIC = 1 << 17;
    static final int CCB_L2 = 1 << 18;
    static final int CCB_R2 = 1 << 19;

    private NativeCore() {}

    static native boolean gameStart(String dataDir, String saveDir, android.content.res.AssetManager assets,
                                    int viewMode, float surfW, float surfH);
    static native void gameTouch(int action, int pointerId, float x, float y);   // action: 0 down, 1 move, 2 up
    static native void gameResize(float surfW, float surfH);
    static native void gameSetView(int viewMode);
    static native void gameSetButtons(int bits);
    static native void gameFrame();
    static native boolean gameQuitRequested();   // Quit chosen on the title
    static native void gameStop();
}
