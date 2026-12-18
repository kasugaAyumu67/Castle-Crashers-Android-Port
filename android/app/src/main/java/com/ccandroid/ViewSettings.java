package com.ccandroid;

import android.content.Context;
import android.content.SharedPreferences;

/** The screen mode the player picked (device, 16:9 or 4:3). Device is the default: ultrawide, no stretching. */
final class ViewSettings {
    private static final String PREFS = "view";
    private static final String KEY_MODE = "mode";

    private ViewSettings() {}

    static int load(Context ctx) {
        SharedPreferences p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        return p.getInt(KEY_MODE, NativeCore.VIEW_DEVICE);
    }

    static void save(Context ctx, int mode) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putInt(KEY_MODE, mode).apply();
    }
}
