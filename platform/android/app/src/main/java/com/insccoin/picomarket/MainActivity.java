package com.insccoin.picomarket;

import android.animation.ValueAnimator;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.function.Consumer;

/** The frame around every screen: net worth and clock on top, tabs below, sheets and messages over it. */
public final class MainActivity extends Activity {
    private static final int EXPORT = 1, IMPORT = 2;
    private static final String[] TABS = { "Market", "Portfolio", "World", "Bank", "More" }, ICONS = { "market", "me", "world", "bank", "more" };

    Game game;
    JSONObject top = new JSONObject();           // the latest "top" answer: clock, money, features, colours
    private File saves;
    private FrameLayout root, barHost, content, navHost, over, toast;
    private LinearLayout frame, column;
    private View scrim, sheetView;
    private Page sheet;
    private Page[] tabs;
    private Page home;
    private int tab, seq = -1;
    private final List<Page> stack = new ArrayList<>();
    private boolean backTaken, asking, moreNews;
    private int low;                             // the gesture bar's height
    private Object backCallback;
    private final Runnable hideToast = () -> toast.animate().alpha(0).setDuration(180).withEndAction(() -> toast.setVisibility(View.GONE));

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        saves = new File(getFilesDir(), "PicoMarket");
        game = Game.get();
        game.init(saves.getPath());
        if (Build.VERSION.SDK_INT < 35) getWindow().setDecorFitsSystemWindows(false);   // 15 and up always draw edge to edge
        root = new FrameLayout(this);
        setContentView(root);
        build();
        root.setOnApplyWindowInsetsListener((v, in) -> {
            Insets i = in.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            frame.setPadding(i.left, i.top, i.right, i.bottom);
            over.setPadding(i.left, i.top, i.right, 0);
            low = i.bottom;
            if (sheetView != null) sheetView.setPadding(0, 0, 0, low);
            return WindowInsets.CONSUMED;
        });
        game.onChange(this::news);
        news();
    }

    private boolean wide() { return getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE; }

    private void build() {
        root.removeAllViews();
        root.setBackgroundColor(Ui.bg);
        frame = new LinearLayout(this);
        column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        barHost = new FrameLayout(this);
        content = new FrameLayout(this);
        navHost = new FrameLayout(this);
        over = new FrameLayout(this);
        toast = new FrameLayout(this);
        toast.setVisibility(View.GONE);
        column.addView(barHost, new LinearLayout.LayoutParams(-1, -2));
        column.addView(content, new LinearLayout.LayoutParams(-1, 0, 1));
        boolean side = wide();
        frame.setOrientation(side ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        if (side) { frame.addView(navHost, new LinearLayout.LayoutParams(-2, -1)); frame.addView(column, new LinearLayout.LayoutParams(0, -1, 1)); }
        else { frame.addView(column, new LinearLayout.LayoutParams(-1, 0, 1)); frame.addView(navHost, new LinearLayout.LayoutParams(-1, -2)); }
        root.addView(frame, new FrameLayout.LayoutParams(-1, -1));
        scrim = null; sheetView = null;
        root.addView(over, new FrameLayout.LayoutParams(-1, -1));
        FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(-1, -2, Gravity.TOP);
        over.addView(toast, p);
        if (home == null) { home = new HomePage(this); tabs = new Page[] { new MarketPage(this), new PortfolioPage(this), new WorldPage(this), new BankPage(this), new MorePage(this) }; }
        home.forget();
        for (Page x : tabs) x.forget();
        for (Page x : stack) x.forget();
        if (sheet != null) { Page s = sheet; sheet = null; s.forget(); sheet(s); }
        WindowInsetsController b = root.getWindowInsetsController();
        if (b != null) {
            int light = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
            b.setSystemBarsAppearance(Ui.light() ? light : 0, light);
        }
        root.requestApplyInsets();
        open();
    }
    @Override public void onConfigurationChanged(Configuration c) { super.onConfigurationChanged(c); build(); }
    @Override protected void onStart() { super.onStart(); game.setActive(true); }
    @Override protected void onPause() { game.keep(); super.onPause(); }
    @Override protected void onStop() { game.setActive(false); super.onStop(); }
    @Override protected void onDestroy() { game.onChange(null); super.onDestroy(); }

    boolean playing() { return top.optInt("g") == 1; }
    boolean allows(String feature) { return top.optInt(feature, 1) == 1; }

    /* ---- keeping up with the game ---- */
    void news() {
        if (asking) { moreNews = true; return; }
        asking = true;
        game.ask("top", j -> {
            asking = false;
            if (isDestroyed()) return;
            boolean was = playing(), fresh = top.length() == 0;
            top = j;
            Ui.cur = j.optString("cur", "$");
            if (Ui.theme(j.optJSONArray("th"))) build();
            if (was != playing() || fresh) { stack.clear(); tab = 0; closeSheet(); open(); }
            bars();
            Page p = page();
            p.refresh();
            if (sheet != null) sheet.refresh();
            JSONArray m = j.optJSONArray("msg");
            if (m != null && m.optInt(0) != seq) { boolean first = seq < 0; seq = m.optInt(0); if (!first && !m.optString(2).isEmpty()) say(m.optString(2), m.optInt(1)); }
            JSONObject g = j.optJSONObject("goal");
            if (g != null && g.optInt("state") != 0 && g.optInt("seen") == 0 && !(sheet instanceof Sheets.Result)) { sheet(new Sheets.Result(this)); game.act("seen", x -> {}); }
            if (j.optInt("run") == 1) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            if (moreNews) { moreNews = false; news(); }
        });
    }
    /** A command; its answer shows as a message, and everything on screen catches up. */
    void act(String cmd, Consumer<Boolean> then) {
        game.act(cmd, j -> {
            boolean ok = j.optInt("ok") == 1;
            String m = j.optString("msg");
            if (!m.isEmpty()) say(m, ok ? 1 : 2);
            if (then != null) then.accept(ok);
            news();
        });
    }
    void act(String cmd) { act(cmd, null); }

    void later(Page p) { root.post(p::refresh); }

    private Page page() { return !playing() && stack.isEmpty() ? home : stack.isEmpty() ? tabs[tab] : stack.get(stack.size() - 1); }

    /* ---- moving around ---- */
    void push(Page p) { closeSheet(); stack.add(p); open(); }
    void pop() { if (!stack.isEmpty()) { stack.remove(stack.size() - 1); open(); } }
    void go(int t) { closeSheet(); stack.clear(); tab = t; open(); }
    /** Into a new or loaded game: from its first screen. */
    void enter() { closeSheet(); stack.clear(); tab = 0; news(); }
    private void open() {
        Page p = page();
        content.removeAllViews();
        View v = p.view();
        if (v.getParent() != null) ((FrameLayout) v.getParent()).removeView(v);
        int max = Ui.dp(720), w = getResources().getDisplayMetrics().widthPixels;
        content.addView(v, new FrameLayout.LayoutParams(w > max && !(p instanceof MarketPage) ? max : -1, -1, Gravity.CENTER_HORIZONTAL));
        v.setAlpha(0); v.animate().alpha(1).setDuration(110);
        bars();
        p.refresh();
    }
    void asset(int i) { push(new AssetPage(this, i)); }

    /** A page learned its own name from the game's answer. */
    void titled(Page p) { if (!stack.isEmpty() && page() == p && !p.title().equals(shownTitle)) bars(); }
    private String shownTitle = "";

    private void bars() {
        Page p = page();
        N c = N.col();
        shownTitle = p.title();
        if (playing()) c.add(money());
        if (!stack.isEmpty()) c.add(N.row(Ui.iconButton("back", Ui.fg, "Back", this::pop), N.text(p.title(), 20, Ui.fg).bold().lines(1).flex(1).left(4)).pad(6, 2));
        c.show(barHost);
        if (playing()) nav().show(navHost); else navHost.removeAllViews();
        takeBack(playing() || !stack.isEmpty() || sheet != null);
    }
    private N money() {
        double dp = top.optDouble("dp"); boolean run = top.optInt("run") == 1;
        N left = N.col(N.text(top.optString("eq"), 24, Ui.fg).bold().lines(1),
                N.text(Ui.signed(top.optString("dpl"), dp) + "  " + Ui.pct(dp) + " today", Ui.S, Ui.tone(dp)).lines(1).top(3)).flex(1).on(() -> go(1)).bg(0, 10).says("Net worth " + top.optString("eq"));
        N clock = N.col(N.text(top.optString("date"), Ui.S, Ui.dim).right().lines(1), N.row(N.text(run ? "Speed " + top.optString("spd") : "Paused", Ui.S, run ? Ui.up : Ui.warn).bold(), Ui.icon("down", Ui.dim, 14).left(3)).top(3)).pad(10, 6).bg(0, 10)
                .on(() -> sheet(new Sheets.Clock(this))).says("Clock and speed").width(-2);
        N play = N.col(Ui.icon(run ? "pause" : "play", Ui.on(run ? Ui.panel : Ui.hi), 24)).center().width(52).height(52).bg(run ? Ui.sel : Ui.hi, 26).left(6).on(() -> act("run " + (run ? 0 : 1))).says(run ? "Pause" : "Play");
        N c = N.col(N.row(left, clock.gravEnd(), play).pad(16, 8));
        JSONObject g = top.optJSONObject("goal");
        if (g != null) c.add(N.row(N.text(g.optString("goal"), Ui.S, Ui.fg).bold().lines(1).flex(1), N.text(g.optInt("state") == 1 ? "Won" : g.optInt("state") == 2 ? "Lost" : g.optInt("left") + " days left", Ui.S, g.optInt("track") < 0 ? Ui.warn : Ui.up).bold().left(10))
                .pad(14, 9).bg(Ui.panel, 12).margin(12, 0, 12, 6).on(() -> sheet(new Sheets.Goal(this))));
        return c;
    }
    private N nav() {
        boolean side = wide();
        N n = side ? N.col().pad(6, 8) : N.row().pad(4, 4);
        for (int i = 0; i < 5; i++) {
            int x = i; boolean on = i == tab;
            N b = N.col(N.col(Ui.icon(ICONS[i], on ? Ui.hi : Ui.dim, 24)).center().width(52).height(30).bg(on ? Ui.sel : 0, 15), N.text(TABS[i], 12, on ? Ui.fg : Ui.dim).bold().center().lines(1).top(4)).center().bg(0, 14).pad(2, 6)
                    .on(() -> { if (tab == x && stack.isEmpty()) return; go(x); }).says(TABS[i] + (on ? ", selected" : ""));
            n.add(side ? b.width(76).top(4) : b.flex(1));
        }
        return N.col(side ? null : Ui.rule(), n);
    }

    /* ---- sheets: they slide up, and a swipe down puts them away ---- */
    void sheet(Page s) {
        if (sheet != null) dropSheet();
        sheet = s;
        scrim = new View(this);
        scrim.setBackgroundColor(0x99000000);
        scrim.setOnClickListener(v -> closeSheet());
        scrim.setContentDescription(getString(R.string.close));
        root.addView(scrim, root.indexOfChild(over), new FrameLayout.LayoutParams(-1, -1));
        LinearLayout box = new LinearLayout(this) {
            private float y0; private boolean pull;
            @Override protected void onMeasure(int w, int h) { super.onMeasure(w, View.MeasureSpec.makeMeasureSpec(Math.round(View.MeasureSpec.getSize(h) * 0.94f), View.MeasureSpec.AT_MOST)); }
            @Override public boolean onInterceptTouchEvent(MotionEvent e) {
                if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { y0 = e.getRawY(); pull = e.getY() < Ui.dp(64); }
                return pull && e.getActionMasked() == MotionEvent.ACTION_MOVE && e.getRawY() - y0 > Ui.dp(10);
            }
            @Override public boolean onTouchEvent(MotionEvent e) {
                if (!pull) return true;
                float d = Math.max(0, e.getRawY() - y0);
                if (e.getActionMasked() == MotionEvent.ACTION_MOVE) setTranslationY(d);
                else if (e.getActionMasked() == MotionEvent.ACTION_UP) { if (d > Ui.dp(90)) closeSheet(); else animate().translationY(0).setDuration(140); }
                else if (e.getActionMasked() == MotionEvent.ACTION_CANCEL) animate().translationY(0).setDuration(140);
                return true;
            }
        };
        box.setOrientation(LinearLayout.VERTICAL);
        android.graphics.drawable.GradientDrawable g = new android.graphics.drawable.GradientDrawable();
        g.setColor(Ui.bg); float r = Ui.dp(24); g.setCornerRadii(new float[] { r, r, r, r, 0, 0, 0, 0 }); g.setStroke(Ui.dp(1), Ui.line);
        box.setBackground(g);
        box.setPadding(0, 0, 0, low);
        FrameLayout grip = new FrameLayout(this);
        N.col(N.col().width(40).height(4).bg(Ui.line, 2)).center().pad(0, 10).show(grip);
        box.addView(grip, new LinearLayout.LayoutParams(-1, -2));
        View v = s.view();
        if (v.getParent() != null) ((android.view.ViewGroup) v.getParent()).removeView(v);
        box.addView(v, new LinearLayout.LayoutParams(-1, -2));
        sheetView = box;
        int max = Ui.dp(560), w = getResources().getDisplayMetrics().widthPixels;
        over.addView(box, 0, new FrameLayout.LayoutParams(Math.min(max, w), -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL));
        box.setTranslationY(getResources().getDisplayMetrics().heightPixels);
        box.animate().translationY(0).setDuration(ValueAnimator.areAnimatorsEnabled() ? 240 : 0).setInterpolator(new android.view.animation.DecelerateInterpolator(2));
        scrim.setAlpha(0); scrim.animate().alpha(1).setDuration(180);
        s.refresh();
        takeBack(true);
    }
    void closeSheet() {
        if (sheet == null) return;
        View b = sheetView, c = scrim;
        sheet = null; sheetView = null; scrim = null;
        c.setOnClickListener(null);
        c.animate().alpha(0).setDuration(160).withEndAction(() -> root.removeView(c));
        b.animate().translationY(root.getHeight()).setDuration(180).withEndAction(() -> over.removeView(b));
        takeBack(playing() || !stack.isEmpty());
    }
    private void dropSheet() { over.removeView(sheetView); root.removeView(scrim); sheet = null; }

    /* ---- messages: 0 news, 1 done, 2 refused, 3 needs attention ---- */
    void say(String s, int kind) {
        int c = kind == 1 ? Ui.up : kind == 2 ? Ui.dn : kind == 3 ? Ui.warn : Ui.hi;
        N.row(N.col().width(4).height(22).bg(c, 2), N.text(s, Ui.B, Ui.fg).bold().lines(3).flex(1).left(12)).pad(14, 14).bg(Ui.sel, 14).margin(12, 6, 12, 0).on(() -> { toast.removeCallbacks(hideToast); hideToast.run(); }).show(wrap(toast));
        toast.animate().cancel();
        toast.setVisibility(View.VISIBLE); toast.setAlpha(1);
        toast.announceForAccessibility(s);
        toast.removeCallbacks(hideToast);
        toast.postDelayed(hideToast, kind >= 2 ? 5000 : 2800);
    }
    private static FrameLayout wrap(FrameLayout f) { int p = Ui.dp(12); f.setPadding(p, p / 2, p, 0); return f; }
    void confirm(String title, String body, String yes, Runnable run) { sheet(new Sheets.Confirm(this, title, body, yes, run)); }

    /* ---- back ---- */
    private void back() { if (sheet != null) closeSheet(); else if (!stack.isEmpty()) pop(); else if (playing() && tab != 0) go(0); else if (playing()) leave(); }
    void leave() { sheet(new Sheets.Confirm(this, "Leave this game?", "It is saved automatically. Continue picks it up from the title screen.", "Save and leave", () -> { stack.clear(); act("home"); })); }
    private void takeBack(boolean take) {
        if (take == backTaken) return;
        backTaken = take;
        if (Build.VERSION.SDK_INT < 33) return;
        if (backCallback == null) backCallback = (OnBackInvokedCallback) this::back;
        OnBackInvokedDispatcher d = getOnBackInvokedDispatcher();
        if (take) d.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, (OnBackInvokedCallback) backCallback);
        else d.unregisterOnBackInvokedCallback((OnBackInvokedCallback) backCallback);
    }
    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() { if (backTaken) back(); else super.onBackPressed(); }      // Android 11 and 12

    /* ---- save files in and out ---- */
    void backup() { pick(Intent.ACTION_CREATE_DOCUMENT, "application/zip", EXPORT); }
    void restore() { pick(Intent.ACTION_OPEN_DOCUMENT, "*/*", IMPORT); }
    private void pick(String action, String type, int code) {
        Intent i = new Intent(action);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType(type);
        if (code == EXPORT) i.putExtra(Intent.EXTRA_TITLE, "PicoMarket-saves.zip");
        try { startActivityForResult(i, code); } catch (ActivityNotFoundException e) { say("No file picker on this device", 2); }
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        Uri uri = data == null ? null : data.getData();
        if (result != RESULT_OK || uri == null) return;
        if (request == EXPORT) game.between(() -> {
            try (OutputStream out = getContentResolver().openOutputStream(uri, "wt")) {
                if (out == null) throw new IOException("no stream");
                tell("Backed up " + SaveFiles.export(saves, out) + " files", 1);
            } catch (IOException | SecurityException e) { tell("The backup failed: " + e.getMessage(), 2); }
        });
        else if (request == IMPORT) {
            String name = nameOf(uri);
            if (!name.toLowerCase(java.util.Locale.ROOT).endsWith(".zip") && SaveFiles.place(saves, name) == null) { say("Not a PicoMarket file. Saves are named save1.txt to save8.txt or autosave.txt.", 2); return; }
            new AlertDialog.Builder(this).setMessage("Import " + name + "? Files with the same names on this phone are replaced.")
                    .setPositiveButton("Import", (d, w) -> bringIn(uri, name)).setNegativeButton(android.R.string.cancel, null).show();
        }
    }
    private void bringIn(Uri uri, String name) {
        game.between(() -> {
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                if (in == null) throw new IOException("no stream");
                tell("Imported " + SaveFiles.importFrom(saves, name, in) + " files", 1);
            } catch (IOException | SecurityException e) { tell("The import failed: " + e.getMessage(), 2); }
            runOnUiThread(() -> act("reload"));
        });
    }
    private String nameOf(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) return c.getString(0);
        }
        String p = uri.getLastPathSegment();
        return p == null ? "" : p;
    }
    private void tell(String s, int kind) { runOnUiThread(() -> say(s, kind)); }
}
