package pl.paranav.phone;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.KeyEvent;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** "Teach the buttons": tap a function, then press the phone key that should do it. */
public class KeysActivity extends Activity {
    private int learning = Keys.NONE;
    private TextView prompt;
    private final TextView[] rows = new TextView[5];
    private boolean pl;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        pl = Core.lang() == 0;
        int pad = dp(16);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, pad, pad, pad);
        root.setBackgroundColor(Color.WHITE);
        TextView t = text(pl ? "Przyciski telefonu" : "Phone buttons", 24, true);
        root.addView(t);
        root.addView(text(pl ? "Dotknij funkcji, potem naciśnij przycisk telefonu, który ma ją wykonywać. Ekranem dotykowym i gestami obsłużysz wszystko także bez przycisków."
                : "Tap a function, then press the phone button that should do it. Touch and gestures work for everything without buttons too.", 15, false));
        for (int f = Keys.NEXT; f <= Keys.TARGET; f++) {
            final int fn = f;
            TextView r = text("", 20, true);
            r.setPadding(pad, pad, pad, pad);
            r.setBackgroundColor(Color.rgb(235, 235, 235));
            r.setOnClickListener(v -> startLearning(fn));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = dp(10);
            root.addView(r, lp);
            rows[f] = r;
        }
        prompt = text("", 18, true);
        prompt.setTextColor(Color.BLACK);
        root.addView(prompt);
        Button reset = new Button(this);
        reset.setAllCaps(false);
        reset.setText(pl ? "Przywróć domyślne (vol dn DALEJ, F1 WYBIERZ, vol up WSTECZ, F9 CEL)"
                : "Defaults (vol dn NEXT, F1 SELECT, vol up BACK, F9 TARGET)");
        reset.setOnClickListener(v -> {
            Keys.reset(this);
            learning = Keys.NONE;
            refresh();
        });
        root.addView(reset);
        Button swap = new Button(this);
        swap.setAllCaps(false);
        swap.setText(pl ? "Przyciski działają po złej stronie – zamień strony"
                : "Buttons act on the wrong side – swap the sides");
        swap.setOnClickListener(v -> {
            Keys.swapSides(this);
            refresh();
        });
        root.addView(swap);
        root.addView(text(pl ? "Funkcje idą za położeniem: po obróceniu telefonu o 180° prawy górny przycisk dalej robi DALEJ."
                : "Functions follow the position: with the phone turned by 180° the top right button still does NEXT.", 14, false));
        Button done = new Button(this);
        done.setAllCaps(false);
        done.setText(pl ? "Gotowe" : "Done");
        done.setOnClickListener(v -> finish());
        root.addView(done);
        ScrollView sv = new ScrollView(this);
        sv.addView(root);
        setContentView(sv);
        refresh();
    }

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private TextView text(String s, int sp, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(Color.BLACK);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, dp(6), 0, dp(6));
        return t;
    }

    private void startLearning(int f) {
        learning = f;
        refresh();
    }

    private void refresh() {
        for (int f = Keys.NEXT; f <= Keys.TARGET; f++) {
            int k = Keys.keyAt(this, f, rotation());
            String key = k < 0 ? (pl ? "– brak –" : "– none –") : KeyEvent.keyCodeToString(k).replace("KEYCODE_", "");
            String name = (pl ? Keys.NAMES_PL : Keys.NAMES_EN)[f];
            rows[f].setText(name + "   ·   " + key + "\n" + (pl ? Keys.HELP_PL : Keys.HELP_EN)[f]);
            rows[f].setBackgroundColor(f == learning ? Color.rgb(170, 170, 170) : Color.rgb(235, 235, 235));
        }
        prompt.setText(learning == Keys.NONE ? ""
                : (pl ? "Naciśnij teraz przycisk dla: " : "Press the button for: ") + (pl ? Keys.NAMES_PL : Keys.NAMES_EN)[learning]);
    }

    @SuppressWarnings("deprecation")
    private int rotation() {
        return getWindowManager().getDefaultDisplay().getRotation();
    }

    @Override
    public void onConfigurationChanged(android.content.res.Configuration c) {
        super.onConfigurationChanged(c);
        refresh();
    }

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        if (learning != Keys.NONE && code != KeyEvent.KEYCODE_BACK) {
            Keys.assignAt(this, code, learning, rotation());
            learning = Keys.NONE;
            refresh();
            return true;
        }
        return super.onKeyDown(code, e);
    }

    @Override
    public boolean onKeyUp(int code, KeyEvent e) {
        return code != KeyEvent.KEYCODE_BACK || super.onKeyUp(code, e);
    }
}
