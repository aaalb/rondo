package javax.microedition.lcdui;

import android.graphics.Paint;
import android.graphics.Typeface;

public final class Font {
  public static final int STYLE_PLAIN = 0, STYLE_BOLD = 1, STYLE_ITALIC = 2, STYLE_UNDERLINED = 4;
  public static final int SIZE_MEDIUM = 0, SIZE_SMALL = 8, SIZE_LARGE = 16;
  public static final int FACE_SYSTEM = 0, FACE_MONOSPACE = 32, FACE_PROPORTIONAL = 64;
  public static final int FONT_STATIC_TEXT = 0, FONT_INPUT_TEXT = 1;
  private static final Font[] cache = new Font[48];

  private final int face, style, size;
  final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final Paint.FontMetricsInt fm;

  private Font(int face, int style, int size) {
    this.face = face;
    this.style = style;
    this.size = size;
    int tf = (style & STYLE_BOLD) != 0 ? ((style & STYLE_ITALIC) != 0 ? Typeface.BOLD_ITALIC : Typeface.BOLD)
        : ((style & STYLE_ITALIC) != 0 ? Typeface.ITALIC : Typeface.NORMAL);
    paint.setTypeface(Typeface.create(face == FACE_MONOSPACE ? Typeface.MONOSPACE : Typeface.SANS_SERIF, tf));
    // the sizes a 240 x 320 phone's fonts had, in pixels
    paint.setTextSize(size == SIZE_SMALL ? 11 : size == SIZE_LARGE ? 18 : 14);
    paint.setUnderlineText((style & STYLE_UNDERLINED) != 0);
    fm = paint.getFontMetricsInt();
  }

  public static Font getDefaultFont() {
    return getFont(FACE_SYSTEM, STYLE_PLAIN, SIZE_MEDIUM);
  }

  public static Font getFont(int fontSpecifier) {
    return getDefaultFont();
  }

  public static Font getFont(int face, int style, int size) {
    int i = (face >> 5) * 16 + (size >> 3) * 8 + (style & 7);
    if (i < 0 || i >= cache.length) i = 0;
    synchronized (cache) {
      if (cache[i] == null) cache[i] = new Font(face, style, size);
      return cache[i];
    }
  }

  public int getStyle() {
    return style;
  }

  public int getSize() {
    return size;
  }

  public int getFace() {
    return face;
  }

  public boolean isPlain() {
    return style == 0;
  }

  public boolean isBold() {
    return (style & STYLE_BOLD) != 0;
  }

  public boolean isItalic() {
    return (style & STYLE_ITALIC) != 0;
  }

  public boolean isUnderlined() {
    return (style & STYLE_UNDERLINED) != 0;
  }

  public int getHeight() {
    return fm.descent - fm.ascent;
  }

  public int getBaselinePosition() {
    return -fm.ascent;
  }

  public int charWidth(char ch) {
    return (int) Math.ceil(paint.measureText(String.valueOf(ch)));
  }

  public int charsWidth(char[] ch, int offset, int length) {
    return (int) Math.ceil(paint.measureText(ch, offset, length));
  }

  public int stringWidth(String str) {
    return (int) Math.ceil(paint.measureText(str));
  }

  public int substringWidth(String str, int offset, int len) {
    return (int) Math.ceil(paint.measureText(str, offset, offset + len));
  }
}
