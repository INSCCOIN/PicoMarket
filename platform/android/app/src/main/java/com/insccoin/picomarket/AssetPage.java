package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

/** One stock, coin, bond or fund. */
final class AssetPage extends Page {
    private static final String[] RANGES = { "1W", "1M", "3M", "6M", "1Y", "All" };
    private static final int[] DAYS = { 5, 21, 63, 126, 252, 399 };
    private static boolean candles = true;
    private static int range = 2;
    private final int id;
    private JSONArray bar;                 // the day under the finger
    private double first;

    AssetPage(MainActivity a, int id) { super(a); this.id = id; }

    @Override String title() { return d("asset").optString("tk") + (has("asset") ? "  " + d("asset").optString("sec") : ""); }
    @Override String[] asks() { return new String[] { "asset " + id, "bars " + id + " " + DAYS[range] }; }

    @Override N draw() {
        JSONObject x = d("asset");
        if (!has("asset")) return N.col();
        if (x.optInt("gone") == 1) return Ui.empty(x.optString("name") + " is gone", "It went bankrupt or was bought. A new company will take its place on the market soon.");
        double dc = x.optDouble("dc"), pos = x.optDouble("pos");
        boolean read = bar != null;
        double moved = read ? bar.optDouble(3) / first - 1 : dc;
        N c = N.col(
                N.row(N.col(N.text(x.optString("name"), Ui.B, Ui.dim).lines(1),
                                N.text(read ? bar.optString(6) : x.optString("ps"), 34, Ui.fg).bold().top(4),
                                N.text(read ? bar.optString(5) + "  " + Ui.pct(moved) + " since the left edge" : Ui.signed(x.optString("dd"), dc) + "  " + Ui.pct(dc) + " today", Ui.B, Ui.tone(moved)).bold().lines(1).top(4)).flex(1),
                        Ui.iconButton("bell", x.optJSONArray("alerts") != null && x.optJSONArray("alerts").length() > 0 ? Ui.hi : Ui.fg, "Price alert", () -> a.sheet(new Sheets.AlertAt(a, id, x.optDouble("p")))),
                        Ui.iconButton(x.optInt("watch") == 1 ? "starred" : "star", x.optInt("watch") == 1 ? Ui.hi : Ui.fg, x.optInt("watch") == 1 ? "Remove from watchlist" : "Add to watchlist", () -> a.act("watch " + id))).margin(20, 0, 8, 6),
                N.view(Charts.Price.class, Charts.Price::new, v -> v.set(id + "/" + range, d("bars"), candles && range < 4, (b, f) -> { bar = b; first = f; redraw(); })).height(270));
        N r = N.row().pad(12, 8);
        for (int i = 0; i < RANGES.length; i++) { int k = i; r.add(N.text(RANGES[i], 14, i == range ? Ui.fg : Ui.dim).bold().center().bg(i == range ? Ui.sel : 0, 12).height(40).flex(1).on(() -> { range = k; refresh(); })); }
        r.add(Ui.iconButton("market", candles && range < 4 ? Ui.hi : Ui.dim, candles ? "Show a line" : "Show candles", () -> { candles = !candles; if (candles && range > 3) range = 3; refresh(); }).height(40));
        c.add(r);
        if (x.optInt("halt") > 0) c.add(note("Trading is halted for " + x.optInt("halt") + " more hour" + (x.optInt("halt") == 1 ? "" : "s") + ". Orders are refused until then."));
        if (x.optInt("dist") > 0) c.add(note("In a debt crisis. It may be rescued, or go bankrupt and take your shares with it."));
        if (pos != 0) {
            double pnl = x.optDouble("pnlv");
            c.add(Ui.card(N.row(Ui.head(pos > 0 ? "Your position" : "Your short").flex(1), Ui.pill(Ui.pct(x.optDouble("pp")), pnl)),
                    N.row(N.col(Ui.small("You hold"), N.text(x.optString("posq"), 16, Ui.fg).bold().lines(1).top(3)).flex(1), N.col(Ui.small("Worth"), N.text(x.optString("val"), 16, Ui.fg).bold().lines(1).top(3)).flex(1)).top(12),
                    N.row(N.col(Ui.small("Average price"), N.text(x.optString("avg"), 16, Ui.fg).bold().top(3)).flex(1), N.col(Ui.small("Profit"), N.text(Ui.signed(x.optString("pnl"), pnl), 16, Ui.tone(pnl)).bold().lines(1).top(3)).flex(1)).top(12)));
        }
        if (x.optInt("opt") == 1) c.add(N.row(N.col(Ui.t("Options").bold(), Ui.small("Calls and puts on " + x.optString("tk")).top(3)).flex(1), Ui.icon("next", Ui.dim, 20)).pad(16, 14).bg(Ui.panel, 16).margin(12, 10, 12, 0).on(() -> a.push(new OptionsPage(a, id))));
        JSONArray al = x.optJSONArray("alerts");
        for (int i = 0; al != null && i < al.length(); i++) {
            JSONArray l = al.optJSONArray(i);
            c.add(N.row(Ui.icon("bell", Ui.hi, 18), Ui.t("Alert at " + l.optString(2) + (l.optInt(1) == 1 ? " or above" : " or below")).flex(1).left(10), Ui.iconButton("close", Ui.dim, "Remove alert", () -> a.act("unalert " + l.optInt(0)))).pad(16, 0).bg(Ui.panel, 16).margin(12, 10, 12, 0));
        }
        c.add(Ui.section(x.optInt("kind") == 1 ? "The network" : x.optInt("kind") >= 2 ? "The fund" : "The company"), Ui.card(Ui.facts(x.optJSONArray("stats"))));
        c.add(Ui.section("Order book"), book(x));
        JSONArray n = x.optJSONArray("news");
        if (n != null && n.length() > 0) { c.add(Ui.section("News")); c.add(WorldPage.news(a, n, false)); }
        return c;
    }
    private static N note(String s) { return N.text(s, Ui.B, Ui.warn).bold().pad(16, 14).bg(Ui.panel, 16).stroke(Ui.warn).margin(12, 10, 12, 0); }

    private static N book(JSONObject x) {
        JSONArray b = x.optJSONArray("book");
        if (b == null || b.length() < 8) return N.col();
        double most = 1e-9;
        for (int i = 0; i < 8; i++) most = Math.max(most, b.optJSONArray(i).optDouble(3));
        N c = Ui.card(N.row(Ui.small("Price").flex(1), Ui.small("For sale (red), wanted (green)")));
        int[] order = { 3, 2, 1, 0, 4, 5, 6, 7 };
        for (int k : order) {
            JSONArray l = b.optJSONArray(k); int col = l.optInt(0) == 0 ? Ui.dn : Ui.up; double m = most;
            c.add(N.row(N.text(l.optString(1), Ui.B, col).bold().width(100), N.view(Charts.Shares.class, Charts.Shares::new, v -> v.set(new double[] { l.optDouble(3), m - l.optDouble(3) }, new int[] { col, Ui.line })).height(6).flex(1),
                    N.text(l.optString(2) + (l.optInt(4) == 1 ? " (yours)" : ""), Ui.S, l.optInt(4) == 1 ? Ui.hi : Ui.fg).right().width(96).lines(1)).minHeight(28).top(k == 4 ? 10 : 0));
        }
        return c;
    }

    @Override N foot() {
        JSONObject x = d("asset");
        if (!has("asset") || x.optInt("gone") == 1) return null;
        double pos = x.optDouble("pos");
        N r = N.row().pad(12, 10);
        if (pos < 0) r.add(Ui.button("Short more", Ui.dn, () -> order(2)).flex(1), Ui.button("Cover", Ui.up, () -> order(3)).flex(1).left(10));
        else {
            r.add(pos > 0 ? Ui.button("Sell", Ui.dn, () -> order(1)).flex(1) : a.allows("short") ? Ui.quiet("Short", () -> order(2)).height(52).flex(1) : null);
            r.add(Ui.button("Buy", Ui.up, () -> order(0)).flex(pos > 0 ? 1 : 1.6f).left(10));
        }
        return N.col(Ui.rule(), r);
    }
    private void order(int side) { a.sheet(new OrderSheet(a, id, side)); }
}
