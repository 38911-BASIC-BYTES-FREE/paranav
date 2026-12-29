package pl.paranav.phone;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.Calendar;
import java.util.Locale;
import java.util.TimeZone;

/**
 * Traffic from the OGN network (Open Glider Network) over the mobile internet: FLARM, FANET, OGN
 * trackers ... heard by the OGN ground stations. Read only (APRS-IS, unverified login, range filter
 * around the own position). Positions are delayed by a few seconds - an overview, not collision
 * warning. Aircraft with the "no tracking" flag are skipped.
 */
final class OgnClient extends Thread {
    static volatile double lat = Double.NaN, lon = Double.NaN;  // own position (from the GPS)
    private static final String HOST = "aprs.glidernet.org";
    private static final int PORT = 14580, RANGE_KM = 50;
    private volatile boolean running = true;
    private int count = 0;

    OgnClient() {
        super("ogn");
        setDaemon(true);
    }

    void shutdown() {
        running = false;
        interrupt();
    }

    @Override
    public void run() {
        long backoff = 5000;
        while (running) {
            try {
                if (!Core.ognWanted() || Double.isNaN(lat)) {
                    Core.ognState(0, "", count);
                    Thread.sleep(2000);
                    continue;
                }
                session();
                backoff = 5000;
            } catch (InterruptedException e) {
                return;
            } catch (Exception e) {
                Core.ognState(3, "OGN: " + (e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage()), count);
                try {
                    Thread.sleep(backoff);
                } catch (InterruptedException ie) {
                    return;
                }
                backoff = Math.min(backoff * 2, 60000);
            }
        }
    }

    private void session() throws Exception {
        double lat0 = lat, lon0 = lon;
        try (Socket s = new Socket()) {
            s.connect(new InetSocketAddress(HOST, PORT), 10000);
            s.setSoTimeout(60000);
            OutputStream o = s.getOutputStream();
            String login = String.format(Locale.ROOT, "user PNAV%04d pass -1 vers ParaNavPhone 0.2 filter r/%.3f/%.3f/%d\r\n",
                    (int) (Math.random() * 10000), lat0, lon0, RANGE_KM);
            o.write(login.getBytes(StandardCharsets.US_ASCII));
            o.flush();
            Core.ognState(1, "", count);
            BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.UTF_8));
            long lastKeep = System.currentTimeMillis();
            String line;
            while (running && Core.ognWanted() && (line = r.readLine()) != null) {
                if (System.currentTimeMillis() - lastKeep > 240000) {  // keep-alive
                    o.write("# keepalive\r\n".getBytes(StandardCharsets.US_ASCII));
                    o.flush();
                    lastKeep = System.currentTimeMillis();
                }
                if (!line.startsWith("#") && parse(line)) {
                    count++;
                    if (count % 20 == 0) Core.ognState(1, "", count);
                }
                // moved far from the filter centre: reconnect with a new range filter
                if (!Double.isNaN(lat) && dist(lat, lon, lat0, lon0) > 20) return;
            }
        }
    }

    private static double dist(double a1, double o1, double a2, double o2) {
        double dy = (a1 - a2) * 111.2, dx = (o1 - o2) * 111.2 * Math.cos(Math.toRadians(a1));
        return Math.hypot(dx, dy);
    }

    // OGN aircraft type -> FANET aircraft type
    private static int fanetType(int ogn) {
        switch (ogn) {
            case 7: return 1;   // paraglider
            case 6: return 2;   // hang glider
            case 11: case 12: return 3;  // balloon, airship
            case 1: case 2: return 4;    // glider, tow plane
            case 5: case 8: case 9: return 5;  // powered
            case 3: return 6;   // helicopter
            case 13: return 7;  // UAV
            default: return 0;
        }
    }

    /**
     * One APRS position, e.g.
     * FLRDDE626>OGFLR,qAS,EGHL:/074548h5111.32N/00102.04W'086/007/A=000607 !W80! id0ADDE626 -019fpm +0.0rot
     */
    boolean parse(String l) {
        int gt = l.indexOf('>'), colon = l.indexOf(':');
        if (gt <= 0 || colon < gt || colon + 2 >= l.length()) return false;
        String head = l.substring(0, colon);
        if (head.contains("OGNSDR") || head.contains("TCPIP*") && !head.contains("OGNFNT")) return false;  // receivers
        char t = l.charAt(colon + 1);
        if (t != '/' && t != '@') return false;
        String b = l.substring(colon + 2);
        if (b.length() < 26 || b.charAt(6) != 'h') return false;
        try {
            int hh = Integer.parseInt(b.substring(0, 2)), mm = Integer.parseInt(b.substring(2, 4)), ss = Integer.parseInt(b.substring(4, 6));
            String la = b.substring(7, 15), lo = b.substring(16, 25);  // ddmm.mmN  dddmm.mmE
            double lat = Integer.parseInt(la.substring(0, 2)) + Double.parseDouble(la.substring(2, 7)) / 60.0;
            if (la.charAt(7) == 'S') lat = -lat;
            double lon = Integer.parseInt(lo.substring(0, 3)) + Double.parseDouble(lo.substring(3, 8)) / 60.0;
            if (lo.charAt(8) == 'W') lon = -lon;
            String rest = b.substring(26);
            float course = 0, speedKmh = 0, altM = 0, climb = 0;
            if (rest.length() >= 7 && rest.charAt(3) == '/' && Character.isDigit(rest.charAt(0))) {
                course = Integer.parseInt(rest.substring(0, 3));
                speedKmh = Integer.parseInt(rest.substring(4, 7)) * 1.852f;
            }
            int a = rest.indexOf("/A=");
            if (a >= 0 && rest.length() >= a + 9) altM = Integer.parseInt(rest.substring(a + 3, a + 9).replace("-", "0")) * 0.3048f;
            int w = rest.indexOf("!W");
            if (w >= 0 && rest.length() >= w + 5 && rest.charAt(w + 4) == '!') {  // extra precision digit
                double dLa = (rest.charAt(w + 2) - '0') / 1000.0 / 60.0, dLo = (rest.charAt(w + 3) - '0') / 1000.0 / 60.0;
                lat += lat >= 0 ? dLa : -dLa;
                lon += lon >= 0 ? dLo : -dLo;
            }
            int id = rest.indexOf(" id");
            if (id < 0 || rest.length() < id + 11) return false;
            int flags = Integer.parseInt(rest.substring(id + 3, id + 5), 16);
            int addr = Integer.parseInt(rest.substring(id + 5, id + 11), 16);
            if ((flags & 0x40) != 0 || (flags & 0x80) != 0) return false;  // "no tracking" / stealth: respect it
            int type = (flags >> 2) & 0x0F;
            int fpm = rest.indexOf("fpm");
            if (fpm > 0) {
                int s0 = rest.lastIndexOf(' ', fpm) + 1;
                climb = Integer.parseInt(rest.substring(s0, fpm).replace("+", "")) * 0.00508f;
            }
            // age: report time (UTC hhmmss) to now
            Calendar c = Calendar.getInstance(TimeZone.getTimeZone("UTC"));
            int now = c.get(Calendar.HOUR_OF_DAY) * 3600 + c.get(Calendar.MINUTE) * 60 + c.get(Calendar.SECOND);
            int age = now - (hh * 3600 + mm * 60 + ss);
            if (age < -43200) age += 86400;
            if (age < 0) age = 0;
            if (age > 120) return false;  // too old for a live picture
            String name = l.substring(0, gt);
            Core.ognTraffic(addr, lat, lon, altM, speedKmh, climb, course, fanetType(type), age * 1000, name);
            return true;
        } catch (RuntimeException e) {
            return false;  // other APRS formats
        }
    }
}
