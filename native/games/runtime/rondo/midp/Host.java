package rondo.midp;

import java.io.*;
import java.util.Hashtable;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import javax.microedition.midlet.MIDlet;

/**
 * What a phone's application manager is to a game: its files (the .jar it was copied as), its manifest's
 * attributes, a folder of its own for saves, and the way out. Not MIDP: the game never sees this class.
 */
public final class Host {
  static String jarPath, dataDir;
  static MIDlet midlet;
  static final Hashtable properties = new Hashtable();
  static ZipFile jar;
  // detailed log (every sound call, the paint rate): RONDO_GAME_STATS in a development run, or a file named
  // game-stats in Rondo's data folder (beside games/), which needs no restart of Rondo
  static boolean stats = System.getenv("RONDO_GAME_STATS") != null;
  static final long started = System.currentTimeMillis();

  private Host() {}

  static void init(String originalJar, String data) throws IOException {
    jarPath = originalJar;
    dataDir = data;
    File root = new File(data).getParentFile() == null ? null : new File(data).getParentFile().getParentFile();
    if (root != null && new File(root, "game-stats").exists()) stats = true;
    jar = new ZipFile(originalJar);
    // the manifest's attributes are the game's properties (MIDlet.getAppProperty)
    ZipEntry e = jar.getEntry("META-INF/MANIFEST.MF");
    if (e != null) {
      BufferedReader in = new BufferedReader(new InputStreamReader(jar.getInputStream(e), "UTF-8"));
      String line, key = null;
      StringBuffer value = null;
      while ((line = in.readLine()) != null) {
        if (line.length() == 0) break;
        if (line.charAt(0) == ' ' && key != null) {
          value.append(line.substring(1));
          continue;
        }
        if (key != null) properties.put(key, value.toString().trim());
        int colon = line.indexOf(':');
        key = colon > 0 ? line.substring(0, colon) : null;
        value = new StringBuffer(colon > 0 ? line.substring(colon + 1) : "");
      }
      if (key != null) properties.put(key, value.toString().trim());
      in.close();
    }
  }

  public static String property(String key) {
    return (String) properties.get(key);
  }

  /** System.getProperty's MIDP keys */
  public static String systemProperty(String key) {
    if (key.equals("microedition.platform")) return "Rondo";
    if (key.equals("microedition.locale")) return "en-US";
    if (key.equals("microedition.encoding")) return "UTF-8";
    if (key.equals("microedition.configuration")) return "CLDC-1.1";
    if (key.equals("microedition.profiles")) return "MIDP-2.0";
    return null;
  }

  public static String dataDir() {
    return dataDir;
  }

  /** a resource of the game's jar ("/x.png" or "x.png"), or null */
  public static InputStream resource(String name) {
    try {
      while (name.startsWith("/")) name = name.substring(1);
      ZipEntry e = jar.getEntry(name);
      if (e == null) {
        log("no resource " + name);
        return null;
      }
      // Whole and in memory, as a phone gives it: a game reads "all of it" with one read call and marks and
      // skips in it, which a stream that inflates as it goes (partial reads, no mark) doesn't allow
      InputStream in = jar.getInputStream(e);
      ByteArrayOutputStream bytes = new ByteArrayOutputStream(e.getSize() > 0 ? (int) e.getSize() : 4096);
      byte[] buf = new byte[8192];
      int n;
      while ((n = in.read(buf)) > 0) bytes.write(buf, 0, n);
      in.close();
      return new ByteArrayInputStream(bytes.toByteArray());
    } catch (IOException e) {
      return null;
    }
  }

  /** the game ends itself (MIDlet.notifyDestroyed) */
  public static void leave() {
    Control.send("X");
    exit();
  }

  static void exit() {
    note("the game ends");
    Sound.closeAll();
    System.exit(0);
  }

  /** a line in the game's own log (game.log, Rondo's data folder): what a game saved and how it was told to end */
  public static void note(String s) {
    System.err.println("rondo: [" + (System.currentTimeMillis() - started) + " ms] " + s);
  }

  public static void log(String s) {
    android.util.Log.i("rondo-game", s);
  }
}
