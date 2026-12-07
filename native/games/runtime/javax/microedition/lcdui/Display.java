package javax.microedition.lcdui;

import javax.microedition.midlet.MIDlet;
import rondo.midp.Screen;

public class Display {
  private static final Display only = new Display();
  private Displayable current;

  public static Display getDisplay(MIDlet m) {
    return only;
  }

  /** the displayable now shown, for the host (not MIDP) */
  public static Displayable hostCurrent() {
    return only.current;
  }

  public Displayable getCurrent() {
    return current;
  }

  public void setCurrent(Displayable d) {
    if (d == null) return;
    Displayable old = current;
    if (old != null && old != d) {
      old.shown = false;
      if (old instanceof Canvas) ((Canvas) old).hideNotify();
    }
    current = d;
    d.shown = true;
    if (d instanceof Canvas) {
      ((Canvas) d).showNotify();
      ((Canvas) d).repaint();
    }
  }

  public void setCurrent(Alert a, Displayable next) {
    setCurrent(next);
  }

  public void callSerially(Runnable r) {
    Screen.later(r);
  }

  public boolean isColor() {
    return true;
  }

  public int numColors() {
    return 1 << 24;
  }

  public int numAlphaLevels() {
    return 256;
  }

  public boolean flashBacklight(int duration) {
    return false;
  }

  public boolean vibrate(int duration) {
    return false;
  }
}
