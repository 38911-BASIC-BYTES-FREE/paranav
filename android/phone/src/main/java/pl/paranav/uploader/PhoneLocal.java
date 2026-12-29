package pl.paranav.uploader;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

import pl.paranav.phone.Core;

/**
 * ParaNav Phone: the screens of the ParaNav app (routes, airspace, waypoints, profiles) work as with
 * a connected device, but every "upload" is handed to the program running in this phone. It installs
 * the file with the same code as on the LilyGO (checks, reload, active route).
 */
public final class PhoneLocal {
    private PhoneLocal() {}

    public static void setup(File dataDir, boolean polish) {
        Tr.pl = polish;
        Store.localData = dataDir;
        Conn.local = true;
        Conn.banner = "PARANAV 1 phone";
        Conn.uploader = new LocalUploader(dataDir);
    }

    /** Desktop test hook (tools / simulator): upload through the local uploader. */
    public static String test(String kind, String name, byte[] data) throws Exception {
        return Conn.uploader.upload(kind, name, data, 0, null);
    }

    static final class LocalUploader extends Uploader {
        private final File dir;
        private int seq = 0;

        LocalUploader(File dir) {
            super(null);
            this.dir = dir;
        }

        private static String waitResult(String okPrefix, long timeoutMs) throws IOException, InterruptedException {
            long end = System.currentTimeMillis() + timeoutMs;
            while (System.currentTimeMillis() < end) {
                String r = Core.takeResult();
                if (r != null) {
                    if (r.startsWith(okPrefix)) return r;
                    if (r.startsWith("ERR")) throw new ProtocolException(Uploader.describe(r));
                }
                Thread.sleep(100);
            }
            throw new ProtocolException(Tr.t("ParaNav nie odpowiada", "ParaNav does not respond"));
        }

        @Override
        public String upload(String kind, String name, byte[] data, int flags, Progress progress)
                throws IOException, InterruptedException {
            if (data.length == 0) throw new ProtocolException(Tr.t("plik jest pusty", "the file is empty"));
            File inc = new File(dir, ".incoming");
            if (!inc.exists() && !inc.mkdirs()) throw new IOException(Tr.t("nie mogę utworzyć ", "cannot create ") + inc);
            File tmp = new File(inc, "f" + System.currentTimeMillis() + "_" + (seq++) + ".tmp");
            try (FileOutputStream o = new FileOutputStream(tmp)) {
                o.write(data);
            }
            if (progress != null) progress.onProgress(data.length, data.length);
            while (Core.takeResult() != null) {
                // drop old results
            }
            Core.installFile(kind, name.replace('\n', ' ').replace('\r', ' ').trim(), tmp.getAbsolutePath(), flags);
            return waitResult("OK END", 180_000);
        }

        @Override
        public List<String> list() {
            List<String> out = new ArrayList<>();
            for (String sub : new String[] {"airspace", "waypoints", "route"}) {
                File[] fs = new File(dir, sub).listFiles();
                if (fs == null) continue;
                for (File f : fs)
                    if (f.isFile()) out.add(sub + "/" + f.getName() + " " + f.length());
            }
            return out;
        }

        @Override
        public void delete(String path) throws IOException, InterruptedException {
            if (path.contains("..")) throw new ProtocolException(Tr.t("niedozwolona ścieżka", "path not allowed"));
            File f = new File(dir, path);
            if (f.exists() && !f.delete()) throw new IOException(Tr.t("nie mogę usunąć ", "cannot delete ") + path);
            while (Core.takeResult() != null) {
                // drop old results
            }
            Core.installFile("reload", path, "", 0);  // the program reads its data again
            waitResult("OK RELOADED", 180_000);
        }
    }
}
