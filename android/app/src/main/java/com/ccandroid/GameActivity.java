package com.ccandroid;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.graphics.drawable.ColorDrawable;
import android.net.Uri;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.provider.MediaStore;
import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * Runs the game on a GL surface. The native loop (game.c) loads the player's MAIN.swf, ticks the
 * game at 30 a second and draws each frame. Progress is saved in filesDir/saves, outside the data
 * folder, so importing the zip again keeps it.
 */
public class GameActivity extends Activity {
    private static final String TAG = "CCAndroid";

    private GLSurfaceView view;
    private boolean started;
    private int buttons;   // CCB_* bits from the gamepad (touch joins later)

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        view = new GLSurfaceView(this);
        view.setEGLContextClientVersion(3);
        view.setEGLConfigChooser(8, 8, 8, 8, 16, 8);   // a stencil buffer: the game's masks need it
        view.setPreserveEGLContextOnPause(true);       // the loaded game survives a pause
        view.setRenderer(new Renderer());
        view.setOnTouchListener(this::onTouch);
        view.setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
        setContentView(view);
        hideSystemBars();
    }

    /**
     * Copies the game's log (saves/game_log.txt, in the app's private folder) to Downloads as
     * cc_game_log.txt, so it can be opened from the file manager. Needs Android 10 or later; the
     * copy is replaced each time, and it runs when the game is left (pause or close).
     */
    private void exportLog() {
        File log = new File(new File(getFilesDir(), "saves"), "game_log.txt");
        if (!log.isFile() || Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) return;
        ContentResolver cr = getContentResolver();
        String name = "cc_game_log.txt";
        try {
            cr.delete(MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                    MediaStore.MediaColumns.DISPLAY_NAME + "=?", new String[] {name});
            ContentValues v = new ContentValues();
            v.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
            v.put(MediaStore.MediaColumns.MIME_TYPE, "text/plain");
            v.put(MediaStore.MediaColumns.IS_PENDING, 1);
            Uri uri = cr.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, v);
            if (uri == null) return;
            try (InputStream in = new FileInputStream(log); OutputStream out = cr.openOutputStream(uri)) {
                if (out == null) return;
                byte[] buf = new byte[8192];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
            ContentValues done = new ContentValues();
            done.put(MediaStore.MediaColumns.IS_PENDING, 0);
            cr.update(uri, done, null, null);
        } catch (IOException e) {
            Log.e(TAG, "No se pudo copiar el log a Descargas", e);
        }
    }

    /** Every finger goes to the native touch controls, which decide what it presses (touch_layout.c). */
    private boolean onTouch(View v, MotionEvent e) {
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            int i = e.getActionIndex();
            NativeCore.gameTouch(0, e.getPointerId(i), e.getX(i), e.getY(i));
        } else if (action == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                NativeCore.gameTouch(1, e.getPointerId(i), e.getX(i), e.getY(i));
            }
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            NativeCore.gameTouch(2, e.getPointerId(e.getActionIndex()), 0, 0);
        } else if (action == MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                NativeCore.gameTouch(2, e.getPointerId(i), 0, 0);
            }
        }
        return true;
    }

    /**
     * Full screen, edge to edge: the game draws under the status and navigation bars and into the
     * display cutout, so the picture fills the whole screen. The bars come back as a swipe.
     */
    private void hideSystemBars() {
        Window w = getWindow();
        w.setBackgroundDrawable(new ColorDrawable(0xFF000000));
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = w.getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            w.setAttributes(lp);
        }
        if (Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            view.setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    // The system brings the bars back after a swipe or a dialog: hide them again when focus returns.
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    @Override
    protected void onResume() {
        super.onResume();
        view.onResume();
        AudioBridge.resumeAll();
    }

    @Override
    protected void onPause() {
        exportLog();
        AudioBridge.pauseAll();
        view.onPause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        exportLog();
        if (started) {
            view.queueEvent(NativeCore::gameStop);
        }
        super.onDestroy();
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        int bit = bitFor(keyCode);
        if (bit == 0) return super.onKeyDown(keyCode, event);
        if (event.getRepeatCount() == 0) {
            buttons |= bit;
            NativeCore.gameSetButtons(buttons);
        }
        return true;
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        int bit = bitFor(keyCode);
        if (bit == 0) return super.onKeyUp(keyCode, event);
        buttons &= ~bit;
        NativeCore.gameSetButtons(buttons);
        return true;
    }

    /**
     * Gamepad to the game's buttons, with the PlayStation layout the Vita port uses:
     * Square = light attack, Triangle = heavy, Cross = jump and accept, Circle = projectile and back,
     * L1 = shield, R1 = magic, Start, Select, D-pad = run and menus.
     */
    static int bitFor(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_BUTTON_X: return NativeCore.CCB_PUNCH1;
            case KeyEvent.KEYCODE_BUTTON_Y: return NativeCore.CCB_PUNCH2;
            case KeyEvent.KEYCODE_BUTTON_A: return NativeCore.CCB_JUMP | NativeCore.CCB_ACCEPT;
            case KeyEvent.KEYCODE_BUTTON_B: return NativeCore.CCB_PROJECTILE | NativeCore.CCB_BACK;
            case KeyEvent.KEYCODE_BUTTON_L1: return NativeCore.CCB_SHIELD;
            case KeyEvent.KEYCODE_BUTTON_R1: return NativeCore.CCB_MAGIC;
            case KeyEvent.KEYCODE_BUTTON_START: return NativeCore.CCB_START;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return NativeCore.CCB_SELECT;
            case KeyEvent.KEYCODE_DPAD_LEFT: return NativeCore.CCB_LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return NativeCore.CCB_RIGHT;
            case KeyEvent.KEYCODE_DPAD_UP: return NativeCore.CCB_UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return NativeCore.CCB_DOWN;
            default: return 0;
        }
    }

    private final class Renderer implements GLSurfaceView.Renderer {
        @Override
        public void onSurfaceCreated(GL10 gl, EGLConfig config) {
            // The context may be new after a pause that dropped it; nothing to do here, see onSurfaceChanged.
        }

        @Override
        public void onSurfaceChanged(GL10 gl, int w, int h) {
            if (!started) {
                File data = DataImporter.dataDir(GameActivity.this);
                File saves = new File(getFilesDir(), "saves");
                saves.mkdirs();
                int mode = ViewSettings.load(GameActivity.this);
                started = NativeCore.gameStart(data.getAbsolutePath(), saves.getAbsolutePath(), getAssets(), mode, w, h);
                if (!started) {
                    Log.e(TAG, "No se pudo iniciar el juego");
                    runOnUiThread(() -> {
                        Toast.makeText(GameActivity.this, "No se pudo iniciar el juego (ver logcat)", Toast.LENGTH_LONG).show();
                        finish();
                    });
                }
            } else {
                NativeCore.gameResize(w, h);
            }
        }

        @Override
        public void onDrawFrame(GL10 gl) {
            if (started) {
                NativeCore.gameFrame();
                if (NativeCore.gameQuitRequested()) {
                    runOnUiThread(new Runnable() {
                        @Override public void run() { GameActivity.this.finish(); }
                    });
                }
            } else {
                gl.glClearColor(0f, 0f, 0f, 1f);
                gl.glClear(GL10.GL_COLOR_BUFFER_BIT);
            }
        }
    }
}
