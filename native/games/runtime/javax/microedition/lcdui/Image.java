package javax.microedition.lcdui;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import java.io.IOException;
import java.io.InputStream;
import rondo.midp.Host;

public class Image {
  Bitmap bitmap;
  private final boolean mutable;

  Image(Bitmap b, boolean mutable) {
    bitmap = b;
    this.mutable = mutable;
  }

  public static Image createImage(int width, int height) {
    if (width <= 0 || height <= 0) {
      Host.log("createImage(" + width + ", " + height + ")");
      throw new IllegalArgumentException();
    }
    Bitmap b = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
    b.eraseColor(Color.WHITE);  // a new mutable image is white
    return new Image(b, true);
  }

  public static Image createImage(String name) throws IOException {
    InputStream in = Host.resource(name);
    if (in == null) throw new IOException(name);
    try {
      return createImage(in);
    } finally {
      in.close();
    }
  }

  public static Image createImage(InputStream in) throws IOException {
    Bitmap b = BitmapFactory.decodeStream(in);
    if (b == null) throw new IOException("not an image");
    return new Image(b.getConfig() == Bitmap.Config.ARGB_8888 ? b : b.copy(Bitmap.Config.ARGB_8888, false), false);
  }

  public static Image createImage(byte[] data, int offset, int length) {
    Bitmap b = BitmapFactory.decodeByteArray(data, offset, length);
    if (b == null) {
      Host.log("not an image: " + length + " bytes at " + offset);
      throw new IllegalArgumentException("not an image");
    }
    return new Image(b.getConfig() == Bitmap.Config.ARGB_8888 ? b : b.copy(Bitmap.Config.ARGB_8888, false), false);
  }

  public static Image createImage(Image source) {
    return new Image(source.bitmap.copy(Bitmap.Config.ARGB_8888, false), false);
  }

  public static Image createImage(Image image, int x, int y, int width, int height, int transform) {
    Bitmap b = Bitmap.createBitmap(image.bitmap, x, y, width, height);
    return new Image(Graphics.transformed(b, transform), false);
  }

  public static Image createRGBImage(int[] rgb, int width, int height, boolean processAlpha) {
    try {
      return createRGBImage0(rgb, width, height, processAlpha);
    } catch (RuntimeException e) {
      Host.log("createRGBImage(" + (rgb == null ? "null" : "" + rgb.length) + ", " + width + ", " + height + "): " + e);
      throw e;
    }
  }

  private static Image createRGBImage0(int[] rgb, int width, int height, boolean processAlpha) {
    if (!processAlpha) {
      int[] opaque = new int[width * height];
      for (int i = 0; i < opaque.length; i++) opaque[i] = rgb[i] | 0xff000000;
      rgb = opaque;
    }
    return new Image(Bitmap.createBitmap(rgb, width, height, Bitmap.Config.ARGB_8888), false);
  }

  public Graphics getGraphics() {
    if (!mutable) throw new IllegalStateException();
    return new Graphics(new Canvas(bitmap), bitmap.getWidth(), bitmap.getHeight());
  }

  public int getWidth() {
    return bitmap.getWidth();
  }

  public int getHeight() {
    return bitmap.getHeight();
  }

  public boolean isMutable() {
    return mutable;
  }

  public void getRGB(int[] rgbData, int offset, int scanlength, int x, int y, int width, int height) {
    bitmap.getPixels(rgbData, offset, scanlength, x, y, width, height);
  }
}
