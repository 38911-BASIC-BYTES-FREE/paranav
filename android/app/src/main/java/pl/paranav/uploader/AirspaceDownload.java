package pl.paranav.uploader;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.nio.charset.StandardCharsets;
import java.time.LocalDate;
import java.time.ZoneOffset;
import java.time.temporal.ChronoUnit;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Polish airspace (OpenAir) from open flightmaps, the current AIRAC cycle (pure Java - no Android classes,
 * tested on the desktop in tools/android_proto_test).
 *
 * The files sit in a public bucket under a fixed path where only the cycle number changes, e.g.
 * live/2613/openair/epww/latest/openair_ep.zip. We take the cycle in force today; if it is not there yet,
 * the one before it.
 */
public final class AirspaceDownload {
    private AirspaceDownload() {}

    public static final String BASE = "https://storage.googleapis.com/snapshots.openflightmaps.org/live/";
    public static final String FILE_NAME = "openflightmaps_ep.txt";
    private static final int MAX_ZIP = 30 * 1024 * 1024;

    public interface Log {
        void line(String s);
    }

    public static final class Result {
        public final byte[] data;
        public final int airac;
        public final int zones;

        Result(byte[] data, int airac, int zones) {
            this.data = data;
            this.airac = airac;
            this.zones = zones;
        }
    }

    // ------------------------------------------------------------------ AIRAC cycles (28 days, 2001 = 2 Jan 2020)
    private static final LocalDate EPOCH = LocalDate.of(2020, 1, 2);

    private static LocalDate effective(LocalDate d) {
        long n = Math.floorDiv(ChronoUnit.DAYS.between(EPOCH, d), 28);
        return EPOCH.plusDays(28 * n);
    }

    /** Cycle in force on the given day, e.g. 2613. */
    public static int cycleOn(LocalDate d) {
        LocalDate e = effective(d);
        return (e.getYear() % 100) * 100 + (e.getDayOfYear() - 1) / 28 + 1;
    }

    public static int currentCycle() {
        return cycleOn(LocalDate.now(ZoneOffset.UTC));
    }

    /** First day of a cycle (2613 -> 2026-12-24). */
    public static LocalDate start(int cycle) {
        int year = 2000 + cycle / 100, nr = cycle % 100;
        LocalDate first = effective(LocalDate.of(year, 1, 1));
        if (first.getYear() < year) first = first.plusDays(28);
        return first.plusDays(28L * (nr - 1));
    }

    public static int previous(int cycle) {
        return cycleOn(start(cycle).minusDays(1));
    }

    public static int next(int cycle) {
        return cycleOn(start(cycle).plusDays(28));
    }

    public static String url(int cycle) {
        return BASE + cycle + "/openair/epww/latest/openair_ep.zip";
    }

    // ------------------------------------------------------------------ download
    /**
     * Downloads the newest published cycle (current, else the previous one).
     *
     * @param embedded true: Poland plus the strip of the neighbours' airspace along the border
     * @return null when no cycle could be found (404)
     */
    public static Result download(boolean embedded, Log log) throws IOException {
        int c = currentCycle();
        IOException last = null;
        for (int cycle : new int[] {c, previous(c)}) {  // never the next one: it is not in force yet
            byte[] zip;
            try {
                zip = get(url(cycle));
            } catch (IOException e) {
                last = e;
                continue;
            }
            if (zip == null) continue;  // not published (yet)
            if (log != null) log.line(String.format(Locale.ROOT, "open flightmaps AIRAC %d: %d kB", cycle, zip.length / 1024));
            return fromZip(zip, cycle, embedded);
        }
        if (last != null) throw last;
        return null;
    }

    /** HTTP GET; null on 404. */
    static byte[] get(String u) throws IOException {
        HttpURLConnection h = (HttpURLConnection) java.net.URI.create(u).toURL().openConnection();
        h.setConnectTimeout(15_000);
        h.setReadTimeout(60_000);
        h.setRequestProperty("User-Agent", "ParaNav");
        try {
            int code = h.getResponseCode();
            if (code == 404 || code == 403) return null;
            if (code != 200) throw new IOException("HTTP " + code);
            try (InputStream in = h.getInputStream()) {
                return readAll(in, MAX_ZIP);
            }
        } finally {
            h.disconnect();
        }
    }

    private static byte[] readAll(InputStream in, int max) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[16384];
        int n;
        while ((n = in.read(buf)) > 0) {
            out.write(buf, 0, n);
            if (out.size() > max) throw new IOException(Tr.t("za duży plik", "file too big"));
        }
        return out.toByteArray();
    }

    /** Takes the SeeYou variant (arcs already turned into points) out of the zip and adds a header. */
    public static Result fromZip(byte[] zip, int cycle, boolean embedded) throws IOException {
        String want = (embedded ? "embedded" : "isolated") + "/epww.seeyou.openair.txt";
        try (ZipInputStream z = new ZipInputStream(new java.io.ByteArrayInputStream(zip))) {
            ZipEntry e;
            while ((e = z.getNextEntry()) != null) {
                if (!e.getName().endsWith(want)) continue;
                byte[] body = readAll(z, Proto.MAX_FILE_SIZE);
                String text = new String(body, StandardCharsets.UTF_8);
                int zones = countZones(text);
                if (zones < 50) throw new IOException(Tr.t("plik stref prawie pusty (", "airspace file almost empty (") + zones + ")");
                String head = String.format(Locale.ROOT,
                        "* ParaNav: open flightmaps, AIRAC %d (od %s), %s\r\n"
                                + "* www.openflightmaps.org - OFMA General Users' License\r\n",
                        cycle, start(cycle), embedded ? "Polska + pas przygraniczny" : "Polska");
                byte[] h = head.getBytes(StandardCharsets.UTF_8);
                byte[] all = new byte[h.length + body.length];
                System.arraycopy(h, 0, all, 0, h.length);
                System.arraycopy(body, 0, all, h.length, body.length);
                if (all.length > Proto.MAX_FILE_SIZE) throw new IOException(Tr.t("plik większy niż 8 MB", "file larger than 8 MB"));
                return new Result(all, cycle, zones);
            }
        }
        throw new IOException(Tr.t("w archiwum brak ", "the archive has no ") + want);
    }

    static int countZones(String text) {
        int n = 0;
        for (String l : text.split("\\r?\\n"))
            if (l.startsWith("AC ") || l.startsWith("AC\t")) n++;
        return n;
    }

    /** AIRAC cycle recorded in our header, 0 if the file is not ours. */
    public static int cycleOfFile(byte[] head) {
        String s = new String(head, 0, Math.min(head.length, 200), StandardCharsets.UTF_8);
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("open flightmaps, AIRAC (\\d{4})").matcher(s);
        return m.find() ? Integer.parseInt(m.group(1)) : 0;
    }
}
