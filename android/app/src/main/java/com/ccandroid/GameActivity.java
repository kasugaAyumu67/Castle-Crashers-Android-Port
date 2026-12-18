package com.ccandroid;

import android.app.Activity;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.util.Log;

import java.io.File;
import java.util.concurrent.atomic.AtomicReference;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * The game surface. For now it loads the player's MAIN.swf through the core to read the stage size,
 * and clears the screen. The renderer, ultrawide layout and touch overlay come next.
 */
public class GameActivity extends Activity {
    private static final String TAG = "CCAndroid";

    private GLSurfaceView view;
    /** Stage size from the core, {w, h}, set once the renderer has run the probe. */
    private final AtomicReference<int[]> stage = new AtomicReference<>();

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        view = new GLSurfaceView(this);
        view.setEGLContextClientVersion(3);
        view.setRenderer(new Renderer());
        view.setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
        setContentView(view);
    }

    @Override
    protected void onResume() {
        super.onResume();
        view.onResume();
    }

    @Override
    protected void onPause() {
        view.onPause();
        super.onPause();
    }

    private final class Renderer implements GLSurfaceView.Renderer {
        private boolean probed;

        @Override
        public void onSurfaceCreated(GL10 gl, EGLConfig config) {
            probed = false;
        }

        @Override
        public void onSurfaceChanged(GL10 gl, int w, int h) {
            gl.glViewport(0, 0, w, h);
        }

        @Override
        public void onDrawFrame(GL10 gl) {
            if (!probed) {
                probed = true;
                File swf = new File(DataImporter.dataDir(GameActivity.this), DataImporter.MAIN_SWF);
                int[] size = NativeCore.probeStage(swf.getAbsolutePath());
                stage.set(size);
                Log.i(TAG, size == null ? "No se pudo leer MAIN.swf"
                        : "Stage del juego: " + size[0] + "x" + size[1]);
            }
            gl.glClearColor(0f, 0f, 0f, 1f);
            gl.glClear(GL10.GL_COLOR_BUFFER_BIT);
        }
    }
}
