package com.ccandroid;

import android.content.ContentResolver;
import android.net.Uri;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Imports the player's own copy of the game from a .zip picked with the system file picker.
 *
 * The zip may hold the game folders at its root (game/, levels/, fonts/, sfx/, music/, strings_en.txt)
 * or inside one wrapper folder. Nothing is ever shipped with the app: the data comes only from the player.
 */
final class DataImporter {

    static final String MARKER = ".imported";
    static final String MAIN_SWF = "game/MAIN.swf";

    private DataImporter() {}

    /** Where the game data lives once imported. */
    static File dataDir(android.content.Context ctx) {
        return new File(ctx.getFilesDir(), "CastleCrashers");
    }

    static boolean isImported(File dataDir) {
        return new File(dataDir, MARKER).isFile() && new File(dataDir, MAIN_SWF).isFile();
    }

    /** Extracts the zip into a staging folder, validates it, then swaps it in. Throws with a readable message. */
    static void importZip(ContentResolver resolver, Uri zipUri, File dataDir) throws IOException {
        File parent = dataDir.getParentFile();
        File staging = new File(parent, dataDir.getName() + ".importing");
        deleteRecursive(staging);
        if (!staging.mkdirs()) {
            throw new IOException("No se pudo crear la carpeta temporal");
        }

        try (InputStream raw = resolver.openInputStream(zipUri)) {
            if (raw == null) {
                throw new IOException("No se pudo abrir el archivo elegido");
            }
            extract(raw, staging);
        }

        File root = findGameRoot(staging);
        if (root == null) {
            deleteRecursive(staging);
            throw new IOException("El zip no contiene game/MAIN.swf");
        }

        deleteRecursive(dataDir);
        if (!root.renameTo(dataDir)) {
            deleteRecursive(staging);
            throw new IOException("No se pudo instalar los datos");
        }
        deleteRecursive(staging);

        if (!new File(dataDir, MAIN_SWF).isFile()) {
            throw new IOException("Faltan los datos del juego tras importar");
        }
        new File(dataDir, MARKER).createNewFile();
    }

    private static void extract(InputStream in, File dest) throws IOException {
        String destCanonical = dest.getCanonicalPath() + File.separator;
        try (ZipInputStream zis = new ZipInputStream(in)) {
            ZipEntry entry;
            byte[] buf = new byte[1 << 16];
            while ((entry = zis.getNextEntry()) != null) {
                File out = new File(dest, entry.getName());
                // Zip-slip guard: every entry must stay inside the staging folder.
                if (!out.getCanonicalPath().startsWith(destCanonical)) {
                    throw new IOException("Entrada insegura en el zip: " + entry.getName());
                }
                if (entry.isDirectory()) {
                    out.mkdirs();
                    continue;
                }
                File pdir = out.getParentFile();
                if (pdir != null) {
                    pdir.mkdirs();
                }
                try (OutputStream os = new FileOutputStream(out)) {
                    int n;
                    while ((n = zis.read(buf)) > 0) {
                        os.write(buf, 0, n);
                    }
                }
                zis.closeEntry();
            }
        }
    }

    /** Finds the folder that directly contains game/MAIN.swf, at the top or one level down. */
    private static File findGameRoot(File staging) {
        if (new File(staging, MAIN_SWF).isFile()) {
            return staging;
        }
        File[] children = staging.listFiles();
        if (children != null) {
            for (File child : children) {
                if (child.isDirectory() && new File(child, MAIN_SWF).isFile()) {
                    return child;
                }
            }
        }
        return null;
    }

    private static void deleteRecursive(File f) {
        if (!f.exists()) {
            return;
        }
        File[] kids = f.listFiles();
        if (kids != null) {
            for (File k : kids) {
                deleteRecursive(k);
            }
        }
        f.delete();
    }
}
