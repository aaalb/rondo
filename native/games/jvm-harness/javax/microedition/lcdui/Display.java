package javax.microedition.lcdui;

import javax.microedition.midlet.MIDlet;

public class Display {
  private static final Display only = new Display();
  private Displayable current;
  public static Display getDisplay(MIDlet m) { return only; }
  public static Displayable hostCurrent() { return only.current; }
  public Displayable getCurrent() { return current; }
  public void setCurrent(Displayable d) { current = d; d.shown = true; harness.H.say("setCurrent " + d.getClass().getName()); if (d instanceof Canvas) ((Canvas) d).showNotify(); }
  public void setCurrent(Alert a, Displayable next) { setCurrent(next); }
  public void callSerially(Runnable r) { new Thread(r).start(); }
  public boolean isColor() { return true; }
  public int numColors() { return 1 << 24; }
  public int numAlphaLevels() { return 256; }
  public boolean flashBacklight(int d) { return false; }
  public boolean vibrate(int d) { harness.H.say("vibrate " + d); return false; }
}
