package javax.microedition.midlet;

import harness.H;

public abstract class MIDlet {
  protected MIDlet() {}
  protected abstract void startApp() throws MIDletStateChangeException;
  protected abstract void pauseApp();
  protected abstract void destroyApp(boolean unconditional) throws MIDletStateChangeException;
  public final void hostStart() throws Throwable { startApp(); }
  public final void notifyDestroyed() { H.say("notifyDestroyed"); }
  public final void notifyPaused() {}
  public final void resumeRequest() {}
  public final String getAppProperty(String key) { return H.prop(key); }
  public final boolean platformRequest(String url) throws javax.microedition.io.ConnectionNotFoundException { H.say("platformRequest " + url); return false; }
  public final int checkPermission(String permission) { return 1; }
}
