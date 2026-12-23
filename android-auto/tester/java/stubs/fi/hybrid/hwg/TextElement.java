package fi.hybrid.hwg;
/** PC stand-in (compile and tests only, never on the unit). */
public class TextElement extends Drawable {
    public int getWidth() { return w; }
    public void setPosition(int x, int y) { px = x; py = y; }
    public void setOpacity(float f) { opacity = f; }
    public String s; public Font font;
    public void setString(String x) { s = x; }
    public void setFont(Font f) { font = f; }
    public Font getFont() { return font; }
    public void setColor(int argb) { colour = argb; }
    public int getColor() { return colour; }
}
