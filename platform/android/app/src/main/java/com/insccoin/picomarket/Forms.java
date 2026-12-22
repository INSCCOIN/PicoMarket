package com.insccoin.picomarket;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Locale;

/** Lists of values to step through: settings, the scenario editor, the sandbox, a new game. */
final class Forms {
    private Forms() {}

    interface Step { void by(int id, int d); }
    /** rows: [id, type, label, value, hint]; type 0 heading, 1 stepper, 2 off, 3 on, 4 just text */
    static N rows(JSONArray r, Step s) {
        N c = N.col(), card = null;
        for (int i = 0; r != null && i < r.length(); i++) {
            JSONArray x = r.optJSONArray(i); int id = x.optInt(0), t = x.optInt(1); String l = x.optString(2), v = x.optString(3), h = x.optString(4);
            if (t == 0) { c.add(Ui.section(l)); card = null; continue; }
            boolean first = card == null;
            if (first) { card = N.col().bg(Ui.panel, 16).pad(16, 4).margin(12, 10, 12, 0); c.add(card); }
            if (!first) card.add(Ui.rule());
            N name = N.col(Ui.t(l), h.isEmpty() ? null : Ui.small(h).top(3));
            if (t == 2 || t == 3) card.add(N.row(name.flex(1), Ui.toggle(t == 3)).minHeight(56).bg(0, 8).on(() -> s.by(id, 1)).says(l + (t == 3 ? ", on" : ", off")));
            else if (t == 4) card.add(N.row(name.flex(1), N.text(v, Ui.B, Ui.fg).bold().right()).minHeight(56));
            else card.add(N.col(name, N.row(Ui.step("minus", l + ", less", () -> s.by(id, -1)), N.text(v, 16, Ui.fg).bold().center().lines(2).flex(1), Ui.step("plus", l + ", more", () -> s.by(id, 1))).top(8)).pad(0, 12));
        }
        return c;
    }

    static final class Settings extends Page {
        Settings(MainActivity a) { super(a); }
        @Override String title() { return "Settings"; }
        @Override String[] asks() { return new String[] { "settings" }; }
        @Override N draw() {
            return N.col(rows(d("settings").optJSONArray("rows"), (i, k) -> a.act("set " + i + " " + k, ok -> a.game.act("setsave", j -> {}))),
                    N.col(Ui.quiet("Back to normal settings", () -> a.confirm("Reset all settings?", "Your saved games are not touched.", "Reset", () -> a.act("defaults")))).pad(12, 18));
        }
    }

    static final class Editor extends Page {
        Editor(MainActivity a) { super(a); }
        @Override String title() { return "Your scenario"; }
        @Override String[] asks() { return new String[] { "editor" }; }
        @Override N draw() { return rows(d("editor").optJSONArray("rows"), (i, k) -> a.act("edstep " + i + " " + k)); }
        @Override N foot() { return N.col(Ui.rule(), N.row(Ui.quiet("Save", () -> a.act("edsave")).height(52).flex(1), Ui.button("Play", Ui.hi, () -> ScenarioPage.start(a, "edplay")).flex(1.4f).left(10)).pad(12, 10)); }
    }

    static final class Sandbox extends Page {
        private int group, cmd = -1; private String name = "";
        Sandbox(MainActivity a) { super(a); }
        @Override String title() { return "Sandbox"; }
        @Override String[] asks() { return cmd < 0 ? new String[] { "admin" } : new String[] { "admin", "admargs" }; }
        @Override N draw() {
            JSONArray g = d("admin").optJSONArray("groups"); if (g == null) return N.col();
            String[] n = new String[g.length()]; for (int i = 0; i < n.length; i++) n[i] = g.optJSONArray(i).optString(0);
            N c = N.col(Ui.small("Bend the world. A game where you use these no longer counts for scenario records.").margin(20, 0, 20, 10), Ui.chips(n, group, i -> { group = i; cmd = -1; refresh(); }));
            JSONArray k = g.optJSONArray(group).optJSONArray(1);
            for (int i = 0; k != null && i < k.length(); i++) {
                JSONArray x = k.optJSONArray(i); int id = x.optInt(0); boolean on = id == cmd;
                N card = N.col(N.row(N.text(x.optString(1), 16, on ? Ui.hi : Ui.fg).bold().flex(1), Ui.icon(on ? "down" : "next", Ui.dim, 18)).height(56).pad(16, 0).bg(0, 16).on(() -> { if (on) { cmd = -1; redraw(); } else { cmd = id; name = x.optString(1); a.game.act("admpick " + group + " " + id, j -> refresh()); } })).bg(Ui.panel, 16).margin(12, 8, 12, 0);
                if (on) {
                    JSONArray r = d("admargs").optJSONArray("rows");
                    for (int q = 0; r != null && q < r.length(); q++) { JSONArray y = r.optJSONArray(q); int f = y.optInt(0); card.add(N.col(Ui.small(y.optString(2)), N.row(Ui.step("minus", "Back", () -> step(f, -1)), N.text(y.optString(3), 17, Ui.fg).bold().center().flex(1), Ui.step("plus", "Forward", () -> step(f, 1))).top(6)).pad(16, 6)); }
                    card.add(N.col(Ui.button("Do it", Ui.mag, () -> a.act("admrun"))).pad(16, 12));
                }
                c.add(card);
            }
            return c;
        }
        private void step(int f, int k) { a.game.act("admstep " + f + " " + k, j -> refresh()); }
    }

    static final class NewGame extends Page {
        private long seed = -1; private int cash = 3, ns, nc, nb;
        private static final double[] CASH = { 1000, 5000, 10000, 25000, 50000, 100000, 250000, 500000, 1e6, 1e7, 1e8 };
        NewGame(MainActivity a) { super(a); }
        @Override String title() { return "New game"; }
        @Override String[] asks() { return seed < 0 ? new String[] { "new" } : new String[0]; }
        private static float at(int v, int max) { return (float) Math.pow((double) v / max, 0.5); }       // finer at the small end
        private static int from(float f, int max) { int v = (int) Math.round(max * Math.pow(f, 2)); return v > 100 ? v / 10 * 10 : v; }
        @Override N draw() {
            JSONObject n = d("new"); if (!has("new")) return N.col();
            if (seed < 0) { seed = n.optLong("seed"); ns = n.optInt("ns"); nc = n.optInt("nc"); nb = n.optInt("nb"); double c = n.optDouble("cash"); for (int i = 0; i < CASH.length; i++) if (CASH[i] <= c) cash = i; }
            int ms = n.optInt("mxs"), mc = n.optInt("mxc"), mb = n.optInt("mxb");
            return N.col(Ui.card(Ui.small("You start with"), N.text(Ui.money(CASH[cash]), 32, Ui.fg).bold().top(4), Ui.slider(cash / (CASH.length - 1f), Ui.hi, "Starting cash", f -> { cash = Math.round(f * (CASH.length - 1)); redraw(); })),
                    Ui.card(slide("Companies", ns, ms, v -> ns = v), slide("Crypto coins", nc, mc, v -> nc = v), slide("Rival funds", nb, mb, v -> nb = v), Ui.small("More of everything makes a busier world and uses more battery.").top(4)),
                    N.row(N.col(Ui.small("World number"), N.text(String.valueOf(seed), 20, Ui.fg).bold().top(3), Ui.small("The same number and sizes make the same world.").top(4)).flex(1), Ui.iconButton("dice", Ui.hi, "Another world", () -> { seed = (seed * 48271 + 11) % 1000000; redraw(); })).pad(16, 14).bg(Ui.panel, 16).margin(12, 10, 12, 0));
        }
        private N slide(String s, int v, int max, java.util.function.IntConsumer set) { return N.col(N.row(Ui.t(s).flex(1), N.text(String.valueOf(v), 18, Ui.fg).bold()), Ui.slider(at(v, max), Ui.hi, s, f -> { set.accept(from(f, max)); redraw(); })); }
        @Override N foot() { return N.col(Ui.rule(), N.col(Ui.button("Start", Ui.hi, () -> a.act(String.format(Locale.US, "new %d %.0f %d %d %d", seed, CASH[cash], ns, nc, nb), ok -> a.enter()))).pad(12, 10)); }
    }
}
