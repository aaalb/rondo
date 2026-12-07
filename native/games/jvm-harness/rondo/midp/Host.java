package rondo.midp;

import java.io.File;
import java.io.InputStream;

/** The harness's Host, for the runtime's own RecordStore: a folder of saves in the temp directory (or -Dharness.data=). */
public final class Host {
  private Host() {}

  public static String dataDir() {
    String d = System.getProperty("harness.data", System.getProperty("java.io.tmpdir") + "/rondo-harness");
    new File(d).mkdirs();
    return d;
  }

  public static String property(String key) {
    return harness.H.prop(key);
  }

  public static InputStream resource(String name) {
    return harness.H.resource(name);
  }

  public static void note(String s) {
    harness.H.say(s);
  }

  public static void log(String s) {
    harness.H.say(s);
  }
}
