package fi.hybrid.hwg;
/** PC stand-in (compile and tests only, never on the unit). */
public class Bitmap extends Drawable {
    public int getWidth() { return w; }
    public int getHeight() { return h; }
    public void setPosition(int x, int y) { px = x; py = y; }
    public void setOpacity(float f) { opacity = f; }
}
