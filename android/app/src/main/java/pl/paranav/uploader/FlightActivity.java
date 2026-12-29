package pl.paranav.uploader;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.location.GnssStatus;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.BatteryManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * Flight computer on the phone (prototype for e-paper phones like the Bigme HiBreak Pro): the
 * ParaNav screens from the C++ core, phone GPS, volume keys = KEY (next screen) / BOOT (previous).
 * Data: the SD card content copied to Android/data/pl.paranav.uploader/files/ (USB cable).
 * The screen is redrawn only when the picture changes (e-paper friendly, no animations).
 */
public class FlightActivity extends Activity implements LocationListener {
    private ImageView view;
    private TextView info;
    private Bitmap bmp;
    private ByteBuffer buf;
    private final Handler h = new Handler(Looper.getMainLooper());
    private final long t0 = SystemClock.elapsedRealtime();
    private LocationManager lm;
    private int sats = 0;
    private GnssStatus.Callback gnss;

    private int uptime() {
        return (int) ((SystemClock.elapsedRealtime() - t0) / 1000) + 1;
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);

        File root = getExternalFilesDir(null);
        if (root != null && !root.exists()) root.mkdirs();
        NativeCore.init(root != null ? root.getAbsolutePath() : getFilesDir().getAbsolutePath());
        int w = NativeCore.width(), hh = NativeCore.height();
        bmp = Bitmap.createBitmap(w, hh, Bitmap.Config.ARGB_8888);
        buf = ByteBuffer.allocateDirect(w * hh * 4).order(ByteOrder.nativeOrder());

        LinearLayout rootView = new LinearLayout(this);
        rootView.setOrientation(LinearLayout.HORIZONTAL);
        rootView.setBackgroundColor(Color.WHITE);
        view = new ImageView(this);
        view.setScaleType(ImageView.ScaleType.FIT_CENTER);
        view.setAdjustViewBounds(true);
        rootView.addView(view, new LinearLayout.LayoutParams(0, -1, 1));

        // right column: big buttons (gloves) + one status line
        LinearLayout side = new LinearLayout(this);
        side.setOrientation(LinearLayout.VERTICAL);
        side.setGravity(Gravity.CENTER);
        Button next = bigButton("▶", v -> press(0));
        Button prev = bigButton("◀", v -> press(1));
        side.addView(next, new LinearLayout.LayoutParams(-1, 0, 1));
        side.addView(prev, new LinearLayout.LayoutParams(-1, 0, 1));
        info = new TextView(this);
        info.setTextSize(12);
        info.setTextColor(Color.BLACK);
        info.setGravity(Gravity.CENTER);
        side.addView(info, new LinearLayout.LayoutParams(-1, -2));
        rootView.addView(side, new LinearLayout.LayoutParams(dp(110), -1));
        setContentView(rootView);

        lm = (LocationManager) getSystemService(LOCATION_SERVICE);
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.ACCESS_FINE_LOCATION}, 1);
        else startGps();
        h.post(tick);
    }

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private Button bigButton(String t, View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(t);
        b.setTextSize(40);
        b.setAllCaps(false);
        b.setOnClickListener(l);
        return b;
    }

    private void press(int k) {
        NativeCore.key(k);
        redraw();
    }

    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            Intent bat = registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            int pct = -1;
            boolean chg = false;
            if (bat != null) {
                int lvl = bat.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), sc = bat.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
                pct = lvl >= 0 && sc > 0 ? lvl * 100 / sc : -1;
                int st = bat.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
                chg = st == BatteryManager.BATTERY_STATUS_CHARGING || st == BatteryManager.BATTERY_STATUS_FULL;
            }
            NativeCore.tick(uptime(), pct, chg);
            redraw();
            h.postDelayed(this, 1000);
        }
    };

    private void redraw() {
        buf.rewind();
        if (NativeCore.render(buf)) {
            buf.rewind();
            bmp.copyPixelsFromBuffer(buf);
            view.setImageBitmap(bmp);
            view.invalidate();
        }
    }

    // ---- GPS
    private void startGps() {
        try {
            lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000, 0, this, Looper.getMainLooper());
            gnss = new GnssStatus.Callback() {
                @Override
                public void onSatelliteStatusChanged(GnssStatus s) {
                    int n = 0;
                    for (int i = 0; i < s.getSatelliteCount(); i++)
                        if (s.usedInFix(i)) n++;
                    sats = n;
                }
            };
            lm.registerGnssStatusCallback(gnss, h);
            info.setText(Tr.t("GPS: szukam…", "GPS: searching…"));
        } catch (SecurityException e) {
            info.setText(Tr.t("Brak zgody na GPS", "No GPS permission"));
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] p, int[] r) {
        if (r.length > 0 && r[0] == PackageManager.PERMISSION_GRANTED) startGps();
        else info.setText(Tr.t("Brak zgody na GPS", "No GPS permission"));
    }

    @Override
    public void onLocationChanged(Location l) {
        // altitude: MSL when Android provides it (API 34), else WGS84 ellipsoid (~30-40 m higher in Poland)
        double alt = l.hasAltitude() ? l.getAltitude() : 0;
        if (android.os.Build.VERSION.SDK_INT >= 34 && l.hasMslAltitude()) alt = l.getMslAltitudeMeters();
        NativeCore.gps(l.getLatitude(), l.getLongitude(), alt, l.hasSpeed() ? l.getSpeed() : 0, l.getBearing(),
                l.hasBearing() && l.getSpeed() > 1.5f, l.hasAccuracy() ? l.getAccuracy() : 50, sats, l.getTime(), uptime());
        info.setText(String.format(java.util.Locale.ROOT, "GPS %d\n±%.0f m", sats, l.hasAccuracy() ? l.getAccuracy() : 0f));
        redraw();
    }

    @Override
    public void onProviderDisabled(String p) {
        info.setText(Tr.t("Włącz lokalizację", "Turn location on"));
    }

    @Override
    public void onProviderEnabled(String p) {}

    @Override
    public void onStatusChanged(String p, int s, Bundle e) {}

    // ---- volume keys: up = KEY (next screen), down = BOOT (previous)
    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        if (code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN) {
            if (e.getRepeatCount() == 0) press(code == KeyEvent.KEYCODE_VOLUME_UP ? 0 : 1);
            return true;
        }
        return super.onKeyDown(code, e);
    }

    @Override
    public boolean onKeyUp(int code, KeyEvent e) {
        if (code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN) return true;
        return super.onKeyUp(code, e);
    }

    @Override
    protected void onDestroy() {
        h.removeCallbacks(tick);
        if (lm != null) {
            lm.removeUpdates(this);
            if (gnss != null) lm.unregisterGnssStatusCallback(gnss);
        }
        super.onDestroy();
    }
}
