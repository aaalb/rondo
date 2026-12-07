package rondo.midp;

import java.lang.reflect.Constructor;
import javax.microedition.midlet.MIDlet;

/**
 * Rondo's Java ME runtime: runs one game's MIDlet in a process of its own (app_process, no Android
 * framework services), drawing into a file Rondo shows.
 *
 *   Main <game as dex jar> <game as it was copied> <MIDlet class> <frame file> <socket name> <width> <height> <data folder>
 */
public final class Main {
  private Main() {}

  public static void main(String[] a) throws Throwable {
    String dexJar = a[0], jar = a[1], className = a[2], frames = a[3], socket = a[4], data = a[7];
    int w = Integer.parseInt(a[5]), h = Integer.parseInt(a[6]);
    Host.init(jar, data);
    if (!Host.stats) {  // a game's System.out is debug output (one line a frame in Diamond Rush's case): a log that grows for hours
      System.setOut(new java.io.PrintStream(new java.io.OutputStream() {
        public void write(int b) {}

        public void write(byte[] b, int off, int len) {}
      }));
    }
    for (String key : new String[] {"microedition.platform", "microedition.locale", "microedition.encoding", "microedition.configuration", "microedition.profiles"})
      System.setProperty(key, Host.systemProperty(key));
    Screen.init(frames, w, h);
    Sound.init(data);
    Control.serve(socket);  // Rondo connects once it has the frame file mapped
    new java.io.File(data, "dex").mkdirs();  // where Dalvik keeps the game optimized
    ClassLoader loader = new GameLoader(dexJar, data + "/dex", Main.class.getClassLoader());
    Constructor<?> k = loader.loadClass(className).getDeclaredConstructor();
    k.setAccessible(true);
    MIDlet m = (MIDlet) k.newInstance();
    Host.midlet = m;
    m.hostStart();
    // app_process closes this process's binder connection when main returns (it is how a command line tool
    // ends), and the game's threads go on using it for sound: main stays until the game leaves (Host.exit)
    for (;;) Thread.sleep(Long.MAX_VALUE);
  }
}
