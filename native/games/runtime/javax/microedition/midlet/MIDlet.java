package javax.microedition.midlet;

import rondo.midp.Host;

/** MIDP's MIDlet: what a game extends. The host starts, pauses and ends it (rondo.midp.Host). */
public abstract class MIDlet {
  protected MIDlet() {}

  /** the host starts, pauses and ends it (not MIDP) */
  public final void hostStart() throws Throwable {
    startApp();
  }

  public final void hostPause() {
    pauseApp();
  }

  public final void hostDestroy() throws Throwable {
    destroyApp(true);
  }

  protected abstract void startApp() throws MIDletStateChangeException;

  protected abstract void pauseApp();

  protected abstract void destroyApp(boolean unconditional) throws MIDletStateChangeException;

  public final void notifyDestroyed() {
    Host.leave();
  }

  public final void notifyPaused() {}

  public final void resumeRequest() {}

  public final String getAppProperty(String key) {
    return Host.property(key);
  }

  public final boolean platformRequest(String url) throws javax.microedition.io.ConnectionNotFoundException {
    return false;
  }

  public final int checkPermission(String permission) {
    return 1;
  }
}
