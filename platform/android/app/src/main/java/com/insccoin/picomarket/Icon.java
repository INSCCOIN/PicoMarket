package com.insccoin.picomarket;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;

/** Line icons on a 24-unit grid. */
final class Icon extends View {
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private String name = "";
    private int color;

    Icon(Context c) { super(c); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND); setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO); }
    void set(String n, int c) { if (!n.equals(name) || c != color) { name = n; color = c; invalidate(); } }

    private void l(Canvas c, float... v) { for (int i = 0; i + 3 < v.length; i += 4) c.drawLine(v[i], v[i + 1], v[i + 2], v[i + 3], p); }
    private void poly(Canvas c, boolean fill, float... v) {
        path.reset(); path.moveTo(v[0], v[1]);
        for (int i = 2; i < v.length; i += 2) path.lineTo(v[i], v[i + 1]);
        path.close();
        p.setStyle(fill ? Paint.Style.FILL_AND_STROKE : Paint.Style.STROKE);
        c.drawPath(path, p);
        p.setStyle(Paint.Style.STROKE);
    }
    @Override protected void onDraw(Canvas c) {
        float k = Math.min(getWidth(), getHeight()) / 24f;
        c.save(); c.scale(k, k);
        p.setColor(color); p.setStrokeWidth(2); p.setStyle(Paint.Style.STROKE);
        switch (name) {
            case "market": l(c, 6, 4, 6, 20, 12, 3, 12, 17, 18, 7, 18, 21); p.setStyle(Paint.Style.FILL_AND_STROKE); c.drawRect(4.5f, 8, 7.5f, 15, p); c.drawRect(10.5f, 6, 13.5f, 12, p); c.drawRect(16.5f, 11, 19.5f, 17, p); break;
            case "me": c.drawArc(3, 4, 20, 21, -80, 340, false, p); l(c, 11.5f, 12.5f, 11.5f, 4, 11.5f, 12.5f, 19, 9); break;
            case "world": c.drawCircle(12, 12, 9, p); c.drawOval(8, 3, 16, 21, p); l(c, 3, 12, 21, 12); break;
            case "bank": poly(c, false, 3, 9, 12, 3.5f, 21, 9); l(c, 6, 12, 6, 17, 12, 12, 12, 17, 18, 12, 18, 17, 3.5f, 20.5f, 20.5f, 20.5f); break;
            case "more": for (int i = 0; i < 4; i++) c.drawRoundRect(4 + (i & 1) * 9, 4 + (i >> 1) * 9, 11 + (i & 1) * 9, 11 + (i >> 1) * 9, 2, 2, p); break;
            case "play": poly(c, true, 8, 5.5f, 18.5f, 12, 8, 18.5f); break;
            case "pause": p.setStrokeWidth(4); l(c, 8.5f, 6.5f, 8.5f, 17.5f, 15.5f, 6.5f, 15.5f, 17.5f); break;
            case "back": l(c, 20, 12, 5, 12, 5, 12, 11, 6, 5, 12, 11, 18); break;
            case "close": l(c, 6, 6, 18, 18, 18, 6, 6, 18); break;
            case "plus": l(c, 12, 5, 12, 19, 5, 12, 19, 12); break;
            case "minus": l(c, 5, 12, 19, 12); break;
            case "next": l(c, 9, 6, 15, 12, 15, 12, 9, 18); break;
            case "down": l(c, 6, 9, 12, 15, 12, 15, 18, 9); break;
            case "star": case "starred": {
                float[] v = new float[20];
                for (int i = 0; i < 10; i++) { double a = Math.PI * i / 5 - Math.PI / 2; float r = i % 2 == 0 ? 9 : 4; v[2 * i] = 12 + (float) Math.cos(a) * r; v[2 * i + 1] = 12.5f + (float) Math.sin(a) * r; }
                poly(c, name.equals("starred"), v); break;
            }
            case "bell": path.reset(); path.moveTo(5, 17); path.cubicTo(8, 14, 5, 5, 12, 5); path.cubicTo(19, 5, 16, 14, 19, 17); path.close(); c.drawPath(path, p); l(c, 10.5f, 20.5f, 13.5f, 20.5f, 12, 3, 12, 5); break;
            case "list": l(c, 4, 6, 20, 6, 4, 12, 20, 12, 4, 18, 20, 18); break;
            case "heat": c.drawRect(3.5f, 4, 13, 20, p); c.drawRect(13, 4, 20.5f, 11, p); c.drawRect(13, 11, 20.5f, 20, p); break;
            case "sort": l(c, 4, 7, 20, 7, 7, 12, 17, 12, 10, 17, 14, 17); break;
            case "dice": c.drawRoundRect(4, 4, 20, 20, 4, 4, p); p.setStrokeWidth(3); l(c, 8.5f, 8.5f, 8.5f, 8.5f, 12, 12, 12, 12, 15.5f, 15.5f, 15.5f, 15.5f); break;
            default: break;
        }
        c.restore();
    }
}
