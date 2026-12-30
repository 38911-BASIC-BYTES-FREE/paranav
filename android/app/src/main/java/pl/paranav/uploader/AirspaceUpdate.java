package pl.paranav.uploader;

import android.content.Context;
import android.content.SharedPreferences;

import java.util.Locale;

/**
 * Downloads the current Polish airspace from open flightmaps and sends it to ParaNav (Bluetooth, or straight
 * into the program in ParaNav Phone). Remembers the AIRAC cycle, so an update is due once a new one starts.
 */
public final class AirspaceUpdate {
    private AirspaceUpdate() {}

    public interface Done {
        /** Called on the worker thread. */
        void done(boolean ok, String message);
    }

    static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("airspace", Context.MODE_PRIVATE);
    }

    /** Cycle of the last file installed / sent, 0 = none. */
    public static int installedCycle(Context c) {
        return prefs(c).getInt("airac", 0);
    }

    public static boolean auto(Context c) {
        return prefs(c).getBoolean("auto", true);
    }

    public static void setAuto(Context c, boolean on) {
        prefs(c).edit().putBoolean("auto", on).apply();
    }

    public static boolean embedded(Context c) {
        return prefs(c).getBoolean("embedded", false);
    }

    public static void setEmbedded(Context c, boolean on) {
        prefs(c).edit().putBoolean("embedded", on).apply();
    }

    /** Automatic update wanted and a newer cycle has started since the last download. */
    public static boolean due(Context c) {
        return auto(c) && installedCycle(c) < AirspaceDownload.currentCycle();
    }

    /** One line for the screen: "AIRAC 2613 (od 2026-12-24)" or "brak". */
    public static String describe(Context c) {
        int a = installedCycle(c);
        if (a == 0) return Tr.t("nie pobrano", "not downloaded");
        String s = String.format(Locale.ROOT, "AIRAC %d (%s %s)", a, Tr.t("od", "from"), AirspaceDownload.start(a));
        if (a < AirspaceDownload.currentCycle()) s += Tr.t(" – jest nowszy cykl", " – a newer cycle is out");
        return s;
    }

    /**
     * Download + send on Conn.worker. replace = delete the other airspace files on ParaNav first.
     * Does nothing (done(false, ...)) when not connected.
     */
    public static void run(Context ctx, boolean replace, AirspaceDownload.Log log, Done done) {
        Context c = ctx.getApplicationContext();
        boolean emb = embedded(c);
        Conn.worker.execute(() -> {
            try {
                if (!Conn.connected()) {
                    done.done(false, Tr.t("brak połączenia z ParaNav", "not connected to ParaNav"));
                    return;
                }
                AirspaceDownload.Result r = AirspaceDownload.download(emb, log);
                if (r == null) {
                    done.done(false, Tr.t("open flightmaps: brak pliku dla bieżącego cyklu", "open flightmaps: no file for the current cycle"));
                    return;
                }
                if (!Conn.local) {
                    try {  // the planner map shows the same zones
                        Store.saveOverlay(c, Store.OVL_AIRSPACE, AirspaceDownload.FILE_NAME, r.data, replace);
                    } catch (java.io.IOException ignored) {
                        // the map overlay is a convenience only
                    }
                }
                String res = Conn.uploader.upload(Proto.KIND_AIRSPACE, AirspaceDownload.FILE_NAME, r.data, replace, null);
                String[] p = res.split(" ", 4);
                String count = p.length > 2 ? p[2] : String.valueOf(r.zones);
                prefs(c).edit().putInt("airac", r.airac).apply();
                done.done(true, String.format(Locale.ROOT, Tr.t("Strefy AIRAC %d zainstalowane: %s", "Airspace AIRAC %d installed: %s zones"),
                        r.airac, count));
            } catch (Exception e) {
                done.done(false, Tr.t("pobieranie stref: ", "airspace download: ") + e.getMessage());
            }
        });
    }
}
