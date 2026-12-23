package org.mmi3gplus.appconnect;

import java.io.File;
import java.io.FileOutputStream;
import org.osgi.framework.BundleActivator;
import org.osgi.framework.BundleContext;

/**
 * Audi's launcher starts this as bundle 90. It connects to aa-hu and tells the
 * start-up wrapper (file -Dmmi3gplus.alivefile) that the menu came up: 10 s of running and a menu screen shown.
 * Without that report three times in a row the wrapper goes back to Audi's own start. Java 1.4, nothing may escape.
 */
public final class Start implements BundleActivator, Runnable {
    public void start(BundleContext context) {
        try {
            Thread t = new Thread(this, "aa-start");
            t.setDaemon(true);
            t.setPriority(Thread.MIN_PRIORITY);
            t.start();
        } catch (Throwable e) {
            // the menu goes on without us
        }
    }

    public void stop(BundleContext context) {
    }

    public void run() {
        try {
            AppConnect.start();
            for (int s = 0; s < 10 || AppConnect.screensShown() == 0; s++) {
                Thread.sleep(1000L);
            }
            report(System.getProperty("mmi3gplus.alivefile"));
        } catch (Throwable e) {
            // no report
        }
    }

    /** "ok", as a second file first, then renamed. */
    static boolean report(String path) throws Exception {
        if (path == null || path.length() == 0) {
            return false;
        }
        File tmp = new File(path + ".tmp"), file = new File(path);
        FileOutputStream o = new FileOutputStream(tmp);
        o.write("ok\n".getBytes());
        o.close();
        file.delete();
        return tmp.renameTo(file);
    }
}
