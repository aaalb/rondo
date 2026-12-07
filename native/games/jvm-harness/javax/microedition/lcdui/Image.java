package javax.microedition.lcdui;

import java.io.IOException;
import java.io.InputStream;

public class Image {
  final int w, h;
  boolean mutable;
  Image(int w, int h, boolean m) { this.w = w; this.h = h; mutable = m; }
  public static Image createImage(int w, int h) { if (w <= 0 || h <= 0) throw new IllegalArgumentException(); harness.H.images++; return new Image(w, h, true); }
  public static Image createImage(byte[] d, int off, int len) { harness.H.images++; return new Image(8, 8, false); }
  public static Image createRGBImage(int[] rgb, int w, int h, boolean alpha) {
    if (w <= 0 || h <= 0 || rgb.length < w * h) throw new IllegalArgumentException("rgb " + rgb.length + " " + w + "x" + h);
    harness.H.images++;
    return new Image(w, h, false);
  }
  public Graphics getGraphics() { if (!mutable) throw new IllegalStateException(); return new Graphics(w, h); }
  public int getWidth() { return w; }
  public int getHeight() { return h; }
}
