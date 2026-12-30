package pl.paranav.phone;

import java.nio.ByteBuffer;

/**
 * The ParaNav program (the LilyGO firmware's src/main.cpp + lib/navcore, built with the NDK) and
 * the phone platform layer (src/main/cpp/platform.cpp). It runs in its own native thread.
 */
public final class Core {
    private Core() {}

    static {
        System.loadLibrary("paranavphone");
    }

    // buttons (platform.cpp maps them to KEY / BOOT short / long)
    static final int KEY_SHORT = 1, KEY_LONG = 2, BOOT_SHORT = 3, BOOT_LONG = 4;

    /** Starts the program working in dir (the "SD card": airspace/, route/, logs/ ...). */
    static native void start(String dir);

    static native int width();

    static native int height();

    /** Data folder the program works in (given to start). */
    static native String dataDir();

    /** Newest picture (ARGB_8888, width x height) into a direct buffer; false = nothing new. */
    static native boolean frame(ByteBuffer out);

    static native void key(int ev);

    static native void tap(int x, int y);

    static native void gps(double lat, double lon, double altMsl, float speedMs, float bearing, boolean hasBearing,
                           float accuracyM, int sats, long utcMs);

    static native void battery(int pct, boolean charging, float volts);

    static native boolean powerOffRequested();

    // BlueFlyVario over Bluetooth LE (done by the app, data go to the same parser as on the device)
    static native boolean blueflyWanted();

    static native boolean blueflyReconnect();

    static native void blueflyState(int state, String name, int rssi, String error);

    static native void blueflyData(byte[] data);

    // touch gestures (platform.cpp maps them to the program's events)
    static final int SWIPE = 1, ZOOM = 2, PAN = 3;

    static native void gesture(int type, int x, int y, int dx, int dy);

    /** A file for the program to install (kind as in uploads; flags 1 replace, 2 activate). */
    public static native void installFile(String kind, String name, String tmpPath, int flags);

    /** "OK END ..." / "OK RELOADED" / "ERR ..." of an installed file, or null. */
    public static native String takeResult();

    /** Menu "Phone": 1 buttons, 2 airspace / waypoints, 3 routes, 4 profiles; 0 = nothing. */
    static native int takeRequest();

    /** Program language: 0 Polish, 1 English. */
    static native int lang();

    // OGN traffic over the internet (FANET switched on in the menu)
    static native boolean ognWanted();

    static native void ognState(int state, String error, int count);

    static native void ognTraffic(int addr, double lat, double lon, float altM, float speedKmh, float climbMs, float headingDeg,
                                  int aircraft, int ageMs, String name);
}
