package fi.hybrid.a2dg;
/** PC stand-in for the unit's graphics class (tests only, never on the unit). */
public class SolidPaint extends Paint {
    private final int c;
    public SolidPaint(int c) { this.c = c; }
    public int getColor() { return c; }
}
