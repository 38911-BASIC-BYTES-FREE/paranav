// Gear profiles of the Android app (pure Java): INI written by the app == format read by the firmware.
// Run: tools/android_proto_test/run.sh (also writes /tmp/proto_test/profiles.ini for the C++ side)
package pl.paranav.uploader;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;

public class ProfilesTest {
    static int fails = 0;
    static void check(boolean c, String what) {
        System.out.println((c ? "  ok   " : "  FAIL ") + what);
        if (!c) fails++;
    }

    public static void main(String[] a) throws Exception {
        List<Profiles.Profile> v = new ArrayList<>();
        Profiles.Profile p = new Profiles.Profile();
        p.name = "Hadron 3 XX";
        p.wingMaker = "Dudek"; p.wingModel = "Hadron 3"; p.wingType = "reflex";
        p.wingM2 = 22.5f; p.weightMinKg = 80; p.weightMaxKg = 140;
        p.trimKmh = 42; p.trimMaxKmh = 55; p.barMaxKmh = 64;
        p.glideRatio = 8.5f; p.glideKmh = 40; p.minSinkMs = 1.15f;
        p.takeoffKg = 132; p.engine = "Polini Thor 190"; p.prop = "130 cm, 3 blades";
        p.tankL = 14; p.fuelLph = 3.8f;
        v.add(p);
        Profiles.Profile q = new Profiles.Profile();
        q.name = "Klasyczne łąka";
        q.wingType = "classic"; q.trimKmh = 37;
        v.add(q);
        String ini = Profiles.write(v);
        List<Profiles.Profile> r = Profiles.parse(ini);
        check(r.size() == 2, "two profiles back");
        Profiles.Profile p2 = r.get(0);
        check(p2.name.equals("Hadron 3 XX") && p2.wingModel.equals("Hadron 3") && p2.engine.equals("Polini Thor 190")
                && p2.prop.equals("130 cm, 3 blades"), "texts round trip");
        check(p2.wingM2 == 22.5f && p2.minSinkMs == 1.15f && p2.fuelLph == 3.8f && p2.trimMaxKmh == 55, "numbers round trip");
        check(r.get(1).wingType.equals("classic") && r.get(1).name.equals("Klasyczne łąka"), "classic wing, Polish name");
        check(Profiles.find(r, "Klasyczne łąka") == 1 && Profiles.find(r, "x") == -1, "find");
        check(p.check().isEmpty(), "valid profile");
        Profiles.Profile bad = p.copy();
        bad.trimMaxKmh = 30;
        check(!bad.check().isEmpty(), "open trims slower than closed: error");
        bad = p.copy();
        bad.name = " ";
        check(!bad.check().isEmpty(), "empty name: error");
        bad = p.copy();
        bad.takeoffKg = 150;
        check(!bad.weightWarning().isEmpty() && p.weightWarning().isEmpty(), "take-off mass outside the range: warning");
        check(Profiles.parse("[A]\nfuelLph=4,2\n").get(0).fuelLph == 4.2f, "decimal comma accepted");
        check(Profiles.parse("﻿# x\n[A]\ntrimKmh=40\n").get(0).trimKmh == 40, "BOM and comments");
        Files.write(Paths.get(a[0]), ini.getBytes(StandardCharsets.UTF_8));
        System.out.println(fails == 0 ? "PROFILES OK" : fails + " FAILED");
        System.exit(fails == 0 ? 0 : 1);
    }
}
