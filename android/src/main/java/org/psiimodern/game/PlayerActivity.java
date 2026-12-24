// SPDX-License-Identifier: GPL-3.0-or-later
package org.psiimodern.game;

import android.content.Intent;
import android.graphics.Rect;
import android.media.AudioManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.DisplayCutout;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import org.libsdl.app.SDLActivity;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.CountDownLatch;

public class PlayerActivity extends SDLActivity {
    private static final int PICK = 901;

    // One request for a document. The program waits on it, so every way out
    // must answer it once, including the end of the activity.
    private static final class Pick {
        final CountDownLatch answered = new CountDownLatch(1);
        int limit;
        File file;
        String error;
    }
    private Pick pending;
    private volatile boolean closing;

    // Cameras and other parts of the window without a picture, as left, top,
    // right and bottom. The program reads them from its own thread.
    private volatile int[] holes = new int[0];
    public int[] holes() { return holes; }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mLayout == null) return;    // SDL is showing why it cannot start
        View window = getWindow().getDecorView();
        window.setOnApplyWindowInsetsListener((view, insets) -> {
            holes = cutouts(insets);
            return view.onApplyWindowInsets(insets);
        });
        // Buttons at the edges must not mean Back or Home. Android then asks
        // for a second swipe, after showing its own bars.
        if (Build.VERSION.SDK_INT >= 29)
            mLayout.addOnLayoutChangeListener((view, left, top, right, bottom, a, b, c, d) ->
                view.setSystemGestureExclusionRects(Collections.singletonList(new Rect(0, 0, right - left, bottom - top))));
    }
    private static int[] cutouts(WindowInsets insets) {
        DisplayCutout cutout = Build.VERSION.SDK_INT >= 28 ? insets.getDisplayCutout() : null;
        if (cutout == null) return new int[0];
        List<Rect> all = cutout.getBoundingRects();
        int[] edges = new int[4 * all.size()];
        for (int i = 0; i < all.size(); ++i) {
            Rect r = all.get(i);
            edges[4 * i] = r.left;
            edges[4 * i + 1] = r.top;
            edges[4 * i + 2] = r.right;
            edges[4 * i + 3] = r.bottom;
        }
        return edges;
    }

    // The program stands still, in silence, while another one is in front, the
    // screen is off or the telephone rings. Side by side with another program
    // it goes on.
    private static native void setAway(boolean on);
    private boolean hidden, call, ignored;
    private void tell() { if (!mBrokenLibraries) setAway(hidden || (call && !ignored)); }

    // A call can come as a small notice over the game. Its state is open to
    // every program, unlike who is calling. Older systems do not announce a
    // change, so ask. A touch or a gamepad's button goes on during the call.
    private final Handler clock = new Handler(Looper.getMainLooper());
    private final Runnable look = new Runnable() {
        @Override public void run() {
            int mode = ((AudioManager) getSystemService(AUDIO_SERVICE)).getMode();
            call = mode == AudioManager.MODE_RINGTONE || mode == AudioManager.MODE_IN_CALL;
            if (!call) ignored = false;
            tell();
            clock.postDelayed(this, 500);
        }
    };
    private void goOn() {
        if (!call || ignored) return;
        ignored = true;
        tell();
    }
    @Override public boolean dispatchTouchEvent(MotionEvent event) {
        boolean used = super.dispatchTouchEvent(event);
        if (event.getActionMasked() == MotionEvent.ACTION_DOWN) goOn();
        return used;
    }
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        boolean used = super.dispatchKeyEvent(event);
        if (event.getAction() == KeyEvent.ACTION_DOWN && KeyEvent.isGamepadButton(event.getKeyCode())) goOn();
        return used;
    }
    @Override protected void onResume() {
        super.onResume();
        hidden = false;
        tell();
        clock.removeCallbacks(look);
        clock.post(look);
    }
    // First of all, while the window is still there.
    @Override protected void onPause() {
        clock.removeCallbacks(look);
        hidden = !isInMultiWindowMode();
        tell();
        super.onPause();
    }
    @Override protected void onStop() {
        hidden = true;
        tell();
        super.onStop();
    }

    // Called by the program's own thread. Returns a copy inside the app, or
    // null after a cancellation. A document longer than the limit is cut one
    // byte above it, and the program refuses it for its contents.
    public String chooseDocument(int limit) throws IOException, InterruptedException {
        final Pick pick = new Pick();
        pick.limit = limit;
        synchronized (this) {
            if (closing) return null;
            pending = pick;
        }
        runOnUiThread(() -> {
            synchronized (this) { if (pending != pick) return; }
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            try { startActivityForResult(intent, PICK); }
            catch (RuntimeException e) { answer(pick, null, e.toString()); }
        });
        pick.answered.await();
        if (pick.error != null) throw new IOException(pick.error);
        return pick.file == null ? null : pick.file.getPath();
    }

    private synchronized boolean answer(Pick pick, File file, String error) {
        if (pending != pick) return false;
        pending = null;
        pick.file = file;
        pick.error = error;
        pick.answered.countDown();
        return true;
    }

    // The source can be slow or never answer. Its copy belongs to this thread
    // until the program accepts it.
    private void read(Pick pick, Uri uri) {
        File copy = null;
        try {
            File home = getExternalFilesDir(null);
            if (home == null) throw new IOException("App storage is unavailable");
            File folder = new File(home, "incoming");
            folder.mkdirs();
            File[] old = folder.listFiles();
            if (old != null) for (File f : old) f.delete();
            copy = File.createTempFile("document-", ".tmp", folder);
            try (InputStream in = getContentResolver().openInputStream(uri);
                 FileOutputStream out = new FileOutputStream(copy)) {
                if (in == null) throw new IOException("Cannot open the document");
                byte[] buffer = new byte[32768];
                for (int left = pick.limit + 1; left > 0;) {
                    int n = in.read(buffer, 0, Math.min(buffer.length, left));
                    if (n < 0) break;
                    synchronized (this) { if (pending != pick) return; }
                    out.write(buffer, 0, n);
                    left -= n;
                }
                out.getFD().sync();
            }
            if (answer(pick, copy, null)) copy = null;
        } catch (Exception e) {
            answer(pick, null, e.toString());
        } finally {
            if (copy != null) copy.delete();
        }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK) return;
        final Pick pick;
        synchronized (this) { pick = pending; }
        if (pick == null) return;
        final Uri uri = data == null ? null : data.getData();
        if (result != RESULT_OK || uri == null) answer(pick, null, null);
        else new Thread(() -> read(pick, uri), "Document reader").start();
    }

    // SDL waits here for the program's thread, which may be waiting for an
    // answer that nobody can give any more.
    @Override protected void onDestroy() {
        synchronized (this) {
            closing = true;
            if (pending != null) answer(pending, null, null);
        }
        clock.removeCallbacks(look);
        final Thread program = mSDLThread;
        if (program != null) new Thread(() -> {
            while (program.isAlive()) {
                synchronized (messageboxSelection) { messageboxSelection.notifyAll(); }
                SystemClock.sleep(20);
            }
        }, "Last answer").start();
        super.onDestroy();
    }
    @Override public int messageboxShowMessageBox(int flags, String title, String message, int[] buttonFlags,
                                                  int[] buttonIds, String[] buttonTexts, int[] colors) {
        return closing ? -1 : super.messageboxShowMessageBox(flags, title, message, buttonFlags, buttonIds, buttonTexts, colors);
    }
    @Override protected void messageboxCreateAndShow(Bundle args) {
        if (!closing) super.messageboxCreateAndShow(args);
    }
    // SDL finishes the activity when the program ends. If Android is replacing
    // it by another, that would close the new one.
    @Override public void finish() { if (!closing) super.finish(); }
}
