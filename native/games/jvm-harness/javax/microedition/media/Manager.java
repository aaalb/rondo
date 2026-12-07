package javax.microedition.media;

import java.io.*;

public final class Manager {
  public static Player createPlayer(InputStream s, String type) throws IOException, MediaException {
    byte[] b = new byte[4096]; int n, total = 0;
    while ((n = s.read(b)) > 0) total += n;
    harness.H.say("createPlayer " + type + " " + total + " bytes");
    return new Player() {
      int state = UNREALIZED;
      public void realize() { state = REALIZED; }
      public void prefetch() { state = PREFETCHED; }
      public void start() { state = STARTED; harness.H.say("player start"); }
      public void stop() { state = PREFETCHED; }
      public void deallocate() { state = REALIZED; }
      public void close() { state = CLOSED; }
      public long setMediaTime(long t) { return t; }
      public long getMediaTime() { return 0; }
      public int getState() { return state; }
      public long getDuration() { return 1000000; }
      public String getContentType() { return type; }
      public void setLoopCount(int c) {}
      public void addPlayerListener(PlayerListener l) {}
      public void removePlayerListener(PlayerListener l) {}
      public Control[] getControls() { return new Control[0]; }
      public Control getControl(String t) { return new javax.microedition.media.control.VolumeControl() { int l = 100; public void setMute(boolean m) {} public boolean isMuted() { return false; } public int setLevel(int x) { l = x; return x; } public int getLevel() { return l; } }; }
    };
  }
}
