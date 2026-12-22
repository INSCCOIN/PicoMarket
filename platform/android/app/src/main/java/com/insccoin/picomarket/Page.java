package com.insccoin.picomarket;

import android.content.Context;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import org.json.JSONObject;

import java.util.HashMap;
import java.util.Map;

/** One screen: the questions it asks the game, and how to draw the answers. */
abstract class Page {
    final MainActivity a;
    private final Map<String, JSONObject> data = new HashMap<>();
    private FrameLayout top, body, foot;
    private View root;
    private int waiting;
    private boolean again;

    Page(MainActivity a) { this.a = a; }

    String title() { return ""; }
    /** What to ask on every change. The first word is the key for {@link #d}. */
    abstract String[] asks();
    abstract N draw();
    /** Stays put above the scrolling part, and below it. */
    N head() { return null; }
    N foot() { return null; }
    /** A fixed view instead of the scrolling body (the market list, the heatmap). */
    View fixed(Context c) { return null; }
    void drawn() {}

    final JSONObject d(String key) { JSONObject j = data.get(key); return j == null ? new JSONObject() : j; }
    final boolean has(String key) { return data.containsKey(key); }

    final View view() {
        if (root != null) return root;
        LinearLayout l = new LinearLayout(a) {
            /** In a sheet the middle scrolls, so the button below it never leaves the screen. */
            @Override protected void onMeasure(int w, int h) {
                if (isSheet() && MeasureSpec.getMode(h) != MeasureSpec.UNSPECIFIED && getChildCount() == 3) {
                    int any = MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED);
                    View s = getChildAt(1);
                    top.measure(w, any); foot.measure(w, any);
                    s.measure(w, MeasureSpec.makeMeasureSpec(Math.max(0, MeasureSpec.getSize(h) - top.getMeasuredHeight() - foot.getMeasuredHeight()), MeasureSpec.AT_MOST));
                    s.getLayoutParams().height = s.getMeasuredHeight();
                }
                super.onMeasure(w, h);
            }
        };
        l.setOrientation(LinearLayout.VERTICAL);
        top = new FrameLayout(a); body = new FrameLayout(a); foot = new FrameLayout(a);
        l.addView(top, new LinearLayout.LayoutParams(-1, -2));
        View f = fixed(a);
        if (f != null) l.addView(f, new LinearLayout.LayoutParams(-1, 0, 1));
        else {
            ScrollView s = new ScrollView(a);
            s.setVerticalScrollBarEnabled(false);
            s.setClipToPadding(false);
            s.setPadding(0, 0, 0, Ui.dp(20));
            s.addView(body, new FrameLayout.LayoutParams(-1, -2));
            l.addView(s, isSheet() ? new LinearLayout.LayoutParams(-1, -2) : new LinearLayout.LayoutParams(-1, 0, 1));
        }
        l.addView(foot, new LinearLayout.LayoutParams(-1, -2));
        root = l;
        return root;
    }
    boolean isSheet() { return false; }

    /** Asks again; answers still on their way are waited for, not piled up. */
    final void refresh() {
        String[] q = asks();
        if (q.length == 0) { redraw(); return; }
        if (waiting > 0) { again = true; return; }
        waiting = q.length;
        for (String s : q) a.game.ask(s, j -> {
            data.put(s.split(" ")[0], j);
            if (--waiting > 0) return;
            redraw();
            if (again) { again = false; refresh(); }
        });
    }
    final void redraw() {
        if (root == null) return;
        put(head(), top);
        if (body.getParent() != null) put(draw(), body);
        put(foot(), foot);
        drawn();
        a.titled(this);
    }
    private static void put(N n, FrameLayout f) { if (n == null) f.removeAllViews(); else n.show(f); }
    /** New colours: throw the old views away. */
    final void forget() { root = null; }
}
