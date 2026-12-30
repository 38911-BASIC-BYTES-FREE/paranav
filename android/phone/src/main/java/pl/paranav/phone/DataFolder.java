package pl.paranav.phone;

import android.content.Context;
import android.os.Build;
import android.os.Environment;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Where ParaNav keeps its data (the "SD card" of the device: airspace/, waypoints/, route/, logs/, maps/,
 * terrain/, config.ini, profiles.ini).
 *
 * With the "all files access" permission: the folder "ParaNav" in the phone's storage, next to Download and
 * Documents, so a file manager or a browser can put files there and IGC logs are easy to copy. Without it:
 * the app's own folder (Android/data/pl.paranav.phone/files), which other apps cannot read on Android 11+.
 */
final class DataFolder {
    private DataFolder() {}

    private static final String TAG = "ParaNav";

    static File publicDir() {
        return new File(Environment.getExternalStorageDirectory(), "ParaNav");
    }

    /** Android 11+ with the permission granted (the HiBreak Pro runs Android 14). */
    static boolean publicAllowed() {
        return Build.VERSION.SDK_INT >= 30 && Environment.isExternalStorageManager();
    }

    /** The permission exists on this Android version (it is asked for once). */
    static boolean canAsk() {
        return Build.VERSION.SDK_INT >= 30;
    }

    /** Folder to start the program in; moves the data out of the app's own folder the first time. */
    static File choose(Context c) {
        File own = c.getExternalFilesDir(null);
        if (!publicAllowed()) return own;
        File pub = publicDir();
        if (!pub.isDirectory() && !pub.mkdirs()) {
            Log.e(TAG, "cannot create " + pub);
            return own;
        }
        if (own != null && hasData(own)) {
            try {
                copyTree(own, pub);
                deleteTree(own, false);  // copied: the old place is emptied so there is one set of data
            } catch (IOException e) {
                Log.e(TAG, "moving the data failed", e);  // the copy that worked stays; nothing is lost
            }
        }
        return pub;
    }

    private static boolean hasData(File dir) {
        String[] n = dir.list();
        return n != null && n.length > 0;
    }

    /** Copies files that are not in the target yet (never overwrites the user's newer files). */
    private static void copyTree(File from, File to) throws IOException {
        File[] list = from.listFiles();
        if (list == null) return;
        if (!to.isDirectory() && !to.mkdirs()) throw new IOException("mkdir " + to);
        for (File f : list) {
            File t = new File(to, f.getName());
            if (f.isDirectory()) copyTree(f, t);
            else if (!t.exists()) copyFile(f, t);
        }
    }

    private static void copyFile(File f, File t) throws IOException {
        File tmp = new File(t.getPath() + ".part");
        try (InputStream in = new FileInputStream(f); OutputStream out = new FileOutputStream(tmp)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
        if (tmp.length() != f.length() || !tmp.renameTo(t)) {
            tmp.delete();
            throw new IOException("copy " + f);
        }
        t.setLastModified(f.lastModified());
    }

    private static void deleteTree(File dir, boolean self) {
        File[] list = dir.listFiles();
        if (list != null)
            for (File f : list) {
                if (f.isDirectory()) deleteTree(f, true);
                else f.delete();
            }
        if (self) dir.delete();
    }
}
