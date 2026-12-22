package com.insccoin.picomarket;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;
import java.util.Objects;
import java.util.function.Consumer;
import java.util.function.Function;

/**
 * A description of a piece of screen. Screens return a fresh tree whenever
 * the game moves; {@link #show} changes only the views that differ, so
 * scrolling, sliders and presses are never interrupted.
 */
final class N {
    static final int COL = 0, ROW = 1, TEXT = 2, VIEW = 3, HSCROLL = 4;
    private static final int WRAP = -2, FILL = -1;

    final int type;
    private CharSequence text = "";
    private float size = 15, weight, alpha = 1;
    private int color, lines, align = Gravity.START;
    private boolean bold, hasBg, hold, off;
    private int bg, radius, stroke;
    private int pl, pt, pr, pb, ml, mt, mr, mb;
    private int w = Integer.MIN_VALUE, h = WRAP, minH;
    private int grav = -1;
    private Runnable click;
    private String says;
    private Object kind;
    private Function<Context, View> make;
    private Consumer<View> bind;
    private final List<N> kids = new ArrayList<>();

    private N(int type) { this.type = type; }

    static N col(N... k) { return new N(COL).add(k); }
    static N row(N... k) { return new N(ROW).add(k); }
    static N hscroll(N... k) { return new N(HSCROLL).add(row(k)); }
    static N text(CharSequence s, float size, int color) { N n = new N(TEXT); n.text = s; n.size = size; n.color = color; return n; }
    static <V extends View> N view(Class<V> kind, Function<Context, V> make, Consumer<V> bind) {
        N n = new N(VIEW);
        n.kind = kind;
        n.make = make::apply;
        n.bind = v -> bind.accept(kind.cast(v));
        return n;
    }
    static N gap(float dp) { return col().height(dp).width(dp); }

    N add(N... k) { for (N n : k) if (n != null) kids.add(n); return this; }
    N bold() { bold = true; return this; }
    N lines(int n) { lines = n; return this; }
    N right() { align = Gravity.END; return this; }
    N center() { align = Gravity.CENTER; if (type != TEXT) grav = Gravity.CENTER; return this; }
    /** Children against the right edge. */
    N gravEnd() { grav = Gravity.END; return this; }
    N mid() { grav = Gravity.CENTER_VERTICAL; return this; }
    N bg(int c, float r) { hasBg = true; bg = c; radius = Ui.dp(r); return this; }
    N stroke(int c) { stroke = c; hasBg = true; return this; }
    N pad(float x, float y) { pl = pr = Ui.dp(x); pt = pb = Ui.dp(y); return this; }
    N margin(float l, float t, float r, float b) { ml = Ui.dp(l); mt = Ui.dp(t); mr = Ui.dp(r); mb = Ui.dp(b); return this; }
    N top(float t) { mt = Ui.dp(t); return this; }
    N left(float l) { ml = Ui.dp(l); return this; }
    N flex(float f) { weight = f; return this; }
    N width(float d) { w = d == WRAP ? WRAP : d < 0 ? FILL : Ui.dp(d); return this; }
    N height(float d) { h = d < 0 ? FILL : Ui.dp(d); return this; }
    N minHeight(float d) { minH = Ui.dp(d); return this; }
    N alpha(float a) { alpha = a; return this; }
    N on(Runnable r) { click = r; return this; }
    N hold() { hold = true; return this; }
    N says(String s) { says = s; return this; }
    N off(boolean b) { off = b; return this; }

    /** Puts this tree into a host, reusing what is already there. */
    void show(ViewGroup host) {
        View old = host.getChildCount() > 0 ? host.getChildAt(0) : null;
        View v = patch(host.getContext(), old);
        if (v != old) {
            host.removeAllViews();
            host.addView(v, new ViewGroup.LayoutParams(FILL, h));
        }
    }

    private boolean fits(View v) {
        if (v == null || !(v.getTag() instanceof N)) return false;
        N o = (N) v.getTag();
        return o.type == type && Objects.equals(o.kind, kind);
    }

    View patch(Context c, View v) {
        N old = fits(v) ? (N) v.getTag() : null;
        if (old == null) v = create(c);
        v.setTag(this);
        style(v, old);
        if (type == TEXT) {
            TextView t = (TextView) v;
            if (old == null || !TextUtils.equals(old.text, text)) t.setText(text);
            if (old == null || old.size != size) t.setTextSize(size);
            if (old == null || old.color != color) t.setTextColor(color);
            if (old == null || old.bold != bold) t.setTypeface(Typeface.create(bold ? "sans-serif-medium" : "sans-serif", Typeface.NORMAL));
            if (old == null || old.align != align) t.setGravity(align == Gravity.CENTER ? Gravity.CENTER : align | Gravity.CENTER_VERTICAL);
            if (old == null || old.lines != lines) {
                t.setMaxLines(lines > 0 ? lines : Integer.MAX_VALUE);
                t.setEllipsize(lines > 0 ? TextUtils.TruncateAt.END : null);
            }
        } else if (type == VIEW) {
            bind.accept(v);
        } else {
            ViewGroup g = (ViewGroup) v;
            if (type != HSCROLL) {
                int gr = grav >= 0 ? grav : hugs() ? Gravity.END : type == ROW ? Gravity.CENTER_VERTICAL : Gravity.TOP;
                if (old == null || (old.grav >= 0 ? old.grav : gr) != gr || old.grav != grav) ((LinearLayout) g).setGravity(gr);
            }
            for (int i = 0; i < kids.size(); i++) {
                View had = i < g.getChildCount() ? g.getChildAt(i) : null;
                N kid = kids.get(i);
                View now = kid.patch(c, had);
                if (now != had) {
                    if (had != null) g.removeViewAt(i);
                    g.addView(now, i, kid.params(type, hugs()));
                } else if (!kid.sameParams((N) now.getTag(R.id.laid))) now.setLayoutParams(kid.params(type, hugs()));
                now.setTag(R.id.laid, kid);
            }
            while (g.getChildCount() > kids.size()) g.removeViewAt(g.getChildCount() - 1);
        }
        return v;
    }

    private boolean hugs() { return type == COL && w == WRAP; }
    private boolean sameParams(N o) {
        return o != null && o.w == w && o.h == h && o.weight == weight && o.ml == ml && o.mt == mt && o.mr == mr && o.mb == mb;
    }
    private ViewGroup.LayoutParams params(int parent, boolean hug) {
        if (parent == HSCROLL) return new HorizontalScrollView.LayoutParams(WRAP, WRAP);
        int ww = w != Integer.MIN_VALUE ? w : parent == COL && !hug ? FILL : WRAP, hh = h;
        if (weight > 0) { if (parent == ROW) ww = 0; else hh = 0; }
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(ww, hh, weight);
        p.setMargins(ml, mt, mr, mb);
        return p;
    }

    private View create(Context c) {
        View v;
        if (type == TEXT) {
            TextView t = new TextView(c);
            t.setIncludeFontPadding(false);
            t.setFontFeatureSettings("tnum");
            t.setLineSpacing(Ui.dp(3), 1);
            v = t;
        } else if (type == VIEW) v = make.apply(c);
        else if (type == HSCROLL) {
            HorizontalScrollView s = new HorizontalScrollView(c);
            s.setHorizontalScrollBarEnabled(false);
            s.setClipToPadding(false);
            v = s;
        } else {
            LinearLayout l = new LinearLayout(c);
            l.setOrientation(type == COL ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
            l.setBaselineAligned(false);
            v = l;
        }
        return v;
    }

    private void style(View v, N old) {
        boolean tap = click != null && !off;
        if (old == null ? hasBg || tap : old.hasBg != hasBg || old.bg != bg || old.radius != radius || old.stroke != stroke || (old.click != null && !old.off) != tap)
            v.setBackground(back(tap));
        if (type != VIEW && (old == null || old.pl != pl || old.pt != pt || old.pr != pr || old.pb != pb)) v.setPadding(pl, pt, pr, pb);
        if (old == null || old.minH != minH) v.setMinimumHeight(minH);
        float al = off ? 0.35f : alpha;
        if (v.getAlpha() != al) v.setAlpha(al);
        if (old == null || !Objects.equals(old.says, says)) v.setContentDescription(says);
        if (type == VIEW && click == null) return;
        if (old == null || (old.click != null && !old.off) != tap || old.hold != hold) {
            if (tap) {
                v.setOnClickListener(x -> {
                    N n = (N) x.getTag();
                    if (n.click == null || n.off) return;
                    x.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
                    n.click.run();
                });
                v.setOnTouchListener(hold ? new Repeat() : null);
            } else {
                v.setOnClickListener(null);
                v.setOnTouchListener(null);
                v.setClickable(false);
            }
        }
    }
    private Drawable back(boolean tap) {
        GradientDrawable g = null;
        if (hasBg) {
            g = new GradientDrawable();
            g.setColor(bg);
            g.setCornerRadius(radius);
            if (stroke != 0) g.setStroke(Math.max(1, Ui.dp(1)), stroke);
        }
        if (!tap) return g;
        GradientDrawable mask = new GradientDrawable();
        mask.setColor(0xFFFFFFFF);
        mask.setCornerRadius(radius);
        return new RippleDrawable(ColorStateList.valueOf((Ui.fg & 0xFFFFFF) | 0x22000000), g, mask);
    }

    /** Held down, a stepper keeps stepping, faster and faster. */
    private static final class Repeat implements View.OnTouchListener, Runnable {
        private View v;
        private int n;
        @Override public void run() {
            if (v == null || !v.isAttachedToWindow() || !v.isPressed()) return;
            n++;
            v.callOnClick();
            v.postDelayed(this, n < 6 ? 130 : 55);
        }
        @Override public boolean onTouch(View x, MotionEvent e) {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { v = x; n = 0; x.removeCallbacks(this); x.postDelayed(this, 420); }
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) {
                x.removeCallbacks(this);
                v = null;
                if (n > 0) { x.setPressed(false); return true; }     // the repeats were the click
            }
            return false;
        }
    }
}
