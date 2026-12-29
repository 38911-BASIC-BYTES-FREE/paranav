package pl.paranav.uploader;

import java.nio.ByteBuffer;

/**
 * The ParaNav flight computer (C++ navcore, the same code as the LilyGO firmware), built into the app
 * with the NDK (src/main/cpp). Screens are drawn at width() x height() and scaled by the activity.
 */
final class NativeCore {
    private NativeCore() {}

    static {
        System.loadLibrary("paranav");
    }

    /** root = folder with the SD card content (config.ini, airspace/, maps/, terrain/, waypoints/ ...). */
    static native void init(String root);

    static native void gps(double lat, double lon, double altMsl, float speedMs, float bearing, boolean hasBearing,
                           float accuracyM, int sats, long utcMs, int uptimeS);

    static native void tick(int uptimeS, int battPct, boolean charging);

    /** 0 = next screen, 1 = previous screen. */
    static native void key(int k);

    static native int width();

    static native int height();

    /** Draws into a direct buffer (ARGB_8888, width x height); false = picture unchanged. */
    static native boolean render(ByteBuffer out);
}
