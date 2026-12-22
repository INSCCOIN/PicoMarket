package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Locale;

/** The small panels that slide up over a screen. */
final class Sheets {
    private Sheets() {}

    abstract static class Base extends Page {
        Base(MainActivity a) { super(a); }
        @Override boolean isSheet() { return true; }
    }

    static final class Confirm extends Base {
        private final String title, body, yes; private final Runnable run;
        Confirm(MainActivity a, String title, String body, String yes, Runnable run) { super(a); this.title = title; this.body = body; this.yes = yes; this.run = run; }
        @Override String[] asks() { return new String[0]; }
        @Override N draw() {
            return N.col(N.text(title, 22, Ui.fg).bold(), N.text(body, 16, Ui.dim).top(8),
                    Ui.button(yes, Ui.hi, () -> { a.closeSheet(); run.run(); }).top(22), Ui.quiet("Cancel", a::closeSheet).top(10)).pad(20, 4);
        }
    }

    static final class Clock extends Base {
        Clock(MainActivity a) { super(a); }
        @Override String[] asks() { return new String[0]; }
        @Override N draw() {
            JSONArray s = a.top.optJSONArray("spds"); int at = a.top.optInt("si"), n = s == null ? 1 : s.length();
            N skips = N.row().top(12);
            String[] name = { "1 hour", "1 day", "1 week", "1 month" }; int[] h = { 1, 7, 35, 147 };
            for (int i = 0; i < 4; i++) { int k = h[i]; skips.add(Ui.quiet(name[i], () -> a.act("step " + k)).pad(2, 0).flex(1).left(i == 0 ? 0 : 8)); }
            return N.col(N.row(N.text("Clock", 22, Ui.fg).bold().flex(1), N.text(a.top.optString("date"), Ui.B, Ui.dim)),
                    N.row(Ui.t("Speed").flex(1), N.text(a.top.optString("spd"), 24, Ui.hi).bold()).top(18),
                    Ui.slider(n > 1 ? at / (n - 1f) : 0, Ui.hi, "Speed", f -> { int k = Math.round(f * (n - 1)); if (k != a.top.optInt("si")) a.act("speed " + k); }),
                    Ui.small("At x1 a trading hour takes two seconds. A trading day has seven hours."),
                    Ui.t("Jump ahead").bold().top(22), skips, Ui.small("Jumping stops early if a stop, an alert or a margin call needs you.").top(10)).pad(20, 4);
        }
    }

    static final class AlertAt extends Base {
        private final int id; private final double p; private double at;
        AlertAt(MainActivity a, int id, double p) { super(a); this.id = id; this.p = p; at = p * 1.05; }
        @Override String[] asks() { return new String[] { String.format(Locale.US, "est %d 0 1 0 %.8g 0", id, at) }; }
        @Override N draw() {
            double off = at / p - 1;
            return N.col(N.text("Price alert", 22, Ui.fg).bold(), Ui.small("The clock pauses when the price gets there.").top(6),
                    N.row(Ui.step("minus", "Lower", () -> { at *= 0.9975; refresh(); }), N.col(N.text(d("est").optString("pxs"), 30, Ui.fg).bold().center(), N.text(Ui.pct(off) + " from now", Ui.S, Ui.tone(off)).center().top(4)).flex(1), Ui.step("plus", "Higher", () -> { at *= 1.0025; refresh(); })).top(18),
                    Ui.slider((float) ((off + 0.5) / 1.0), Ui.hi, "Alert price", f -> { at = p * (0.5 + f); refresh(); }),
                    Ui.button(at >= p ? "Alert when it rises to this" : "Alert when it falls to this", Ui.hi, () -> { a.closeSheet(); a.act(String.format(Locale.US, "alert %d %d %.8g", id, at >= p ? 1 : 0, at)); }).top(14)).pad(20, 4);
        }
    }

    private static N goal(JSONObject g) {
        N c = N.col(N.text(g.optString("title"), 22, Ui.fg).bold(), N.text(g.optString("goal"), 17, Ui.hi).bold().top(10));
        if (!g.optString("rules").isEmpty()) c.add(N.text(g.optString("rules"), Ui.B, Ui.dim).top(6));
        return c.add(N.text(g.optString("prog"), Ui.B, g.optInt("track") < 0 ? Ui.warn : Ui.fg).top(14));
    }
    static final class Goal extends Base {
        Goal(MainActivity a) { super(a); }
        @Override String[] asks() { return new String[] { "goal" }; }
        @Override N draw() {
            JSONObject g = d("goal"); double days = g.optDouble("days", 1), left = g.optDouble("left");
            N c = goal(g).pad(20, 4);
            c.add(N.view(Charts.Shares.class, Charts.Shares::new, v -> v.set(new double[] { Math.max(0, days - left), Math.max(0, left) }, new int[] { Ui.hi, Ui.line })).height(8).top(18), N.text(g.optInt("left") + " of " + g.optInt("days") + " trading days left", Ui.S, Ui.dim).top(8));
            if (g.optInt("ranked") == 0) c.add(N.text("Sandbox tools were used, so the result will not be recorded.", Ui.S, Ui.warn).top(10));
            return c.add(Ui.quiet("Save this as my own scenario", () -> a.game.act("edit 3", j -> a.push(new Forms.Editor(a)))).top(18));
        }
    }
    static final class Result extends Base {
        Result(MainActivity a) { super(a); }
        @Override String[] asks() { return new String[] { "goal" }; }
        @Override N draw() {
            JSONObject g = d("goal"); boolean won = g.optInt("state") == 1;
            return N.col(N.text(won ? "You did it" : "Not this time", 30, won ? Ui.up : Ui.dn).bold().center(), goal(g).top(16), N.text("Your return: " + Ui.pct(g.optDouble("ret")), 17, Ui.tone(g.optDouble("ret"))).bold().top(14),
                    Ui.button("Keep playing this world", Ui.hi, a::closeSheet).top(22), Ui.quiet("Pick another challenge", () -> a.push(new ScenarioPage(a))).top(10)).pad(20, 4);
        }
    }
}
