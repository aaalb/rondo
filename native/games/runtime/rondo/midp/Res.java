package rondo.midp;

import java.io.InputStream;

/**
 * Where a game's Class.getResourceAsStream goes. On a phone every class shares one loader, so a game may
 * ask any class for its files (Diamond Rush asks String.class). On Dalvik a boot class has no jar to look
 * in, so the converter (tool/Patcher) points every such call here, with the class it was asked of.
 */
public final class Res {
  private Res() {}

  public static InputStream open(Class<?> c, String name) {
    if (!name.startsWith("/") && c != null) {  // relative: to the class's package, as Class does
      String n = c.getName();
      int dot = n.lastIndexOf('.');
      if (dot > 0) name = n.substring(0, dot).replace('.', '/') + "/" + name;
    }
    return Host.resource(name);
  }
}
