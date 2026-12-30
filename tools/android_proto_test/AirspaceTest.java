package pl.paranav.uploader;

import java.io.ByteArrayOutputStream;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.time.LocalDate;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** AIRAC cycle arithmetic and the open flightmaps zip (optional live download: argument "live"). */
public class AirspaceTest {
    static int fails = 0;

    static void check(boolean c, String what) {
        if (!c) {
            fails++;
            System.out.println("FAIL " + what);
        }
    }

    public static void main(String[] a) throws Exception {
        check(AirspaceDownload.cycleOn(LocalDate.of(2026, 12, 24)) == 2613, "2026-12-24 = 2613");
        check(AirspaceDownload.cycleOn(LocalDate.of(2026, 12, 23)) == 2612, "2026-12-23 = 2612");
        check(AirspaceDownload.cycleOn(LocalDate.of(2027, 1, 21)) == 2701, "2027-01-21 = 2701");
        check(AirspaceDownload.cycleOn(LocalDate.of(2020, 1, 2)) == 2001, "2020-01-02 = 2001");
        check(AirspaceDownload.cycleOn(LocalDate.of(2020, 12, 31)) == 2014, "2020-12-31 = 2014 (14 cycles)");
        check(AirspaceDownload.cycleOn(LocalDate.of(2026, 1, 22)) == 2601, "2026-01-22 = 2601");
        check(AirspaceDownload.start(2613).equals(LocalDate.of(2026, 12, 24)), "start 2613");
        check(AirspaceDownload.start(2701).equals(LocalDate.of(2027, 1, 21)), "start 2701");
        check(AirspaceDownload.previous(2701) == 2613, "previous 2701");
        check(AirspaceDownload.previous(2101) == 2014, "previous 2101");
        check(AirspaceDownload.next(2613) == 2701, "next 2613");
        check(AirspaceDownload.url(2613).endsWith("/live/2613/openair/epww/latest/openair_ep.zip"), "url");

        // zip like the real one
        StringBuilder sb = new StringBuilder("* OFM\r\n");
        for (int i = 0; i < 60; i++)
            sb.append("AC G   \r\nAN TRA EPTR").append(i).append(" 126.505\r\nAH FL 95\r\nAL GND\r\nDP 50:00:00 N 019:00:00 E\r\n");
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        try (ZipOutputStream z = new ZipOutputStream(bo)) {
            z.putNextEntry(new ZipEntry("openair_ep/amendments.pdf"));
            z.write(new byte[100]);
            z.putNextEntry(new ZipEntry("openair_ep/isolated/epww.seeyou.openair.txt"));
            z.write(sb.toString().getBytes(StandardCharsets.UTF_8));
            z.putNextEntry(new ZipEntry("openair_ep/embedded/epww.seeyou.openair.txt"));
            z.write((sb.toString() + sb).getBytes(StandardCharsets.UTF_8));
        }
        AirspaceDownload.Result r = AirspaceDownload.fromZip(bo.toByteArray(), 2613, false);
        check(r.zones == 60 && r.airac == 2613, "isolated zones " + r.zones);
        check(AirspaceDownload.cycleOfFile(r.data) == 2613, "header cycle");
        check(new String(r.data, StandardCharsets.UTF_8).contains("AN TRA EPTR59"), "body kept");
        check(AirspaceDownload.fromZip(bo.toByteArray(), 2613, true).zones == 120, "embedded zones");

        if (a.length > 0 && a[0].equals("live")) {
            AirspaceDownload.Result l = AirspaceDownload.download(false, System.out::println);
            check(l != null && l.zones > 300, "live download");
            if (l != null) {
                System.out.println("live: AIRAC " + l.airac + ", " + l.zones + " zones, " + l.data.length / 1024 + " kB");
                try (FileOutputStream f = new FileOutputStream(a[1])) {
                    f.write(l.data);
                }
            }
        }
        System.out.println(fails == 0 ? "AIRSPACE OK" : "AIRSPACE: " + fails + " failures");
        if (fails > 0) System.exit(1);
    }
}
