package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Locale;

/** Savings and loans at eight banks. */
final class BankPage extends Page {
    BankPage(MainActivity a) { super(a); }
    @Override String[] asks() { return new String[] { "bank" }; }
    @Override N draw() {
        JSONObject b = d("bank"); JSONArray r = b.optJSONArray("rows"), ln = b.optJSONArray("loans"); if (r == null) return N.col();
        int g = b.optInt("gi"); double lim = b.optDouble("limv"), debt = b.optDouble("debtv");
        N c = N.col(Ui.card(N.row(N.col(Ui.small("Credit grade"), N.text(b.optString("grade"), 34, g >= 6 ? Ui.dn : g >= 5 ? Ui.warn : Ui.up).bold().top(2)).flex(1), N.col(Ui.small("You can still borrow").right(), N.text(b.optString("room"), 20, Ui.fg).bold().right().top(4)).width(-2)),
                N.view(Charts.Shares.class, Charts.Shares::new, v -> v.set(new double[] { debt, Math.max(0, lim - debt) }, new int[] { Ui.warn, Ui.line })).height(8).top(14),
                N.row(Ui.small("Owed " + b.optString("debt")).flex(1), Ui.small("Limit " + b.optString("lim"))).top(8), N.row(Ui.small("Saved " + b.optString("dep")).flex(1), Ui.small("Interest earned " + b.optString("in"))).top(4)));
        if (ln != null && ln.length() > 0) {
            c.add(Ui.section("Your fixed loans"));
            for (int i = 0; i < ln.length(); i++) { JSONArray x = ln.optJSONArray(i); int left = x.optInt(3); c.add(Ui.card(N.row(Ui.head(x.optString(1)).flex(1), Ui.small(Ui.rate(x.optDouble(2)) + " fixed")), Ui.small(x.optString(0)).top(4), Ui.small(x.optInt(6) == 0 ? "Due in full in " + left + " days" : "Pays " + x.optString(4) + " in " + x.optInt(5) + " days. " + left + " days to go.").top(4))); }
        }
        c.add(Ui.section("Banks"));
        for (int i = 0; i < r.length(); i++) {
            JSONObject x = r.optJSONObject(i); double dep = x.optDouble("depv"), owe = x.optDouble("owev"); boolean lend = x.optInt("lend") == 1, shaky = x.optDouble("stress") > 0.004;
            c.add(N.col(N.row(Ui.head(x.optString("name")).lines(1).flex(1), !lend ? N.text("Not lending", Ui.S, Ui.dn).bold() : shaky ? N.text("Under stress", Ui.S, Ui.warn).bold() : null, Ui.icon("next", Ui.dim, 18).left(8)),
                    N.row(N.col(Ui.small("Savings pay"), N.text(Ui.rate(x.optDouble("dr")), 17, Ui.up).bold().top(3)).flex(1), N.col(Ui.small("Loans cost"), N.text(Ui.rate(x.optDouble("lr")), 17, Ui.warn).bold().top(3)).flex(1)).top(12),
                    dep > 0 || owe > 0 ? N.text((dep > 0 ? "Saved " + x.optString("dep") : "") + (dep > 0 && owe > 0 ? ", " : "") + (owe > 0 ? "owed " + x.optString("owe") : ""), Ui.B, Ui.hi).bold().top(10) : null).bg(Ui.panel, 16).pad(16, 14).margin(12, 10, 12, 0).on(() -> a.sheet(new Desk(a, x.optInt("b")))));
        }
        return c.add(Ui.small("Savings are insured up to " + Ui.money(250000) + " per bank. If a bank fails, anything above that is lost.").margin(20, 14, 20, 0));
    }

    private static final class Desk extends Sheets.Base {
        private static final String[] PAY = { "All at the end", "Monthly", "Yearly" };
        private final int b; private int what, term = -1, pay = 1; private float f = 0.25f;
        Desk(MainActivity a, int b) { super(a); this.b = b; }
        @Override String[] asks() { return new String[] { "bank" }; }
        private double most(JSONObject x) { JSONObject k = d("bank"); return Math.max(0, what == 0 ? k.optDouble("freev") : what == 1 ? x.optDouble("depv") : what == 2 ? k.optDouble("roomv") : Math.min(x.optDouble("owev"), k.optDouble("freev"))); }
        /** Round amounts, unless it is everything. */
        private double amount(double m) {
            if (f > 0.995f) return Math.floor(m * 100) / 100;
            double v = m * f; if (v < 1) return 0;
            double e = Math.pow(10, Math.max(0, Math.floor(Math.log10(v)) - 1)); return Math.floor(v / e) * e;
        }
        @Override N draw() {
            JSONArray r = d("bank").optJSONArray("rows"); if (r == null) return N.col().height(360);
            JSONObject x = r.optJSONObject(b); double m = most(x), v = amount(m); JSONArray t = x.optJSONArray("terms");
            boolean lend = x.optInt("lend") == 1;
            N c = N.col(N.text(x.optString("name"), 22, Ui.fg).bold().lines(1).margin(20, 0, 20, 4), Ui.small("Runs on the fortunes of " + x.optString("tie") + ". Saved here " + x.optString("dep") + ", owed " + x.optString("owe") + ".").margin(20, 0, 20, 14),
                    Ui.segments(new String[] { "Save", "Take out", "Borrow", "Repay" }, what, i -> { what = i; f = i == 0 || i == 2 ? 0.25f : 1; redraw(); }).margin(16, 0, 16, 0),
                    N.text(Ui.money(v), 36, Ui.fg).bold().center().top(18), N.text("of " + Ui.money(m) + (what == 0 ? " free cash" : what == 1 ? " saved here" : what == 2 ? " you may borrow" : " you can repay now"), Ui.S, Ui.dim).center().top(4),
                    N.row(Ui.step("minus", "Less", () -> { f = Math.max(0, f - 0.02f); redraw(); }), Ui.slider(f, what == 2 ? Ui.warn : Ui.up, "Amount", n -> { f = n; redraw(); }).flex(1), Ui.step("plus", "More", () -> { f = Math.min(1, f + 0.02f); redraw(); })).margin(16, 8, 16, 0));
            if (what == 0) c.add(Ui.small("Earns " + Ui.rate(x.optDouble("dr")) + " a year, added daily. Take it out whenever you like.").margin(20, 10, 20, 0));
            if (what == 2) {
                String[] n = new String[1 + (t == null ? 0 : t.length())]; n[0] = "Flexible";
                for (int i = 1; i < n.length; i++) { int mo = t.optJSONArray(i - 1).optInt(0); n[i] = mo < 12 ? mo + " months" : mo / 12 + (mo == 12 ? " year" : " years"); }
                double rate = term < 0 || t == null ? x.optDouble("lr") : t.optJSONArray(term).optDouble(1);
                c.add(Ui.chips(n, term + 1, i -> { term = i - 1; redraw(); }).top(12));
                if (term >= 0) c.add(Ui.segments(PAY, pay, i -> { pay = i; redraw(); }).margin(16, 10, 16, 0));
                c.add(Ui.small(term < 0 ? "A credit line at " + Ui.rate(rate) + " today. The rate moves with the market; repay any time." : "Fixed at " + Ui.rate(rate) + " a year for the whole term.").margin(20, 10, 20, 0));
                if (!lend) c.add(N.text("This bank has stopped lending for now.", Ui.B, Ui.dn).bold().margin(20, 8, 20, 0));
            }
            String[] verb = { "Save", "Take out", "Borrow", "Repay" }; int mo = term < 0 || t == null ? 0 : t.optJSONArray(term).optInt(0);
            return c.add(N.col(Ui.button(verb[what] + " " + Ui.money(v), what == 2 ? Ui.warn : Ui.up, () -> a.act(String.format(Locale.US, "%s %d %.2f %d %d", new String[] { "dep", "wd", "bor", "rep" }[what], b, v, mo, pay), ok -> { if (ok) a.closeSheet(); })).off(v <= 0 || what == 2 && !lend)).pad(16, 16));
        }
    }
}
