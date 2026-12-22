package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

/** Worlds with a goal. */
final class ScenarioPage extends Page {
    private long code;
    ScenarioPage(MainActivity a) { super(a); }
    @Override String title() { return "Scenarios"; }
    @Override String[] asks() { return new String[] { "scen " + code }; }

    static void start(MainActivity a, String cmd) {
        Runnable go = () -> a.act(cmd, ok -> { if (ok) a.enter(); });
        if (a.playing()) a.confirm("Start this now?", "The game you are playing is replaced. Save it to a slot first if you want to keep it.", "Start", go); else go.run();
    }
    private static N body(JSONObject x) {
        String r = x.optString("rules").trim();
        return N.col(N.text(x.optString("goal"), Ui.B, Ui.hi).bold(), Ui.small("In " + x.optString("time") + ", starting with " + x.optString("cash") + ".").top(5), r.isEmpty() ? null : Ui.small(r).top(5));
    }
    @Override N draw() {
        JSONObject s = d("scen"), ch = s.optJSONObject("chal"); JSONArray b = s.optJSONArray("built"), own = s.optJSONArray("own"); if (b == null || ch == null) return N.col();
        if (code == 0) code = ch.optLong("code");
        N c = N.col(Ui.card(N.row(Ui.head("Random challenge").flex(1), N.text("No. " + ch.optLong("code"), Ui.B, Ui.dim)), body(ch).top(8), N.row(Ui.quiet("Another one", () -> { code = 100000 + (code * 48271 + 7919) % 900000; refresh(); }).flex(1), Ui.button("Play", Ui.hi, () -> start(a, "chal " + ch.optLong("code"))).height(48).flex(1).left(8)).top(14)));
        for (int i = 0; i < b.length(); i++) {
            JSONObject x = b.optJSONObject(i); int k = i, tried = x.optInt("rt"), won = x.optInt("rw");
            c.add(Ui.card(Ui.head(x.optString("title")), N.text(x.optString("text"), Ui.B, Ui.dim).top(8), tried > 0 ? N.text(won > 0 ? "Won " + won + " of " + tried : "Tried " + tried + (tried == 1 ? " time" : " times"), Ui.S, won > 0 ? Ui.up : Ui.dim).bold().top(8) : null,
                    N.row(Ui.quiet("Make my own", () -> a.game.act("edit 1 " + k, j -> a.push(new Forms.Editor(a)))).flex(1), Ui.button("Play", Ui.hi, () -> start(a, "scn " + k)).height(48).flex(1).left(8)).top(14)));
        }
        c.add(Ui.section("Yours"));
        for (int i = 0; own != null && i < own.length(); i++) {
            JSONObject x = own.optJSONObject(i); int k = x.optInt("k");
            c.add(Ui.card(N.row(Ui.head(x.optString("name")).lines(1).flex(1), Ui.iconButton("close", Ui.dim, "Delete", () -> a.confirm("Delete " + x.optString("name") + "?", "This cannot be undone.", "Delete", () -> a.act("customdel " + k)))), body(x), N.row(Ui.quiet("Edit", () -> a.game.act("edit 2 " + k, j -> a.push(new Forms.Editor(a)))).flex(1), Ui.button("Play", Ui.hi, () -> start(a, "custom " + k)).height(48).flex(1).left(8)).top(14)));
        }
        return c.add(N.col(Ui.quiet("Create a new scenario", () -> a.game.act("edit 0", j -> a.push(new Forms.Editor(a))))).pad(12, 12));
    }
}

/** The title screen. */
final class HomePage extends Page {
    HomePage(MainActivity a) { super(a); }
    @Override String[] asks() { return new String[] { "saves" }; }
    @Override N draw() {
        JSONArray r = d("saves").optJSONArray("rows"); JSONArray x = r == null ? null : r.optJSONArray(0); boolean on = x != null && x.optInt(1) == 1;
        N c = N.col(N.view(Logo.class, Logo::new, v -> v.invalidate()).height(210).margin(0, 24, 0, 0), N.text("PicoMarket", 42, Ui.fg).bold().center().top(8), N.text("Your money, a living market", 16, Ui.dim).center().top(6).margin(0, 6, 0, 26));
        if (on) c.add(N.row(N.col(N.text("Continue", 20, Ui.on(Ui.hi)).bold(), N.text(x.optString(3) + " on day " + x.optInt(2), Ui.B, Ui.on(Ui.hi)).top(4)).flex(1), Ui.icon("play", Ui.on(Ui.hi), 28)).pad(20, 18).bg(Ui.hi, 18).margin(20, 0, 20, 0).on(() -> a.act("load 0", ok -> { if (ok) a.enter(); })));
        N fresh = on ? Ui.quiet("New game", () -> a.push(new Forms.NewGame(a))).height(56) : Ui.button("New game", Ui.hi, () -> a.push(new Forms.NewGame(a))).height(60);
        return c.add(fresh.margin(20, 12, 20, 0), Ui.quiet("Scenarios and challenges", () -> a.push(new ScenarioPage(a))).height(56).margin(20, 12, 20, 0),
                N.row(Ui.quiet("Saves", () -> a.push(new SavesPage(a))).flex(1), Ui.quiet("Settings", () -> a.push(new Forms.Settings(a))).flex(1).left(10), Ui.quiet("Help", () -> a.push(new HelpPage(a))).flex(1).left(10)).margin(20, 12, 20, 0));
    }

    /** A run of candles, rising. */
    static final class Logo extends android.view.View {
        private final android.graphics.Paint p = new android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG);
        private static final float[] O = { .16f, .30f, .24f, .40f, .34f, .30f, .48f, .60f, .54f, .72f }, C = { .30f, .24f, .40f, .34f, .30f, .48f, .60f, .54f, .72f, .88f };
        Logo(android.content.Context c) { super(c); setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO); }
        @Override protected void onDraw(android.graphics.Canvas c) {
            float w = Math.min(getWidth() - Ui.dp(40), Ui.dp(420)), x0 = (getWidth() - w) / 2, h = getHeight(), s = w / O.length;
            for (int i = 0; i < O.length; i++) {
                float x = x0 + s * (i + .5f), a = h * (1 - Math.max(O[i], C[i])), b = h * (1 - Math.min(O[i], C[i]));
                p.setColor(i == O.length - 1 ? Ui.hi : C[i] >= O[i] ? Ui.up : Ui.dn); p.setStrokeWidth(Ui.dp(2));
                c.drawLine(x, a - h * .07f, x, b + h * .06f, p);
                c.drawRoundRect(x - s * .3f, a, x + s * .3f, Math.max(b, a + Ui.dp(4)), Ui.dp(3), Ui.dp(3), p);
            }
        }
    }
}
