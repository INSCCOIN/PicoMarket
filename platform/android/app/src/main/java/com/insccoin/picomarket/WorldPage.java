package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

/** News, the economy, and the other funds. */
final class WorldPage extends Page {
    private int view;
    WorldPage(MainActivity a) { super(a); }
    @Override String[] asks() { return new String[] { view == 0 ? "news" : view == 1 ? "eco" : "funds" }; }
    @Override N head() { return N.col(Ui.segments(a.allows("lead") ? new String[] { "News", "Economy", "Rivals" } : new String[] { "News", "Economy" }, view, i -> { view = i; refresh(); }).margin(12, 2, 12, 8)); }
    @Override N draw() {
        if (view == 0) { JSONArray n = d("news").optJSONArray("news"); return !has("news") ? N.col() : n == null || n.length() == 0 ? Ui.empty("No news yet", "Start the clock and the world begins to move.") : N.col(news(a, n, true)); }
        return view == 1 ? eco() : funds();
    }

    static N news(MainActivity a, JSONArray n, boolean link) {
        N c = N.col(); int day = -1;
        for (int i = 0; i < n.length(); i++) {
            JSONArray x = n.optJSONArray(i); int tone = x.optInt(1), id = x.optInt(3);
            if (x.optInt(5) != day) { day = x.optInt(5); c.add(N.row(Ui.t(Ui.ago(day)).bold().flex(1), Ui.small(x.optString(0))).margin(20, i == 0 ? 8 : 18, 20, 2)); }
            N r = N.row(N.col().width(8).height(8).bg(tone > 0 ? Ui.up : tone < 0 ? Ui.dn : Ui.dim, 4), N.text(x.optString(2), Ui.B, Ui.fg).flex(1).left(12), link && id >= 0 ? N.text(x.optString(4), Ui.S, Ui.hi).bold().left(10) : null).pad(20, 8).minHeight(48);
            c.add(link && id >= 0 ? r.bg(0, 0).on(() -> a.asset(id)) : r);
        }
        return c;
    }

    private N eco() {
        JSONObject e = d("eco"); if (!has("eco")) return N.col();
        JSONArray ph = e.optJSONArray("phases"), sec = e.optJSONArray("sec"), cal = e.optJSONArray("cal"); int at = e.optInt("phase");
        N p = N.row().top(12);
        for (int i = 0; ph != null && i < ph.length(); i++) p.add(N.col(N.col().height(6).bg(i == at ? Ui.hi : Ui.line, 3), N.text(ph.optString(i), 11, i == at ? Ui.fg : Ui.dim).bold().center().lines(1).top(6)).flex(1).margin(2, 0, 2, 0));
        N c = N.col(Ui.card(N.row(Ui.head(ph == null ? "" : ph.optString(at)).flex(1), Ui.small("about " + e.optInt("left") + " days left")), p), Ui.card(Ui.facts(e.optJSONArray("stats"))));
        c.add(Ui.section("Stock market, past year"), Ui.card(N.view(Charts.Line.class, Charts.Line::new, v -> v.set("", true, new int[] { Ui.hi }, arr(e, "idx"))).height(120)));
        if (a.allows("crypto")) c.add(Ui.section("Crypto market, past year"), Ui.card(N.view(Charts.Line.class, Charts.Line::new, v -> v.set("", true, new int[] { Ui.cyan }, arr(e, "cidx"))).height(120)));
        c.add(Ui.section("Government bond yields"), Ui.card(N.view(Charts.Line.class, Charts.Line::new, v -> v.set("%", false, new int[] { Ui.warn, Ui.cyan }, arr(e, "y2"), arr(e, "y10"))).height(130),
                N.row(N.col().width(10).height(10).bg(Ui.warn, 5), Ui.small("2-year").left(8), N.col().width(10).height(10).bg(Ui.cyan, 5).left(18), Ui.small("10-year").left(8)).top(10),
                e.optInt("inv") == 1 ? N.text("The 2-year pays more than the 10-year. That often comes before a recession.", Ui.S, Ui.warn).top(8) : null));
        N s = Ui.card(N.row(Ui.small("Sector").flex(1), Ui.small("Today").right().width(76), Ui.small("20 days").right().width(76)));
        for (int i = 0; sec != null && i < sec.length(); i++) { JSONArray x = sec.optJSONArray(i); s.add(N.row(Ui.t(x.optString(0)).flex(1), N.text(Ui.pct(x.optDouble(1)), Ui.B, Ui.tone(x.optDouble(1))).bold().right().width(76), N.text(Ui.pct(x.optDouble(2)), Ui.B, Ui.tone(x.optDouble(2))).bold().right().width(76)).minHeight(34)); }
        c.add(Ui.section("Sectors"), s, Ui.section("Coming up"));
        N k = Ui.card();
        for (int i = 0; cal != null && i < cal.length(); i++) { JSONArray x = cal.optJSONArray(i); int id = x.optInt(3); N r = N.row(N.text(x.optString(1), Ui.B, x.optInt(2) == 1 ? Ui.hi : Ui.fg).lines(1).flex(1), Ui.small(Ui.days(x.optInt(0))).left(10)).minHeight(40); k.add(id >= 0 ? r.bg(0, 8).on(() -> a.asset(id)) : r); }
        return c.add(k);
    }
    private static JSONArray arr(JSONObject o, String k) { JSONArray a = o.optJSONArray(k); return a == null ? new JSONArray() : a; }

    private N funds() {
        JSONArray r = d("funds").optJSONArray("rows"); if (r == null) return N.col();
        N c = N.col(Ui.small("Everyone ranked by return since the start. Tap a fund to see what it holds.").margin(20, 4, 20, 6));
        for (int i = 0; i < r.length(); i++) {
            JSONArray x = r.optJSONArray(i); int w = x.optInt(0); boolean me = w == 0; double v = x.optDouble(4);
            c.add(N.row(N.text(String.valueOf(i + 1), Ui.B, Ui.dim).bold().width(34), N.col(N.text(x.optString(1), 16, me ? Ui.hi : Ui.fg).bold().lines(1), Ui.small(Ui.cap(x.optString(2)) + ", " + x.optString(3)).lines(1).top(3)).flex(1), Ui.pill(Ui.pct(v), v).left(10)).pad(20, 0).height(62).bg(me ? Ui.panel : 0, 0).on(() -> a.push(new Fund(a, w, x.optString(1)))));
        }
        return c;
    }

    static final class Fund extends Page {
        private final int w; private final String name;
        Fund(MainActivity a, int w, String name) { super(a); this.w = w; this.name = name; }
        @Override String title() { return name; }
        @Override String[] asks() { return new String[] { "fund " + w }; }
        @Override N draw() {
            JSONObject f = d("fund"); JSONArray r = f.optJSONArray("rows"); if (r == null) return N.col();
            N c = N.col(Ui.card(Ui.line("Style", Ui.cap(f.optString("strat")), Ui.fg), Ui.line("Net worth", f.optString("eq"), Ui.fg), Ui.line("Return", Ui.pct(f.optDouble("ret")), Ui.tone(f.optDouble("ret"))), Ui.line("Cash", f.optString("cash"), Ui.fg), Ui.line("Trades", f.optString("trades"), Ui.fg)), Ui.section("Holdings"));
            N l = Ui.card(); if (r.length() == 0) l.add(Ui.small("All cash."));
            for (int i = 0; i < r.length(); i++) { JSONArray x = r.optJSONArray(i); boolean s = x.optString(2).startsWith("-"); l.add(N.row(Ui.t(x.optString(1)).bold().width(76), Ui.small(s ? "Short " + x.optString(2).substring(1) : x.optString(2)).flex(1), N.text(x.optString(3).replace("-", ""), Ui.B, s ? Ui.dn : Ui.fg).bold()).minHeight(40).bg(0, 8).on(() -> a.asset(x.optInt(0)))); }
            return c.add(l);
        }
    }
}
