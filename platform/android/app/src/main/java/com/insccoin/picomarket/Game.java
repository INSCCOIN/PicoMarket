package com.insccoin.picomarket;

import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.util.Log;

import org.json.JSONException;
import org.json.JSONObject;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.function.Consumer;

/** The C game and the one thread it lives on. Questions and commands go in, JSON comes back on the UI thread. */
final class Game implements Runnable {
    static { System.loadLibrary("picomarket"); }

    private static Game instance;
    static synchronized Game get() {
        if (instance == null) {
            instance = new Game();
            new Thread(instance, "PicoMarket").start();
        }
        return instance;
    }

    private final LinkedBlockingQueue<Runnable> queue = new LinkedBlockingQueue<>();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private volatile Runnable changed;
    private boolean ready, active;              // game thread only

    void init(String dir) { queue.add(() -> { nInit(dir); ready = true; }); }
    /** Called on the UI thread, at most about four times a second, when the world moved. */
    void onChange(Runnable r) { changed = r; }

    void ask(String what, Consumer<JSONObject> then) {
        queue.add(() -> { JSONObject j = parse(what, nGet(what)); ui.post(() -> then.accept(j)); });
    }
    void act(String cmd, Consumer<JSONObject> then) {
        queue.add(() -> { JSONObject j = parse(cmd, nDo(cmd)); ui.post(() -> then.accept(j)); });
    }
    /** File work between frames, so it never meets a save half written. */
    void between(Runnable r) { queue.add(r); }

    void setActive(boolean on) {
        Runnable r = () -> { active = on; nActive(on); };
        if (on) queue.add(r); else await(r);
    }
    /** The app lost the front: save at once, because it may be killed before Android says it stopped. */
    void keep() { await(() -> { if (ready && active) nDo("keep"); }); }

    private void await(Runnable r) {
        CountDownLatch done = new CountDownLatch(1);
        queue.add(() -> { r.run(); done.countDown(); });
        try {                                   // leaving: the save must finish first
            if (!done.await(4, TimeUnit.SECONDS)) Log.w("PicoMarket", "saving is taking long");
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }

    private static JSONObject parse(String what, String s) {
        try { return new JSONObject(s); }
        catch (JSONException e) { Log.e("PicoMarket", what, e); return new JSONObject(); }
    }

    @Override public void run() {
        Process.setThreadPriority(Process.THREAD_PRIORITY_DEFAULT);
        int rest = 0;
        long told = 0;
        boolean news = false;
        while (true) {
            try {
                Runnable r = ready && active ? queue.poll(news ? Math.min(rest, 60) : rest, TimeUnit.MILLISECONDS) : queue.take();
                while (r != null) { r.run(); r = queue.poll(); }
            } catch (InterruptedException e) {
                continue;
            }
            if (!ready || !active) continue;
            int v = nTick();
            rest = v % 10000;
            if (v >= 10000) news = true;
            long now = android.os.SystemClock.uptimeMillis();
            if (news && now - told >= 240) {
                told = now;
                news = false;
                Runnable c = changed;
                if (c != null) ui.post(c);
            }
        }
    }

    private static native void nInit(String dir);
    private static native void nActive(boolean on);
    private static native int nTick();
    private static native String nGet(String what);
    private static native String nDo(String cmd);
}
