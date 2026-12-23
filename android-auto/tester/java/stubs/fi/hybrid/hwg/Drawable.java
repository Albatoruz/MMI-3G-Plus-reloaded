package fi.hybrid.hwg;
/** PC stand-in (compile and tests only, never on the unit). Remembers what it was told, for the PC tests. */
public abstract class Drawable {
    public int px, py, w, h, colour;
    public float opacity = 1f, sx = 1f, sy = 1f;
    public String name;
    public void setPosition(int x, int y) { px = x; py = y; }
    public void setOpacity(float f) { opacity = f; }
    public void setScale(float x, float y) { sx = x; sy = y; }
}
