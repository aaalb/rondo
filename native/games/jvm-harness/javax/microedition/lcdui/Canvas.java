package javax.microedition.lcdui;

public abstract class Canvas extends Displayable {
  public static final int UP = 1, LEFT = 2, RIGHT = 5, DOWN = 6, FIRE = 8, GAME_A = 9, GAME_B = 10, GAME_C = 11, GAME_D = 12;
  protected Canvas() {}
  protected abstract void paint(Graphics g);
  protected void keyPressed(int k) {}
  protected void keyReleased(int k) {}
  protected void keyRepeated(int k) {}
  protected void showNotify() {}
  protected void hideNotify() {}
  public final void repaint() { harness.H.repaints++; }
  public final void repaint(int x, int y, int w, int h) { harness.H.repaints++; }
  public final void serviceRepaints() {}
  public void setFullScreenMode(boolean m) { harness.H.say("setFullScreenMode " + m); }
  public boolean isDoubleBuffered() { return true; }
  public final void hostKey(int code, boolean down) { if (down) keyPressed(code); else keyReleased(code); }
  public final void hostPaint(Graphics g) { paint(g); }
}
