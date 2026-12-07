package rondo.midp;

import java.io.InputStream;

/** The harness's Res: the game's resources from the jar it was started from (the runtime's reads them from its own jar). */
public final class Res {
  private Res() {}

  public static InputStream open(Class<?> c, String name) {
    return harness.H.resource(name);
  }
}
