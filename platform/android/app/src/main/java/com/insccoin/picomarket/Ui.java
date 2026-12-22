package com.insccoin.picomarket;

import android.content.res.Resources;
import android.graphics.Color;

import org.json.JSONArray;

import java.util.Locale;
import java.util.function.Consumer;
import java.util.function.IntConsumer;

/** Colours from the game's theme, and the pieces every screen is made of. */
final class Ui {
    static int bg = 0xFF0A0E14, fg = 0xFFE6EAF0, dim = 0xFF8892A0, line = 0xFF2E3744, up = 0xFF34D399, dn = 0xFFF87171,
            upBg = 0xFF0F3B2C, dnBg = 0xFF47181C, hi = 0xFFFBBF24, cyan = 0xFF38BDF8, mag = 0xFFC084FC, warn = 0xFFFB923C, sel = 0xFF1E3A5F, panel = 0xFF131A24;
    static final float S = 13, B = 15, L = 18;             // small, body, large

    static String cur = "$";

    private Ui() {}

    static int dp(float d) { return Math.round(d * Resources.getSystem().getDisplayMetrics().density); }

    /** 1 when the colours changed: everything needs drawing again. */
    static boolean theme(JSONArray t) {
        if (t == null || t.length() < 16) return false;
        int[] c = new int[16];
        for (int i = 0; i < 16; i++) c[i] = Color.BLACK | t.optInt(i);
        boolean same = bg == c[0] && fg == c[1] && up == c[4] && hi == c[8] && panel == c[15];
        bg = c[0]; fg = c[1]; dim = c[2]; line = c[3]; up = c[4]; dn = c[5]; upBg = c[6]; dnBg = c[7]; hi = c[8];
        cyan = c[9]; mag = c[11]; warn = c[12]; sel = c[13]; panel = c[15];
        return !same;
    }
    static boolean light() { return Color.luminance(bg) > 0.5f; }
    static int on(int back) { return Color.luminance(back) > 0.36f ? 0xFF0A0E14 : 0xFFFFFFFF; }
    static int tone(double v) { return v > 0.00005 ? up : v < -0.00005 ? dn : dim; }
    static int kind(int k) { return k == 1 ? cyan : k == 3 ? mag : k == 2 ? warn : hi; }

    static String money(double v) { return cur + String.format(Locale.US, "%,.0f", v); }
    static String pct(double v) { if (Math.abs(v) < 0.00005) return "0.00%"; return String.format(Locale.US, Math.abs(v) >= 9.995 ? "%+.0f%%" : "%+.2f%%", v * 100); }
    static String rate(double v) { return String.format(Locale.US, "%.2f%%", v * 100); }
    static String signed(String amount, double v) { return (v > 0 ? "+" : v < 0 ? "\u2212" : "") + amount; }
    static String days(int d) { return d <= 0 ? "Today" : d == 1 ? "Tomorrow" : "In " + d + " days"; }
    static String ago(int d) { return d <= 0 ? "Today" : d == 1 ? "Yesterday" : d + " days ago"; }
    static String cap(String s) { return s.isEmpty() ? s : Character.toUpperCase(s.charAt(0)) + s.substring(1); }

    static N t(CharSequence s) { return N.text(s, B, fg); }
    static N small(CharSequence s) { return N.text(s, S, dim); }
    static N head(CharSequence s) { return N.text(s, L, fg).bold(); }
    static N card(N... k) { return N.col(k).bg(panel, 16).pad(16, 14).margin(12, 10, 12, 0); }
    static N section(String s) { return N.text(s, B, fg).bold().margin(20, 22, 20, 0); }
    static N rule() { return N.col().height(1).bg(line, 0).alpha(0.6f); }
    static N empty(String title, String body) {
        return N.col(N.text(title, L, fg).bold().center(), N.text(body, B, dim).center().top(8)).pad(36, 44);
    }

    static N button(String s, int back, Runnable r) {
        return N.text(s, 16, on(back)).bold().center().bg(back, 14).height(52).pad(14, 0).lines(1).on(r).says(s);
    }
    static N quiet(String s, Runnable r) {
        return N.text(s, B, fg).bold().center().bg(panel, 14).stroke(line).height(48).pad(14, 0).lines(1).on(r).says(s);
    }
    static N chip(String s, boolean on, Runnable r) {
        return N.text(s, 14, on ? on(hi) : fg).bold().center().bg(on ? hi : panel, 20).height(40).pad(16, 0).margin(0, 0, 8, 0).lines(1).on(r).says(s + (on ? ", selected" : ""));
    }
    static N chips(String[] names, int at, IntConsumer pick) {
        N[] k = new N[names.length];
        for (int i = 0; i < k.length; i++) { int x = i; k[i] = chip(names[i], i == at, () -> pick.accept(x)); }
        return N.hscroll(k).pad(12, 0);
    }
    /** Two to five choices side by side; the picked one is filled. */
    static N segments(String[] names, int at, IntConsumer pick) {
        N r = N.row().bg(panel, 14).pad(4, 4);
        for (int i = 0; i < names.length; i++) {
            int x = i;
            r.add(N.text(names[i], 14, i == at ? fg : dim).bold().center().bg(i == at ? sel : 0, 11).height(40).flex(1).lines(1)
                    .on(() -> pick.accept(x)).says(names[i] + (i == at ? ", selected" : "")));
        }
        return r;
    }
    static N icon(String name, int color, float size) {
        return N.view(Icon.class, Icon::new, v -> v.set(name, color)).width(size).height(size);
    }
    static N iconButton(String name, int color, String says, Runnable r) {
        return N.col(icon(name, color, 24)).center().width(48).height(48).bg(0, 24).on(r).says(says);
    }
    static N step(String name, String says, Runnable r) {
        return N.col(icon(name, fg, 20)).center().width(48).height(48).bg(sel, 14).on(r).hold().says(says);
    }
    static N slider(float v, int color, String says, Consumer<Float> change) {
        return N.view(Slider.class, Slider::new, s -> s.set(v, color, says, change)).height(48);
    }
    static N toggle(boolean on) {
        N knob = N.col().width(22).height(22).bg(on ? on(hi) : dim, 11);
        return N.row(on ? N.col().flex(1) : null, knob).width(50).height(30).pad(4, 0).bg(on ? hi : line, 15).left(12);
    }
    /** label ........ value */
    static N line(String label, CharSequence value, int color) {
        return N.row(N.text(label, B, dim).flex(1).lines(2), N.text(value, B, color).right().left(12)).minHeight(34);
    }
    /** [["P/E","12"],...] as a two-column table */
    static N facts(JSONArray a) {
        N c = N.col();
        for (int i = 0; a != null && i < a.length(); i += 2) {
            N r = N.row().top(i == 0 ? 0 : 14);
            for (int k = i; k < i + 2; k++) {
                JSONArray p = a.optJSONArray(k);
                r.add(p == null ? N.col().flex(1) : N.col(small(p.optString(0)).lines(1), N.text(p.optString(1), 16, fg).bold().lines(1).top(3)).flex(1));
            }
            c.add(r);
        }
        return c;
    }
    static N pill(String s, double v) {
        return N.text(s, 14, v > 0.00005 ? up : v < -0.00005 ? dn : dim).bold().center().bg(v > 0.00005 ? upBg : v < -0.00005 ? dnBg : panel, 9).pad(8, 5).lines(1);
    }
}
