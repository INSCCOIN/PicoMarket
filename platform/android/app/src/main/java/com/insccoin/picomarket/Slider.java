package com.insccoin.picomarket;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.Bundle;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.accessibility.AccessibilityNodeInfo;

import java.util.function.Consumer;

/** 0 to 1, by dragging anywhere along it. */
final class Slider extends View {
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private float v, downX, downY;
    private int color, notch = -1;
    private boolean held;
    private Consumer<Float> change;

    Slider(Context c) { super(c); setFocusable(true); }

    void set(float value, int color, String says, Consumer<Float> change) {
        this.change = change;
        setContentDescription(says);
        float x = Math.max(0, Math.min(1, value));
        if (held || (x == v && color == this.color)) return;       // the finger is in charge while it is down
        v = x; this.color = color;
        invalidate();
    }

    @Override protected void onDraw(Canvas c) {
        float r = Ui.dp(12), y = getHeight() / 2f, a = r + Ui.dp(2), b = getWidth() - a, x = a + (b - a) * v;
        p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(Ui.dp(6));
        p.setColor(Ui.line); c.drawLine(a, y, b, y, p);
        p.setColor(color); if (v > 0) c.drawLine(a, y, x, y, p);
        p.setStyle(Paint.Style.FILL);
        if (held) { p.setAlpha(60); c.drawCircle(x, y, r * 1.7f, p); p.setAlpha(255); }
        c.drawCircle(x, y, r, p);
        p.setColor(Ui.panel); c.drawCircle(x, y, r * 0.42f, p);
    }

    private void move(float x) {
        float a = Ui.dp(14), n = Math.max(0, Math.min(1, (x - a) / Math.max(1, getWidth() - 2 * a)));
        int k = Math.round(n * 20);
        if (k != notch) { if (notch >= 0) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK); notch = k; }
        if (n == v) return;
        v = n; invalidate();
        if (change != null) change.accept(v);
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
        int slop = ViewConfiguration.get(getContext()).getScaledTouchSlop();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: downX = e.getX(); downY = e.getY(); notch = -1; return true;
            case MotionEvent.ACTION_MOVE:
                if (!held && Math.abs(e.getX() - downX) > slop / 2f && Math.abs(e.getX() - downX) >= Math.abs(e.getY() - downY)) {
                    held = true; getParent().requestDisallowInterceptTouchEvent(true);
                }
                if (held) move(e.getX());
                return true;
            case MotionEvent.ACTION_UP: move(e.getX()); held = false; invalidate(); performClick(); return true;
            case MotionEvent.ACTION_CANCEL: held = false; invalidate(); return true;
            default: return true;
        }
    }
    @Override public boolean performClick() { return super.performClick(); }

    @Override public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo i) {
        super.onInitializeAccessibilityNodeInfo(i);
        i.setClassName("android.widget.SeekBar");
        i.setRangeInfo(new AccessibilityNodeInfo.RangeInfo(AccessibilityNodeInfo.RangeInfo.RANGE_TYPE_PERCENT, 0, 100, v * 100));
        i.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD);
        i.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_BACKWARD);
    }
    @Override public boolean performAccessibilityAction(int action, Bundle args) {
        int d = action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD ? 1 : action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD ? -1 : 0;
        if (d == 0) return super.performAccessibilityAction(action, args);
        v = Math.max(0, Math.min(1, v + d * 0.05f));
        invalidate();
        if (change != null) change.accept(v);
        return true;
    }
}
