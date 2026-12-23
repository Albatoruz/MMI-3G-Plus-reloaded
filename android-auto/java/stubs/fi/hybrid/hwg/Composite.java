package fi.hybrid.hwg;
/** PC stand-in (compile and tests only, never on the unit). */
public class Composite extends Drawable {
    public final java.util.Vector in = new java.util.Vector(), depths = new java.util.Vector();
    public boolean addDrawable(Drawable d, int depth) { if (d == null) throw new NullPointerException(); in.addElement(d); depths.addElement(new Integer(depth)); return true; }
    public boolean removeDrawable(Drawable d) { int i = in.indexOf(d); if (i < 0) return false; in.removeElementAt(i); depths.removeElementAt(i); return true; }
    public void clearDrawables() { in.removeAllElements(); depths.removeAllElements(); }
    public void setPosition(int x, int y) { px = x; py = y; }
    public void setOpacity(float f) { opacity = f; }
    public Drawable[] getAllDrawables() { return (Drawable[]) in.toArray(new Drawable[0]); }
    public int getPosX() { return px; }
    public int getWidth() { return w; }
    public int getHeight() { return h; }
    public void setModulateColor(int argb) { colour = argb; }
    public void setScale(float x, float y) { sx = x; sy = y; }
}
