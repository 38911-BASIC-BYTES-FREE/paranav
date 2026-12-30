package pl.paranav.phone;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.IntentFilter;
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
import android.view.GestureDetector;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.Toast;

import java.io.File;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

import pl.paranav.uploader.AirspaceUpdate;
import pl.paranav.uploader.PhoneLocal;

/**
 * ParaNav Phone: the ParaNav screens on the whole screen (landscape), the same program as on the
 * LilyGO. Touch: tap, swipe left / right = next / previous screen (in the menu: right = back, up /
 * down = pages), pinch = zoom of the maps and of a saved flight, drag = move a saved flight's map,
 * long press = menu. Phone buttons: one function each, learned in Menu > Phone > Phone buttons
 * (defaults: vol dn DALEJ, F1 WYBIERZ, vol up WSTECZ, F9 CEL).
 */
public class MainActivity extends Activity implements LocationListener {
    private ImageView view;
    private Bitmap bmp;
    private ByteBuffer buf;
    private final Handler h = new Handler(Looper.getMainLooper());
    private LocationManager lm;
    private GnssStatus.Callback gnss;
    private int sats = 0;
    private int W, H;
    private GestureDetector gestures;
    private ScaleGestureDetector pinch;
    private float pinchAcc = 1f;
    private boolean pinching = false;
    private OgnClient ogn;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        if (android.os.Build.VERSION.SDK_INT >= 28)  // use the whole screen, also next to a camera cut-out
            getWindow().getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;

        W = Core.width();
        H = Core.height();
        bmp = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
        buf = ByteBuffer.allocateDirect(W * H * 4).order(ByteOrder.nativeOrder());

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.WHITE);
        view = new ImageView(this);
        view.setScaleType(ImageView.ScaleType.FIT_CENTER);
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));
        setContentView(root);
        hideBars();
        setupTouch();

        h.post(poll);
        h.post(battery);
        startWhenFolderKnown();

        lm = (LocationManager) getSystemService(LOCATION_SERVICE);
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.ACCESS_FINE_LOCATION}, 1);
        else startGps();

    }

    // ---- data folder: "ParaNav" in the phone's storage (asked once: "all files access"), else the app's own
    private boolean coreStarted, folderAsking;

    private void startWhenFolderKnown() {
        if (coreStarted || folderAsking) return;
        android.content.SharedPreferences p = getSharedPreferences("folder", MODE_PRIVATE);
        if (DataFolder.canAsk() && !DataFolder.publicAllowed() && !p.getBoolean("asked", false)) {
            folderAsking = true;
            new AlertDialog.Builder(this)
                    .setTitle("Folder ParaNav")
                    .setMessage("ParaNav może trzymać swoje dane (strefy, punkty, trasy, mapy, loty IGC) w folderze "
                            + "„ParaNav” w pamięci telefonu – widocznym w menedżerze plików, tak jak karta SD w urządzeniu.\n\n"
                            + "Android wymaga do tego zgody „Dostęp do wszystkich plików”. Włącz ją na następnym ekranie "
                            + "i wróć do aplikacji.\n\nBez zgody dane zostają w folderze aplikacji (Android/data).")
                    .setCancelable(false)
                    .setPositiveButton("Włącz", (d, w) -> {
                        p.edit().putBoolean("asked", true).apply();
                        try {
                            startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                    android.net.Uri.parse("package:" + getPackageName())));
                        } catch (Exception e) {
                            startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                        }
                        folderAsking = false;  // onResume (back from the settings) starts the program
                    })
                    .setNegativeButton("Nie teraz", (d, w) -> {
                        p.edit().putBoolean("asked", true).apply();
                        folderAsking = false;
                        startWhenFolderKnown();
                    })
                    .show();
            return;
        }
        File dir = DataFolder.choose(this);
        coreStarted = true;
        Core.start(dir.getAbsolutePath());
        // the app's data screens (routes, airspace, profiles) write straight into the program
        PhoneLocal.setup(dir, true);
        ogn = new OgnClient();
        ogn.start();
        // new AIRAC cycle: current airspace from open flightmaps by itself (Menu > Data: download)
        h.postDelayed(() -> {
            if (AirspaceUpdate.due(this)) updateAirspace(false);
        }, 5000);
    }

    // status and navigation bars hidden right away; a swipe from the edge shows them over the picture for a moment
    private void hideBars() {
        android.view.Window w = getWindow();
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            android.view.WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(android.view.WindowInsets.Type.statusBars() | android.view.WindowInsets.Type.navigationBars());
                c.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean f) {
        super.onWindowFocusChanged(f);
        if (f) hideBars();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideBars();
        if (!coreStarted) {  // back from the "all files access" settings
            startWhenFolderKnown();
            return;
        }
        PhoneLocal.setup(new File(Core.dataDir()), Core.lang() == 0);  // language may have changed in the menu
        if (DataFolder.publicAllowed() && !Core.dataDir().equals(DataFolder.publicDir().getAbsolutePath()))
            toast(Core.lang() == 0 ? "Folder ParaNav będzie używany po ponownym uruchomieniu aplikacji"
                    : "The ParaNav folder will be used after the app is restarted");
    }

    // ---- picture and requests from the program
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
            int r = Core.takeRequest();  // Menu > Phone
            if (r != 0) openScreen(r);
            h.postDelayed(this, 100);
        }
    };

    private void openScreen(int r) {
        PhoneLocal.setup(new File(Core.dataDir()), Core.lang() == 0);
        if (r == 5) {
            updateAirspace(true);
            return;
        }
        Class<?> c = r == 1 ? KeysActivity.class
                : r == 2 ? pl.paranav.uploader.MainActivity.class
                : r == 3 ? pl.paranav.uploader.RoutesActivity.class
                : r == 4 ? pl.paranav.uploader.ProfilesActivity.class : null;
        if (c != null) startActivity(new Intent(this, c));
    }

    @SuppressWarnings("deprecation")
    private int rotation() {
        return getWindowManager().getDefaultDisplay().getRotation();
    }

    // ---- airspace from open flightmaps (manual: Menu > Phone; automatic: once per AIRAC cycle)
    private boolean airspaceBusy;

    private void updateAirspace(boolean manual) {
        if (airspaceBusy) return;
        airspaceBusy = true;
        boolean pl = Core.lang() == 0;
        if (manual) toast(pl ? "Pobieram strefy z open flightmaps…" : "Downloading airspace from open flightmaps…");
        AirspaceUpdate.run(this, true, null, (ok, msg) -> runOnUiThread(() -> {
            airspaceBusy = false;
            if (ok || manual) toast(ok ? msg : (pl ? "Nie pobrano stref: " : "Airspace not downloaded: ") + msg);
        }));
    }

    private void toast(String s) {
        Toast.makeText(this, s, Toast.LENGTH_LONG).show();
    }

    // ---- touch: tap, swipe, pinch, drag, long press
    private float scale() {
        return Math.min(view.getWidth() / (float) W, view.getHeight() / (float) H);
    }

    private int sx(float x) {
        float s = scale();
        return Math.round((x - (view.getWidth() - W * s) / 2) / s);
    }

    private int sy(float y) {
        float s = scale();
        return Math.round((y - (view.getHeight() - H * s) / 2) / s);
    }

    private void setupTouch() {
        gestures = new GestureDetector(this, new GestureDetector.SimpleOnGestureListener() {
            @Override
            public boolean onDown(MotionEvent e) {
                return true;
            }

            @Override
            public boolean onSingleTapUp(MotionEvent e) {
                int x = sx(e.getX()), y = sy(e.getY());
                if (x >= 0 && y >= 0 && x < W && y < H) Core.tap(x, y);
                return true;
            }

            @Override
            public void onLongPress(MotionEvent e) {
                if (!pinching) Core.key(Core.KEY_LONG);  // = WYBIERZ (menu)
            }

            @Override
            public boolean onScroll(MotionEvent e1, MotionEvent e2, float dX, float dY) {
                if (pinching || e1 == null) return true;
                float s = scale();
                Core.gesture(Core.PAN, sx(e1.getX()), sy(e1.getY()), Math.round(-dX / s), Math.round(-dY / s));
                return true;
            }

            @Override
            public boolean onFling(MotionEvent e1, MotionEvent e2, float vX, float vY) {
                if (pinching || e1 == null) return false;
                float dx = e2.getX() - e1.getX(), dy = e2.getY() - e1.getY();
                float min = view.getWidth() * 0.12f;
                if (Math.abs(dx) > Math.abs(dy) * 1.5f && Math.abs(dx) > min)
                    Core.gesture(Core.SWIPE, sx(e1.getX()), sy(e1.getY()), dx < 0 ? -1 : 1, 0);
                else if (Math.abs(dy) > Math.abs(dx) * 1.5f && Math.abs(dy) > min)
                    Core.gesture(Core.SWIPE, sx(e1.getX()), sy(e1.getY()), 0, dy < 0 ? -1 : 1);
                return true;
            }
        });
        gestures.setIsLongpressEnabled(true);
        pinch = new ScaleGestureDetector(this, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
            @Override
            public boolean onScaleBegin(ScaleGestureDetector d) {
                pinching = true;
                pinchAcc = 1f;
                return true;
            }

            @Override
            public boolean onScale(ScaleGestureDetector d) {
                pinchAcc *= d.getScaleFactor();
                int x = sx(d.getFocusX()), y = sy(d.getFocusY());
                // one zoom step per doubling / halving of the finger distance
                while (pinchAcc > 1.6f) {
                    Core.gesture(Core.ZOOM, x, y, 1, 0);
                    pinchAcc /= 1.6f;
                }
                while (pinchAcc < 1 / 1.6f) {
                    Core.gesture(Core.ZOOM, x, y, -1, 0);
                    pinchAcc *= 1.6f;
                }
                return true;
            }
        });
        view.setOnTouchListener((v, e) -> {
            pinch.onTouchEvent(e);
            if (e.getActionMasked() == MotionEvent.ACTION_DOWN) pinching = false;
            if (e.getPointerCount() > 1) pinching = true;
            gestures.onTouchEvent(e);
            return true;
        });
    }

    // ---- phone buttons: one function per press (DALEJ, WYBIERZ, WSTECZ, CEL)
    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        int f = Keys.functionAt(this, code, rotation());
        if (f == Keys.NONE) return super.onKeyDown(code, e);
        if (e.getRepeatCount() > 0) return true;  // held: no repeats
        switch (f) {
            case Keys.NEXT: Core.key(Core.KEY_SHORT); break;
            case Keys.SELECT: Core.key(Core.KEY_LONG); break;
            case Keys.BACK: Core.key(Core.BOOT_SHORT); break;
            case Keys.TARGET: Core.key(Core.BOOT_LONG); break;
            default: break;
        }
        return true;
    }

    @Override
    public boolean onKeyUp(int code, KeyEvent e) {
        return Keys.function(this, code) != Keys.NONE || super.onKeyUp(code, e);
    }

    @Override
    public void onBackPressed() {
        Core.key(Core.BOOT_SHORT);  // system "back" = WSTECZ (closes menus); the app keeps running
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
        } catch (SecurityException e) {
            // no permission: the program shows "no GPS"
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] p, int[] r) {
        if (r.length > 0 && r[0] == PackageManager.PERMISSION_GRANTED) startGps();
    }

    @Override
    public void onLocationChanged(Location l) {
        // altitude above sea level when Android gives it (Android 14), else the ellipsoid height
        double alt = l.hasAltitude() ? l.getAltitude() : 0;
        if (android.os.Build.VERSION.SDK_INT >= 34 && l.hasMslAltitude()) alt = l.getMslAltitudeMeters();
        boolean brg = l.hasBearing() && l.hasSpeed() && l.getSpeed() > 1.5f;
        Core.gps(l.getLatitude(), l.getLongitude(), alt, l.hasSpeed() ? l.getSpeed() : 0, l.getBearing(), brg,
                l.hasAccuracy() ? l.getAccuracy() : 50, sats, l.getTime());
        OgnClient.lat = l.getLatitude();
        OgnClient.lon = l.getLongitude();
    }

    @Override
    public void onProviderDisabled(String p) {}

    @Override
    public void onProviderEnabled(String p) {}

    @Override
    public void onStatusChanged(String p, int s, Bundle e) {}

    @Override
    protected void onDestroy() {
        h.removeCallbacks(poll);
        h.removeCallbacks(battery);
        if (ogn != null) ogn.shutdown();
        if (lm != null) {
            lm.removeUpdates(this);
            if (gnss != null) lm.unregisterGnssStatusCallback(gnss);
        }
        super.onDestroy();
        // the native program lives in this process: a new start must begin from setup() again
        if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid());
    }
}
