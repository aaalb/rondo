package javax.microedition.lcdui;

public class Graphics {
  public static final int HCENTER = 1, VCENTER = 2, LEFT = 4, RIGHT = 8, TOP = 16, BOTTOM = 32, BASELINE = 64;
  int w, h, cx, cy, cw, ch, tx, ty;
  public Graphics(int w, int h) { this.w = w; this.h = h; cw = w; ch = h; }
  public void translate(int x, int y) { tx += x; ty += y; cx -= x; cy -= y; }
  public void setColor(int r, int g, int b) {}
  public void setColor(int rgb) {}
  public void setFont(Font f) {}
  public void clipRect(int x, int y, int w, int h) { setClip(Math.max(cx, x), Math.max(cy, y), Math.min(cx + cw, x + w) - Math.max(cx, x), Math.min(cy + ch, y + h) - Math.max(cy, y)); }
  public void setClip(int x, int y, int w, int h) { cx = x; cy = y; cw = w; ch = h; }
  public int getClipX() { return cx; }
  public int getClipY() { return cy; }
  public int getClipWidth() { return cw; }
  public int getClipHeight() { return ch; }
  public void drawLine(int a, int b, int c, int d) {}
  public void drawRect(int a, int b, int c, int d) {}
  public void fillRect(int a, int b, int c, int d) {}
  public void drawRoundRect(int a, int b, int c, int d, int e, int f) {}
  public void fillRoundRect(int a, int b, int c, int d, int e, int f) {}
  public void drawString(String s, int x, int y, int a) { harness.H.text(s); }
  public void drawImage(Image i, int x, int y, int a) { if (i == null) throw new NullPointerException("drawImage(null)"); }
  public void drawRegion(Image i, int xs, int ys, int w, int h, int t, int xd, int yd, int a) {
    if (i == null) throw new NullPointerException("drawRegion(null)");
    if (xs < 0 || ys < 0 || xs + w > i.w || ys + h > i.h) throw new IllegalArgumentException("drawRegion " + i.w + "x" + i.h + " from " + xs + "," + ys + " " + w + "x" + h);
  }
}
