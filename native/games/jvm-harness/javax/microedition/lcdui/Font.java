package javax.microedition.lcdui;

public final class Font {
  public static final int STYLE_PLAIN = 0, STYLE_BOLD = 1, STYLE_ITALIC = 2, STYLE_UNDERLINED = 4, SIZE_MEDIUM = 0, SIZE_SMALL = 8, SIZE_LARGE = 16, FACE_SYSTEM = 0, FACE_MONOSPACE = 32, FACE_PROPORTIONAL = 64;
  private final int size;
  private Font(int size) { this.size = size; }
  public static Font getDefaultFont() { return new Font(0); }
  public static Font getFont(int face, int style, int size) { return new Font(size); }
  public int getHeight() { return size == 8 ? 12 : size == 16 ? 20 : 16; }
  public int charWidth(char c) { return getHeight() / 2; }
  public int stringWidth(String s) { return s.length() * (getHeight() / 2); }
  public int getBaselinePosition() { return getHeight() - 3; }
}
