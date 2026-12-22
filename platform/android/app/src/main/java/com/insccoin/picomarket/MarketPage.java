package com.insccoin.picomarket;

import android.content.Context;
import android.view.View;
import android.view.ViewGroup;
import android.widget.BaseAdapter;
import android.widget.FrameLayout;
import android.widget.ListView;

import org.json.JSONArray;

/** Everything you can trade, as a list or a heatmap. */
final class MarketPage extends Page {
    static final String[] SORTS = { "Listed order", "Today's change", "20-day change", "Money traded", "Size", "Price" };
    private int filter, sort;
    private boolean rev, heat;
    private ListView list;
    private Charts.Heat map;
    private JSONArray rows = new JSONArray();

    MarketPage(MainActivity a) { super(a); }

    @Override String[] asks() { return new String[] { heat ? "heat " + filter : "market " + filter + " " + sort + " " + (rev ? 1 : 0) }; }
    @Override N draw() { return null; }

    @Override N head() {
        String[] names = { "All", "Stocks", "Crypto", "Bonds", "Funds", "Watchlist" };
        N chips = N.row();
        for (int i = 0; i < names.length; i++) {
            if (i == 2 && !a.allows("crypto") || i == 3 && !a.allows("bonds") || i == 4 && !a.allows("etfs")) continue;
            int x = i;
            chips.add(Ui.chip(names[i], i == filter, () -> { filter = x; list.setSelection(0); refresh(); }));
        }
        double pc = d("market").optDouble("pc", 0);
        return N.col(N.hscroll(chips).pad(12, 2),
                N.row(heat ? N.text("Size is value, colour is today's move", Ui.S, Ui.dim).flex(1)
                                : N.row(Ui.icon("sort", Ui.dim, 18), N.text(SORTS[sort] + (sort == 0 ? "" : rev ? ", lowest first" : ", highest first"), 14, Ui.fg).bold().left(8)).bg(0, 10).pad(4, 10).flex(1).on(() -> a.sheet(new Sorter())),
                        heat ? null : N.text("Market " + Ui.pct(pc), 14, Ui.tone(pc)).bold(),
                        Ui.iconButton(heat ? "list" : "heat", Ui.fg, heat ? "Show as a list" : "Show as a heatmap", () -> { heat = !heat; refresh(); })).pad(14, 0));
    }

    @Override View fixed(Context c) {
        FrameLayout f = new FrameLayout(c);
        list = new ListView(c);
        list.setDivider(null);
        list.setSelector(android.R.color.transparent);
        list.setVerticalScrollBarEnabled(false);
        list.setAdapter(adapter);
        map = new Charts.Heat(c);
        f.addView(list, new FrameLayout.LayoutParams(-1, -1));
        FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(-1, -1);
        p.setMargins(Ui.dp(6), 0, Ui.dp(6), Ui.dp(6));
        f.addView(map, p);
        return f;
    }
    @Override void drawn() {
        list.setVisibility(heat ? View.GONE : View.VISIBLE);
        map.setVisibility(heat ? View.VISIBLE : View.GONE);
        if (heat) { map.set(d("heat").optJSONArray("rows"), a::asset); return; }
        JSONArray r = d("market").optJSONArray("rows");
        rows = r == null ? new JSONArray() : r;
        adapter.notifyDataSetChanged();
    }

    private final BaseAdapter adapter = new BaseAdapter() {
        @Override public int getCount() { return rows.length() == 0 && has("market") ? 1 : rows.length(); }
        @Override public Object getItem(int i) { return rows.optJSONArray(i); }
        @Override public long getItemId(int i) { return i; }
        @Override public View getView(int i, View v, ViewGroup parent) {
            FrameLayout f = v instanceof FrameLayout ? (FrameLayout) v : new FrameLayout(a);
            JSONArray r = rows.optJSONArray(i);
            if (r == null) (filter == 5 ? Ui.empty("Nothing on your watchlist", "Open anything and tap its star to keep an eye on it here.") : Ui.empty("Nothing here", "This world has none of these.")).show(f);
            else row(r).show(f);
            return f;
        }
    };
    private N row(JSONArray r) {
        int id = r.optInt(0), halt = r.optInt(7); double dc = r.optDouble(5); String q = r.optString(6);
        N name = N.row(N.text(r.optString(1), 16, Ui.fg).bold(), halt == 0 ? null : N.text(halt == 1 ? "Halted" : "In trouble", 11, Ui.warn).bold().left(8));
        return N.row(N.col().width(3).height(34).bg(Ui.kind(r.optInt(3)), 2),
                N.col(name, N.text(q.isEmpty() ? r.optString(2) : "You hold " + q, Ui.S, q.isEmpty() ? Ui.dim : Ui.hi).lines(1).top(4)).flex(1).left(12),
                N.view(Charts.Spark.class, Charts.Spark::new, s -> s.set(r.optJSONArray(8))).width(64).height(34).left(8),
                N.col(N.text(r.optString(4), 16, Ui.fg).bold().right().lines(1), N.text(Ui.pct(dc), 14, Ui.tone(dc)).bold().right().top(4)).width(98).left(8))
                .pad(16, 0).height(68).bg(0, 0).on(() -> a.asset(id)).says(r.optString(1) + ", " + r.optString(2) + ", " + r.optString(4) + ", " + Ui.pct(dc));
    }

    private final class Sorter extends Sheets.Base {
        Sorter() { super(MarketPage.this.a); }
        @Override String[] asks() { return new String[0]; }
        @Override N draw() {
            N c = N.col(Ui.head("Sort by").margin(20, 0, 20, 8));
            for (int i = 0; i < SORTS.length; i++) {
                int x = i;
                c.add(N.row(N.text(SORTS[i], 16, i == sort ? Ui.hi : Ui.fg).bold().flex(1), i == sort && i > 0 ? N.text(rev ? "Lowest first" : "Highest first", Ui.S, Ui.dim) : null).height(52).pad(20, 0).bg(0, 0).on(() -> {
                    if (x == sort && x > 0) rev = !rev; else { sort = x; rev = false; }
                    this.a.closeSheet(); list.setSelection(0); MarketPage.this.refresh();
                }));
            }
            return c.add(Ui.small("Tap the selected one again to flip the order.").margin(20, 8, 20, 0));
        }
    }
}
