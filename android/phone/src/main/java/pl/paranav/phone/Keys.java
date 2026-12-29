package pl.paranav.phone;

import android.content.Context;
import android.content.SharedPreferences;
import android.view.KeyEvent;

/**
 * The four button functions of ParaNav Phone and which phone keys do them (learned in KeysActivity).
 * DALEJ / WSTECZ: short press and hold like the LilyGO's KEY / BOOT; WYBIERZ = KEY held,
 * CEL = BOOT held (go home, close views).
 */
final class Keys {
    private Keys() {}

    static final int NONE = 0, NEXT = 1, SELECT = 2, BACK = 3, TARGET = 4;
    static final String[] NAMES_PL = {"", "DALEJ", "WYBIERZ", "WSTECZ", "CEL"};
    static final String[] NAMES_EN = {"", "NEXT", "SELECT", "BACK", "TARGET"};
    static final String[] HELP_PL = {"", "następny ekran / pozycja, przytrzymaj = WYBIERZ", "otwórz menu, wybierz, zapisz",
            "poprzedni ekran / pozycja, przytrzymaj = CEL", "do startu (Go Home), wyjdź, zamknij"};
    static final String[] HELP_EN = {"", "next screen / item, hold = SELECT", "open the menu, select, save",
            "previous screen / item, hold = TARGET", "go home, exit, close"};

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("keys", Context.MODE_PRIVATE);
    }

    /** Function of a key code (defaults: volume up = DALEJ, volume down = WSTECZ). */
    static int function(Context c, int keyCode) {
        SharedPreferences p = prefs(c);
        if (p.getBoolean("learned", false)) return p.getInt("k" + keyCode, NONE);
        if (keyCode == KeyEvent.KEYCODE_VOLUME_UP) return NEXT;
        if (keyCode == KeyEvent.KEYCODE_VOLUME_DOWN) return BACK;
        return NONE;
    }

    /** Key code doing a function, -1 if none. */
    static int keyOf(Context c, int function) {
        SharedPreferences p = prefs(c);
        if (!p.getBoolean("learned", false)) {
            if (function == NEXT) return KeyEvent.KEYCODE_VOLUME_UP;
            if (function == BACK) return KeyEvent.KEYCODE_VOLUME_DOWN;
            return -1;
        }
        for (String k : p.getAll().keySet())
            if (k.startsWith("k") && p.getInt(k, NONE) == function) return Integer.parseInt(k.substring(1));
        return -1;
    }

    static void assign(Context c, int keyCode, int function) {
        SharedPreferences p = prefs(c);
        SharedPreferences.Editor e = p.edit();
        if (!p.getBoolean("learned", false)) {  // start from the defaults
            e.putInt("k" + KeyEvent.KEYCODE_VOLUME_UP, NEXT);
            e.putInt("k" + KeyEvent.KEYCODE_VOLUME_DOWN, BACK);
            e.putBoolean("learned", true);
        }
        for (String k : p.getAll().keySet())  // one key per function
            if (k.startsWith("k") && p.getInt(k, NONE) == function) e.remove(k);
        e.putInt("k" + keyCode, function);
        e.apply();
    }

    static void reset(Context c) {
        prefs(c).edit().clear().apply();
    }
}
