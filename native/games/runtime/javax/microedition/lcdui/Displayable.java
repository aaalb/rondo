package javax.microedition.lcdui;

import java.util.Vector;
import rondo.midp.Screen;

public abstract class Displayable {
  private String title;
  private CommandListener listener;
  private final Vector commands = new Vector();
  boolean shown;

  public int getWidth() {
    return Screen.width;
  }

  public int getHeight() {
    return Screen.height;
  }

  public boolean isShown() {
    return shown;
  }

  public String getTitle() {
    return title;
  }

  public void setTitle(String s) {
    title = s;
  }

  public void addCommand(Command c) {
    if (!commands.contains(c)) commands.addElement(c);
  }

  public void removeCommand(Command c) {
    commands.removeElement(c);
  }

  public void setCommandListener(CommandListener l) {
    listener = l;
  }

  /** a soft key pressed with commands on the screen: the first one for the left key, the last for the right */
  public boolean softKey(boolean left) {
    if (listener == null || commands.isEmpty()) return false;
    Command c = (Command) (left ? commands.firstElement() : commands.lastElement());
    listener.commandAction(c, this);
    return true;
  }

  protected void sizeChanged(int w, int h) {}
}
