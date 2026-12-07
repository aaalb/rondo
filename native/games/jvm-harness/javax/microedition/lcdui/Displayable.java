package javax.microedition.lcdui;

public abstract class Displayable {
  boolean shown;
  public int getWidth() { return harness.H.W; }
  public int getHeight() { return harness.H.HT; }
  public boolean isShown() { return shown; }
  public String getTitle() { return null; }
  public void setTitle(String s) {}
  public void addCommand(Command c) {}
  public void removeCommand(Command c) {}
  public void setCommandListener(CommandListener l) {}
}
