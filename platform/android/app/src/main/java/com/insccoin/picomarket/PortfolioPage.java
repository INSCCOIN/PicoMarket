package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

/** What you own, what is waiting, what happened, and how you are doing. */
final class PortfolioPage extends Page {
    private int view, range = 1;
    private static final int[] DAYS = { 21, 63, 252, 399 };
    PortfolioPage(MainActivity a) { super(a); }

    @Override String[] asks() { return new String[] { view == 0 ? "port " + DAYS[range] : view == 1 ? "orders" : view == 2 ? "log" : "stats" }; }
    @Override N head() { return N.col(Ui.segments(new String[] { "Holdings", "Orders", "Activity", "Insight" }, view, i -> { view = i; refresh(); }).margin(12, 2, 12, 8)); }
    @Override N draw() { return view == 0 ? holdings() : view == 1 ? orders() : view == 2 ? log() : stats(); }

    private N holdings() {
        JSONObject p = d("port");
        if (!has("port")) return N.col();
        double t = p.optDouble("tplv"), dv = p.optDouble("dplv");
        N c = N.col(N.row(N.col(Ui.small("Since you started"), N.text(Ui.signed(p.optString("tpl"), t), 20, Ui.tone(t)).bold().lines(1).top(4), N.text(Ui.pct(p.optDouble("ret")), Ui.B, Ui.tone(t)).bold().top(3)).flex(1),
                N.col(Ui.small("Today"), N.text(Ui.signed(p.optString("dpl"), dv), 20, Ui.tone(dv)).bold().lines(1).top(4), N.text(Ui.pct(p.optDouble("dp")), Ui.B, Ui.tone(dv)).bold().top(3)).flex(1)).margin(20, 4, 20, 10),
                N.view(Charts.Line.class, Charts.Line::new, v -> { JSONArray h = p.optJSONArray("h"); v.set("", true, new int[] { h != null && h.length() > 1 && h.optDouble(h.length() - 1) >= h.optDouble(0) ? Ui.up : Ui.dn }, h == null ? new JSONArray() : h); }).height(150));
        N r = N.row().pad(12, 8); String[] n = { "1M", "3M", "1Y", "All" };
        for (int i = 0; i < 4; i++) { int k = i; r.add(N.text(n[i], 14, i == range ? Ui.fg : Ui.dim).bold().center().bg(i == range ? Ui.sel : 0, 12).height(40).flex(1).on(() -> { range = k; refresh(); })); }
        c.add(r);
        double bank = p.optDouble("bankv");
        c.add(Ui.card(N.view(Charts.Shares.class, Charts.Shares::new, v -> v.set(new double[] { Math.max(0, p.optDouble("cashv")), p.optDouble("longv"), p.optDouble("shortv"), Math.max(0, bank) }, new int[] { Ui.cyan, Ui.up, Ui.dn, Ui.mag })).height(10),
                N.row(key(Ui.cyan, "Cash", p.optString("cash")), key(Ui.up, "Invested", p.optString("long"))).top(14), N.row(key(Ui.dn, "Sold short", p.optString("short")), key(Ui.mag, bank < 0 ? "Bank debt" : "In the bank", p.optString("bank"))).top(12)));
        JSONArray a1 = p.optJSONArray("pos"), o = p.optJSONArray("opts"), d = p.optJSONArray("drv");
        int k = len(a1) + len(o) + len(d);
        if (k == 0) return c.add(Ui.empty("You own nothing right now", "Find something in the Market and tap Buy. A market fund like MKT is a calm first step."), N.col(Ui.button("Go to the market", Ui.hi, () -> a.go(0))).pad(20, 0));
        if (len(a1) > 0) {
            c.add(Ui.section("Holdings"));
            N l = N.col().bg(Ui.panel, 16).margin(12, 10, 12, 0);
            for (int i = 0; i < a1.length(); i++) {
                JSONArray x = a1.optJSONArray(i); double pnl = x.optDouble(8); int id = x.optInt(0);
                if (i > 0) l.add(Ui.rule());
                l.add(N.row(N.col().width(3).height(34).bg(Ui.kind(x.optInt(3)), 2), N.col(N.text(x.optString(1), 16, Ui.fg).bold(), Ui.small((x.optInt(5) < 0 ? "Short " : "") + x.optString(4) + (x.optInt(3) == 1 ? " coins" : " shares")).lines(1).top(4)).flex(1).left(12),
                        N.col(N.text(x.optString(6), 16, Ui.fg).bold().right().lines(1), N.text(Ui.signed(x.optString(7), pnl) + "  " + Ui.pct(x.optDouble(9)), 14, Ui.tone(pnl)).bold().right().lines(1).top(4)).width(-2).left(10)).pad(16, 0).height(68).bg(0, 16).on(() -> a.asset(id)));
            }
            c.add(l);
        }
        if (len(o) > 0) {
            c.add(Ui.section("Options"));
            for (int i = 0; i < o.length(); i++) {
                JSONArray x = o.optJSONArray(i); double pnl = x.optDouble(9);
                c.add(Ui.card(N.row(Ui.head(x.optString(1) + " " + x.optString(3) + (x.optInt(2) == 1 ? " call" : " put")).lines(1).flex(1), N.text(Ui.signed(x.optString(8), pnl), 16, Ui.tone(pnl)).bold()),
                        Ui.small(x.optInt(5) + (x.optInt(5) == 1 ? " contract" : " contracts") + ", worth " + x.optString(10) + ". Expires " + Ui.days(x.optInt(4)).toLowerCase(java.util.Locale.ROOT) + ".").top(6),
                        N.row(x.optInt(5) > 1 ? Ui.quiet("Sell one", () -> a.act("optsell " + x.optInt(0) + " 1")).flex(1) : null, Ui.quiet("Sell all", () -> a.act("optsell " + x.optInt(0) + " " + x.optInt(5))).flex(1).left(x.optInt(5) > 1 ? 8 : 0)).top(12)));
            }
        }
        if (len(d) > 0) {
            c.add(Ui.section("Futures and currencies"));
            for (int i = 0; i < d.length(); i++) { JSONArray x = d.optJSONArray(i); double pnl = x.optDouble(4); c.add(N.row(Ui.head(x.optString(1)).width(90), Ui.small((x.optDouble(2) < 0 ? "Short " : "Long ") + (long) Math.abs(x.optDouble(2))).flex(1), N.text(Ui.signed(x.optString(3), pnl), 16, Ui.tone(pnl)).bold()).pad(16, 0).height(60).bg(Ui.panel, 16).margin(12, 10, 12, 0).on(() -> a.push(new FuturesPage(a)))); }
        }
        c.add(Ui.section("Totals"), Ui.card(Ui.line("Free cash", p.optString("free"), Ui.fg), Ui.line("Realized profit", p.optString("realized"), Ui.fg), Ui.line("Return after inflation", Ui.pct(p.optDouble("real")), Ui.tone(p.optDouble("real"))), Ui.line("Fees paid", p.optString("fees"), Ui.fg), Ui.line("Tax paid", p.optString("tax"), Ui.fg)));
        return c.add(N.col(Ui.quiet("Close every position", () -> a.confirm("Close everything?", "Sells all you hold and covers every short at today's prices, futures included. Waiting orders on them are cancelled.", "Close all", () -> a.act("closeall")))).pad(12, 14));
    }
    private static int len(JSONArray a) { return a == null ? 0 : a.length(); }
    private static N key(int c, String n, String v) { return N.row(N.col().width(10).height(10).bg(c, 5), N.col(Ui.small(n), N.text(v, 16, Ui.fg).bold().lines(1).top(2)).flex(1).left(10)).flex(1); }

    private N orders() {
        JSONArray r = d("orders").optJSONArray("rows"), al = d("orders").optJSONArray("alerts");
        if (!has("orders")) return N.col();
        if (len(r) + len(al) == 0) return Ui.empty("Nothing is waiting", "Limit, stop, trailing and split orders wait here until they fill. So do price alerts.");
        N c = N.col();
        for (int i = 0; i < len(r); i++) {
            JSONArray o = r.optJSONArray(i); int s = o.optInt(8);
            c.add(Ui.card(N.row(N.text(o.optString(2), 16, s == 0 || s == 3 ? Ui.up : Ui.dn).bold(), Ui.head(o.optString(4) + " " + o.optString(1)).lines(1).left(8).flex(1), Ui.small(o.optString(3))),
                    Ui.small((o.optInt(9) == 4 ? "" : "At ") + o.optString(5) + ". " + o.optString(6) + "." + (o.optInt(13) == 1 ? " Paired with another order." : "")).top(6),
                    N.row(o.optInt(9) == 4 ? null : Ui.quiet("Change", () -> a.sheet(new OrderSheet(a, o))).flex(1), Ui.quiet("Cancel", () -> a.act("cancel " + o.optLong(0))).flex(1).left(o.optInt(9) == 4 ? 0 : 8)).top(12)));
        }
        if (len(r) > 1) c.add(N.col(Ui.quiet("Cancel all orders", () -> a.act("cancelall"))).pad(12, 12));
        if (len(al) > 0) c.add(Ui.section("Price alerts"));
        for (int i = 0; i < len(al); i++) { JSONArray x = al.optJSONArray(i); c.add(N.row(Ui.icon("bell", Ui.hi, 18), Ui.t(x.optString(1) + (x.optInt(2) == 1 ? " at or above " : " at or below ") + x.optString(3)).flex(1).left(10), Ui.iconButton("close", Ui.dim, "Remove alert", () -> a.act("unalert " + x.optInt(0)))).pad(16, 4).bg(Ui.panel, 16).margin(12, 10, 12, 0)); }
        return c;
    }

    private N log() {
        JSONArray r = d("log").optJSONArray("rows");
        if (!has("log")) return N.col();
        if (len(r) == 0) return Ui.empty("No activity yet", "Trades, dividends, fines and margin calls are listed here.");
        N c = N.col(); int day = -1;
        for (int i = 0; i < r.length(); i++) {
            JSONArray x = r.optJSONArray(i); double pnl = x.optDouble(3);
            if (x.optInt(4) != day) { day = x.optInt(4); c.add(N.row(Ui.t(Ui.ago(day)).bold().flex(1), Ui.small(x.optString(0))).margin(20, 18, 20, 4)); }
            c.add(N.row(Ui.t(x.optString(1)).lines(2).flex(1), pnl == 0 ? null : N.text(Ui.signed(x.optString(2), pnl), Ui.B, Ui.tone(pnl)).bold().left(10)).margin(20, 0, 20, 0).minHeight(40));
        }
        return c;
    }

    private N stats() {
        JSONObject s = d("stats"); if (!has("stats")) return N.col();
        JSONArray mix = s.optJSONArray("mix");
        N m = Ui.card();
        for (int i = 0; i < len(mix); i++) { JSONArray x = mix.optJSONArray(i); double v = x.optDouble(1); m.add(N.row(Ui.t(x.optString(0)).width(112).lines(1), N.view(Charts.Shares.class, Charts.Shares::new, w -> w.set(new double[] { Math.min(1, Math.abs(v)), Math.max(0, 1 - Math.abs(v)) }, new int[] { v < 0 ? Ui.dn : Ui.hi, Ui.line })).height(8).flex(1), N.text(String.format(java.util.Locale.US, "%.1f%%", v * 100), Ui.B, Ui.fg).bold().right().width(66)).minHeight(32)); }
        if (len(mix) == 0) m.add(Ui.small("All cash so far."));
        N c = N.col(Ui.section("Risk"), Ui.card(Ui.facts(s.optJSONArray("risk"))), Ui.section("Where your money is"), m, Ui.section("Your trading"), Ui.card(Ui.facts(s.optJSONArray("rev"))));
        return c.add(trades("Best trades", s.optJSONArray("best")), trades("Worst trades", s.optJSONArray("worst")));
    }
    private static N trades(String t, JSONArray r) {
        if (len(r) == 0) return null;
        N c = Ui.card();
        for (int i = 0; i < r.length(); i++) { JSONArray x = r.optJSONArray(i); double p = x.optDouble(3); int h = x.optInt(5); c.add(N.row(Ui.t(x.optString(0)).bold().width(76), Ui.small((x.optInt(1) < 0 ? "Short, " : "") + h + (h == 1 ? " day" : " days")).flex(1), N.text(Ui.signed(x.optString(2), p) + "  " + Ui.pct(x.optDouble(4)), Ui.B, Ui.tone(p)).bold()).minHeight(34)); }
        return N.col(Ui.section(t), c);
    }
}
