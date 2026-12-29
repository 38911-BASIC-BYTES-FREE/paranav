package pl.paranav.uploader;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Typeface;
import android.os.Bundle;
import android.text.InputType;
import android.view.View;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * "Gear profiles": wing + take-off mass + engine. Kept on the phone (profiles.ini, the device's
 * format) and sent to ParaNav as /profiles.ini; the device learns fuel use and trim speeds per profile.
 */
public class ProfilesActivity extends Activity {
    private LinearLayout list;
    private List<Profiles.Profile> profiles = new ArrayList<>();

    private File file() {
        return new File(getFilesDir(), "profiles.ini");
    }

    private void load() {
        profiles = new ArrayList<>();
        File f = file();
        if (!f.exists()) return;
        try {
            profiles = Profiles.parse(Store.decode(Store.read(f)));
        } catch (IOException e) {
            toast(Tr.t("Nie mogę odczytać profili: ", "Cannot read the profiles: ") + e.getMessage());
        }
    }

    private void save() {
        try {
            Store.write(file(), Profiles.write(profiles).getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            toast(Tr.t("Nie mogę zapisać profili: ", "Cannot save the profiles: ") + e.getMessage());
        }
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        int pad = dp(16);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, pad, pad, pad);
        TextView t = new TextView(this);
        t.setText(Tr.t("Profile sprzętu", "Gear profiles"));
        t.setTextSize(22);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        root.addView(t);
        TextView info = new TextView(this);
        info.setText(Tr.t("Profil to zestaw: skrzydło, masa startowa i napęd. Aktywny profil wybierasz przy wysyłaniu "
                        + "albo w urządzeniu (Menu > Paliwo > Profil sprzętu). ParaNav uczy się zużycia paliwa i prędkości "
                        + "trymerów osobno dla każdego profilu.",
                "A profile is a set: wing, take-off mass and engine. Choose the active profile when sending, or on the "
                        + "device (Menu > Fuel > Gear profile). ParaNav learns the fuel use and trimmer speeds separately "
                        + "for every profile."));
        info.setTextSize(13);
        root.addView(info);
        LinearLayout bar = new LinearLayout(this);
        Button nw = new Button(this);
        nw.setAllCaps(false);
        nw.setText(Tr.t("Nowy profil", "New profile"));
        nw.setOnClickListener(v -> edit(-1));
        Button send = new Button(this);
        send.setAllCaps(false);
        send.setText(Tr.t("Wyślij do ParaNav", "Send to ParaNav"));
        send.setOnClickListener(v -> sendDialog());
        bar.addView(nw, new LinearLayout.LayoutParams(0, -2, 1));
        bar.addView(send, new LinearLayout.LayoutParams(0, -2, 1));
        root.addView(bar);
        ScrollView sv = new ScrollView(this);
        list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        sv.addView(list);
        root.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1));
        setContentView(root);
        load();
        refresh();
    }

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private void toast(String s) {
        Toast.makeText(this, s, Toast.LENGTH_LONG).show();
    }

    private void refresh() {
        list.removeAllViews();
        if (profiles.isEmpty()) {
            TextView e = new TextView(this);
            e.setText(Tr.t("Brak profili. Dodaj pierwszy: „Nowy profil”.", "No profiles yet. Add one: \"New profile\"."));
            e.setPadding(0, dp(16), 0, 0);
            list.addView(e);
            return;
        }
        for (int i = 0; i < profiles.size(); i++) {
            final int idx = i;
            Profiles.Profile p = profiles.get(i);
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.VERTICAL);
            row.setPadding(0, dp(12), 0, dp(12));
            TextView n = new TextView(this);
            n.setText(p.name);
            n.setTextSize(18);
            n.setTypeface(Typeface.DEFAULT_BOLD);
            TextView s = new TextView(this);
            s.setText(p.summary());
            s.setTextSize(13);
            row.addView(n);
            row.addView(s);
            String extra = (p.engine.isEmpty() ? "" : p.engine) + (p.prop.isEmpty() ? "" : (p.engine.isEmpty() ? "" : " · ") + p.prop);
            if (!extra.isEmpty()) {
                TextView x = new TextView(this);
                x.setText(extra);
                x.setTextSize(13);
                row.addView(x);
            }
            row.setOnClickListener(v -> edit(idx));
            row.setOnLongClickListener(v -> {
                new AlertDialog.Builder(this)
                        .setTitle(p.name)
                        .setItems(new String[] {Tr.t("Edytuj", "Edit"), Tr.t("Duplikuj", "Duplicate"), Tr.t("Usuń", "Delete")}, (d, w) -> {
                            if (w == 0) edit(idx);
                            if (w == 1) {
                                Profiles.Profile c = p.copy();
                                c.name = p.name + Tr.t(" (kopia)", " (copy)");
                                profiles.add(idx + 1, c);
                                save();
                                refresh();
                            }
                            if (w == 2) confirmDelete(idx);
                        })
                        .show();
                return true;
            });
            list.addView(row);
            View sep = new View(this);
            sep.setBackgroundColor(0x22000000);
            list.addView(sep, new LinearLayout.LayoutParams(-1, dp(1)));
        }
    }

    private void confirmDelete(int idx) {
        new AlertDialog.Builder(this)
                .setMessage(Tr.t("Usunąć profil „", "Delete the profile \"") + profiles.get(idx).name
                        + Tr.t("”? Zapisane w ParaNav pomiary zostają (logs/flights.csv).", "\"? The records kept on ParaNav stay (logs/flights.csv)."))
                .setPositiveButton(Tr.t("Usuń", "Delete"), (d, w) -> {
                    profiles.remove(idx);
                    save();
                    refresh();
                })
                .setNegativeButton(Tr.t("Anuluj", "Cancel"), null)
                .show();
    }

    // ---- editor
    private EditText field(LinearLayout l, String label, String value, boolean number) {
        TextView t = new TextView(this);
        t.setText(label);
        t.setTextSize(13);
        t.setPadding(0, dp(8), 0, 0);
        l.addView(t);
        EditText e = new EditText(this);
        e.setText(value);
        e.setSingleLine(true);
        e.setInputType(number ? InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL : InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        l.addView(e);
        return e;
    }

    private static String nv(float v) {
        return v > 0 ? Profiles.fmt(v) : "";
    }

    private static float pf(EditText e) {
        try {
            String s = e.getText().toString().trim().replace(',', '.');
            return s.isEmpty() ? 0 : Float.parseFloat(s);
        } catch (NumberFormatException x) {
            return 0;
        }
    }

    private void head(LinearLayout l, String s) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(16);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, dp(16), 0, 0);
        l.addView(t);
    }

    private void edit(int idx) {
        final Profiles.Profile p = idx >= 0 ? profiles.get(idx).copy() : new Profiles.Profile();
        int pad = dp(16);
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setPadding(pad, 0, pad, pad);
        EditText name = field(l, Tr.t("Nazwa profilu (np. Hadron 3 XX, lato)", "Profile name (e.g. Hadron 3 XX, summer)"), p.name, false);
        head(l, Tr.t("Skrzydło", "Wing"));
        EditText maker = field(l, Tr.t("Producent", "Manufacturer"), p.wingMaker, false);
        EditText model = field(l, Tr.t("Model i rozmiar", "Model and size"), p.wingModel, false);
        RadioGroup type = new RadioGroup(this);
        type.setOrientation(RadioGroup.HORIZONTAL);
        RadioButton reflex = new RadioButton(this);
        reflex.setText("reflex");
        reflex.setId(View.generateViewId());
        RadioButton classic = new RadioButton(this);
        classic.setText(Tr.t("klasyczne", "classic"));
        classic.setId(View.generateViewId());
        type.addView(reflex);
        type.addView(classic);
        type.check("classic".equals(p.wingType) ? classic.getId() : reflex.getId());
        l.addView(type);
        EditText m2 = field(l, Tr.t("Powierzchnia płaska [m²]", "Flat area [m²]"), nv(p.wingM2), true);
        EditText wmin = field(l, Tr.t("Masa startowa skrzydła: min [kg]", "Wing take-off weight: min [kg]"), nv(p.weightMinKg), true);
        EditText wmax = field(l, Tr.t("Masa startowa skrzydła: maks [kg]", "Wing take-off weight: max [kg]"), nv(p.weightMaxKg), true);
        head(l, Tr.t("Prędkości (dane producenta)", "Speeds (manufacturer)"));
        EditText trim = field(l, Tr.t("Trymery zamknięte [km/h]", "Trimmers closed [km/h]"), nv(p.trimKmh), true);
        EditText trimMax = field(l, Tr.t("Trymery otwarte [km/h]", "Trimmers open [km/h]"), nv(p.trimMaxKmh), true);
        EditText bar = field(l, Tr.t("Z belką [km/h]", "With speed bar [km/h]"), nv(p.barMaxKmh), true);
        EditText glide = field(l, Tr.t("Doskonałość (silnik wyłączony)", "Glide ratio (engine off)"), nv(p.glideRatio), true);
        EditText glideKmh = field(l, Tr.t("Prędkość najlepszego szybowania [km/h]", "Best glide speed [km/h]"), nv(p.glideKmh), true);
        EditText sink = field(l, Tr.t("Opadanie minimalne [m/s]", "Minimum sink [m/s]"), nv(p.minSinkMs), true);
        head(l, Tr.t("Zestaw", "Set"));
        EditText kg = field(l, Tr.t("Masa startowa: pilot + sprzęt + paliwo [kg]", "Take-off mass: pilot + gear + fuel [kg]"), nv(p.takeoffKg), true);
        EditText engine = field(l, Tr.t("Napęd (np. Polini Thor 190)", "Engine (e.g. Polini Thor 190)"), p.engine, false);
        EditText prop = field(l, Tr.t("Śmigło", "Propeller"), p.prop, false);
        EditText tank = field(l, Tr.t("Pojemność baku [l]", "Tank capacity [l]"), nv(p.tankL), true);
        EditText lph = field(l, Tr.t("Zużycie na start [l/h] – potem ParaNav uczy się sam", "Starting fuel flow [l/h] – then ParaNav learns it"),
                nv(p.fuelLph), true);
        ScrollView sv = new ScrollView(this);
        sv.addView(l);
        AlertDialog dlg = new AlertDialog.Builder(this)
                .setTitle(idx >= 0 ? Tr.t("Edytuj profil", "Edit profile") : Tr.t("Nowy profil", "New profile"))
                .setView(sv)
                .setPositiveButton(Tr.t("Zapisz", "Save"), null)
                .setNegativeButton(Tr.t("Anuluj", "Cancel"), null)
                .create();
        dlg.setOnShowListener(d -> dlg.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            p.name = name.getText().toString().trim();
            p.wingMaker = maker.getText().toString().trim();
            p.wingModel = model.getText().toString().trim();
            p.wingType = type.getCheckedRadioButtonId() == classic.getId() ? "classic" : "reflex";
            p.wingM2 = pf(m2);
            p.weightMinKg = pf(wmin);
            p.weightMaxKg = pf(wmax);
            p.trimKmh = pf(trim);
            p.trimMaxKmh = pf(trimMax);
            p.barMaxKmh = pf(bar);
            p.glideRatio = pf(glide);
            p.glideKmh = pf(glideKmh);
            p.minSinkMs = pf(sink);
            p.takeoffKg = pf(kg);
            p.engine = engine.getText().toString().trim();
            p.prop = prop.getText().toString().trim();
            p.tankL = pf(tank);
            p.fuelLph = pf(lph);
            String err = p.check();
            int other = Profiles.find(profiles, p.name);
            if (err.isEmpty() && other >= 0 && other != idx) err = Tr.t("Profil o tej nazwie już jest.", "A profile with this name already exists.");
            if (!err.isEmpty()) {
                toast(err);
                return;
            }
            if (idx >= 0) profiles.set(idx, p);
            else profiles.add(p);
            save();
            refresh();
            String warn = p.weightWarning();
            if (!warn.isEmpty()) toast(warn);
            dlg.dismiss();
        }));
        dlg.show();
    }

    // ---- send
    private void sendDialog() {
        if (profiles.isEmpty()) {
            toast(Tr.t("Najpierw dodaj profil.", "Add a profile first."));
            return;
        }
        if (!Conn.connected()) {
            new AlertDialog.Builder(this)
                    .setMessage(Tr.t("Nie połączono z ParaNav. Wróć do ekranu głównego i naciśnij „Połącz z ParaNav”.",
                            "Not connected to ParaNav. Go back to the main screen and press \"Connect to ParaNav\"."))
                    .setPositiveButton("OK", null).show();
            return;
        }
        String[] names = new String[profiles.size()];
        for (int i = 0; i < names.length; i++) names[i] = profiles.get(i).name;
        final int[] sel = {0};
        new AlertDialog.Builder(this)
                .setTitle(Tr.t("Który profil ustawić jako aktywny?", "Which profile should be active?"))
                .setSingleChoiceItems(names, 0, (d, w) -> sel[0] = w)
                .setPositiveButton(Tr.t("Wyślij", "Send"), (d, w) -> doSend(names[sel[0]]))
                .setNegativeButton(Tr.t("Anuluj", "Cancel"), null)
                .show();
    }

    private void doSend(String active) {
        byte[] data = Profiles.write(profiles).getBytes(StandardCharsets.UTF_8);
        ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        int pad = dp(16);
        bar.setPadding(pad, pad, pad, pad);
        AlertDialog dlg = new AlertDialog.Builder(this).setTitle(Tr.t("Wysyłam…", "Sending…")).setView(bar).setCancelable(false).show();
        Conn.worker.execute(() -> {
            String msg;
            try {
                Conn.uploader.upload(Proto.KIND_PROFILES, active, data, Uploader.FLAG_ACTIVATE,
                        (done, total) -> runOnUiThread(() -> bar.setProgress(total > 0 ? (int) (done * 1000 / total) : 0)));
                msg = Tr.t("Profile wysłane. Aktywny: ", "Profiles sent. Active: ") + active;
            } catch (Exception e) {
                String m = e.getMessage() == null ? "" : e.getMessage();
                msg = m.contains("KIND") ? Tr.t("Firmware ParaNav jest za stary na profile – zaktualizuj firmware.",
                        "ParaNav firmware is too old for profiles – update the firmware.")
                        : Tr.t("Błąd: ", "Error: ") + m;
            }
            String m = msg;
            runOnUiThread(() -> {
                dlg.dismiss();
                new AlertDialog.Builder(this).setMessage(m).setPositiveButton("OK", null).show();
            });
        });
    }
}
