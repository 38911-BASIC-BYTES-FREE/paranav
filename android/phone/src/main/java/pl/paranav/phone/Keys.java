package pl.paranav.phone;

import android.content.Context;
import android.content.SharedPreferences;
import android.view.KeyEvent;

/**
 * The four button functions of ParaNav Phone and which phone keys do them (learned in KeysActivity).
 * DALEJ = the LilyGO's KEY short, WYBIERZ = KEY held, WSTECZ = BOOT short, CEL = BOOT held
 * (go home, close views). Each key does one function on press - no holding needed.
 * Defaults (Bigme HiBreak Pro, landscape): right top vol down = DALEJ, right bottom F1 = WYBIERZ,
 * left top vol up = WSTECZ, left bottom F9 = CEL.
 */
final class Keys {
    private Keys() {}

    static final int NONE = 0, NEXT = 1, SELECT = 2, BACK = 3, TARGET = 4;
    static final String[] NAMES_PL = {"", "DALEJ", "WYBIERZ", "WSTECZ", "CEL"};
    static final String[] NAMES_EN = {"", "NEXT", "SELECT", "BACK", "TARGET"};
    static final String[] HELP_PL = {"", "następny ekran / pozycja", "otwórz menu, wybierz, zapisz",
            "poprzedni ekran / pozycja", "do startu (Go Home), wyjdź, zamknij"};
    static final String[] HELP_EN = {"", "next screen / item", "open the menu, select, save",
            "previous screen / item", "go home, exit, close"};

    private static int defaultFunction(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_VOLUME_DOWN: return NEXT;
            case KeyEvent.KEYCODE_F1: return SELECT;
            case KeyEvent.KEYCODE_VOLUME_UP: return BACK;
            case KeyEvent.KEYCODE_F9: return TARGET;
            default: return NONE;
        }
    }

    private static final int[] DEFAULT_KEYS = {KeyEvent.KEYCODE_VOLUME_DOWN, KeyEvent.KEYCODE_F1, KeyEvent.KEYCODE_VOLUME_UP,
            KeyEvent.KEYCODE_F9};

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("keys", Context.MODE_PRIVATE);
    }

    /** Function of a key code (learned, else the defaults). */
    static int function(Context c, int keyCode) {
        SharedPreferences p = prefs(c);
        if (p.getBoolean("learned", false)) return p.getInt("k" + keyCode, NONE);
        return defaultFunction(keyCode);
    }

    /** Key code doing a function, -1 if none. */
    static int keyOf(Context c, int function) {
        SharedPreferences p = prefs(c);
        if (!p.getBoolean("learned", false)) {
            for (int k : DEFAULT_KEYS)
                if (defaultFunction(k) == function) return k;
            return -1;
        }
        for (String k : p.getAll().keySet())
            if (k.startsWith("k") && p.getInt(k, NONE) == function) return Integer.parseInt(k.substring(1));
        return -1;
    }

    static void assign(Context c, int keyCode, int function) {
        SharedPreferences p = prefs(c);
        SharedPreferences.Editor e = p.edit();
        // start from the defaults (learned or not), one key per function
        java.util.Map<Integer, Integer> m = new java.util.HashMap<>();
        if (!p.getBoolean("learned", false))
            for (int k : DEFAULT_KEYS) m.put(k, defaultFunction(k));
        else
            for (String k : p.getAll().keySet())
                if (k.startsWith("k")) m.put(Integer.parseInt(k.substring(1)), p.getInt(k, NONE));
        m.values().removeIf(f -> f == function);
        m.put(keyCode, function);
        e.clear();
        e.putBoolean("learned", true);
        for (java.util.Map.Entry<Integer, Integer> x : m.entrySet()) e.putInt("k" + x.getKey(), x.getValue());
        e.putInt("k" + keyCode, function);
        e.apply();
    }

    static void reset(Context c) {
        prefs(c).edit().clear().apply();
        c.getSharedPreferences("keys_rot", Context.MODE_PRIVATE).edit().clear().apply();
    }

    // ---- by position: the phone turned by 180 degrees swaps the sides, so the functions follow the place
    // (DALEJ top right, WYBIERZ bottom right, WSTECZ top left, CEL bottom left): DALEJ <-> CEL, WYBIERZ <-> WSTECZ.
    static int flip(int function) {
        switch (function) {
            case NEXT: return TARGET;
            case TARGET: return NEXT;
            case SELECT: return BACK;
            case BACK: return SELECT;
            default: return NONE;
        }
    }

    /** Screen rotation the assignment is made for (Surface.ROTATION_90 unless swapped). */
    static int baseRotation(Context c) {
        return c.getSharedPreferences("keys_rot", Context.MODE_PRIVATE).getInt("base", android.view.Surface.ROTATION_90);
    }

    static void swapSides(Context c) {
        int b = baseRotation(c);
        int other = b == android.view.Surface.ROTATION_90 ? android.view.Surface.ROTATION_270
                : b == android.view.Surface.ROTATION_270 ? android.view.Surface.ROTATION_90 : (b + 2) % 4;
        c.getSharedPreferences("keys_rot", Context.MODE_PRIVATE).edit().putInt("base", other).apply();
    }

    /** The phone is turned by 180 degrees against the orientation of the assignment. */
    static boolean flipped(Context c, int rotation) {
        return (rotation - baseRotation(c) + 4) % 4 == 2;
    }

    /** Function of a key in the current screen rotation. */
    static int functionAt(Context c, int keyCode, int rotation) {
        int f = function(c, keyCode);
        return flipped(c, rotation) ? flip(f) : f;
    }

    /** Key doing a function in the current screen rotation, -1 if none. */
    static int keyAt(Context c, int function, int rotation) {
        return keyOf(c, flipped(c, rotation) ? flip(function) : function);
    }

    /** Learn: this key does this function in the current rotation. */
    static void assignAt(Context c, int keyCode, int function, int rotation) {
        assign(c, keyCode, flipped(c, rotation) ? flip(function) : function);
    }
}
