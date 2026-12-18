package com.ccandroid;

/** JNI bridge to the portable core (cc-vita's AVM1 engine and SWF loader). */
final class NativeCore {
    static {
        System.loadLibrary("ccandroid");
    }

    private NativeCore() {}

    /**
     * Opens a SWF with the core loader and returns {stage_w, stage_h} in pixels,
     * or null when the file is missing or unreadable (see logcat for the reason).
     */
    static native int[] probeStage(String swfPath);
}
