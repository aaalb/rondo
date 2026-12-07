package test;

import java.io.InputStream;
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Font;
import javax.microedition.lcdui.Graphics;
import javax.microedition.media.Manager;
import javax.microedition.media.Player;
import javax.microedition.midlet.MIDlet;
import javax.microedition.rms.RecordStore;

/**
 * Rondo Test Game: a MIDlet written for Rondo's own tests. It draws and animates (a ball bouncing, a
 * square you move), reads keys (the last code and game action are shown), plays a sound (Center plays
 * its MIDI tune, the left soft key a tone), keeps a count of its starts in a record store, and leaves
 * with the right soft key.
 */
public class TestMidlet extends MIDlet {
  private TestCanvas canvas;

  protected void startApp() {
    if (canvas == null) {
      canvas = new TestCanvas(this);
      Display.getDisplay(this).setCurrent(canvas);
    }
    canvas.resume();
  }

  protected void pauseApp() {
    if (canvas != null) canvas.pause();
  }

  protected void destroyApp(boolean unconditional) {
    if (canvas != null) canvas.stop();
  }
}

class TestCanvas extends Canvas implements Runnable {
  private final MIDlet midlet;
  private volatile boolean running = true, paused = false;
  private int ballX = 40, ballY = 30, dx = 3, dy = 2, px, py, lastKey = 0, frames = 0, fps = 0, starts = 0;
  private long fpsSince = System.currentTimeMillis();
  private String note = "";
  private Player tune;

  TestCanvas(MIDlet m) {
    midlet = m;
    setFullScreenMode(true);
    px = getWidth() / 2;
    py = getHeight() - 40;
    starts = countStart();
    new Thread(this).start();
  }

  /** the number of times it has started, kept in a record store (MIDP's RMS) */
  private int countStart() {
    try {
      RecordStore rs = RecordStore.openRecordStore("TestGame", true);
      int n = 1;
      if (rs.getNumRecords() == 0) {
        byte[] b = {(byte) n};
        rs.addRecord(b, 0, 1);
      } else {
        n = (rs.getRecord(1)[0] & 255) + 1;
        byte[] b = {(byte) n};
        rs.setRecord(1, b, 0, 1);
      }
      rs.closeRecordStore();
      return n;
    } catch (Exception e) {
      note = "RMS: " + e;
      return 0;
    }
  }

  void pause() {
    paused = true;
  }

  void resume() {
    paused = false;
  }

  void stop() {
    running = false;
    closeTune();
  }

  public void run() {
    while (running) {
      if (!paused) {
        int w = getWidth(), h = getHeight();
        ballX += dx;
        ballY += dy;
        if (ballX < 8 || ballX > w - 8) dx = -dx;
        if (ballY < 40 || ballY > h - 60) dy = -dy;
        frames++;
        long now = System.currentTimeMillis();
        if (now - fpsSince >= 1000) {
          fps = frames;
          frames = 0;
          fpsSince = now;
        }
        repaint();
      }
      try {
        Thread.sleep(33);
      } catch (InterruptedException e) {
        return;
      }
    }
  }

  protected void paint(Graphics g) {
    int w = getWidth(), h = getHeight();
    for (int y = 0; y < h; y += 4) {  // a sky that darkens downward
      g.setColor(20 + y * 40 / h, 24 + y * 30 / h, 80 + y * 90 / h);
      g.fillRect(0, y, w, 4);
    }
    g.setColor(0xffffff);
    g.setFont(Font.getFont(Font.FACE_SYSTEM, Font.STYLE_BOLD, Font.SIZE_LARGE));
    g.drawString("Rondo Test Game", w / 2, 6, Graphics.TOP | Graphics.HCENTER);
    g.setFont(Font.getFont(Font.FACE_SYSTEM, Font.STYLE_PLAIN, Font.SIZE_SMALL));
    g.drawString("key " + lastKey + " action " + getGameAction(lastKey) + "  " + fps + " fps  starts " + starts, 6, 28, Graphics.TOP | Graphics.LEFT);
    g.setColor(0xffd24d);
    g.fillArc(ballX - 8, ballY - 8, 16, 16, 0, 360);
    g.setColor(0xff8fc8);
    g.fillRect(px - 10, py - 10, 20, 20);
    g.setColor(0xffffff);
    g.drawRect(px - 10, py - 10, 20, 20);
    g.drawString(note, w / 2, h - 44, Graphics.TOP | Graphics.HCENTER);
    g.drawString("Beep", 6, h - 6, Graphics.BOTTOM | Graphics.LEFT);
    g.drawString("Center: tune", w / 2, h - 6, Graphics.BOTTOM | Graphics.HCENTER);
    g.drawString("Exit", w - 6, h - 6, Graphics.BOTTOM | Graphics.RIGHT);
  }

  protected void keyPressed(int code) {
    lastKey = code;
    switch (getGameAction(code)) {
      case UP: py -= 8; break;
      case DOWN: py += 8; break;
      case LEFT: px -= 8; break;
      case RIGHT: px += 8; break;
      case FIRE: playTune(); return;
      default: break;
    }
    if (code == -6) beep();
    else if (code == -7) {
      midlet.notifyDestroyed();
    }
    px = Math.max(10, Math.min(getWidth() - 10, px));
    py = Math.max(50, Math.min(getHeight() - 10, py));
  }

  private void beep() {
    try {
      Manager.playTone(72, 150, 80);
      note = "beep";
    } catch (Exception e) {
      note = "tone: " + e;
    }
  }

  private void closeTune() {
    if (tune != null) {
      tune.close();
      tune = null;
    }
  }

  private void playTune() {
    try {
      closeTune();
      InputStream in = getClass().getResourceAsStream("/test.mid");
      tune = Manager.createPlayer(in, "audio/midi");
      tune.realize();
      tune.prefetch();
      tune.start();
      note = "playing";
    } catch (Exception e) {
      note = "tune: " + e;
    }
  }

  protected void showNotify() {}

  protected void hideNotify() {}
}
