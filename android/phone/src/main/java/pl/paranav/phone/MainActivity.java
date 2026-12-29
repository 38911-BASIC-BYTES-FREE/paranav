package pl.paranav.phone;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Typeface;
import android.location.GnssStatus;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.BatteryManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * ParaNav Phone: the ParaNav screens full screen in landscape, the same menu and buttons as on the
 * device. KEY / BOOT = the two big buttons on the right or the volume keys (up = KEY, down = BOOT);
 * short press and hold (0.7 s) like on the LilyGO. Touch works as on the device's screen.
 * The picture changes only when the program draws a new frame (e-paper friendly).
 */
public class MainActivity extends Activity implements LocationListener {
    private static final int LONG_MS = 700;  // src/config.h LONG_PRESS_MS

    private ImageView view;
    private TextView gpsInfo;
    private Bitmap bmp;
    private ByteBuffer buf;
    private final Handler h = new Handler(Looper.getMainLooper());
    private LocationManager lm;
    private GnssStatus.Callback gnss;
    private int sats = 0;
    private int W, H;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        hideBars();

        // the app's own folder = the "SD card" (created here, before the program starts)
        File dir = getExternalFilesDir(null);
        String want = Core.dataDir();
        boolean dirOk = dir != null && dir.getAbsolutePath().equals(want);

        W = Core.width();
        H = Core.height();
        bmp = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
        buf = ByteBuffer.allocateDirect(W * H * 4).order(ByteOrder.nativeOrder());

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.HORIZONTAL);
        root.setBackgroundColor(Color.WHITE);
        view = new ImageView(this);
        view.setScaleType(ImageView.ScaleType.FIT_CENTER);
        view.setOnTouchListener(this::onScreenTouch);
        root.addView(view, new LinearLayout.LayoutParams(0, -1, 1));

        LinearLayout side = new LinearLayout(this);
        side.setOrientation(LinearLayout.VERTICAL);
        side.addView(button("KLAWISZ", Core.KEY_SHORT, Core.KEY_LONG), new LinearLayout.LayoutParams(-1, 0, 1));
        side.addView(button("BOOT", Core.BOOT_SHORT, Core.BOOT_LONG), new LinearLayout.LayoutParams(-1, 0, 1));
        gpsInfo = new TextView(this);
        gpsInfo.setTextColor(Color.BLACK);
        gpsInfo.setTextSize(12);
        gpsInfo.setGravity(Gravity.CENTER);
        side.addView(gpsInfo, new LinearLayout.LayoutParams(-1, -2));
        int sw = getResources().getDisplayMetrics().widthPixels, sh = getResources().getDisplayMetrics().heightPixels;
        int land = Math.max(sw, sh), short_ = Math.min(sw, sh);
        int col = Math.max(dp(64), land - short_ * W / H);  // what the scaled screen leaves free
        root.addView(side, new LinearLayout.LayoutParams(col, -1));
        setContentView(root);

        Core.start();
        h.post(poll);
        h.post(battery);

        lm = (LocationManager) getSystemService(LOCATION_SERVICE);
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.ACCESS_FINE_LOCATION}, 1);
        else startGps();

        if (!dirOk)
            new AlertDialog.Builder(this)
                    .setMessage("Folder danych aplikacji to " + (dir == null ? "(brak)" : dir.getAbsolutePath())
                            + ", a program używa " + want + ". Dane (strefy, mapy, logi) mogą się nie wczytać.")
                    .setPositiveButton("OK", null).show();
    }

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private void hideBars() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    @Override
    public void onWindowFocusChanged(boolean f) {
        super.onWindowFocusChanged(f);
        if (f) hideBars();
    }

    // ---- picture
    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            buf.rewind();
            if (Core.frame(buf)) {
                buf.rewind();
                bmp.copyPixelsFromBuffer(buf);
                view.setImageBitmap(bmp);
                view.invalidate();
            }
            if (Core.powerOffRequested()) {  // Menu > power off
                finishAndRemoveTask();
                android.os.Process.killProcess(android.os.Process.myPid());
                return;
            }
            h.postDelayed(this, 100);
        }
    };

    // touch on the picture -> screen coordinates of the program (FIT_CENTER scaling)
    private boolean onScreenTouch(View v, MotionEvent e) {
        if (e.getActionMasked() != MotionEvent.ACTION_DOWN) return true;
        float s = Math.min(v.getWidth() / (float) W, v.getHeight() / (float) H);
        float x0 = (v.getWidth() - W * s) / 2, y0 = (v.getHeight() - H * s) / 2;
        int x = Math.round((e.getX() - x0) / s), y = Math.round((e.getY() - y0) / s);
        if (x >= 0 && y >= 0 && x < W && y < H) Core.tap(x, y);
        return true;
    }

    // ---- KEY / BOOT: short press and hold, like the device
    private final class Press {
        final int shortEv, longEv;
        boolean down, longSent;
        final Runnable fireLong = () -> {
            if (down) {
                longSent = true;
                Core.key(Press.this.longEv);
            }
        };

        Press(int s, int l) {
            shortEv = s;
            longEv = l;
        }

        void press() {
            if (down) return;
            down = true;
            longSent = false;
            h.postDelayed(fireLong, LONG_MS);
        }

        void release() {
            if (!down) return;
            down = false;
            h.removeCallbacks(fireLong);
            if (!longSent) Core.key(shortEv);
        }
    }

    private final Press keyP = new Press(Core.KEY_SHORT, Core.KEY_LONG), bootP = new Press(Core.BOOT_SHORT, Core.BOOT_LONG);

    private View button(String label, int shortEv, int longEv) {
        Press p = shortEv == Core.KEY_SHORT ? keyP : bootP;
        TextView b = new TextView(this);
        b.setText(label);
        b.setTextSize(18);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setTextColor(Color.BLACK);
        b.setGravity(Gravity.CENTER);
        b.setBackgroundColor(Color.rgb(230, 230, 230));
        b.setOnTouchListener((v, e) -> {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) {
                p.press();
                v.setBackgroundColor(Color.rgb(160, 160, 160));
            } else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) {
                p.release();
                v.setBackgroundColor(Color.rgb(230, 230, 230));
            }
            return true;
        });
        return b;
    }

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        if (code == KeyEvent.KEYCODE_VOLUME_UP) {
            keyP.press();
            return true;
        }
        if (code == KeyEvent.KEYCODE_VOLUME_DOWN) {
            bootP.press();
            return true;
        }
        return super.onKeyDown(code, e);
    }

    @Override
    public boolean onKeyUp(int code, KeyEvent e) {
        if (code == KeyEvent.KEYCODE_VOLUME_UP) {
            keyP.release();
            return true;
        }
        if (code == KeyEvent.KEYCODE_VOLUME_DOWN) {
            bootP.release();
            return true;
        }
        return super.onKeyUp(code, e);
    }

    @Override
    public void onBackPressed() {
        Core.key(Core.BOOT_SHORT);  // "back" = BOOT short (closes menus); the app keeps running
    }

    // ---- battery
    private final Runnable battery = new Runnable() {
        @Override
        public void run() {
            Intent bat = registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            if (bat != null) {
                int lvl = bat.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), sc = bat.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
                int st = bat.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
                float v = bat.getIntExtra(BatteryManager.EXTRA_VOLTAGE, 0) / 1000f;
                Core.battery(lvl >= 0 && sc > 0 ? lvl * 100 / sc : -1,
                        st == BatteryManager.BATTERY_STATUS_CHARGING || st == BatteryManager.BATTERY_STATUS_FULL, v);
            }
            h.postDelayed(this, 10000);
        }
    };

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
            gpsInfo.setText("GPS…");
        } catch (SecurityException e) {
            gpsInfo.setText("brak zgody GPS");
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] p, int[] r) {
        if (r.length > 0 && r[0] == PackageManager.PERMISSION_GRANTED) startGps();
        else gpsInfo.setText("brak zgody GPS");
    }

    @Override
    public void onLocationChanged(Location l) {
        // altitude above sea level when Android gives it (Android 14), else the ellipsoid height
        double alt = l.hasAltitude() ? l.getAltitude() : 0;
        if (android.os.Build.VERSION.SDK_INT >= 34 && l.hasMslAltitude()) alt = l.getMslAltitudeMeters();
        boolean brg = l.hasBearing() && l.hasSpeed() && l.getSpeed() > 1.5f;
        Core.gps(l.getLatitude(), l.getLongitude(), alt, l.hasSpeed() ? l.getSpeed() : 0, l.getBearing(), brg,
                l.hasAccuracy() ? l.getAccuracy() : 50, sats, l.getTime());
        gpsInfo.setText(String.format(java.util.Locale.ROOT, "GPS %d\n±%.0f m", sats, l.hasAccuracy() ? l.getAccuracy() : 0f));
    }

    @Override
    public void onProviderDisabled(String p) {
        gpsInfo.setText("włącz lokalizację");
    }

    @Override
    public void onProviderEnabled(String p) {}

    @Override
    public void onStatusChanged(String p, int s, Bundle e) {}

    @Override
    protected void onDestroy() {
        h.removeCallbacks(poll);
        h.removeCallbacks(battery);
        if (lm != null) {
            lm.removeUpdates(this);
            if (gnss != null) lm.unregisterGnssStatusCallback(gnss);
        }
        super.onDestroy();
        // the native program lives in this process: a new start must begin from setup() again
        if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid());
    }
}
