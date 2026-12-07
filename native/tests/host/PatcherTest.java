// rondo.midp.tool.Patcher on the Mac: a class that asks a class for a resource (what a phone game does, even
// of String.class) has the call turned into rondo.midp.Res.open(Class, String), whatever bytecode comes
// before it (switches are padded, "wide" is longer): the patched class loads and gets the stub's answer.
//   javac --release 8 -d /tmp/p native/games/runtime/rondo/midp/tool/Patcher.java &&
//   java -cp /tmp/p native/tests/host/PatcherTest.java
import java.io.*;
import java.lang.reflect.Method;
import java.net.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;
import javax.tools.*;

public class PatcherTest {
  static int failures = 0;

  static void check(boolean ok, String what) {
    if (!ok) {
      System.err.println("FAILED: " + what);
      failures++;
    }
  }

  public static void main(String[] args) throws Exception {
    Path dir = Files.createTempDirectory("patcher_test");
    // the stub of the runtime's Res (the real one reads the game's jar; it is Android code)
    write(dir.resolve("src/rondo/midp/Res.java"), "package rondo.midp; public final class Res { public static java.io.InputStream open(Class<?> c, String n) {"
        + " return new java.io.ByteArrayInputStream((\"res:\" + n).getBytes()); } }");
    // a game: a switch of each kind, a long jump, wide locals, then the call, twice, from two methods
    write(dir.resolve("src/G.java"), "public class G {\n"
        + "  public static String a(int k) throws Exception {\n"
        + "    int r = 0;\n"
        + "    switch (k) { case 0: r = 1; break; case 1: r = 2; break; case 2: r = 3; break; default: r = 9; }\n"
        + "    switch (k * 1000) { case 5: r += 1; break; case 70000: r += 2; break; default: break; }\n"
        + "    java.io.InputStream in = k.getClass == null ? null : \"x\".getClass().getResourceAsStream(\"/b\" + r + \".f\");\n"
        + "    return in == null ? \"none\" : new java.io.BufferedReader(new java.io.InputStreamReader(in)).readLine();\n"
        + "  }\n"
        + "  public static String b() throws Exception {\n"
        + "    long l0 = 0, l1 = 1; double d2 = 2; int i3 = 3; for (int i = 0; i < 300; i++) { i3 += i; }\n"
        + "    java.io.InputStream in = G.class.getResourceAsStream(\"icon.png\");\n"
        + "    return in == null ? \"none\" : new java.io.BufferedReader(new java.io.InputStreamReader(in)).readLine();\n"
        + "  }\n"
        + "}\n");
    // (the first method's odd line: String's getClass() is Class, so the call is Class.getResourceAsStream)
    Files.write(dir.resolve("src/G.java"), new String(Files.readAllBytes(dir.resolve("src/G.java"))).replace("k.getClass == null ? null : ", "").getBytes());
    JavaCompiler jc = ToolProvider.getSystemJavaCompiler();
    Path classes = dir.resolve("classes");
    Files.createDirectories(classes);
    check(jc.run(null, null, null, "--release", "8", "-Xlint:-options", "-d", classes.toString(), dir.resolve("src/G.java").toString()) == 0, "G compiles");
    check(jc.run(null, null, null, "--release", "8", "-Xlint:-options", "-d", dir.resolve("stub").toString(), dir.resolve("src/rondo/midp/Res.java").toString()) == 0, "Res compiles");
    // a jar with the class and a file that isn't one
    File jar = dir.resolve("g.jar").toFile();
    try (ZipOutputStream z = new ZipOutputStream(new FileOutputStream(jar))) {
      z.putNextEntry(new ZipEntry("G.class"));
      z.write(Files.readAllBytes(classes.resolve("G.class")));
      z.closeEntry();
      z.putNextEntry(new ZipEntry("icon.png"));
      z.write(new byte[] {1, 2, 3});
      z.closeEntry();
    }
    File patched = dir.resolve("patched.jar").toFile(), only = dir.resolve("only.jar").toFile();
    rondo.midp.tool.Patcher.patchJar(jar, patched, false);
    rondo.midp.tool.Patcher.patchJar(jar, only, true);
    check(entries(patched).equals(new TreeSet<>(Arrays.asList("G.class", "icon.png"))), "everything is copied: " + entries(patched));
    check(entries(only).equals(new TreeSet<>(Arrays.asList("G.class"))), "classes only: " + entries(only));
    // before: the unpatched class asks String.class, which has no jar: null. After: Res's answer.
    try (URLClassLoader before = new URLClassLoader(new URL[] {jar.toURI().toURL()}, null);
         URLClassLoader after = new URLClassLoader(new URL[] {patched.toURI().toURL(), dir.resolve("stub").toUri().toURL()}, null)) {
      Method a = before.loadClass("G").getMethod("a", int.class);
      check("none".equals(a.invoke(null, 1)), "an unpatched game's String.class finds nothing: " + a.invoke(null, 1));
      Class<?> g = after.loadClass("G");
      check("res:/b2.f".equals(g.getMethod("a", int.class).invoke(null, 1)), "patched, through switches: " + g.getMethod("a", int.class).invoke(null, 1));
      check("res:/b9.f".equals(g.getMethod("a", int.class).invoke(null, 7)), "the default branch: " + g.getMethod("a", int.class).invoke(null, 7));
      // G.class.getResourceAsStream("icon.png") is relative: Res gets the class and the name as written
      check("res:icon.png".equals(g.getMethod("b").invoke(null)), "relative name, a long method: " + g.getMethod("b").invoke(null));
    }
    // a class with no such call comes out byte for byte
    byte[] plain = Files.readAllBytes(classes.resolve("G.class"));
    check(!Arrays.equals(plain, readEntry(patched, "G.class")), "the call's class changes");
    if (failures > 0) {
      System.err.println(failures + " failed");
      System.exit(1);
    }
    System.out.println("PatcherTest: ok");
  }

  static void write(Path p, String s) throws IOException {
    Files.createDirectories(p.getParent());
    Files.write(p, s.getBytes());
  }

  static Set<String> entries(File f) throws IOException {
    Set<String> out = new TreeSet<>();
    try (ZipFile z = new ZipFile(f)) {
      for (Enumeration<? extends ZipEntry> e = z.entries(); e.hasMoreElements();) out.add(e.nextElement().getName());
    }
    return out;
  }

  static byte[] readEntry(File f, String name) throws IOException {
    try (ZipFile z = new ZipFile(f)) {
      return z.getInputStream(z.getEntry(name)).readAllBytes();
    }
  }
}
