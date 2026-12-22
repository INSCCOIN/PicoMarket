package com.insccoin.picomarket;

import android.content.Context;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;

/** The game's picture; hands fingers and typed text to it. */
final class GameView extends SurfaceView implements SurfaceHolder.Callback {
    private static final int DOWN = 0, MOVE = 1, UP = 2, CANCEL = 3, PINCH = 4;   // touch.h
    private final Game game;
    private boolean pinching;

    GameView(Context c, Game game) {
        super(c);
        this.game = game;
        setFocusable(true);
        setFocusableInTouchMode(true);
        setContentDescription(c.getString(R.string.game_screen));
        getHolder().addCallback(this);
    }

    @Override public void surfaceCreated(SurfaceHolder h) {}
    @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int ht) { game.surface(h.getSurface(), getWidth(), getHeight()); }
    @Override public void surfaceDestroyed(SurfaceHolder h) { game.surface(null, 0, 0); }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int t = (int) e.getEventTime();
        if (e.getPointerCount() >= 2) {
            float dx = e.getX(0) - e.getX(1), dy = e.getY(0) - e.getY(1);
            pinching = true;
            game.touch(PINCH, (e.getX(0) + e.getX(1)) / 2, (e.getY(0) + e.getY(1)) / 2, (float) Math.hypot(dx, dy), t);
            return true;
        }
        int a = e.getActionMasked();
        if (a == MotionEvent.ACTION_DOWN) { pinching = false; requestFocus(); send(DOWN, e, t); }
        else if (a == MotionEvent.ACTION_MOVE) { if (!pinching) send(MOVE, e, t); }
        else if (a == MotionEvent.ACTION_UP) {
            send(pinching ? CANCEL : UP, e, t);
            if (!pinching) performClick();
        } else if (a == MotionEvent.ACTION_CANCEL) send(CANCEL, e, t);
        return true;
    }
    private void send(int act, MotionEvent e, int t) { game.touch(act, e.getX(), e.getY(), 0, t); }
    @Override public boolean performClick() { return super.performClick(); }

    /** A mouse wheel or trackpad (DeX). */
    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if (e.getActionMasked() == MotionEvent.ACTION_SCROLL) {
            float v = e.getAxisValue(MotionEvent.AXIS_VSCROLL);
            if (v != 0) game.key(v > 0 ? Keys.UP : Keys.DOWN);
            return true;
        }
        return super.onGenericMotionEvent(e);
    }

    @Override public boolean onKeyDown(int code, KeyEvent e) {
        int k = Keys.from(code, e);
        if (k < 0) return super.onKeyDown(code, e);
        game.key(k);
        return true;
    }

    /* ---- the on-screen keyboard: everything it writes becomes key presses ---- */
    @Override public boolean onCheckIsTextEditor() { return true; }

    @Override public InputConnection onCreateInputConnection(EditorInfo info) {
        info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;      // no autocorrect on tickers
        info.imeOptions = EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN;
        return new BaseInputConnection(this, false) {
            private String composing = "";

            /** Some keyboards compose anyway: send only what changed. */
            private void replace(String now) {
                int same = 0, n = Math.min(now.length(), composing.length());
                while (same < n && now.charAt(same) == composing.charAt(same)) same++;
                for (int i = composing.length(); i > same; i--) game.key(Keys.BS);
                for (int i = same; i < now.length(); i++) {
                    char c = now.charAt(i);
                    if (c == '\n') game.key(Keys.ENTER);
                    else if (c >= 32 && c < 127) game.key(c);
                }
                composing = now;
            }
            @Override public boolean setComposingText(CharSequence t, int pos) { replace(t.toString()); return true; }
            @Override public boolean commitText(CharSequence t, int pos) { replace(t.toString()); composing = ""; return true; }
            @Override public boolean finishComposingText() { composing = ""; return true; }
            @Override public boolean deleteSurroundingText(int before, int after) {
                for (int i = 0; i < before; i++) game.key(Keys.BS);
                composing = "";
                return true;
            }
            @Override public boolean performEditorAction(int action) { game.key(Keys.ENTER); return true; }
        };
    }
}
