package com.insccoin.picomarket;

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
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.widget.LinearLayout;
import android.widget.Toast;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public final class MainActivity extends Activity implements Game.Listener, Controls.Host {
    private static final int EXPORT = 1, IMPORT = 2;

    private Game game;
    private LinearLayout root;
    private GameView view;
    private Controls controls;
    private File saves;
    private String last;                 // the last status, for controls built after it
    private boolean typing, titleScreen = true, backTaken;
    private Object backCallback;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        saves = new File(getFilesDir(), "PicoMarket");
        game = Game.get();
        game.init(saves.getPath(), getResources().getDisplayMetrics().density);

        if (Build.VERSION.SDK_INT < 35) getWindow().setDecorFitsSystemWindows(false);   // 15 and up always draw edge to edge
        root = new LinearLayout(this);
        root.setBackgroundColor(Color.rgb(0x0A, 0x0E, 0x14));
        view = new GameView(this, game);
        root.addView(view);
        setContentView(root);
        build(getResources().getConfiguration());
        root.setOnApplyWindowInsetsListener((v, in) -> {
            Insets i = in.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            v.setPadding(i.left, i.top, i.right, i.bottom);
            controls.setKeyboardUp(in.isVisible(WindowInsets.Type.ime()));
            return WindowInsets.CONSUMED;
        });
        view.requestFocus();
        game.setListener(this);
    }

    /** Upright: the buttons go under the game. Sideways: beside it. */
    private void build(Configuration c) {
        boolean side = c.orientation == Configuration.ORIENTATION_LANDSCAPE;
        if (controls != null) root.removeView(controls);
        controls = new Controls(this, game, this, side);
        root.setOrientation(side ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        int full = ViewGroup.LayoutParams.MATCH_PARENT, wrap = ViewGroup.LayoutParams.WRAP_CONTENT;
        view.setLayoutParams(side ? new LinearLayout.LayoutParams(0, full, 1) : new LinearLayout.LayoutParams(full, 0, 1));
        int w = Math.round(216 * getResources().getDisplayMetrics().density);
        root.addView(controls, side ? new LinearLayout.LayoutParams(w, full) : new LinearLayout.LayoutParams(full, wrap));
        WindowInsetsController bars = root.getWindowInsetsController();
        if (bars != null) {
            if (side) bars.hide(WindowInsets.Type.statusBars()); else bars.show(WindowInsets.Type.statusBars());
        }
        if (last != null) show(last);
        root.requestApplyInsets();
    }
    @Override public void onConfigurationChanged(Configuration c) { super.onConfigurationChanged(c); build(c); }

    @Override protected void onStart() { super.onStart(); game.setActive(true); }
    @Override protected void onStop() { game.setActive(false); super.onStop(); }
    @Override protected void onDestroy() { game.setListener(null); super.onDestroy(); }

    /* ---- what the game says about itself, from its thread ---- */
    @Override public void onStatus(String s) { runOnUiThread(() -> { if (!isDestroyed()) show(s); }); }
    private void show(String s) {
        last = s;
        int nl = s.indexOf('\n');
        String[] f = s.substring(0, nl).split("\\|");
        int hub = Integer.parseInt(f[0]);
        boolean running = f[1].equals("1") && hub != 0, nowTyping = f[2].equals("1");
        titleScreen = f[3].equals("1");
        int[] col = new int[8];
        for (int i = 0; i < 8; i++) col[i] = Integer.parseInt(f[4 + i], 16);
        controls.update(hub, running, col, s.substring(nl + 1));
        root.setBackgroundColor(Color.BLACK | col[0]);
        WindowInsetsController bars = root.getWindowInsetsController();
        if (bars != null) {        // dark icons on the light themes
            int light = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
            bars.setSystemBarsAppearance(Color.luminance(Color.BLACK | col[0]) > 0.5f ? light : 0, light);
        }
        if (running) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (nowTyping != typing) { typing = nowTyping; keyboard(typing); }
        takeBack(!titleScreen);
    }

    /* ---- back: Esc in the game; on the title screen it leaves, as usual ---- */
    private void takeBack(boolean take) {
        if (take == backTaken) return;
        backTaken = take;
        if (Build.VERSION.SDK_INT < 33) return;
        if (backCallback == null) backCallback = (OnBackInvokedCallback) () -> game.key(Keys.ESC);
        OnBackInvokedDispatcher d = getOnBackInvokedDispatcher();
        if (take) d.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, (OnBackInvokedCallback) backCallback);
        else d.unregisterOnBackInvokedCallback((OnBackInvokedCallback) backCallback);
    }
    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() { if (titleScreen) super.onBackPressed(); else game.key(Keys.ESC); }   // Android 11 and 12

    /* ---- the keyboard ---- */
    @Override public void keyboard() {
        WindowInsets in = root.getRootWindowInsets();
        keyboard(in == null || !in.isVisible(WindowInsets.Type.ime()));
    }
    private void keyboard(boolean on) {
        InputMethodManager m = getSystemService(InputMethodManager.class);
        view.requestFocus();
        if (on) m.showSoftInput(view, 0); else m.hideSoftInputFromWindow(view.getWindowToken(), 0);
    }

    /* ---- files ---- */
    @Override public void files() {
        new AlertDialog.Builder(this)
                .setTitle(R.string.files_title)
                .setItems(new CharSequence[] { getString(R.string.files_export), getString(R.string.files_import) }, (d, which) -> {
                    Intent i = new Intent(which == 0 ? Intent.ACTION_CREATE_DOCUMENT : Intent.ACTION_OPEN_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType(which == 0 ? "application/zip" : "*/*");
                    if (which == 0) i.putExtra(Intent.EXTRA_TITLE, "PicoMarket-saves.zip");
                    try { startActivityForResult(i, which == 0 ? EXPORT : IMPORT); }
                    catch (ActivityNotFoundException e) { say(getString(R.string.files_none)); }
                })
                .setNegativeButton(android.R.string.cancel, null)
                .show();
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        Uri uri = data == null ? null : data.getData();
        if (result != RESULT_OK || uri == null) return;
        if (request == EXPORT) game.between(() -> {
            try (OutputStream out = getContentResolver().openOutputStream(uri, "wt")) {
                if (out == null) throw new IOException("no stream");
                say(getString(R.string.files_exported, SaveFiles.export(saves, out)));
            } catch (IOException | SecurityException e) { say(getString(R.string.files_failed, e.getMessage())); }
        });
        else if (request == IMPORT) {
            String name = nameOf(uri);
            if (!name.toLowerCase(java.util.Locale.ROOT).endsWith(".zip") && SaveFiles.place(saves, name) == null) {
                say(getString(R.string.files_unknown));
                return;
            }
            new AlertDialog.Builder(this)
                    .setMessage(getString(R.string.files_replace, name))
                    .setPositiveButton(R.string.files_import_go, (d, w) -> bringIn(uri, name))
                    .setNegativeButton(android.R.string.cancel, null)
                    .show();
        }
    }
    private void bringIn(Uri uri, String name) {
        game.between(() -> {
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                if (in == null) throw new IOException("no stream");
                int n = SaveFiles.importFrom(saves, name, in);
                say(getString(R.string.files_imported, n));
                if (n > 0) game.reload();
            } catch (IOException | SecurityException e) { say(getString(R.string.files_failed, e.getMessage())); }
        });
    }
    private String nameOf(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) return c.getString(0);
        }
        String p = uri.getLastPathSegment();
        return p == null ? "" : p;
    }
    private void say(String s) { runOnUiThread(() -> Toast.makeText(this, s, Toast.LENGTH_LONG).show()); }
}
