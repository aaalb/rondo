package javax.microedition.lcdui.game;

import android.graphics.Canvas;
import android.graphics.Bitmap;
import javax.microedition.lcdui.Graphics;
import rondo.midp.Screen;

public abstract class GameCanvas extends javax.microedition.lcdui.Canvas {
  public static final int UP_PRESSED = 1 << 1, DOWN_PRESSED = 1 << 6, LEFT_PRESSED = 1 << 2, RIGHT_PRESSED = 1 << 5, FIRE_PRESSED = 1 << 8,
      GAME_A_PRESSED = 1 << 9, GAME_B_PRESSED = 1 << 10, GAME_C_PRESSED = 1 << 11, GAME_D_PRESSED = 1 << 12;

  private final Bitmap buffer;
  private final Graphics graphics;
  private final boolean suppress;

  protected GameCanvas(boolean suppressKeyEvents) {
    suppress = suppressKeyEvents;
    buffer = Bitmap.createBitmap(Screen.width, Screen.height, Bitmap.Config.ARGB_8888);
    graphics = new Graphics(new Canvas(buffer), Screen.width, Screen.height);
    graphics.setColor(0xffffff);
    graphics.fillRect(0, 0, Screen.width, Screen.height);
  }

  protected Graphics getGraphics() {
    graphics.reset();
    return graphics;
  }

  public void flushGraphics() {
    Screen.publish(buffer);
  }

  public void flushGraphics(int x, int y, int width, int height) {
    Screen.publish(buffer);
  }

  public int getKeyStates() {
    return Screen.keyStates();
  }

  public void paint(Graphics g) {
    Screen.publish(buffer);
  }
}
