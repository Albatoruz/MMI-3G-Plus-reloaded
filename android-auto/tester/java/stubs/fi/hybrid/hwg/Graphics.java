package fi.hybrid.hwg;
/** PC stand-in (compile and strict-load only, never on the unit). */
public class Graphics {
    /** format (PNG colour type 6 = RGBA -> 1, as Nocturne reads it), file path, flags */
    public Bitmap createBitmap(int format, String path, int flags) { return null; }
    public void destroyDrawable(Drawable d) { }
}
