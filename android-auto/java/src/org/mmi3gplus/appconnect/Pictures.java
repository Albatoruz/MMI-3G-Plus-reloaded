package org.mmi3gplus.appconnect;

import de.audi.tghu.hmi.view.HWGManager;
import fi.hybrid.hwg.Bitmap;
import fi.hybrid.hwg.Graphics;
import java.io.File;

/**
 * Our own pictures for Audi's widgets that ask by number (Media > Source: AppConnect.SOURCE_ICONS). Audi loads its pictures by number as
 * resources of its own software, so a new number in its folder is never found (car 2026-12-27: the icon was missing). HWGManager.getBitmap
 * asks here first: for our numbers our file, loaded straight from our folder as the main-menu ring icon (Tile); for all others Audi's.
 */
public class Pictures {
    static final String DIR = "/mnt/efs-system/mmi3gplus/appconnect/";
    static final int FIRST = 28215, LAST = 28217;  // AppConnect.SOURCE_ICONS without the empty 8115: normal, disabled, selected
    private static final Bitmap[] got = new Bitmap[LAST - FIRST + 1];
    private static final boolean[] tried = new boolean[LAST - FIRST + 1];

    /** HWGManager.getBitmap(id, ...): our picture, or null = Audi's own lookup. */
    public static Bitmap get(int id, HWGManager m) {
        if (id < FIRST || id > LAST) {
            return null;
        }
        int i = id - FIRST;
        try {
            if (!tried[i]) {
                tried[i] = true;
                String f = DIR + "source-" + (i + 1) + ".png";
                Graphics g = m.getGraphicsHWG();
                if (g != null && new File(f).exists()) {
                    Bitmap b = g.createBitmap(1, f, 0);       // 1 = PNG with transparency, as Tile
                    got[i] = b != null && b.getWidth() > 1 && b.getHeight() > 1 ? b : null;
                }
            }
            return got[i];
        } catch (Throwable t) {
            return null;                           // Audi's own lookup
        }
    }
}
