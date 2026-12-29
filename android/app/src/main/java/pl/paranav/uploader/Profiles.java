package pl.paranav.uploader;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Gear profiles ("zestawy": wing + take-off mass + engine) - the same INI format as the firmware
 * (lib/navcore/src/profiles.cpp): one [section] per profile, key=value lines. Pure Java (tested on
 * the PC by tools/android_proto_test).
 */
final class Profiles {
    private Profiles() {}

    static final class Profile {
        String name = "";
        String wingMaker = "", wingModel = "", wingType = "reflex";  // reflex | classic
        float wingM2, weightMinKg, weightMaxKg;
        float trimKmh, trimMaxKmh, barMaxKmh;
        float glideRatio, glideKmh, minSinkMs;
        float takeoffKg;
        String engine = "", prop = "";
        float tankL = 14, fuelLph = 3.5f;

        Profile copy() {
            Profile p = new Profile();
            p.name = name; p.wingMaker = wingMaker; p.wingModel = wingModel; p.wingType = wingType;
            p.wingM2 = wingM2; p.weightMinKg = weightMinKg; p.weightMaxKg = weightMaxKg;
            p.trimKmh = trimKmh; p.trimMaxKmh = trimMaxKmh; p.barMaxKmh = barMaxKmh;
            p.glideRatio = glideRatio; p.glideKmh = glideKmh; p.minSinkMs = minSinkMs;
            p.takeoffKg = takeoffKg; p.engine = engine; p.prop = prop; p.tankL = tankL; p.fuelLph = fuelLph;
            return p;
        }

        /** One line for lists: "Dudek Hadron 3 · reflex · 42/55 km/h · 14 l". */
        String summary() {
            StringBuilder b = new StringBuilder();
            String wing = (wingMaker + " " + wingModel).trim();
            if (!wing.isEmpty()) b.append(wing).append(" · ");
            b.append("classic".equals(wingType) ? Tr.t("klasyczne", "classic") : "reflex");
            if (trimKmh > 0) {
                b.append(" · ").append(fmt(trimKmh));
                if (trimMaxKmh > trimKmh) b.append("/").append(fmt(trimMaxKmh));
                b.append(" km/h");
            }
            if (takeoffKg > 0) b.append(" · ").append(fmt(takeoffKg)).append(" kg");
            b.append(" · ").append(fmt(tankL)).append(" l");
            return b.toString();
        }

        /** Problems that make the profile useless for the device (empty = fine). */
        String check() {
            if (name.trim().isEmpty()) return Tr.t("Podaj nazwę profilu.", "Enter the profile name.");
            if (name.contains("[") || name.contains("]")) return Tr.t("Nazwa bez nawiasów [ ].", "No [ ] in the name.");
            if (trimKmh > 0 && trimMaxKmh > 0 && trimMaxKmh < trimKmh)
                return Tr.t("Prędkość z otwartymi trymerami mniejsza niż z zamkniętymi.", "Speed with open trimmers lower than with closed ones.");
            if (weightMinKg > 0 && weightMaxKg > 0 && weightMaxKg < weightMinKg)
                return Tr.t("Masa maks. mniejsza niż min.", "Max weight lower than min.");
            if (tankL <= 0 || tankL > 60) return Tr.t("Pojemność baku 1–60 l.", "Tank capacity 1–60 l.");
            if (fuelLph < 0.5f || fuelLph > 20) return Tr.t("Zużycie 0.5–20 l/h.", "Fuel flow 0.5–20 l/h.");
            return "";
        }

        /** Take-off mass outside the certified range of the wing (warning, not an error). */
        String weightWarning() {
            if (takeoffKg <= 0) return "";
            if (weightMinKg > 0 && takeoffKg < weightMinKg)
                return Tr.t("Masa startowa poniżej zakresu skrzydła.", "Take-off mass below the wing's range.");
            if (weightMaxKg > 0 && takeoffKg > weightMaxKg)
                return Tr.t("Masa startowa powyżej zakresu skrzydła.", "Take-off mass above the wing's range.");
            return "";
        }
    }

    static String fmt(float v) {
        if (v == Math.round(v)) return Integer.toString(Math.round(v));
        return String.format(Locale.ROOT, "%.1f", v);
    }

    private static String num(float v) {
        if (v == Math.round(v)) return Integer.toString(Math.round(v));
        String s = String.format(Locale.ROOT, "%.2f", v);
        while (s.endsWith("0")) s = s.substring(0, s.length() - 1);
        return s;
    }

    private static String clean(String s) {  // one line, no section brackets at the start
        return s.replace('\n', ' ').replace('\r', ' ').trim();
    }

    static String write(List<Profile> list) {
        StringBuilder b = new StringBuilder();
        b.append("# ParaNav gear profiles (wing + take-off mass + engine)\n");
        b.append("# speeds km/h, masses kg, tank l, fuel l/h; written by the ParaNav app\n");
        for (Profile p : list) {
            b.append("\n[").append(clean(p.name)).append("]\n");
            b.append("wingMaker=").append(clean(p.wingMaker)).append('\n');
            b.append("wingModel=").append(clean(p.wingModel)).append('\n');
            b.append("wingType=").append("classic".equals(p.wingType) ? "classic" : "reflex").append('\n');
            b.append("wingM2=").append(num(p.wingM2)).append('\n');
            b.append("weightMinKg=").append(num(p.weightMinKg)).append('\n');
            b.append("weightMaxKg=").append(num(p.weightMaxKg)).append('\n');
            b.append("trimKmh=").append(num(p.trimKmh)).append('\n');
            b.append("trimMaxKmh=").append(num(p.trimMaxKmh)).append('\n');
            b.append("barMaxKmh=").append(num(p.barMaxKmh)).append('\n');
            b.append("glideRatio=").append(num(p.glideRatio)).append('\n');
            b.append("glideKmh=").append(num(p.glideKmh)).append('\n');
            b.append("minSinkMs=").append(num(p.minSinkMs)).append('\n');
            b.append("takeoffKg=").append(num(p.takeoffKg)).append('\n');
            b.append("engine=").append(clean(p.engine)).append('\n');
            b.append("prop=").append(clean(p.prop)).append('\n');
            b.append("tankL=").append(num(p.tankL)).append('\n');
            b.append("fuelLph=").append(num(p.fuelLph)).append('\n');
        }
        return b.toString();
    }

    private static float f(String v) {
        try {
            return Float.parseFloat(v.trim().replace(',', '.'));
        } catch (NumberFormatException e) {
            return 0;
        }
    }

    static List<Profile> parse(String text) {
        List<Profile> list = new ArrayList<>();
        Profile cur = null;
        for (String raw : text.split("\n")) {
            String l = raw.trim();
            if (l.startsWith("﻿")) l = l.substring(1).trim();
            if (l.isEmpty() || l.startsWith("#") || l.startsWith(";")) continue;
            if (l.startsWith("[") && l.endsWith("]")) {
                cur = new Profile();
                cur.name = l.substring(1, l.length() - 1).trim();
                list.add(cur);
                continue;
            }
            int eq = l.indexOf('=');
            if (cur == null || eq < 0) continue;
            String k = l.substring(0, eq).trim(), v = l.substring(eq + 1).trim();
            switch (k) {
                case "wingMaker": cur.wingMaker = v; break;
                case "wingModel": cur.wingModel = v; break;
                case "wingType": cur.wingType = "classic".equalsIgnoreCase(v) ? "classic" : "reflex"; break;
                case "wingM2": cur.wingM2 = f(v); break;
                case "weightMinKg": cur.weightMinKg = f(v); break;
                case "weightMaxKg": cur.weightMaxKg = f(v); break;
                case "trimKmh": cur.trimKmh = f(v); break;
                case "trimMaxKmh": cur.trimMaxKmh = f(v); break;
                case "barMaxKmh": cur.barMaxKmh = f(v); break;
                case "glideRatio": cur.glideRatio = f(v); break;
                case "glideKmh": cur.glideKmh = f(v); break;
                case "minSinkMs": cur.minSinkMs = f(v); break;
                case "takeoffKg": cur.takeoffKg = f(v); break;
                case "engine": cur.engine = v; break;
                case "prop": cur.prop = v; break;
                case "tankL": cur.tankL = f(v); break;
                case "fuelLph": cur.fuelLph = f(v); break;
                default: break;
            }
        }
        return list;
    }

    /** Index of the profile with this name (case-sensitive, as on the device), -1 if none. */
    static int find(List<Profile> list, String name) {
        for (int i = 0; i < list.size(); i++)
            if (list.get(i).name.equals(name)) return i;
        return -1;
    }
}
