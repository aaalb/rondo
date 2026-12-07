package javax.microedition.lcdui;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;

/** MIDP's Graphics drawn on an android.graphics.Canvas (Skia, in software). */
public class Graphics {
  public static final int HCENTER = 1, VCENTER = 2, LEFT = 4, RIGHT = 8, TOP = 16, BOTTOM = 32, BASELINE = 64;
  public static final int SOLID = 0, DOTTED = 1;

  final Canvas canvas;
  private final int width, height;
  private final Paint paint = new Paint();
  private final Paint bitmapPaint = new Paint();
  private int color = 0, stroke = SOLID, tx, ty;
  private int clipX, clipY, clipW, clipH;
  private Font font = Font.getDefaultFont();
  private final RectF rectF = new RectF();
  private final Rect rect = new Rect();
  private final Path path = new Path();

  public Graphics(Canvas canvas, int width, int height) {
    this.canvas = canvas;
    this.width = width;
    this.height = height;
    paint.setStyle(Paint.Style.FILL);
    bitmapPaint.setFilterBitmap(false);
    reset();
  }

  /** the state a new Graphics has, for a screen painted again */
  public void reset() {
    canvas.restoreToCount(1);
    canvas.save();
    tx = ty = 0;
    setClip(0, 0, width, height);
    setColor(0);
    stroke = SOLID;
    font = Font.getDefaultFont();
  }

  public void translate(int x, int y) {
    tx += x;
    ty += y;
    canvas.translate(x, y);
    clipX -= x;
    clipY -= y;
  }

  public int getTranslateX() {
    return tx;
  }

  public int getTranslateY() {
    return ty;
  }

  public int getColor() {
    return color;
  }

  public int getRedComponent() {
    return color >> 16 & 255;
  }

  public int getGreenComponent() {
    return color >> 8 & 255;
  }

  public int getBlueComponent() {
    return color & 255;
  }

  public int getGrayScale() {
    return (getRedComponent() * 30 + getGreenComponent() * 59 + getBlueComponent() * 11) / 100;
  }

  public void setColor(int red, int green, int blue) {
    if ((red | green | blue) >>> 8 != 0) throw new IllegalArgumentException();
    setColor(red << 16 | green << 8 | blue);
  }

  public void setColor(int rgb) {
    color = rgb & 0xffffff;
    paint.setColor(0xff000000 | color);
  }

  public void setGrayScale(int value) {
    setColor(value, value, value);
  }

  public Font getFont() {
    return font;
  }

  public void setFont(Font f) {
    font = f == null ? Font.getDefaultFont() : f;
  }

  public void setStrokeStyle(int style) {
    stroke = style;
  }

  public int getStrokeStyle() {
    return stroke;
  }

  public int getClipX() {
    return clipX;
  }

  public int getClipY() {
    return clipY;
  }

  public int getClipWidth() {
    return clipW;
  }

  public int getClipHeight() {
    return clipH;
  }

  public void clipRect(int x, int y, int w, int h) {
    int x1 = Math.max(clipX, x), y1 = Math.max(clipY, y), x2 = Math.min(clipX + clipW, x + w), y2 = Math.min(clipY + clipH, y + h);
    setClip(x1, y1, Math.max(0, x2 - x1), Math.max(0, y2 - y1));
  }

  public void setClip(int x, int y, int w, int h) {
    clipX = x;
    clipY = y;
    clipW = Math.max(0, w);
    clipH = Math.max(0, h);
    // Canvas.clipRect only narrows: restore the whole, then narrow again
    canvas.restoreToCount(1);
    canvas.save();
    canvas.translate(tx, ty);
    canvas.clipRect(x, y, x + clipW, y + clipH);
  }

  private void lines(Paint p) {
    p.setPathEffect(stroke == DOTTED ? new android.graphics.DashPathEffect(new float[] {2, 2}, 0) : null);
  }

  public void drawLine(int x1, int y1, int x2, int y2) {
    paint.setStyle(Paint.Style.STROKE);
    paint.setStrokeWidth(1);
    lines(paint);
    canvas.drawLine(x1 + 0.5f, y1 + 0.5f, x2 + 0.5f, y2 + 0.5f, paint);
    paint.setStyle(Paint.Style.FILL);
  }

  public void drawRect(int x, int y, int w, int h) {
    if (w < 0 || h < 0) return;
    paint.setStyle(Paint.Style.STROKE);
    paint.setStrokeWidth(1);
    lines(paint);
    canvas.drawRect(x + 0.5f, y + 0.5f, x + w + 0.5f, y + h + 0.5f, paint);
    paint.setStyle(Paint.Style.FILL);
  }

  public void fillRect(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    canvas.drawRect(x, y, x + w, y + h, paint);
  }

  public void drawRoundRect(int x, int y, int w, int h, int aw, int ah) {
    paint.setStyle(Paint.Style.STROKE);
    paint.setStrokeWidth(1);
    rectF.set(x + 0.5f, y + 0.5f, x + w + 0.5f, y + h + 0.5f);
    canvas.drawRoundRect(rectF, aw / 2f, ah / 2f, paint);
    paint.setStyle(Paint.Style.FILL);
  }

  public void fillRoundRect(int x, int y, int w, int h, int aw, int ah) {
    rectF.set(x, y, x + w, y + h);
    canvas.drawRoundRect(rectF, aw / 2f, ah / 2f, paint);
  }

  public void drawArc(int x, int y, int w, int h, int startAngle, int arcAngle) {
    paint.setStyle(Paint.Style.STROKE);
    paint.setStrokeWidth(1);
    rectF.set(x + 0.5f, y + 0.5f, x + w + 0.5f, y + h + 0.5f);
    canvas.drawArc(rectF, -startAngle, -arcAngle, false, paint);
    paint.setStyle(Paint.Style.FILL);
  }

  public void fillArc(int x, int y, int w, int h, int startAngle, int arcAngle) {
    rectF.set(x, y, x + w, y + h);
    canvas.drawArc(rectF, -startAngle, -arcAngle, true, paint);
  }

  public void fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3) {
    path.reset();
    path.moveTo(x1, y1);
    path.lineTo(x2, y2);
    path.lineTo(x3, y3);
    path.close();
    canvas.drawPath(path, paint);
  }

  private float textX(int x, int w, int anchor) {
    return (anchor & HCENTER) != 0 ? x - w / 2f : (anchor & RIGHT) != 0 ? x - w : x;
  }

  private float baselineY(int y, int anchor) {
    if ((anchor & BASELINE) != 0) return y;
    if ((anchor & BOTTOM) != 0) return y - (font.getHeight() - font.getBaselinePosition());
    if ((anchor & VCENTER) != 0) return y - font.getHeight() / 2f + font.getBaselinePosition();
    return y + font.getBaselinePosition();
  }

  public void drawString(String str, int x, int y, int anchor) {
    Paint p = font.paint;
    p.setColor(0xff000000 | color);
    canvas.drawText(str, textX(x, font.stringWidth(str), anchor), baselineY(y, anchor), p);
  }

  public void drawSubstring(String str, int offset, int len, int x, int y, int anchor) {
    drawString(str.substring(offset, offset + len), x, y, anchor);
  }

  public void drawChar(char c, int x, int y, int anchor) {
    drawString(String.valueOf(c), x, y, anchor);
  }

  public void drawChars(char[] data, int offset, int length, int x, int y, int anchor) {
    drawString(new String(data, offset, length), x, y, anchor);
  }

  private float imageX(int x, int w, int anchor) {
    return (anchor & HCENTER) != 0 ? x - w / 2f : (anchor & RIGHT) != 0 ? x - w : x;
  }

  private float imageY(int y, int h, int anchor) {
    return (anchor & VCENTER) != 0 ? y - h / 2f : (anchor & BOTTOM) != 0 ? y - h : y;
  }

  public void drawImage(Image img, int x, int y, int anchor) {
    if (img == null) throw new NullPointerException();
    canvas.drawBitmap(img.bitmap, imageX(x, img.getWidth(), anchor), imageY(y, img.getHeight(), anchor), bitmapPaint);
  }

  /** the sprite transforms of MIDP 2.0 (game.Sprite.TRANS_*: 0 none, 1 mirror then 180, 2 mirror, 3 180, 4 mirror then 270, 5 90, 6 270, 7 mirror then 90) */
  static Bitmap transformed(Bitmap b, int transform) {
    if (transform == 0) return b;
    Matrix m = new Matrix();
    float w = b.getWidth(), h = b.getHeight();
    switch (transform) {
      case 1: m.setScale(1, -1); m.postTranslate(0, h); break;
      case 2: m.setScale(-1, 1); m.postTranslate(w, 0); break;
      case 3: m.setScale(-1, -1); m.postTranslate(w, h); break;
      case 4: m.setScale(-1, 1); m.postTranslate(w, 0); m.postRotate(270); m.postTranslate(0, w); break;
      case 5: m.setRotate(90); m.postTranslate(h, 0); break;
      case 6: m.setRotate(270); m.postTranslate(0, w); break;
      case 7: m.setScale(-1, 1); m.postTranslate(w, 0); m.postRotate(90); m.postTranslate(h, 0); break;
      default: throw new IllegalArgumentException();
    }
    return Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, false);
  }

  public void drawRegion(Image src, int xSrc, int ySrc, int width, int height, int transform, int xDest, int yDest, int anchor) {
    Bitmap part;
    try {
      part = Bitmap.createBitmap(src.bitmap, xSrc, ySrc, width, height);
    } catch (RuntimeException e) {
      rondo.midp.Host.log("drawRegion " + src.getWidth() + "x" + src.getHeight() + " at " + xSrc + "," + ySrc + " " + width + "x" + height + ": " + e);
      throw e;
    }
    Bitmap b = transformed(part, transform);
    canvas.drawBitmap(b, imageX(xDest, b.getWidth(), anchor), imageY(yDest, b.getHeight(), anchor), bitmapPaint);
  }

  public void drawRGB(int[] rgbData, int offset, int scanlength, int x, int y, int width, int height, boolean processAlpha) {
    canvas.drawBitmap(rgbData, offset, scanlength, x, y, width, height, processAlpha, bitmapPaint);
  }

  public void copyArea(int xSrc, int ySrc, int width, int height, int xDest, int yDest, int anchor) {
    throw new IllegalStateException();
  }
}
