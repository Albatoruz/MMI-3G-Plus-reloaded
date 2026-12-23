package org.mmi3gplus.appconnect;

import de.audi.atip.hmi.event.KeyEvent;
import de.audi.tghu.hmi.view.ATIPFont;
import de.audi.tghu.hmi.view.AbstractButtonWidget;
import de.audi.tghu.hmi.view.ButtonWidget;
import de.audi.tghu.hmi.view.d4.WizardLayoutConfiguration;
import de.audi.tghu.hmi.view.d4.WizardWidgetD4;
import fi.hybrid.a2dg.SolidPaint;
import fi.hybrid.hwg.Bitmap;
import fi.hybrid.hwg.Graphics;
import java.io.File;

/** The 12th position of Audi's main menu ring. Pressing it opens App-Connect instead of sending an Audi event. */
public final class Tile extends ButtonWidget {
    /** Text id of our position: outside Audi's own texts. SystemScreenFactory.getText gives our name for it (hook). */
    public static final int TEXT_ID = 99712;
    static final String NAME = "App connect", ICONS = "/mnt/efs-system/mmi3gplus/appconnect/icon-";
    /** x, y of all 12 (2/3, 5/6 and 9/10 share a place, Audi shows one of each) and the angle of the light beam. */
    static final int[] PLACES = { 165, 135, 142, 249, 244, 274, 247, 265, 366, 280, 492, 266, 492, 266, 622, 257, 569, 126, 452, 125, 452, 114, 283, 123 },
        ANGLES = { 214, 143, 115, 115, 88, 62, 62, 35, 338, 301, 301, 250 };
    private static final Bitmap[] icons = new Bitmap[4];
    private static final boolean[] tried = new boolean[4];

    private Tile() {
        super(58, 132, 75, 50);                    // as Audi's own buttons in this ring
    }

    public void keyPressed(KeyEvent e) {
        if (e.getKeyCode() == AppConnect.KNOB) {
            e.consume();
            AppConnect.open();
        }
    }

    public void keyReleased(KeyEvent e) {
        if (e.getKeyCode() == AppConnect.KNOB) {
            e.consume();
        }
    }

    /** Audi's button asks here for its picture. Ours, once loaded; if a file is missing, Audi connect's globe. */
    protected Bitmap getBitmapTextDirection(int state, int cache) {
        try {
            int k = state == 2 ? 2 : state >= 3 && state <= 5 ? 3 : state == 1 ? 1 : 0;
            if (k > 0) {
                if (!tried[k]) {
                    tried[k] = true;
                    String f = ICONS + k + ".png";
                    Graphics g = terminal.getHWGManager().getGraphicsHWG();
                    if (g != null && new File(f).exists()) {
                        Bitmap b = g.createBitmap(1, f, 0);        // 1 = RGBA PNG
                        icons[k] = b != null && b.getWidth() > 1 && b.getHeight() > 1 ? b : null;
                    }
                }
                if (icons[k] != null) {
                    return icons[k];
                }
            }
        } catch (Throwable t) {
            // Audi's picture
        }
        return super.getBitmapTextDirection(state, cache);
    }

    /** Hook: SystemScreenFactory.getText. null = Audi's text. */
    public static String text(int id) {
        return id == TEXT_ID ? NAME : null;
    }


    /** Hook: Audi has added its 11 buttons. The ring was made for 12, so this must add one even if something fails. */
    public static void addTo(WizardWidgetD4 ring, SolidPaint[][] paints, ATIPFont[] fonts) {
        Tile t = new Tile();
        t.setPaints(paints);
        t.setFonts(fonts);
        t.setMirrorEnabled(true);
        t.setBitmaps(new int[] { 8115, 9088, 9089, 9090, 9090 });      // only if our icons are missing
        ring.setTooltipTextIDs(new int[] { 7124, 7118, 7125, 7126, 7127, 7128, 7128, 7129, 7130, 7131, 7126, TEXT_ID });
        ring.add(t);
    }

    /** Hook: start of WizardLayoutConfiguration.initialize. Audi's main menu layouts have 11 positions: add ours. */
    public static void layout(WizardLayoutConfiguration c, AbstractButtonWidget[] buttons) {
        try {
            if (buttons == null || buttons.length != 12 || !(buttons[11] instanceof Tile)) {
                return;
            }
            int[] pos = c.getButtonPositions(), wide = c.getHighlightFigureBaseWidths();
            float[] ang = c.getHighlightPositions(), scale = c.getIconScaleFactors();
            if (pos.length != 22 || wide.length != 11 || ang.length != 11) {
                return;                            // already 12, or not the main menu
            }
            int[] p = new int[24], w = new int[12];
            float[] a = new float[12];
            System.arraycopy(pos, 0, p, 0, 22);
            System.arraycopy(wide, 0, w, 0, 11);
            System.arraycopy(ang, 0, a, 0, 11);
            // nine visible icons on Audi's own curve, spaced so that no name touches another (calculated by work/pages/ring.py)
            System.arraycopy(PLACES, 0, p, 0, 24);
            for (int i = 0; i < 12; i++) {
                a[i] = ANGLES[i];
            }
            w[9] = w[10] = w[11] = 450;            // light beam: Audi's 650 was for one icon at the back
            c.setButtonPositions(p);
            c.setHighlightFigureBaseWidths(w);
            c.setHighlightPositions(a);
            if (scale != null) {
                float[] s = new float[12];
                for (int i = 0; i < 12; i++) {
                    s[i] = i < scale.length ? scale[i] : 1.0f;
                }
                c.setIconScaleFactors(s);
            }
            c.setNumberOfItems(12);
        } catch (Throwable t) {
            // Audi's layout stays
        }
    }
}
