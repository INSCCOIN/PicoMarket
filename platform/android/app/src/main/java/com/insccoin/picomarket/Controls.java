package com.insccoin.picomarket;

import android.annotation.SuppressLint;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;

import java.util.ArrayList;
import java.util.List;

/**
 * Finger-sized buttons under (or beside) the game: the tabs, whatever keys the
 * open screen offers, the arrows, and the clock. Coloured by the game's theme.
 */
@SuppressLint("ViewConstructor")
final class Controls extends LinearLayout {
    interface Host { void keyboard(); void files(); }

    private static final String[] TABS = { "1", "Market", "2", "Asset", "3", "Me", "4", "World", "5", "Desk", "6", "Options", "7", "Bank", "0", "Saves" };
    private static final int REPEAT_FIRST = 380, REPEAT = 70;

    private final Game game;
    private final Host host;
    private final float dp;
    private final LinearLayout context;
    private final List<Button> all = new ArrayList<>(), extra = new ArrayList<>();
    private final Button[] tabs = new Button[8];
    private final List<View> inGame = new ArrayList<>(), roomy = new ArrayList<>();
    private Button clock, enter;
    private int[] col = { 0x0A0E14, 0x131A24, 0xE6EAF0, 0x8892A0, 0xFBBF24, 0x2E3744, 0x34D399, 0xF87171 };
    private int hub = -1;
    private boolean running;
    private String buttons = "";

    Controls(Context c, Game game, Host host, boolean side) {
        super(c);
        this.game = game;
        this.host = host;
        dp = c.getResources().getDisplayMetrics().density;
        setOrientation(VERTICAL);
        int pad = px(3);
        setPadding(pad, pad, pad, pad);

        LinearLayout r = null;
        for (int i = 0; i < 8; i++) {
            if (i == 0 || (side && i == 4)) { r = row(side); inGame.add(r); roomy.add(r); }
            int key = TABS[2 * i].charAt(0);
            tabs[i] = add(r, TABS[2 * i + 1], TABS[2 * i + 1], () -> game.tab(key));
            tabs[i].setTextSize(side ? 11 : 10);
        }

        HorizontalScrollView scroll = new HorizontalScrollView(c);
        scroll.setHorizontalScrollBarEnabled(false);
        scroll.setFillViewport(true);
        context = new LinearLayout(c);
        scroll.addView(context, new HorizontalScrollView.LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.MATCH_PARENT));
        addView(scroll, lp(side));

        r = row(side);
        Button up, down;
        if (side) {
            add(r, "Back", "Back", () -> game.key(Keys.ESC));
            up = add(r, "▲", "Up", () -> game.key(Keys.UP));
            enter = add(r, "OK", "OK", () -> game.key(Keys.ENTER));
            r = row(true);
            repeat(add(r, "◀", "Left", () -> game.key(Keys.LEFT)));
            down = add(r, "▼", "Down", () -> game.key(Keys.DOWN));
            repeat(add(r, "▶", "Right", () -> game.key(Keys.RIGHT)));
        } else {
            repeat(add(r, "◀", "Left", () -> game.key(Keys.LEFT)));
            up = add(r, "▲", "Up", () -> game.key(Keys.UP));
            down = add(r, "▼", "Down", () -> game.key(Keys.DOWN));
            repeat(add(r, "▶", "Right", () -> game.key(Keys.RIGHT)));
            enter = add(r, "OK", "OK", () -> game.key(Keys.ENTER));
            add(r, "Back", "Back", () -> game.key(Keys.ESC));
        }
        repeat(up);
        repeat(down);

        LinearLayout t = row(side);
        roomy.add(t);
        clock = add(t, "Play", "Start the clock", () -> game.global(' '));
        Button minus = add(t, "−", "Slower, or less", () -> game.key('-'));
        Button plus = add(t, "+", "Faster, or more", () -> game.key('+'));
        repeat(minus);
        repeat(plus);
        Button day = add(t, "+Day", "Next day", () -> game.global(Keys.F2));
        if (side) { t = row(true); roomy.add(t); }
        Button actions = add(t, "Do…", "Actions menu", () -> game.global(Keys.F12));
        Button menu = add(t, "Menu", "Main menu", () -> game.global('m'));
        add(t, "Abc", "Keyboard", host::keyboard);
        add(t, "Files", "Back up or import saves", host::files);
        inGame.add(clock);
        inGame.add(day);
        inGame.add(actions);
        inGame.add(menu);
        paint();
    }

    private int px(float d) { return Math.round(d * dp); }
    private LayoutParams lp(boolean side) { return side ? new LayoutParams(LayoutParams.MATCH_PARENT, 0, 1) : new LayoutParams(LayoutParams.MATCH_PARENT, px(46)); }
    private LinearLayout row(boolean side) {
        LinearLayout r = new LinearLayout(getContext());
        addView(r, lp(side));
        return r;
    }

    private Button button(String text, String says, Runnable run) {
        Button b = new Button(getContext(), null, 0);
        b.setText(text);
        b.setContentDescription(says);
        b.setAllCaps(false);
        b.setGravity(Gravity.CENTER);
        b.setTypeface(Typeface.MONOSPACE);
        b.setTextSize(13);
        b.setMaxLines(1);
        b.setPadding(px(2), 0, px(2), 0);
        b.setMinimumWidth(0);
        b.setMinWidth(0);
        b.setFocusable(false);                       // a hardware keyboard keeps talking to the game
        b.setOnClickListener(v -> { v.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY); run.run(); });
        return b;
    }
    private Button add(LinearLayout row, String text, String says, Runnable run) {
        Button b = button(text, says, run);
        LayoutParams p = new LayoutParams(0, LayoutParams.MATCH_PARENT, 1);
        p.setMargins(px(2), px(2), px(2), px(2));
        row.addView(b, p);
        all.add(b);
        return b;
    }

    /** Held down, it keeps pressing. */
    @SuppressLint("ClickableViewAccessibility")
    private void repeat(Button b) {
        Runnable again = new Runnable() {
            @Override public void run() { b.callOnClick(); b.setTag(Boolean.TRUE); b.postDelayed(this, REPEAT); }
        };
        b.setOnTouchListener((v, e) -> {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { b.setTag(null); b.postDelayed(again, REPEAT_FIRST); }
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) {
                b.removeCallbacks(again);
                if (b.getTag() != null) { b.setPressed(false); return true; }   // the repeats were the click
            }
            return false;
        });
        b.addOnAttachStateChangeListener(new OnAttachStateChangeListener() {
            @Override public void onViewAttachedToWindow(View v) {}
            @Override public void onViewDetachedFromWindow(View v) { b.removeCallbacks(again); }
        });
    }

    /** While the keyboard is up only the row of keys and the arrows stay. */
    void setKeyboardUp(boolean up) { for (View v : roomy) v.setVisibility(up ? GONE : VISIBLE); }

    void update(int hub, boolean running, int[] colours, String buttons) {
        boolean repaint = false;
        if (!java.util.Arrays.equals(col, colours)) { col = colours; repaint = true; }
        if (hub != this.hub || running != this.running) {
            this.hub = hub;
            this.running = running;
            clock.setText(running ? "Pause" : "Play");
            clock.setContentDescription(running ? "Pause the clock" : "Start the clock");
            for (View v : inGame) { v.setEnabled(hub != 0); v.setAlpha(hub != 0 ? 1 : 0.3f); }
            for (Button t : tabs) t.setEnabled(hub != 0);
            repaint = true;
        }
        if (!buttons.equals(this.buttons)) {
            this.buttons = buttons;
            context.removeAllViews();
            extra.clear();
            String ok = "OK";
            for (String line : buttons.split("\n")) {
                int tab = line.indexOf('\t');
                if (tab < 0) continue;
                int code = Integer.parseInt(line.substring(0, tab));
                String label = line.substring(tab + 1).trim();
                if (code == Keys.ENTER) { ok = label.length() <= 6 ? cap(label) : "OK"; continue; }
                if (code == '+' || code == '-') continue;        // below, always
                Button b = button(cap(label), label, () -> game.key(code));
                b.setPadding(px(12), 0, px(12), 0);
                LayoutParams p = new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.MATCH_PARENT);
                p.setMargins(px(2), px(2), px(2), px(2));
                b.setMinWidth(px(48));
                context.addView(b, p);
                b.setTag(code);
                extra.add(b);
            }
            enter.setText(ok);
            ((HorizontalScrollView) context.getParent()).scrollTo(0, 0);
            repaint = true;
        }
        if (repaint) paint();
    }
    private static String cap(String s) { return s.isEmpty() ? s : Character.toUpperCase(s.charAt(0)) + s.substring(1); }

    private void paint() {
        setBackgroundColor(rgb(0));
        for (Button b : all) style(b, rgb(1), rgb(2));
        for (int i = 0; i < 8; i++) {
            boolean on = TABS[2 * i].charAt(0) == hub;
            style(tabs[i], on ? rgb(4) : rgb(1), on ? rgb(0) : rgb(2));
        }
        style(enter, rgb(5), rgb(4));
        style(clock, rgb(1), running ? rgb(6) : rgb(4));
        for (Button b : extra) {
            int code = (Integer) b.getTag();
            style(b, rgb(5), code == 'b' || code == 'c' ? rgb(6) : code == 's' || code == 'h' ? rgb(7) : rgb(2));
        }
    }
    private int rgb(int i) { return Color.BLACK | col[i]; }
    private void style(Button b, int back, int text) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(back);
        g.setCornerRadius(px(6));
        g.setStroke(px(1), rgb(5));
        b.setBackground(new RippleDrawable(ColorStateList.valueOf((text & 0xFFFFFF) | 0x40000000), g, null));
        b.setTextColor(text);
    }
}
