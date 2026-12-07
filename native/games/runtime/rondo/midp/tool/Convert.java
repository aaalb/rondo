package rondo.midp.tool;

import java.io.File;

/**
 * Makes a game's jar into what the Y1's Java can run: its class files made ready (Patcher), then dex by
 * dx (the Android SDK's old dexer, carried as dx.jar). Run by Rondo in a process of its own the first time
 * a game is started, with dx.jar after the runtime on the class path:
 *
 *   app_process -Xmx128m -Djava.class.path=runtime.jar:dx.jar /system/bin rondo.midp.tool.Convert <game.jar> <out.jar>
 *
 * The result is written whole to <out.jar>.part.jar and renamed, and holds only classes.dex: the game's other
 * files are read from its own jar. Exit status 0 when it is there.
 */
public final class Convert {
  private Convert() {}

  public static void main(String[] a) throws Throwable {
    File out = new File(a[1]), part = new File(a[1] + ".part.jar"), classes = new File(a[1] + ".classes.jar");  // dx goes by the extensions
    try {
      Patcher.patchJar(new File(a[0]), classes, true);
      // --no-optimize: the optimizer took 98 s for Diamond Rush's 300 KB on the Y1 and --no-optimize 27 s; Dalvik
      // optimizes what it runs anyway. dx ends the process itself when it fails.
      // by name: dx.jar is on the class path when this runs on the Y1 and isn't part of the runtime
      Class.forName("com.android.dx.command.Main").getMethod("main", String[].class)
          .invoke(null, (Object) new String[] {"--dex", "--no-optimize", "--output=" + part.getPath(), classes.getPath()});
      if (!part.renameTo(out)) System.exit(2);
    } finally {
      classes.delete();
      part.delete();
    }
    System.exit(0);
  }
}
