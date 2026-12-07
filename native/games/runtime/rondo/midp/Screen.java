package rondo.midp;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.MappedByteBuffer;
import java.nio.channels.FileChannel;
import java.util.ArrayList;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Displayable;
import javax.microedition.lcdui.Graphics;

/**
 * The game's screen, as a phone has one thread for everything the game sees: keys, paints and
 * callSerially run one after another on the event thread. A painted frame is copied into the file Rondo
 * maps (two slots, so a frame is never read half written): the header holds the size, which slot is
 * ready and a count that grows with each frame.
 *
 * File layout (little endian): 0 magic "RGFB", 4 width, 8 height, 12 ready slot, 16 frame count,
 * 64 slot 0, then slot 1 (each width x height x 4 bytes, R G B A).
 */
public final class Screen {
  public static int width = 320, height = 240;
  private static Bitmap frame;
  private static Graphics frameGraphics;
  private static MappedByteBuffer fb;
  private static int ready = 0, count = 0;
  private static final Object lock = new Object();
  private static final ArrayList<Object[]> queue = new ArrayList<Object[]>();
  private static boolean dirty = false, paused = false;
  private static int keyStates = 0;

  private Screen() {}

  static void init(String path, int w, int h) throws Exception {
    width = w;
    height = h;
    frame = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
    frameGraphics = new Graphics(new Canvas(frame), w, h);
    RandomAccessFile f = new RandomAccessFile(path, "rw");
    long size = 64 + 2L * w * h * 4;
    if (f.length() < size) f.setLength(size);
    fb = f.getChannel().map(FileChannel.MapMode.READ_WRITE, 0, size);
    fb.order(ByteOrder.LITTLE_ENDIAN);
    fb.putInt(0, 0x42464752);  // "RGFB"
    fb.putInt(4, w);
    fb.putInt(8, h);
    fb.putInt(12, 0);
    fb.putInt(16, 0);
    Thread t = new Thread(new Runnable() {
      public void run() {
        loop();
      }
    }, "midp-events");
    t.start();
  }

  // ---- what the game calls (through lcdui) ----

  public static void repaint(javax.microedition.lcdui.Canvas c) {
    synchronized (lock) {
      dirty = true;
      lock.notifyAll();
    }
  }

  /** Canvas.serviceRepaints: paint now if a paint waits, on the caller's thread when it is the event thread */
  public static void service(javax.microedition.lcdui.Canvas c) {
    synchronized (lock) {
      if (!dirty) return;
    }
    if (Thread.currentThread().getName().equals("midp-events")) {
      paintNow();
      return;
    }
    // from another thread: wait until the event thread has painted it
    synchronized (lock) {
      long until = System.currentTimeMillis() + 200;
      while (dirty && System.currentTimeMillis() < until) {
        try {
          lock.wait(20);
        } catch (InterruptedException e) {
          return;
        }
      }
    }
  }

  public static void later(Runnable r) {
    post(new Object[] {r});
  }

  public static int keyStates() {
    synchronized (lock) {
      return keyStates;
    }
  }

  /** a finished frame from a GameCanvas's buffer or the screen's own */
  public static void publish(Bitmap b) {
    synchronized (fb) {
      int slot = 1 - ready;
      fb.position(64 + slot * width * height * 4);
      b.copyPixelsToBuffer(fb);
      fb.putInt(12, slot);
      fb.putInt(16, ++count);
      ready = slot;
    }
  }

  // ---- what the host does ----

  static void key(int code, boolean down) {
    if (Host.stats) Host.note("key " + code + (down ? " down" : " up"));
    post(new Object[] {Integer.valueOf(code), Boolean.valueOf(down), Long.valueOf(System.nanoTime())});
  }

  static void pause(boolean on) {
    synchronized (lock) {
      paused = on;
      lock.notifyAll();
    }
  }

  private static void post(Object[] item) {
    synchronized (lock) {
      queue.add(item);
      lock.notifyAll();
    }
  }

  private static int gameBit(int code) {
    switch (code) {
      case -1: case 50: return 1 << 1;   // UP
      case -2: case 56: return 1 << 6;   // DOWN
      case -3: case 52: return 1 << 2;   // LEFT
      case -4: case 54: return 1 << 5;   // RIGHT
      case -5: case 53: return 1 << 8;   // FIRE
      case 49: return 1 << 9;
      case 51: return 1 << 10;
      case 55: return 1 << 11;
      case 57: return 1 << 12;
      default: return 0;
    }
  }

  // what the game paints and how fast, in the log every 5 s while Host.stats is on (a development run's RONDO_GAME_STATS=1)
  private static long statsSince = 0, statsPaintNs = 0;
  private static int statsPaints = 0;

  private static void stats(long paintNs) {
    if (!Host.stats) return;
    long now = System.nanoTime();
    if (statsSince == 0) statsSince = now;
    statsPaints++;
    statsPaintNs += paintNs;
    if (now - statsSince >= 5000000000L) {
      Host.log("paints " + (statsPaints * 1000000000L / (now - statsSince)) + "/s, the game's paint takes " + (statsPaintNs / statsPaints / 1000) + " us");
      statsSince = now;
      statsPaints = 0;
      statsPaintNs = 0;
    }
  }

  private static void paintNow() {
    Displayable d = Display.hostCurrent();
    if (!(d instanceof javax.microedition.lcdui.Canvas)) return;
    synchronized (lock) {
      dirty = false;
    }
    long t0 = System.nanoTime();
    try {
      frameGraphics.reset();
      ((javax.microedition.lcdui.Canvas) d).hostPaint(frameGraphics);
      if (!(d instanceof javax.microedition.lcdui.game.GameCanvas)) publish(frame);
    } catch (Throwable t) {
      Host.log("paint: " + t);
    }
    stats(System.nanoTime() - t0);
    synchronized (lock) {
      lock.notifyAll();
    }
  }

  private static void loop() {
    for (;;) {
      Object[] item = null;
      boolean paint = false;
      synchronized (lock) {
        while (queue.isEmpty() && (paused || !dirty)) {
          try {
            lock.wait();
          } catch (InterruptedException e) {
            return;
          }
        }
        if (!queue.isEmpty()) item = queue.remove(0);
        else paint = true;
      }
      long began = Host.stats ? System.nanoTime() : 0;
      try {
        if (paint) {
          paintNow();
        } else if (item[0] instanceof Runnable) {
          ((Runnable) item[0]).run();
        } else {
          int code = ((Integer) item[0]).intValue();
          boolean down = ((Boolean) item[1]).booleanValue();
          if (Host.stats && item.length > 2 && began - ((Long) item[2]).longValue() > 60000000L)
            Host.note("key " + code + (down ? " down" : " up") + " waited " + (began - ((Long) item[2]).longValue()) / 1000000 + " ms for the event thread");
          synchronized (lock) {
            int bit = gameBit(code);
            keyStates = down ? keyStates | bit : keyStates & ~bit;
          }
          Displayable d = Display.hostCurrent();
          if (d instanceof javax.microedition.lcdui.Canvas) {
            if ((code == -6 || code == -7) && !down && ((javax.microedition.lcdui.Canvas) d).softKey(code == -6)) continue;
            ((javax.microedition.lcdui.Canvas) d).hostKey(code, down);
          }
        }
      } catch (Throwable t) {
        Host.log("event: " + t);
      }
      // the game's thread of events is one: while it is busy no key reaches the game and nothing is painted
      if (Host.stats && System.nanoTime() - began > 100000000L)
        Host.note((paint ? "a paint" : item[0] instanceof Runnable ? "a callSerially" : "a key") + " kept the event thread " + (System.nanoTime() - began) / 1000000 + " ms");
    }
  }
}
