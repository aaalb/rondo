package harness;

import java.io.*;
import java.net.*;
import java.util.*;
import java.util.zip.*;
import javax.microedition.lcdui.*;
import javax.microedition.midlet.MIDlet;

/** Runs a MIDlet on a desktop JVM with no-op graphics: for finding where a game stops, with the JVM's own NullPointerException messages. */
public class H {
  public static final int W = 320, HT = 240;
  public static volatile int repaints, images;
  static final Map<String, String> props = new HashMap<>();
  static final long t0 = System.currentTimeMillis();
  public static void say(String s) { System.out.println("[" + (System.currentTimeMillis() - t0) + " ms] " + s); }
  static String lastText = "";
  /** the words the game draws, each once in a row: what the screen would say */
  public static void text(String s) { if (!s.equals(lastText)) { lastText = s; say("draws \"" + s + "\""); } }
  public static String prop(String k) { String v = props.get(k); return v; }
  static ZipFile jar;
  /** a resource of the game's jar, whole and in memory as a phone gives it */
  public static InputStream resource(String name) {
    try {
      while (name.startsWith("/")) name = name.substring(1);
      ZipEntry e = jar.getEntry(name);
      if (e == null) { say("no resource " + name); return null; }
      ByteArrayOutputStream b = new ByteArrayOutputStream();
      InputStream in = jar.getInputStream(e);
      byte[] buf = new byte[8192];
      int n;
      while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
      return new ByteArrayInputStream(b.toByteArray());
    } catch (IOException e) { return null; }
  }

  public static void main(String[] a) throws Throwable {
    ZipFile z = new ZipFile(a[0]);
    jar = z;
    BufferedReader r = new BufferedReader(new InputStreamReader(z.getInputStream(z.getEntry("META-INF/MANIFEST.MF"))));
    String line;
    while ((line = r.readLine()) != null) { int c = line.indexOf(':'); if (c > 0) props.put(line.substring(0, c), line.substring(c + 1).trim()); }
    System.setProperty("microedition.platform", a.length > 2 ? a[2] : "Rondo");
    System.setProperty("microedition.locale", "en-US");
    ClassLoader cl = new URLClassLoader(new URL[] {new File(a[0]).toURI().toURL()}, H.class.getClassLoader());
    Class<?> c = cl.loadClass(a[1]);
    java.lang.reflect.Constructor<?> k = c.getDeclaredConstructor();
    k.setAccessible(true);
    MIDlet m = (MIDlet) k.newInstance();
    say("starting " + a[1]);
    m.hostStart();
    say("startApp returned");
    String script = System.getProperty("harness.keys", "");
    final List<int[]> keys = new ArrayList<>();
    for (String ks : script.split(",")) if (!ks.isEmpty()) { String[] p = ks.split(":"); keys.add(new int[] {Integer.parseInt(p[0]), Integer.parseInt(p[1])}); }
    int runFor = Integer.parseInt(System.getProperty("harness.run", "10000"));
    int next = 0;
    for (long t = 0; t < runFor; t += 50) {
      Thread.sleep(50);
      while (next < keys.size() && keys.get(next)[0] <= t) {
        int code = keys.get(next++)[1];
        Displayable d = Display.hostCurrent();
        say("key " + code);
        if (d instanceof Canvas) { ((Canvas) d).hostKey(code, true); Thread.sleep(120); t += 120; ((Canvas) d).hostKey(code, false); }
      }
    }
    say("done after " + runFor + " ms");
    System.exit(0);
  }
}
