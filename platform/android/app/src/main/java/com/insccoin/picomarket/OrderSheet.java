package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Buying and selling: everything by slider, steps and taps. */
final class OrderSheet extends Sheets.Base {
    private static final String[] SIDES = { "Buy", "Sell", "Short", "Cover" };
    private final int id, side;
    private int type, slices = 7;
    private double q = -1, price, trail = 0.08, sl, tp;       // sl, tp: shares away from the price, 0 = off
    private boolean gtc = true, more, sending;
    private long amend;

    OrderSheet(MainActivity a, int id, int side) { super(a); this.id = id; this.side = side; }
    /** Changing an order that is still waiting: a row from "orders". */
    OrderSheet(MainActivity a, JSONArray o) {
        this(a, o.optInt(7), o.optInt(8));
        amend = o.optLong(0); type = o.optInt(9); q = o.optDouble(10); price = o.optDouble(11); gtc = o.optInt(12) == 1;
    }

    private boolean up() { return side == 0 || side == 3; }
    private int color() { return up() ? Ui.up : Ui.dn; }
    @Override String[] asks() { return new String[] { String.format(Locale.US, "est %d %d %d %.8g %.8g %d", id, side, type, Math.max(q, 0), price, slices), "asset " + id }; }

    private double max() { return d("est").optDouble("max"); }
    private boolean whole() { return d("est").optInt("lot") == 1; }
    private void amount(double v) {
        double m = max();
        v = Math.max(0, Math.min(m, v));
        if (whole() && v < m) v = Math.floor(v + 1e-6);
        q = v;
        refresh(); redraw();
    }
    /** One tap on + or -: about a fiftieth of the most you can trade, in round numbers. */
    private double unit() {
        double u = max() / 50;
        if (u <= 0) return whole() ? 1 : 0.001;
        double e = Math.pow(10, Math.floor(Math.log10(u))), k = u / e;
        u = (k < 1.5 ? 1 : k < 3.5 ? 2 : k < 7.5 ? 5 : 10) * e;
        return whole() ? Math.max(1, Math.round(u)) : u;
    }

    @Override N draw() {
        if (!has("est") || !has("asset")) return N.col().height(420);
        JSONObject e = d("est"), x = d("asset");
        double p = e.optDouble("p"), m = max();
        if (q < 0) {                         // to start: a tenth of the most, or all of what you hold
            q = side == 1 || side == 3 ? m : Math.max(whole() ? 1 : m / 10, whole() ? Math.floor(m / 10) : m / 10);
            if (q > m) q = m;
            a.later(this);               // the estimate was for nothing: ask again
        }
        if (type == 1 || type == 2) if (price <= 0) { price = p * (type == 1 ? (up() ? 0.99 : 1.01) : (up() ? 1.05 : 0.95)); a.later(this); }
        N c = N.col(N.row(N.col(N.text(amend > 0 ? "Change order" : SIDES[side] + " " + x.optString("tk"), 22, Ui.fg).bold(), Ui.small(x.optString("name") + "  " + e.optString("ps")).lines(1).top(4)).flex(1), Ui.pill(Ui.pct(e.optDouble("dc")), e.optDouble("dc"))).margin(20, 0, 20, 14));

        /* how much */
        c.add(N.row(Ui.step("minus", "Less", () -> amount(Math.ceil(q / unit() - 1.0001) * unit())),
                N.col(N.text(e.optString("qs"), 32, Ui.fg).bold().center().lines(1), N.text((side == 0 || side == 2 ? "for " : "brings ") + e.optString("val"), Ui.B, Ui.dim).center().lines(1).top(4)).flex(1),
                Ui.step("plus", "More", () -> amount(Math.floor(q / unit() + 1.0001) * unit()))).margin(16, 0, 16, 2));
        c.add(Ui.slider(m > 0 ? (float) (q / m) : 0, color(), "Amount", f -> amount(f > 0.995 ? m : m * f)).margin(14, 0, 14, 0));
        N presets = N.row().margin(12, 0, 12, 0);
        double[] share = { 0.1, 0.25, 0.5, 1 }; String[] said = { "10%", "25%", "50%", "Max" };
        for (int i = 0; i < 4; i++) { double s = share[i]; presets.add(N.text(i == 3 && side % 2 == 1 ? "All" : said[i], 14, Ui.fg).bold().center().bg(Ui.panel, 12).height(42).flex(1).margin(4, 0, 4, 0).on(() -> amount(m * s))); }
        c.add(presets, N.text("Up to " + e.optString("maxs") + (side == 0 ? " with your free cash" : ""), Ui.S, Ui.dim).center().top(8));

        /* what kind */
        List<String> names = new ArrayList<>(List.of("Now", "Limit"));
        if (a.allows("adv")) names.addAll(List.of("Stop", "Trailing", "Split"));
        c.add(Ui.segments(names.toArray(new String[0]), type, i -> { type = i; price = 0; refresh(); }).margin(16, 16, 16, 0));
        String[] what = { "Trades right away at the best prices in the book.", up() ? "Waits until the price falls to your limit." : "Waits until the price rises to your limit.",
                up() ? "Buys once the price climbs to your trigger." : "Sells once the price drops to your trigger.", up() ? "Follows the price down, and buys when it turns up by this much." : "Follows the price up, and sells when it drops back by this much.", "Splits the order over several hours, to move the price less." };
        c.add(Ui.small(what[type]).margin(20, 8, 20, 0));
        if (type == 1 || type == 2) {
            double off = price / p - 1;
            c.add(N.row(Ui.step("minus", "Lower price", () -> { price *= 0.9975; refresh(); }), N.col(N.text(e.optDouble("px") > 0 ? e.optString("pxs") : "\u2026", 24, Ui.fg).bold().center(), N.text(Ui.pct(off) + " from now", Ui.S, Ui.dim).center().top(3)).flex(1), Ui.step("plus", "Higher price", () -> { price *= 1.0025; refresh(); })).margin(16, 10, 16, 0));
            c.add(Ui.slider((float) ((off + 0.3) / 0.6), Ui.hi, "Price", f -> { price = p * (0.7 + 0.6 * f); refresh(); }).margin(14, 0, 14, 0));
            if (type == 1) c.add(toggle("Keep until cancelled", gtc ? "Stays until it fills or you cancel it" : "Ends at today's close", gtc, () -> { gtc = !gtc; redraw(); }));
        }
        if (type == 3) c.add(N.text(String.format(Locale.US, "%.1f%%", trail * 100), 24, Ui.fg).bold().center().top(12), Ui.slider((float) ((trail - 0.005) / 0.295), Ui.hi, "Trail distance", f -> { trail = Math.round((0.005 + 0.295 * f) * 200) / 200.0; redraw(); }).margin(14, 0, 14, 0));
        if (type == 4) c.add(N.text("Over " + slices + " hours", 24, Ui.fg).bold().center().top(12), Ui.slider((slices - 2) / 33f, Ui.hi, "Hours", f -> { slices = 2 + Math.round(33 * f); refresh(); redraw(); }).margin(14, 0, 14, 0));

        /* protection */
        if ((side == 0 || side == 2) && a.allows("adv") && amend == 0) {
            c.add(N.row(Ui.t("Protect this trade").bold().flex(1), Ui.small(sl > 0 || tp > 0 ? "On" : "Off"), Ui.icon("down", Ui.dim, 18).left(6)).height(48).margin(20, 6, 20, 0).bg(0, 8).on(() -> { more = !more; redraw(); }));
            if (more) {
                c.add(guard("Stop-loss", "Sells if it goes wrong", sl, p, side == 0 ? -1 : 1, Ui.dn, v -> { sl = v; redraw(); }));
                c.add(guard("Take-profit", "Sells once it has gone well", tp, p, side == 0 ? 1 : -1, Ui.up, v -> { tp = v; redraw(); }));
            }
        }

        N sum = Ui.card(Ui.line(type == 0 ? "Average price" : "Price", e.optString("avg"), Ui.fg), Ui.line("Fee", e.optString("fee"), Ui.fg));
        if (e.has("pnl")) sum.add(Ui.line("Profit on this", Ui.signed(e.optString("pnl"), e.optDouble("pnlv")), Ui.tone(e.optDouble("pnlv"))));
        sum.add(Ui.line("Free cash after", e.optString("after"), e.optInt("bad") == 1 ? Ui.dn : Ui.fg));
        if (e.optDouble("slip") > 0.003) sum.add(Ui.line("Your order moves the price", Ui.rate(e.optDouble("slip")), Ui.warn));
        if (e.optInt("thin") == 1) sum.add(N.text("Only about " + e.optString("fills") + " can trade right now. A limit or a split order fits better.", Ui.S, Ui.warn).top(6));
        return c.add(sum);
    }
    private static N toggle(String name, String says, boolean on, Runnable r) {
        return N.row(N.col(Ui.t(name), Ui.small(says).top(3)).flex(1), Ui.toggle(on)).minHeight(56).margin(20, 4, 20, 0).bg(0, 8).on(r).says(name + (on ? ", on" : ", off"));
    }
    private N guard(String name, String says, double v, double p, int dir, int col, java.util.function.DoubleConsumer set) {
        N c = N.col(toggle(name, v > 0 ? String.format(Locale.US, "At %.6g, %.0f%% away", p * (1 + dir * v), v * 100) : says, v > 0, () -> set.accept(v > 0 ? 0 : name.startsWith("S") ? 0.05 : 0.1)));
        if (v > 0) c.add(Ui.slider((float) ((v - 0.01) / 0.49), col, name, f -> set.accept(Math.round((0.01 + 0.49 * f) * 100) / 100.0)).margin(14, 0, 14, 0));
        return c;
    }

    @Override N foot() {
        JSONObject e = d("est");
        if (!has("est")) return null;
        String no = e.optString("no");
        if (no.isEmpty() && max() <= 0) no = side == 0 ? "Not enough free cash" : side == 2 ? "Not enough to back a short" : "You hold none of this";
        boolean ok = no.isEmpty() && q > 0 && !sending;
        String s = !no.isEmpty() ? no : amend > 0 ? "Save changes" : type == 0 ? SIDES[side] + " " + e.optString("qs") + " " + d("asset").optString("tk") : "Place " + SIDES[side].toLowerCase(Locale.ROOT) + " order";
        return N.col(Ui.rule(), N.col(Ui.button(s, color(), this::send).off(!ok)).pad(16, 12));
    }
    private void send() {
        sending = true; redraw();
        double p = type == 1 ? price : d("est").optDouble("p"); int dir = side == 0 ? 1 : -1;
        a.act(String.format(Locale.US, "order %d %d %d %.10g %.8g %.5f %d %d %.8g %.8g %d", id, side, type, q, price, trail, slices, gtc ? 1 : 0, sl > 0 ? p * (1 - dir * sl) : 0, tp > 0 ? p * (1 + dir * tp) : 0, amend), ok -> {
            sending = false;
            if (ok) a.closeSheet(); else redraw();
        });
    }
}
