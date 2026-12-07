package rondo.midp;

import dalvik.system.DexClassLoader;
import java.io.InputStream;

/** The game's classes (its jar converted to dex) with its resources read from the jar it came as. */
final class GameLoader extends DexClassLoader {
  GameLoader(String dexJar, String optimizedDir, ClassLoader parent) {
    super(dexJar, optimizedDir, null, parent);
  }

  @Override
  public InputStream getResourceAsStream(String name) {
    return Host.resource(name);
  }
}
