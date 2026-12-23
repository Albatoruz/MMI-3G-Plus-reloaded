package org.mmi3gplus.appconnect;

import de.audi.atip.hmi.event.ATIPEventListener;
import de.audi.atip.hmi.event.HidePartialPopupEvent;
import de.audi.tghu.fwhmi.EventQueue;
import de.audi.tghu.fwhmi.IRootWindowImpl;
import de.audi.tghu.hmi.view.Layout;
import fi.hybrid.hwg.Composite;

/**
 * Audi's small windows over Android Auto. In Audi's drawing tree the menu is container 0; volume and the like are in
 * containers 4 and 6, climate and seats ("popins", they slide in from the side) each in one of its own from 8 on, directly
 * under the root. While such a window is there and Android Auto is open, the menu's container is taken out of the root: the
 * rest of Audi's layer stays see-through and aa-hu shows that layer in front of its picture ("window 1").
 * Afterwards the layer stays empty until aa-hu has taken it away ("window 0"), then the menu is put back and painted.
 * Every draw decides anew whether the menu belongs in, so a fault can never hide it for good.
 */
public final class Windows {
    private static final int MENU = 0, WINDOW = 1, GONE = 2;
    private static final int NO_WINDOW = 1;        // a window number Audi does not have
    private static final int WIDTH = 800, MENU_DEPTH = 23, FIRST_OWN = 8;     // HWGManager: depth name of container 0, first free container
    private static int state, told;
    private static Composite cut, cutFrom;         // the menu's container while it is out, and its root

    private Windows() {
    }

    /** Hook in HWGManager.draw(): what to draw. part = the containers, parent = where each belongs (-1 = root). */
    public static Composite pick(Composite all, Composite[] part, int[] parent, Layout layout, int terminal) {
        try {
            if (AppConnect.isMain(terminal)) {
                synchronized (Windows.class) {
                    if (!AppConnect.windows()) {
                        state = MENU;
                    } else if (any(part, parent)) {
                        state = WINDOW;
                    } else if (state != MENU) {
                        state = GONE;
                    }
                    menu(all, part, layout, state == MENU);
                }
            }
        } catch (Throwable t) {
            // drawn as it is, the next draw tries again
        }
        return all;
    }

    private static void menu(Composite all, Composite[] part, Layout layout, boolean in) {
        if (cut != null && cutFrom == all && (in || cut != part[0])) {
            if (cut == part[0]) {                  // otherwise Audi has built its tree anew, with the menu in it
                all.addDrawable(cut, layout.getDepth(MENU_DEPTH));
            }
            cut = cutFrom = null;
        }
        if (!in && cut == null && part[0] != null && all.removeDrawable(part[0])) {
            cut = part[0];
            cutFrom = all;
        }
    }

    private static boolean any(Composite[] part, int[] parent) {
        if (filled(part[4]) || filled(part[6])) {
            return true;
        }
        for (int i = FIRST_OWN; i < part.length; i++) {
            if (part[i] != null && parent[i] == -1 && filled(part[i])) {
                int x = part[i].getPosX();         // before and after its slide it waits beside the screen
                if (x < WIDTH && x + part[i].getWidth() > 0) {
                    return true;
                }
            }
        }
        return false;
    }

    private static boolean filled(Composite c) {
        return c != null && c.getAllDrawables().length > 0;
    }

    /** Hook at the end of HWGManager.swapBuffers(): the picture chosen above is on Audi's layer now. */
    public static void swapped(int terminal) {
        try {
            if (!AppConnect.isMain(terminal)) {
                return;
            }
            boolean was, is;
            synchronized (Windows.class) {
                was = told == WINDOW;
                is = state == WINDOW;
                told = state;
            }
            if (was != is) {
                AppConnect.window(is);
            }
        } catch (Throwable t) {
            // the next picture tries again
        }
    }

    /** Is the menu missing on Audi's layer? */
    static synchronized boolean menuMissing() {
        return state != MENU || told != MENU;
    }

    /** aa-hu has had its time: Audi's menu back on its layer. Own thread, no lock of ours held. */
    static void menuBack() {
        synchronized (Windows.class) {
            if (state == GONE) {
                state = MENU;
            } else if (state == WINDOW && AppConnect.windows()) {
                AppConnect.windowAgain();          // still there? the paint below finds out
            }
        }
        // hides a window that does not exist and then paints the screen, in Audi's own drawing thread
        try {
            EventQueue.getInstance().postEvent(new HidePartialPopupEvent((ATIPEventListener) IRootWindowImpl.getInstance(0), NO_WINDOW));
        } catch (Throwable t) {
            // Audi paints its menu with the next change anyway; the message to aa-hu must go out
        }
    }
}
