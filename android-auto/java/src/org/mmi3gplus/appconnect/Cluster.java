package org.mmi3gplus.appconnect;

import de.audi.tghu.navi.app.cluster.ClusterService;
import de.audi.tghu.navi.app.command.DSIResponseContainer;
import java.io.File;
import java.io.FileOutputStream;
import java.util.Vector;
import org.dsi.ifc.navigation.DistanceToNextManeuver;
import de.audi.tghu.navi.app.rp.TripHandler$TripData;
import de.audi.atip.sysapp.SysApp;

/**
 * Android Auto's turn-by-turn in Audi's instrument cluster: arrow, street and distance, through the same
 * ClusterService Audi's own navigation uses. While Audi's own route guidance runs it has priority and ours waits.
 * The arrow is Audi's "RGI" byte string; the elements follow the stock navigation's maneuver descriptor.
 */
public final class Cluster {
    /** Off: a file aa-no-cluster beside aa.conf. "raw" in aa-rgi-form: Audi takes the arrow string without our header. */
    static final String DIR = "/mnt/efs-persist/mmi3gplus/";
    static final String RECORD = "/fs/tmpfs/aa/rgi.txt";       // what Audi's own navigation sends, to check our format
    private static boolean ours;                              // our guidance is shown
    private static DistanceToNextManeuver distance;
    private static int checked;                               // 0 = files not looked at yet, 1 on, 2 off
    private static boolean raw;
    private static final Vector seen = new Vector();

    private Cluster() {
    }

    private static synchronized boolean on() {
        if (checked == 0) {
            try {
                checked = new File(DIR + "aa-no-cluster").exists() ? 2 : 1;
                raw = new File(DIR + "aa-rgi-form-raw").exists();
            } catch (Throwable t) {
                checked = 1;
            }
            try {                                  // for the map in the cluster: Audi offers it only with cluster variant 1
                FileOutputStream o = new FileOutputStream(RECORD, true);
                o.write(("cluster variant (SysConst 67) " + de.audi.atip.sysapp.SysConst.getSysConst(67) + "\n").getBytes("ISO-8859-1"));
                o.close();
            } catch (Throwable t) {
                // only a record
            }
        }
        return checked == 1;
    }

    /** A "nav ..." line from aa-hu. */
    static void line(String l) {
        try {
            if (!on() || audiGuides()) {
                return;
            }
            if (l.startsWith("nav status ")) {
                int s = Integer.parseInt(l.substring(11).trim());
                guide(s == 1 || s == 3);
            } else if (l.startsWith("nav turn ")) {
                String[] p = split(l.substring(9), 4);
                int man = Integer.parseInt(p[0]), exit = Integer.parseInt(p[1]), angle = Integer.parseInt(p[2]);
                ClusterService c = ClusterService.getInstance();
                c.updateTurnToStreet(p[3]);
                c.updateRGIString(rgi(man, exit, angle));
                if (!ours) {
                    guide(true);                           // a turn means guidance, also if the status came first or not at all
                }
            } else if (l.startsWith("nav road ")) {
                String r = l.substring(9).trim();
                synchronized (Cluster.class) {
                    road = r.length() > 0 ? r : null;
                }
                if (ours && road != null) {
                    mine(road);                                               // goes through street(): ours while we guide
                }
            } else if (l.startsWith("nav dest ")) {
                String[] p = split(l.substring(9), 2);
                int m = Integer.parseInt(p[0].trim());
                long sec = Long.parseLong(p[1].trim());
                synchronized (Cluster.class) {
                    destMetres = m;
                    destSeconds = sec;
                }
                ClusterService.getInstance().refreshTravelParameters();
            } else if (l.startsWith("nav dist ")) {
                String[] p = split(l.substring(9), 2);
                int m = Integer.parseInt(p[0]);
                synchronized (Cluster.class) {
                    distance = new DistanceToNextManeuver(m > 0, m, false, 0);
                }
                ClusterService.getInstance().refreshDistanceToNextManeuver();
            }
        } catch (Throwable t) {
            // the cluster stays as it was
        }
    }

    /** The phone is gone: Audi's cluster as without us. */
    static void end() {
        try {
            if (ours) {
                guide(false);
            }
        } catch (Throwable t) {
            // nothing
        }
    }

    private static void guide(boolean on) {
        synchronized (Cluster.class) {
            ours = on;
            if (!on) {
                distance = null;
                road = null;
                destMetres = -1;
            }
        }

        ClusterService c = ClusterService.getInstance();
        if (!on) {
            c.updateTurnToStreet("");
            mine(audiStreet);                      // Audi's last street back (parked, Audi may not send one for long: car 2026-12-27)
        } else if (road != null) {
            mine(road);
        }
        c.updateRgActive(on);
        if (!on) {
            try {
                c.refreshTravelParameters();       // Audi's own distance and arrival time back
            } catch (Throwable t) {
                // nothing
            }
        }
    }

    private static boolean audiGuides() {
        try {
            return DSIResponseContainer.getInstance().isRgActive();
        } catch (Throwable t) {
            return false;
        }
    }

    // ---- hooks in Audi's cluster code

    private static String road;                    // the road the car is on, from the phone (Android Auto 1.6+)
    private static String audiStreet = "";         // the last street Audi's own navigation gave
    private static boolean mineNow;                // our own call is on its way through street()

    private static void mine(String s) {
        mineNow = true;
        try {
            ClusterService.getInstance().updateCurrentStreet(s);
        } finally {
            mineNow = false;
        }
    }

    /** ClusterService.updateCurrentStreet(s): while Android Auto guides and knows the road, its road, not Audi's navigation's. */
    public static String street(String audi) {
        if (!mineNow && audi != null) {
            audiStreet = audi;
        }
        String r = road;
        return ours && r != null ? r : audi;
    }

    /** ClusterService.c() and ClusterViewMode.refreshRGState(): Audi's guidance state, or ours. */
    public static boolean rg(boolean audi) {
        return audi || ours;
    }

    private static int destMetres = -1;            // Android Auto's distance to the destination (-1: none)
    private static long destSeconds;               // and its time to the destination

    private static int destChecked;                // 0 not looked yet, 1 on (file aa-cluster-dest), 2 off

    /** Distance and arrival time from the phone in the cluster: not in v0.5.6 by default, only with the file aa-cluster-dest. */
    private static boolean destOn() {
        if (destChecked == 0) {
            try {
                destChecked = new File(DIR + "aa-cluster-dest").exists() ? 1 : 2;
            } catch (Throwable t) {
                destChecked = 2;
            }
        }
        return destChecked == 1;
    }

    /** ClusterService.refreshTravelParameters(): distance and arrival time to the destination, ours while we guide (Audi's map keeps its own). */
    public static TripHandler$TripData trip(TripHandler$TripData audi) {
        try {
            synchronized (Cluster.class) {
                if (!ours || destMetres < 0 || !destOn()) {
                    return audi;
                }
                TripHandler$TripData t = new TripHandler$TripData();
                t.etaModeActive = audi == null || audi.etaModeActive;     // the driver's choice: arrival time or time left
                t.etaValid = true;
                t.timeToNextDestination = destSeconds;
                t.etaToNextDestination = SysApp.getCurrentTime() + 1000L * destSeconds;
                t.distanceToNextDestination = destMetres;
                return t;
            }
        } catch (Throwable x) {
            return audi;
        }
    }

    /** ClusterService.refreshDistanceToNextManeuver(): ours while we guide. */
    public static DistanceToNextManeuver distance(DistanceToNextManeuver audi) {
        synchronized (Cluster.class) {
            if (ours && distance != null) {
                return distance;
            }
        }
        return audi;
    }

    /** ClusterService.updateRGIString(short[]): the strings Audi's own navigation sends are written down (first 40 different ones). */
    public static void record(short[] s) {
        try {
            if (s == null || ours || seen.size() >= 40) {
                return;
            }
            StringBuffer b = new StringBuffer();
            for (int i = 0; i < s.length; i++) {
                b.append(i == 0 ? "" : " ").append(Integer.toHexString(s[i] & 0xffff));
            }
            String t = b.toString();
            if (seen.contains(t)) {
                return;
            }
            seen.addElement(t);
            DistanceToNextManeuver d = DSIResponseContainer.getInstance().getDistanceToNextManeuver();
            String dl = d == null ? "-" : d.distance + " m, bar " + (d.showBargraph ? d.bargraph : -1);
            FileOutputStream o = new FileOutputStream(RECORD, true);
            o.write(("rgi " + t + " | distance " + dl + "\n").getBytes("ISO-8859-1"));
            o.close();
        } catch (Throwable t) {
            // only a record
        }
    }

    // ---- the arrow

    /** Android Auto's maneuver (NavigationManeuver type 0-42) as Audi's arrow string. */
    static short[] rgi(int man, int exit, int angle) {
        int[] e;
        switch (man) {
            case 5: case 13: e = new int[] { 13, 0x20 }; break;             // slight left (on-ramp too)
            case 7: case 15: e = new int[] { 13, 0x40 }; break;             // left
            case 9: case 17: e = new int[] { 13, 0x60 }; break;             // sharp left
            case 6: case 14: e = new int[] { 13, 0xe0 }; break;             // slight right
            case 8: case 16: e = new int[] { 13, 0xc0 }; break;             // right
            case 10: case 18: e = new int[] { 13, 0xa0 }; break;            // sharp right
            case 36: e = new int[] { 13, 0x00 }; break;                     // straight
            case 11: case 19: e = new int[] { 25, 0x40 }; break;            // U-turn left
            case 12: case 20: e = new int[] { 25, 0xc0 }; break;            // U-turn right
            case 3: case 25: e = new int[] { 19, 0x40, 0xff }; break;       // keep / fork left
            case 4: case 26: e = new int[] { 19, 0xc0, 0xff }; break;       // keep / fork right
            case 21: case 23: e = new int[] { 16, 0x40, 0x40 }; break;      // off-ramp left
            case 22: case 24: e = new int[] { 15, 0xc0, 0xc0 }; break;      // off-ramp right
            case 27: e = new int[] { 12, 0x40 }; break;                     // merge left
            case 28: e = new int[] { 12, 0xc0 }; break;                     // merge right
            case 30: e = new int[] { 29, 0x00 }; break;                     // roundabout ahead
            case 32: case 33: e = roundabout(22, exit, angle, true); break; // clockwise (left-hand traffic)
            case 31: case 34: case 35: e = roundabout(21, exit, angle, man == 31); break;
            case 39: case 40: case 41: case 42: e = new int[] { 3 }; break; // destination
            default: e = new int[] { 11, 0xff }; break;                     // depart, name change, ferry, unknown: follow the road
        }
        return frame(e);
    }

    /** Roundabout: symbol, exit direction, then one arm per earlier exit (Android Auto does not send the other roads). */
    static int[] roundabout(int symbol, int exit, int angle, boolean inside) {
        int deg = angle > 0 ? angle % 360 : exit > 0 ? (exit >= 4 ? 300 : exit * 90) : 180;
        if (symbol == 22) {
            deg = 360 - deg;
        }
        int dir = around(deg);
        int arms = exit > 1 ? exit - 1 : 0;
        int[] e = new int[2 + (inside ? 0 : 1) + arms];
        int k = 0;
        e[k++] = symbol;
        e[k++] = dir;
        if (!inside) {
            e[k++] = 0x80;
        }
        for (int i = 1; i <= arms; i++) {
            e[k++] = around(deg * i / (arms + 1));
        }
        return e;
    }

    /** A roundabout exit, degrees around the circle from the entry (90 right, 180 straight across, 270 left), as an arrow byte. */
    static int around(int deg) {
        return dir((540 - deg) % 360);
    }

    /** Degrees in the driving direction (clockwise from straight ahead = 0) as Audi's byte: 0 ahead, 0x40 left, 0x80 back, 0xc0 right. */
    static int dir(int deg) {
        return (256 - (deg % 360) * 256 / 360) & 0xff;
    }

    static short[] frame(int[] e) {
        boolean r;
        synchronized (Cluster.class) {
            r = raw;
        }
        int h = r ? 0 : 2;
        short[] s = new short[h + e.length];
        if (!r) {
            s[0] = 220;
            s[1] = (short) e.length;
        }
        for (int i = 0; i < e.length; i++) {
            s[h + i] = (short) (e[i] & 0xff);
        }
        return s;
    }

    /** n parts split at spaces, the last takes the rest. */
    static String[] split(String s, int n) {
        String[] p = new String[n];
        int at = 0;
        for (int i = 0; i < n - 1; i++) {
            int sp = s.indexOf(' ', at);
            p[i] = sp < 0 ? s.substring(at) : s.substring(at, sp);
            at = sp < 0 ? s.length() : sp + 1;
        }
        p[n - 1] = at <= s.length() ? s.substring(at) : "";
        return p;
    }
}
