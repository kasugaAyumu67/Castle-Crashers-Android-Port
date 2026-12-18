package com.ccandroid;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Start screen: asks for the player's game zip the first time, then opens the game. */
public class MainActivity extends Activity {
    private static final String TAG = "CCAndroid";
    private static final int REQ_PICK_ZIP = 1;

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private TextView status;
    private Button pick;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        int pad = (int) (24 * getResources().getDisplayMetrics().density);
        root.setPadding(pad, pad, pad, pad);

        status = new TextView(this);
        status.setTextSize(16);
        status.setGravity(Gravity.CENTER);
        root.addView(status);

        pick = new Button(this);
        pick.setText("Elegir zip del juego");
        pick.setOnClickListener(v -> openPicker());
        root.addView(pick);

        setContentView(root);

        File dataDir = DataImporter.dataDir(this);
        if (DataImporter.isImported(dataDir)) {
            openGame();
        } else {
            status.setText("Primera vez: elige el .zip con tu copia del juego.\n"
                    + "Debe contener game/MAIN.swf (las carpetas del juego en la raíz o dentro de una carpeta).");
        }
    }

    private void openPicker() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"application/zip", "application/x-zip-compressed"});
        startActivityForResult(i, REQ_PICK_ZIP);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_ZIP || resultCode != RESULT_OK || data == null || data.getData() == null) {
            return;
        }
        Uri uri = data.getData();
        pick.setEnabled(false);
        status.setText("Importando datos… no cierres la app.");
        worker.execute(() -> {
            try {
                DataImporter.importZip(getContentResolver(), uri, DataImporter.dataDir(this));
                runOnUiThread(this::openGame);
            } catch (IOException e) {
                Log.e(TAG, "Importación fallida", e);
                runOnUiThread(() -> {
                    status.setText("No se pudo importar: " + e.getMessage());
                    pick.setEnabled(true);
                });
            }
        });
    }

    private void openGame() {
        startActivity(new Intent(this, GameActivity.class));
        finish();
    }

    @Override
    protected void onDestroy() {
        worker.shutdownNow();
        super.onDestroy();
    }
}
