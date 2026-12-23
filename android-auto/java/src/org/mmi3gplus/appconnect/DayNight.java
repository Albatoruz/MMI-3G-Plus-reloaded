package org.mmi3gplus.appconnect;

import de.audi.atip.hmi.modelaccess.ChoiceModelApp;
import de.audi.tghu.navi.app.Navigation;

/** Dark or light Android Auto, exactly as Audi's own map decides it: map setting day / night / automatic, automatic = the car's light signal. */
public final class DayNight extends Thread {
    private static int setting = 2;                // Audi's numbers: 0 day, 1 night, 2 automatic (their default)
    private static final int MODEL = 41075;        // where Audi's navigation keeps that setting
    private static boolean light, night;
    private static Thread reader;

    private DayNight() {
    }

    static void setting(int s) {
        update(s, light);
    }

    /** Looks at the map's setting every 2 s; runs only once Audi's navigation has passed on a light value, so it is there. */
    public void run() {
        while (true) {
            try {
                Thread.sleep(2000);
                setting(((ChoiceModelApp) Navigation.getModelBank().getModel(MODEL)).getValue());
            } catch (Throwable t) {
                // keep what we have
            }
        }
    }

    /** Hook: updateExternLightActive(boolean, int), 1 = valid. */
    public static void light(boolean on, int valid) {
        if (valid != 1) {
            return;
        }
        update(setting, on);
        try {
            synchronized (DayNight.class) {
                if (reader != null) {
                    return;
                }
                reader = new DayNight();
            }
            reader.setName("mmi3gplus-daynight");
            reader.setDaemon(true);
            reader.setPriority(Thread.MIN_PRIORITY);
            reader.start();
        } catch (Throwable t) {
            // the light signal alone
        }
    }

    public static synchronized boolean isNight() {
        return night;
    }

    private static void update(int s, boolean on) {
        try {
            boolean n, changed;
            synchronized (DayNight.class) {
                setting = s;
                light = on;
                n = s == 2 ? on : s == 1;
                changed = n != night;
                night = n;
            }
            if (changed) {
                AppConnect.night(n);
            }
        } catch (Throwable t) {
            // Audi's map goes on
        }
    }
}
