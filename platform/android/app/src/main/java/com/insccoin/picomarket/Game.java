package com.insccoin.picomarket;

import android.os.Process;
import android.util.Log;
import android.view.Surface;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

/** The C game and the one thread it lives on. Everything native runs there. */
final class Game implements Runnable {
    interface Listener { void onStatus(String status); }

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
    private volatile Listener listener;
    private boolean ready, active, resend;      // game thread only

    void setListener(Listener l) {
        listener = l;
        queue.add(() -> resend = true);
    }

    void init(String dir, float density) { queue.add(() -> { nInit(dir, density); ready = true; }); }

    /** Waits: Android may take the surface away as soon as this returns. */
    void surface(Surface s, int w, int h) { await(() -> nSurface(s, w, h)); }

    void setActive(boolean on) {
        Runnable r = () -> { active = on; nActive(on); };
        if (on) queue.add(r); else await(r);    // leaving: the save must finish first
    }

    void key(int k) { queue.add(() -> nKey(k)); }
    void global(int k) { queue.add(() -> nGlobal(k)); }
    void tab(int k) { queue.add(() -> nTab(k)); }
    void touch(int act, float x, float y, float span, int ms) { queue.add(() -> nTouch(act, x, y, span, ms)); }
    void reload() { queue.add(Game::nReload); }
    /** Runs file work between frames, so it never meets a save half written. */
    void between(Runnable r) { queue.add(r); }

    private void await(Runnable r) {
        CountDownLatch done = new CountDownLatch(1);
        queue.add(() -> { try { r.run(); } finally { done.countDown(); } });
        try {
            if (!done.await(4, TimeUnit.SECONDS)) Log.w("PicoMarket", "the game thread is slow to answer");
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }

    @Override public void run() {
        Process.setThreadPriority(Process.THREAD_PRIORITY_DISPLAY);
        int rest = 0;
        while (true) {
            try {
                Runnable r = ready && active ? queue.poll(rest, TimeUnit.MILLISECONDS) : queue.take();
                while (r != null) { r.run(); r = queue.poll(); }
            } catch (InterruptedException e) {
                continue;
            }
            if (!ready || !active) continue;
            int v = nFrame();
            rest = v % 1000;
            if (v >= 1000 || resend) {
                resend = false;
                Listener l = listener;
                if (l != null) l.onStatus(nStatus());
            }
        }
    }

    private static native void nInit(String dir, float density);
    private static native void nSurface(Surface s, int w, int h);
    private static native void nKey(int k);
    private static native void nGlobal(int k);
    private static native void nTab(int k);
    private static native void nTouch(int act, float x, float y, float span, int ms);
    private static native void nActive(boolean on);
    private static native void nReload();
    private static native int nFrame();
    private static native String nStatus();
}
