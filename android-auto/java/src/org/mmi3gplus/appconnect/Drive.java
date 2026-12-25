package org.mmi3gplus.appconnect;

/**
 * Driving or parked for Android Auto, as Audi itself decides when to lock its TV and DVD pictures: the car's
 * "TV speed threshold" (SysApp.updateTVVelocityThreshold). Above it Android Auto gets its driving restrictions.
 * Needs no GPS: the car's own speed signal sets it.
 */
public final class Drive {
    private static boolean driving;

    private Drive() {
    }

    /** Hook: SysApp.updateTVVelocityThreshold(boolean, int); true = above the threshold, 1 = valid. */
    public static void video(boolean above, int valid) {
        if (valid != 1) {
            return;
        }
        try {
            boolean changed;
            synchronized (Drive.class) {
                changed = above != driving;
                driving = above;
            }
            if (changed) {
                AppConnect.drive(above);
            }
        } catch (Throwable t) {
            // Audi's own lock goes on
        }
    }

    public static synchronized boolean isDriving() {
        return driving;
    }
}
