package com.insccoin.picomarket;

/** Everything that is not an everyday tab. */
final class MorePage extends Page {
    MorePage(MainActivity a) { super(a); }
    @Override String[] asks() { return new String[0]; }
    static N item(String title, String says, Runnable r) {
        return N.row(N.col(N.text(title, 16, Ui.fg).bold(), Ui.small(says).top(4)).flex(1), Ui.icon("next", Ui.dim, 20).left(10)).pad(16, 14).bg(Ui.panel, 16).margin(12, 10, 12, 0).on(r);
    }
    @Override N draw() {
        return N.col(a.allows("fut") ? item("Futures and currencies", "Oil, gold, the stock index, and four currency pairs", () -> a.push(new FuturesPage(a))) : null,
                item("Saved games", "Eight slots, backups, and imports from your other devices", () -> a.push(new SavesPage(a))),
                item("Settings", "Rules, features, colours and sounds", () -> a.push(new Forms.Settings(a))),
                item("Sandbox", "Crash the market, print money, bankrupt a company", () -> a.push(new Forms.Sandbox(a))),
                item("How to play", "The basics in two minutes", () -> a.push(new HelpPage(a))),
                item("Leave this game", "Saves it and goes to the title screen", a::leave));
    }
}

/** Contracts on things you cannot hold as shares. */
final class FuturesPage extends Page {
    FuturesPage(MainActivity a) { super(a); }
    @Override String title() { return "Futures and currencies"; }
    @Override String[] asks() { return new String[] { "drv" }; }
    @Override N draw() {
        org.json.JSONObject j = d("drv"); org.json.JSONArray r = j.optJSONArray("rows"); if (r == null) return N.col();
        N c = N.col(Ui.card(Ui.line("Free cash", j.optString("free"), Ui.fg), Ui.line("Held as margin", j.optString("margin"), Ui.fg), Ui.line("Futures expire in", j.optInt("exp") + " days", Ui.fg)));
        for (int i = 0; i < r.length(); i++) {
            org.json.JSONObject x = r.optJSONObject(i); double dc = x.optDouble("dc"), q = x.optDouble("q"), pnl = x.optDouble("pnlv"); int k = i;
            if (i == 0 || i == 3) c.add(Ui.section(i == 0 ? "Futures" : "Currencies"));
            c.add(N.row(N.col(N.text(x.optString("tk"), 16, Ui.fg).bold(), N.text(q == 0 ? x.optString("name") : (q < 0 ? "Short " : "Long ") + (long) Math.abs(q) + ", " + Ui.signed(x.optString("pnl"), pnl), Ui.S, q == 0 ? Ui.dim : Ui.tone(pnl)).lines(1).top(4)).flex(1), N.view(Charts.Spark.class, Charts.Spark::new, s -> s.set(x.optJSONArray("h"))).width(64).height(34),
                    N.col(N.text(x.optString("ps"), 16, Ui.fg).bold().right(), N.text(Ui.pct(dc), 14, Ui.tone(dc)).bold().right().top(4)).width(96).left(8)).pad(16, 0).height(68).bg(Ui.panel, 16).margin(12, 8, 12, 0).on(() -> a.sheet(new Ticket(a, k))));
        }
        return c;
    }
    private static final class Ticket extends Sheets.Base {
        private final int i; private int n = 1;
        Ticket(MainActivity a, int i) { super(a); this.i = i; }
        @Override String[] asks() { return new String[] { "drv" }; }
        @Override N draw() {
            org.json.JSONArray r = d("drv").optJSONArray("rows"); if (r == null) return N.col().height(360);
            org.json.JSONObject x = r.optJSONObject(i); double q = x.optDouble("q"), st = x.optDouble("step"), pnl = x.optDouble("pnlv"); boolean fut = x.optInt("fut") == 1; String no = d("drv").optString("no");
            N c = N.col(N.row(N.col(N.text(x.optString("tk"), 22, Ui.fg).bold(), Ui.small(x.optString("name")).top(4)).flex(1), N.col(N.text(x.optString("ps"), 20, Ui.fg).bold().right(), N.text(Ui.pct(x.optDouble("dc")), 14, Ui.tone(x.optDouble("dc"))).bold().right().top(3)).width(-2)),
                    N.view(Charts.Line.class, Charts.Line::new, v -> v.set("", true, new int[] { Ui.hi }, x.optJSONArray("h") == null ? new org.json.JSONArray() : x.optJSONArray("h"))).height(110).top(14),
                    q == 0 ? null : N.row(Ui.t((q < 0 ? "Short " : "Long ") + (long) Math.abs(q) + " from " + x.optString("avg")).flex(1), N.text(Ui.signed(x.optString("pnl"), pnl), Ui.B, Ui.tone(pnl)).bold()).top(14),
                    N.row(Ui.step("minus", "Fewer", () -> { n = Math.max(1, n - 1); redraw(); }), N.col(N.text(fut ? n + (n == 1 ? " contract" : " contracts") : String.format(java.util.Locale.US, "%,d units", (long) (n * st)), 22, Ui.fg).bold().center(), Ui.small((fut ? "One contract controls " : "1,000 units are worth ") + x.optString("not")).center().top(4)).flex(1), Ui.step("plus", "More", () -> { n = Math.min(500, n + 1); redraw(); })).top(18));
            if (!no.isEmpty()) return c.add(N.text(no, Ui.B, Ui.dn).bold().top(16)).pad(20, 4);
            c.add(N.row(Ui.button("Sell", Ui.dn, () -> go(-n * st)).flex(1), Ui.button("Buy", Ui.up, () -> go(n * st)).flex(1).left(10)).top(18));
            if (q != 0) c.add(Ui.quiet("Close the position", () -> go(-q)).top(10));
            return c.add(Ui.small("Gains and losses settle in cash every day. If free cash runs out, positions are closed for you.").top(12)).pad(20, 4);
        }
        private void go(double q) { a.act(String.format(java.util.Locale.US, "drv %d %.0f", i, q), ok -> { if (ok) refresh(); }); }
    }
}

/** Calls and puts on one stock. */
final class OptionsPage extends Page {
    private final int id; private int exp; private boolean call = true;
    OptionsPage(MainActivity a, int id) { super(a); this.id = id; }
    @Override String title() { return d("opts").optString("tk") + " options"; }
    @Override String[] asks() { return new String[] { "opts " + id + " " + exp }; }
    @Override N draw() {
        org.json.JSONObject o = d("opts"); org.json.JSONArray e = o.optJSONArray("exp"), r = o.optJSONArray("rows"); if (e == null || r == null) return N.col();
        String[] n = new String[e.length()]; for (int i = 0; i < n.length; i++) n[i] = e.optJSONArray(i).optInt(1) + " days";
        double p = o.optDouble("p"); int day = e.optJSONArray(exp).optInt(0), left = e.optJSONArray(exp).optInt(1);
        N c = N.col(N.row(Ui.small("Price now").flex(1), N.text(o.optString("ps"), 18, Ui.fg).bold()).margin(20, 0, 20, 10), Ui.segments(new String[] { "Calls: it rises", "Puts: it falls" }, call ? 0 : 1, i -> { call = i == 0; redraw(); }).margin(12, 0, 12, 10),
                N.row(Ui.small("Expires in").margin(8, 0, 10, 0), Ui.segments(n, exp, i -> { exp = i; refresh(); }).flex(1)).margin(12, 0, 12, 4), N.row(Ui.small("Strike").flex(1), Ui.small("Sells for").right().width(84), Ui.small("Costs").right().width(84)).margin(28, 12, 28, 0));
        for (int i = 0; i < r.length(); i++) {
            org.json.JSONArray x = r.optJSONArray(i); int k = call ? 2 : 6; boolean in = call ? x.optDouble(0) < p : x.optDouble(0) > p;
            c.add(N.row(N.col(N.text(x.optString(1), 17, Ui.fg).bold(), Ui.small(in ? "In the money" : "Out of the money").top(3)).flex(1), N.text(x.optString(k), 16, Ui.dim).right().width(84), N.text(x.optString(k + 1), 16, Ui.fg).bold().right().width(84)).pad(16, 0).height(62).bg(in ? Ui.sel : Ui.panel, 14).margin(12, 8, 12, 0)
                    .on(() -> a.sheet(new Buy(a, o.optString("tk"), id, call, x.optDouble(0), x.optString(1), x.optDouble(k + 2), Math.abs(x.optDouble(k + 3)), day, left, o.optDouble("freev"), o.optString("no")))));
        }
        return c.add(Ui.small("One contract covers 100 shares. The most you can lose is what you pay.").margin(20, 14, 20, 0));
    }
    private static final class Buy extends Sheets.Base {
        private final String tk, ss, no; private final int id, day, left; private final boolean call; private final double s, ask, delta, free; private int n = 1;
        Buy(MainActivity a, String tk, int id, boolean call, double s, String ss, double ask, double delta, int day, int left, double free, String no) { super(a); this.tk = tk; this.id = id; this.call = call; this.s = s; this.ss = ss; this.ask = ask; this.delta = delta; this.day = day; this.left = left; this.free = free; this.no = no; }
        @Override String[] asks() { return new String[0]; }
        @Override N draw() {
            double each = ask * 100; int max = (int) Math.max(1, Math.min(1000, free / Math.max(each, 0.01) * 0.98));
            return N.col(N.text(tk + " " + ss + (call ? " call" : " put"), 22, Ui.fg).bold(), Ui.small("Pays if " + tk + (call ? " ends above " : " ends below ") + String.format(java.util.Locale.US, "%.2f", call ? s + ask : s - ask) + " in " + left + " days. Chance about " + Math.round(delta * 100) + "%.").top(6),
                    N.row(Ui.step("minus", "Fewer", () -> { n = Math.max(1, n - 1); redraw(); }), N.col(N.text(n + (n == 1 ? " contract" : " contracts"), 24, Ui.fg).bold().center(), N.text(Ui.cur + String.format(java.util.Locale.US, "%,.2f", each * n), Ui.B, Ui.dim).center().top(4)).flex(1), Ui.step("plus", "More", () -> { n = Math.min(max, n + 1); redraw(); })).top(18),
                    Ui.slider(max > 1 ? (n - 1f) / (max - 1) : 0, Ui.up, "Contracts", f -> { n = 1 + Math.round(f * (max - 1)); redraw(); }),
                    Ui.button(!no.isEmpty() ? no : each > free ? "Not enough free cash" : "Buy", Ui.up, () -> a.act(String.format(java.util.Locale.US, "opt %d %d %.8g %d %d", id, call ? 1 : 0, s, day, n), ok -> { if (ok) a.closeSheet(); })).off(!no.isEmpty() || each > free).top(14)).pad(20, 4);
        }
    }
}

/** Save slots, and files in and out. */
final class SavesPage extends Page {
    SavesPage(MainActivity a) { super(a); }
    @Override String title() { return "Saved games"; }
    @Override String[] asks() { return new String[] { "saves" }; }
    @Override N draw() {
        org.json.JSONArray r = d("saves").optJSONArray("rows"); if (r == null) return N.col();
        N c = N.col();
        for (int i = 0; i < r.length(); i++) {
            org.json.JSONArray x = r.optJSONArray(i); boolean on = x.optInt(1) == 1; String name = i == 0 ? "Autosave" : "Slot " + i; int s = i;
            if (!on && !a.playing()) { if (i == 0 || i > 1) continue; }
            N b = N.row().top(12);
            if (i > 0 && a.playing()) b.add(Ui.quiet("Save here", () -> { if (on) a.confirm("Replace " + name + "?", "It holds day " + x.optInt(2) + " with " + x.optString(3) + ".", "Replace", () -> a.act("save " + s)); else a.act("save " + s); }).pad(4, 0).flex(1));
            if (on) b.add(Ui.quiet("Load", () -> { Runnable go = () -> a.act("load " + s, ok -> { if (ok) a.enter(); }); if (a.playing()) a.confirm("Load " + name + "?", "The game you are playing now is replaced. Save it first if you want to keep it.", "Load", go); else go.run(); }).pad(4, 0).flex(1).left(i > 0 && a.playing() ? 8 : 0),
                    i > 0 ? Ui.iconButton("close", Ui.dim, "Delete " + name, () -> a.confirm("Delete " + name + "?", "This cannot be undone.", "Delete", () -> a.act("del " + s))).left(4) : null);
            c.add(Ui.card(N.row(Ui.head(name).flex(1), on ? N.text(x.optString(3), 16, Ui.fg).bold() : Ui.small("Empty")), on ? Ui.small("Day " + x.optInt(2) + ", " + x.optString(5) + ". World " + x.optLong(4)).top(4) : null, on || a.playing() && i > 0 ? b : null));
        }
        return c.add(Ui.section("Files"), Ui.small("Saves work in every version of PicoMarket, the handheld included.").margin(20, 6, 20, 0), N.row(Ui.quiet("Back up to a zip", a::backup).flex(1), Ui.quiet("Import", a::restore).flex(1).left(8)).margin(12, 12, 12, 0));
    }
}

final class HelpPage extends Page {
    HelpPage(MainActivity a) { super(a); }
    @Override String title() { return "How to play"; }
    @Override String[] asks() { return new String[0]; }
    private static N h(String t, String b) { return Ui.card(Ui.head(t), N.text(b, Ui.B, Ui.dim).top(8)); }
    @Override N draw() {
        return N.col(h("The idea", "You start with cash in a living market. Companies report earnings, central banks move rates, crypto booms and busts, and rival funds trade against you. Grow your net worth."),
                h("Time", "Nothing moves until you tap the yellow play button. Tap the date next to it to change the speed or jump ahead."),
                h("Buying", "Open anything in the Market and tap Buy. Drag the slider to set how much. \"Now\" trades at once; \"Limit\" waits for your price. Under \"Protect this trade\" you can add a stop-loss, so a bad surprise costs less."),
                h("Reading a chart", "Slide a finger along it to read any day. Pinch to zoom, and drag with two fingers to go back in time. The dashed line is your average price; the dots are your trades."),
                h("Going short", "Short sells shares you borrowed, hoping to buy them back cheaper. You profit when the price falls, and lose without limit when it rises."),
                h("Margin calls", "If your losses get too big, positions are closed for you. Keep some free cash."),
                h("Borrowing", "Banks lend against your net worth. A better credit grade means cheaper loans. Shaky banks pay more on savings because they might fail."),
                h("Funds, bonds and tips", "MKT owns the whole stock market. Bonds pay monthly and drop when rates rise. A \"TIP\" in the news may be true or false, and acting on inside information can bring a fine."));
    }
}
