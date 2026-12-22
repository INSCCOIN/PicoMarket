package com.insccoin.picomarket;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;
import java.util.function.IntConsumer;

final class Charts {
    private Charts() {}

    private static int fade(int color, int alpha) { return (color & 0xFFFFFF) | alpha << 24; }
    private static double[] nums(JSONArray a) {
        double[] v = new double[a == null ? 0 : a.length()];
        for (int i = 0; i < v.length; i++) v[i] = a.optDouble(i, 0);
        return v;
    }

    /** A tiny line for a list row. */
    static final class Spark extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private double[] v = {};
        Spark(Context c) { super(c); p.setStyle(Paint.Style.STROKE); p.setStrokeJoin(Paint.Join.ROUND); p.setStrokeCap(Paint.Cap.ROUND); }
        void set(JSONArray a) { v = nums(a); invalidate(); }
        @Override protected void onDraw(Canvas c) {
            if (v.length < 2) return;
            double lo = 1e300, hi = -1e300;
            for (double x : v) { lo = Math.min(lo, x); hi = Math.max(hi, x); }
            if (hi <= lo) { hi += 1; lo -= 1; }
            float m = Ui.dp(3), w = getWidth() - 2 * m, h = getHeight() - 2 * m;
            path.reset();
            for (int i = 0; i < v.length; i++) {
                float x = m + w * i / (v.length - 1), y = m + (float) ((hi - v[i]) / (hi - lo)) * h;
                if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
            }
            p.setStrokeWidth(Ui.dp(1.8f));
            p.setColor(v[v.length - 1] >= v[0] ? Ui.up : Ui.dn);
            c.drawPath(path, p);
        }
    }

    /** One to three series over the same days, filled when there is one. */
    static final class Line extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private double[][] v = {};
        private int[] col = {};
        private boolean fill;
        private String unit = "";
        Line(Context c) { super(c); }
        void set(String unit, boolean fill, int[] colors, JSONArray... s) {
            v = new double[s.length][];
            for (int i = 0; i < s.length; i++) v[i] = nums(s[i]);
            col = colors; this.fill = fill; this.unit = unit;
            invalidate();
        }
        @Override protected void onDraw(Canvas c) {
            double lo = 1e300, hi = -1e300;
            for (double[] s : v) for (double x : s) { lo = Math.min(lo, x); hi = Math.max(hi, x); }
            if (hi < lo) return;
            if (hi - lo < Math.abs(hi) * 1e-4) { double pad = Math.max(Math.abs(hi) * 0.002, 1e-9); hi += pad; lo -= pad; }
            float w = getWidth(), h = getHeight(), top = Ui.dp(6), bot = h - Ui.dp(6);
            p.setStyle(Paint.Style.STROKE); p.setShader(null); p.setStrokeWidth(1); p.setColor(fade(Ui.line, 150));
            for (int g = 0; g < 3; g++) { float y = top + (bot - top) * g / 2; c.drawLine(0, y, w, y, p); }
            for (int s = 0; s < v.length; s++) {
                if (v[s].length < 2) continue;
                path.reset();
                for (int i = 0; i < v[s].length; i++) {
                    float x = w * i / (v[s].length - 1), y = top + (float) ((hi - v[s][i]) / (hi - lo)) * (bot - top);
                    if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
                }
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Ui.dp(2)); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(col[s]);
                c.drawPath(path, p);
                if (fill) {
                    path.lineTo(w, h); path.lineTo(0, h); path.close();
                    p.setStyle(Paint.Style.FILL);
                    p.setShader(new LinearGradient(0, top, 0, h, fade(col[s], 70), fade(col[s], 0), Shader.TileMode.CLAMP));
                    c.drawPath(path, p); p.setShader(null);
                }
            }
            if (!unit.isEmpty()) {
                p.setStyle(Paint.Style.FILL); p.setTextSize(Ui.dp(11)); p.setColor(Ui.dim);
                c.drawText(String.format(java.util.Locale.US, "%.1f%s", hi, unit), Ui.dp(2), top + Ui.dp(12), p);
                c.drawText(String.format(java.util.Locale.US, "%.1f%s", lo, unit), Ui.dp(2), bot - Ui.dp(4), p);
            }
        }
    }

    /**
     * The price chart. Slide a finger along it to read any day; pinch to zoom,
     * and drag with two fingers to move back in time.
     */
    static final class Price extends View {
        interface Scrub { void at(JSONArray bar, double first); }
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private double[][] b = {};               // o h l c volume
        private JSONArray raw = new JSONArray(), marks;
        private double avg;
        private boolean candles;
        private float from, span = 1;            // the window, as shares of the bars loaded
        private String key = "";
        private int at = -1;
        private float dx, dy, pinch, mid;
        private boolean scrubbing;
        private Scrub scrub;
        Price(Context c) { super(c); setContentDescription(c.getString(R.string.chart)); }

        void set(String key, JSONObject d, boolean candles, Scrub scrub) {
            JSONArray a = d.optJSONArray("b");
            raw = a == null ? new JSONArray() : a;
            b = new double[raw.length()][];
            for (int i = 0; i < b.length; i++) b[i] = nums(raw.optJSONArray(i));
            marks = d.optJSONArray("marks"); avg = d.optDouble("avg", 0);
            this.candles = candles; this.scrub = scrub;
            if (!key.equals(this.key)) { this.key = key; from = 0; span = 1; at = -1; }
            invalidate();
        }
        private int first() { return Math.max(0, Math.round(from * b.length)); }
        private int count() { return Math.min(b.length - first(), Math.max(8, Math.round(span * b.length))); }

        @Override protected void onDraw(Canvas c) {
            int a = first(), n = count();
            if (b.length < 2 || n < 2) return;
            double lo = 1e300, hi = -1e300, vm = 0;
            for (int i = a; i < a + n; i++) { lo = Math.min(lo, candles ? b[i][2] : b[i][3]); hi = Math.max(hi, candles ? b[i][1] : b[i][3]); vm = Math.max(vm, b[i][4]); }
            if (hi <= lo) { hi = lo * 1.01 + 1e-9; lo *= 0.99; }
            double pad = (hi - lo) * 0.05; hi += pad; lo -= pad;
            float w = getWidth(), h = getHeight(), vh = h * 0.16f, ph = h - vh - Ui.dp(8), cw = w / n;
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(1); p.setColor(fade(Ui.line, 150)); p.setPathEffect(null);
            for (int g = 1; g < 4; g++) c.drawLine(0, ph * g / 4, w, ph * g / 4, p);
            boolean rose = b[a + n - 1][3] >= b[a][3];
            for (int i = 0; i < n; i++) {
                double[] q = b[a + i]; int col = q[3] >= q[0] ? Ui.up : Ui.dn;
                if (vm > 0 && q[4] > 0) { p.setStyle(Paint.Style.FILL); p.setColor(fade(col, 90)); float t = (float) (q[4] / vm) * vh; c.drawRect(i * cw + cw * 0.15f, h - t, (i + 1) * cw - cw * 0.15f, h, p); }
                if (!candles) continue;
                float x = (i + 0.5f) * cw, yo = y(q[0], lo, hi, ph), yc = y(q[3], lo, hi, ph);
                p.setColor(col); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Math.max(1, Math.min(cw * 0.14f, Ui.dp(2))));
                c.drawLine(x, y(q[1], lo, hi, ph), x, y(q[2], lo, hi, ph), p);
                p.setStyle(Paint.Style.FILL);
                float bw = Math.max(1, cw * 0.34f);
                c.drawRect(x - bw, Math.min(yo, yc), x + bw, Math.max(Math.max(yo, yc), Math.min(yo, yc) + 2), p);
            }
            if (!candles) {
                int col = rose ? Ui.up : Ui.dn;
                path.reset();
                for (int i = 0; i < n; i++) { float x = (i + 0.5f) * cw, yy = y(b[a + i][3], lo, hi, ph); if (i == 0) path.moveTo(x, yy); else path.lineTo(x, yy); }
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Ui.dp(2.2f)); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(col);
                c.drawPath(path, p);
                path.lineTo(w - cw / 2, ph); path.lineTo(cw / 2, ph); path.close();
                p.setStyle(Paint.Style.FILL); p.setShader(new LinearGradient(0, 0, 0, ph, fade(col, 64), fade(col, 0), Shader.TileMode.CLAMP));
                c.drawPath(path, p); p.setShader(null);
            }
            if (avg > lo && avg < hi) {
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Ui.dp(1.2f)); p.setColor(Ui.hi); p.setPathEffect(new DashPathEffect(new float[] { Ui.dp(6), Ui.dp(5) }, 0));
                float y = y(avg, lo, hi, ph); c.drawLine(0, y, w, y, p); p.setPathEffect(null);
                p.setStyle(Paint.Style.FILL); p.setTextSize(Ui.dp(11)); float tw = p.measureText("Your average"); p.setColor(Ui.bg); c.drawRoundRect(Ui.dp(2), y - Ui.dp(8), Ui.dp(10) + tw, y + Ui.dp(8), Ui.dp(4), Ui.dp(4), p); p.setColor(Ui.hi); c.drawText("Your average", Ui.dp(6), y + Ui.dp(4), p);
            }
            for (int k = 0; marks != null && k < marks.length(); k++) {
                JSONArray m = marks.optJSONArray(k); int i = m.optInt(0) - a; if (i < 0 || i >= n) continue;
                float x = (i + 0.5f) * cw, y = y(m.optDouble(2), lo, hi, ph);
                p.setStyle(Paint.Style.FILL); p.setColor(Ui.bg); c.drawCircle(x, y, Ui.dp(6), p);
                p.setColor(m.optInt(1) == 1 ? Ui.up : Ui.dn); c.drawCircle(x, y, Ui.dp(4), p);
            }
            if (at >= a && at < a + n) {
                float x = (at - a + 0.5f) * cw, y = y(b[at][3], lo, hi, ph);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Ui.dp(1)); p.setColor(fade(Ui.fg, 170)); c.drawLine(x, 0, x, h, p);
                p.setStyle(Paint.Style.FILL); p.setColor(Ui.fg); c.drawCircle(x, y, Ui.dp(5), p);
            }
        }
        private static float y(double v, double lo, double hi, float h) { return (float) ((hi - v) / (hi - lo)) * h; }

        private void scrubTo(float x) {
            if (b.length == 0) return;
            int i = first() + Math.max(0, Math.min(count() - 1, (int) (x / getWidth() * count())));
            if (i != at) { at = i; performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK); invalidate(); if (scrub != null) scrub.at(raw.optJSONArray(i), b[first()][3]); }
        }
        private void done() { scrubbing = false; pinch = 0; if (at >= 0) { at = -1; invalidate(); if (scrub != null) scrub.at(null, 0); } }

        @SuppressLint("ClickableViewAccessibility")
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (e.getPointerCount() >= 2) {
                getParent().requestDisallowInterceptTouchEvent(true);
                float d = Math.max(Ui.dp(20), Math.abs(e.getX(0) - e.getX(1))), m = (e.getX(0) + e.getX(1)) / 2;
                if (scrubbing || at >= 0) done();
                if (pinch > 0 && e.getActionMasked() == MotionEvent.ACTION_MOVE && b.length > 0) {
                    float min = Math.min(1, 10f / b.length), f = m / getWidth(), hold = from + span * f, s = Math.max(min, Math.min(1, span * pinch / d));
                    from = Math.max(0, Math.min(1 - s, hold - s * f - (m - mid) / getWidth() * s)); span = s;
                    invalidate();
                }
                pinch = d; mid = m;
                return true;
            }
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN: dx = e.getX(); dy = e.getY(); pinch = 0; scrubbing = false; postDelayed(press, 180); return true;
                case MotionEvent.ACTION_MOVE:
                    if (pinch > 0) return true;                  // one finger left of a pinch: wait for it to lift
                    float ax = Math.abs(e.getX() - dx), ay = Math.abs(e.getY() - dy);
                    if (!scrubbing && ax > ViewConfiguration.get(getContext()).getScaledTouchSlop() * 0.6f && ax > ay) start();
                    if (scrubbing) scrubTo(e.getX());
                    return true;
                default: removeCallbacks(press); done(); return true;
            }
        }
        private final Runnable press = () -> { if (pinch == 0) { start(); scrubTo(dx); } };
        private void start() { scrubbing = true; removeCallbacks(press); getParent().requestDisallowInterceptTouchEvent(true); }
        @Override protected void onDetachedFromWindow() { removeCallbacks(press); super.onDetachedFromWindow(); }
    }

    /** A bar split into coloured shares. */
    static final class Shares extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path clip = new Path();
        private double[] v = {}; private int[] col = {};
        Shares(Context c) { super(c); }
        void set(double[] v, int[] col) { this.v = v; this.col = col; invalidate(); }
        @Override protected void onDraw(Canvas c) {
            double sum = 0; for (double x : v) sum += Math.max(0, x);
            float w = getWidth(), h = getHeight(), x = 0;
            clip.reset(); clip.addRoundRect(0, 0, w, h, h / 2, h / 2, Path.Direction.CW); c.clipPath(clip);
            p.setColor(Ui.line); c.drawRect(0, 0, w, h, p);
            if (sum <= 0) return;
            for (int i = 0; i < v.length; i++) { float d = (float) (Math.max(0, v[i]) / sum) * w; p.setColor(col[i]); c.drawRect(x, 0, x + d, h, p); x += d; }
        }
    }

    /** Every asset as a tile: size is its value, colour is today's move. */
    static final class Heat extends View {
        private static final class T { int id; String tk, sec; double v, w; boolean mine; final RectF r = new RectF(); }
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final List<T> tiles = new ArrayList<>();
        private final List<T> groups = new ArrayList<>();
        private float dx, dy;
        private IntConsumer pick;
        Heat(Context c) { super(c); setContentDescription(c.getString(R.string.heatmap)); }
        void set(JSONArray rows, IntConsumer pick) {
            this.pick = pick; tiles.clear(); groups.clear();
            for (int i = 0; rows != null && i < rows.length(); i++) {
                JSONArray a = rows.optJSONArray(i); T t = new T();
                t.id = a.optInt(0); t.tk = a.optString(1); t.v = a.optDouble(2); if (Math.abs(t.v) < 0.00005) t.v = 0; t.w = Math.pow(Math.max(1e-6, a.optDouble(3)), 0.6); t.sec = a.optString(4); t.mine = a.optInt(5) == 1;
                tiles.add(t);
                T g = null; for (T x : groups) if (x.sec.equals(t.sec)) g = x;
                if (g == null) { g = new T(); g.sec = t.sec; groups.add(g); }
                g.w += t.w;
            }
            lay(); invalidate();
        }
        @Override protected void onSizeChanged(int w, int h, int ow, int oh) { lay(); }
        private void lay() {
            if (getWidth() == 0) return;
            square(groups, new RectF(0, 0, getWidth(), getHeight()));
            for (T g : groups) {
                List<T> in = new ArrayList<>(); for (T t : tiles) if (t.sec.equals(g.sec)) in.add(t);
                RectF r = new RectF(g.r); r.inset(Ui.dp(1.5f), Ui.dp(1.5f)); if (groups.size() > 1) r.top += Ui.dp(16);
                square(in, r);
            }
        }
        /** Squarified treemap: rows of tiles, each as close to square as it can be. */
        private static void square(List<T> in, RectF box) {
            List<T> a = new ArrayList<>(in); a.sort((x, y) -> Double.compare(y.w, x.w));
            double sum = 0; for (T t : a) sum += t.w;
            RectF r = new RectF(box); int i = 0;
            while (i < a.size() && r.width() > 0 && r.height() > 0) {
                boolean wide = r.width() >= r.height(); double side = wide ? r.height() : r.width(), area = (double) r.width() * r.height(), row = 0, worst = 1e300; int j = i;
                while (j < a.size()) {
                    double s = row + a.get(j).w, len = s / sum * area / side, big = a.get(i).w / s * side, small = a.get(j).w / s * side;
                    double w = Math.max(Math.max(len / small, small / len), Math.max(len / big, big / len));
                    if (j > i && w > worst) break;
                    worst = w; row = s; j++;
                }
                float len = (float) (row / sum * area / side), at = wide ? r.top : r.left;
                for (; i < j; i++) {
                    float d = (float) (a.get(i).w / row * side);
                    if (wide) a.get(i).r.set(r.left, at, r.left + len, at + d); else a.get(i).r.set(at, r.top, at + d, r.top + len);
                    at += d;
                }
                if (wide) r.left += len; else r.top += len;
                sum -= row;
            }
        }
        private static int mix(int a, int b, float t) {
            int o = 0xFF; for (int s = 16; s >= 0; s -= 8) o = o << 8 | Math.round((a >> s & 255) * (1 - t) + (b >> s & 255) * t); return o;
        }
        @Override protected void onDraw(Canvas c) {
            float in = Ui.dp(1), rad = Ui.dp(4);
            for (T t : tiles) {
                RectF r = t.r; float m = (float) Math.min(1, Math.abs(t.v) / 0.03);
                p.setStyle(Paint.Style.FILL); p.setColor(mix(Ui.panel, t.v >= 0 ? Ui.up : Ui.dn, t.v == 0 ? 0.06f : 0.18f + 0.6f * m));
                int back = p.getColor();
                c.drawRoundRect(r.left + in, r.top + in, r.right - in, r.bottom - in, rad, rad, p);
                if (t.mine) { p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Ui.dp(2)); p.setColor(Ui.hi); c.drawRoundRect(r.left + 2 * in, r.top + 2 * in, r.right - 2 * in, r.bottom - 2 * in, rad, rad, p); p.setStyle(Paint.Style.FILL); }
                float s = Math.min(Ui.dp(20), Math.min(r.width() / 3.6f, r.height() / 2.4f));
                if (s < Ui.dp(8)) continue;
                p.setTextAlign(Paint.Align.CENTER); p.setTextSize(s); p.setFakeBoldText(true); p.setColor(Ui.on(back));
                boolean two = r.height() > s * 2.8f;
                c.drawText(t.tk, r.centerX(), r.centerY() + (two ? 0 : s * 0.35f), p);
                p.setFakeBoldText(false);
                if (two) { p.setTextSize(s * 0.7f); c.drawText(Ui.pct(t.v), r.centerX(), r.centerY() + s * 0.95f, p); }
            }
            p.setTextAlign(Paint.Align.LEFT); p.setTextSize(Ui.dp(11)); p.setColor(Ui.dim);
            if (groups.size() > 1) for (T g : groups) { c.save(); c.clipRect(g.r); c.drawText(g.sec, g.r.left + Ui.dp(4), g.r.top + Ui.dp(13), p); c.restore(); }
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { dx = e.getX(); dy = e.getY(); }
            else if (e.getActionMasked() == MotionEvent.ACTION_UP && Math.hypot(e.getX() - dx, e.getY() - dy) < Ui.dp(12)) {
                for (T t : tiles) if (t.r.contains(dx, dy)) { performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY); performClick(); if (pick != null) pick.accept(t.id); break; }
            }
            return true;
        }
        @Override public boolean performClick() { return super.performClick(); }
    }
}
