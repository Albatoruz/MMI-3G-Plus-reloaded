import de.audi.atip.hmi.event.*;
import de.audi.atip.hmi.model.*;
import de.audi.tghu.hmi.view.*;
import de.audi.tghu.hmi.view.d4.*;
import java.io.*;
import java.lang.reflect.*;
import org.mmi3gplus.appconnect.*;

/** PC: the hooks against the real aa-hu (--no-usb: never touches a phone) and Audi's own event and layout classes. */
public class AppConnectTest {
    static int bad;
    static void ok(String what, boolean good) { System.out.println((good ? "  ok   " : "  FAIL ") + what); if (!good) bad++; }
    static KeyEvent key(int k) { return new KeyEvent(null, 0, k, 0); }
    static int code(int k) { return key(k).getKeyCode(); }
    static boolean press(int k) throws Exception { boolean r = AppConnect.pressed(key(k)); Thread.sleep(250); return r; }
    static boolean turn(int dir) throws Exception { boolean r = AppConnect.turned(new WheelButtonEvent(null, 0, 0L, 17, dir, 1, 0)); Thread.sleep(250); return r; }
    /** aa-hu played by this test: late answers, a hang, and what arrives in which order. */
    static void fake() throws Exception {
        java.net.ServerSocket ss = null;
        for (int i = 0; i < 50 && ss == null; i++) try { ss = new java.net.ServerSocket(5300, 5, java.net.InetAddress.getByName("127.0.0.1")); } catch (IOException e) { Thread.sleep(100); }
        java.net.Socket s = ss.accept(); final BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream())); OutputStream o = s.getOutputStream();
        final java.util.Vector got = new java.util.Vector();
        Thread t = new Thread() { public void run() { try { String l; while ((l = in.readLine()) != null) { if (l.indexOf(" ~w") > 0) { stamped++; l = l.substring(0, l.indexOf(" ~w")); } got.add(System.currentTimeMillis() + " " + l); } } catch (IOException e) { } } }; t.setDaemon(true); t.start();
        say(o, "status phone=1 open=0"); Thread.sleep(200); ack(o, got);
        AppConnect.open(); Thread.sleep(150); ack(o, got); say(o, "status phone=1 open=1"); Thread.sleep(150); ok("fake: open", AppConnect.isOpen());
        for (int i = 0; i < 40; i++) AppConnect.turned(new WheelButtonEvent(null, 0, 0L, 17, 1, 1, 0));
        AppConnect.close(); say(o, "status phone=1 open=1"); Thread.sleep(200);
        ok("stuck case 1: 40 turns, then BACK: 'hide' gets through", seen(got, "hide")); ok("stuck case 2: a late 'open=1' does not open it again", !AppConnect.isOpen());
        ack(o, got); say(o, "status phone=1 open=0"); Thread.sleep(150); say(o, "status phone=1 open=1"); Thread.sleep(150); ok("later 'open=1' counts (phone connected)", AppConnect.isOpen());
        int[] ks = { 17, 15, 9, 11 }; String[] ws = { "ok", "back", "home", "search" }; boolean right = true;
        for (int i = 0; i < ks.length; i++) { got.clear(); right &= AppConnect.pressed(key(ks[i])); Thread.sleep(60); right &= count(got, ws[i]) == 1; right &= AppConnect.released(key(ks[i])); }
        ok("button mapping (as mmi3g-endgame): knob ok, BACK back, upper left home, upper right assistant; none reaches Audi", right); got.clear(); boolean low = AppConnect.pressed(key(10)) && AppConnect.released(key(10)) && AppConnect.pressed(key(12)) && AppConnect.released(key(12)); Thread.sleep(80); int sentKeys = 0; for (int i = 0; i < got.size(); i++) if (((String) got.get(i)).indexOf(" note ") < 0 && ((String) got.get(i)).indexOf(" seq ") < 0) sentKeys++; ok("  lower left and lower right: free, kept from Audi, no key sent", low && sentKeys == 0);
        got.clear(); boolean telk = AppConnect.pressed(key(4)) && AppConnect.released(key(4)); Thread.sleep(100); ok("TEL short with Android Auto in front: its phone app", telk && count(got, "tel") == 1 && AppConnect.isOpen()); ack(o, got); got.clear();
        boolean pads = AppConnect.moved() && AppConnect.pad(0) && AppConnect.pad(1) && AppConnect.pad(4) && AppConnect.pad(2) && AppConnect.pad(3);
        for (int i = 43; i <= 48; i++) pads &= AppConnect.pressed(key(i)) && AppConnect.released(key(i));
        ok("open: touchpad, its number fields and sideways moves do not reach Audi's screen", pads && got.size() == 0);
        AppConnect.pad(1); AppConnect.close(); ok("touch begun with us, ended after closing: not Audi's; the next one is", AppConnect.pad(2) && !AppConnect.pad(1) && !AppConnect.pad(2));
        ack(o, got); say(o, "status phone=1 open=0"); Thread.sleep(120); ok("closed: the four buttons are Audi's", !AppConnect.pressed(key(9)) && !AppConnect.pressed(key(11)) && !AppConnect.pressed(key(10)) && !AppConnect.pressed(key(12)));
        say(o, "status phone=1 open=1"); Thread.sleep(150);
        AppConnect.close(); Thread.sleep(100); ack(o, got); got.clear(); ok("drive case: closed here, MEDIA pressed: the key is Audi's", !AppConnect.pressed(key(1)));
        Thread.sleep(100); ok("  and 'hide' is sent once more", count(got, "hide") == 1); ack(o, got); say(o, "status phone=1 open=1"); Thread.sleep(100);
        got.clear(); for (int i = 0; i < 6; i++) { AppConnect.contextStart(0, 0); AppConnect.contextEnd(0, 0); }
        long t0 = System.currentTimeMillis(); AppConnect.pressed(key(17)); Thread.sleep(1100); long at = when(got, "ok") - t0;
        ok("button during 6 screen changes of Audi: sent after " + at + " ms", at >= 0 && at < 60); ok("the 6 changes became " + count(got, "again") + " 'again'", count(got, "again") == 2);
        long worst = 0; for (int i = 0; i < 20; i++) { got.clear(); long q = System.currentTimeMillis(); AppConnect.pressed(key(17)); Thread.sleep(37); long w = when(got, "ok") - q; if (w < 0) w = 999; if (w > worst) worst = w; }
        ok("20 quick presses: slowest sent after " + worst + " ms", worst < 40);
        ack(o, got); got.clear(); AppConnect.turned(new WheelButtonEvent(null, 0, 0L, 16, 1, 1, 0)); AppConnect.turned(new WheelButtonEvent(null, 0, 0L, 16, 1, 1, 0)); Thread.sleep(150);
        ok("volume wheel: Audi's, and we step back once", count(got, "yield") == 1); ack(o, got); Thread.sleep(100);
        // steering wheel voice button (18; held: 23), with a phone connected
        got.clear(); boolean v1 = AppConnect.pressed(key(18)); Thread.sleep(80); boolean v2 = count(got, "search") == 0; boolean v3 = AppConnect.released(key(18)); Thread.sleep(150);
        ok("voice button short: ours, the assistant ('search') on letting go", v1 && v2 && v3 && count(got, "search") == 1); ack(o, got); got.clear();
        Field rp = AppConnect.class.getDeclaredField("pttReplay"); rp.setAccessible(true);
        Field ru = AppConnect.class.getDeclaredField("pttReplayUp"); ru.setAccessible(true);
        boolean h1 = AppConnect.pressed(key(18)), h2 = AppConnect.pressed(key(23)), h3 = AppConnect.released(key(18)), posted = rp.getBoolean(null);
        if (!posted) { rp.setBoolean(null, true); ru.setBoolean(null, true); }   // on the PC Audi's event queue is not there: as if our tap had been posted
        boolean h4 = !AppConnect.pressed(key(18)), h5 = !AppConnect.released(key(18)); Thread.sleep(150);
        System.out.println("    (our tap posted on this PC: " + posted + ")");
        ok("voice button held: Audi's long-press key is kept back, on letting go Audi gets a short tap (press and release); no assistant", h1 && h2 && h3 && h4 && h5 && count(got, "search") == 0);
        got.clear(); rp.setBoolean(null, false); ru.setBoolean(null, false);
        boolean q1 = AppConnect.pressed(key(18)); Thread.sleep(950); boolean q2 = AppConnect.released(key(18));
        rp.setBoolean(null, true); ru.setBoolean(null, true); boolean q3 = !AppConnect.pressed(key(18)), q4 = !AppConnect.released(key(18)); Thread.sleep(150);
        ok("voice button held 0.95 s without Audi's long-press key: timed by us, Audi gets the short tap, no assistant", q1 && q2 && q3 && q4 && count(got, "search") == 0);
        got.clear(); boolean s1 = AppConnect.pressed(key(18)), s2 = AppConnect.released(key(18)); Thread.sleep(150);
        ok("  and the next short press is the assistant again", s1 && s2 && count(got, "search") == 1); ack(o, got); got.clear();
        // driving or parked
        Drive.video(true, 1); Thread.sleep(150); boolean d1 = count(got, "drive 1") == 1; Drive.video(true, 1); Drive.video(false, 0); Thread.sleep(150);
        ok("driving: 'drive 1' once; the same again and an invalid value send nothing", d1 && count(got, "drive 1") == 1 && count(got, "drive 0") == 0);
        Drive.video(false, 1); Thread.sleep(150); ok("parked again: 'drive 0'", count(got, "drive 0") == 1); ack(o, got); got.clear();
        // the knob pushed sideways (joystick): one direction key per push, diagonals are only kept from Audi's screen
        got.clear(); boolean j1 = AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 2, 0)), j2 = AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 2, 0));
        AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 0, 0)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 8, 0));
        boolean j3 = AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 3, 0)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 0, 0));
        AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 4, 0)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 0, 0)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 6, 0)); Thread.sleep(150);
        ok("joystick: a held direction once ('hold up', aa-hu repeats it), left, right, down, each ended; all kept from Audi", j1 && j2 && j3 && count(got, "hold up") == 1 && count(got, "hold dleft") == 1 && count(got, "hold dright") == 1 && count(got, "hold down") == 1 && count(got, "hold end") >= 3);
        ack(o, got); got.clear();
        // the touchpad: where the finger went down and came up goes to aa-hu, which tells a tap from a swipe
        boolean t1 = AppConnect.padTouch(1, new TouchEvent(null, 10904, 0L, 0, 100, 120)); Thread.sleep(60); boolean t2 = AppConnect.padTouch(2, new TouchEvent(null, 10905, 0L, 0, 180, 125)); Thread.sleep(150);
        boolean tl = false; for (int i = 0; i < got.size(); i++) tl |= ((String) got.get(i)).matches("\\d+ pad 100 120 180 125 \\d+ 0");
        ok("touchpad: press and release positions go to aa-hu ('pad 100 120 180 125 ms 0'), not to Audi", t1 && t2 && tl);
        got.clear(); boolean m1 = AppConnect.padMoved(new MoveEvent(null, 10464, 0L, 0, 100, 120, 100, 150)); Thread.sleep(150);
        boolean ml = false; for (int i = 0; i < got.size(); i++) ml |= ((String) got.get(i)).endsWith(" padmove 100 150");
        ok("touchpad: a slide goes to aa-hu as 'padmove X Y' (its end point), not to Audi", m1 && ml);
        AppConnect.padTouch(1, new TouchEvent(null, 10904, 0L, 0, 20, 120)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 8, 0)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 0, 0));
        got.clear(); AppConnect.padTouch(2, new TouchEvent(null, 10905, 0L, 0, 32767, 32767)); Thread.sleep(150);
        boolean jl = false; for (int i = 0; i < got.size(); i++) jl |= ((String) got.get(i)).matches("\\d+ pad 20 120 32767 32767 \\d+ 1");
        ok("touchpad: a touch the pad turned into a direction is marked (last number 1)", jl); ack(o, got); got.clear();
        AppConnect.padTouch(1, new TouchEvent(null, 10904, 0L, 0, 120, 50)); boolean sy = AppConnect.turned(new WheelButtonEvent(null, 0, 0L, 65, 0, 4, 0));
        AppConnect.padTouch(2, new TouchEvent(null, 10905, 0L, 0, 32767, 32767)); Thread.sleep(150);
        boolean sw = false, st = false; for (int i = 0; i < got.size(); i++) { String g = (String) got.get(i); sw |= g.endsWith(" swipe y 0 4"); st |= g.matches("\\d+ pad 120 50 32767 32767 \\d+ 1"); }
        ok("touchpad mode 16: a swipe (key 65) goes to aa-hu as 'swipe y 0 4', and its touch is no tap", sy && sw && st); ack(o, got); got.clear();
        AppConnect.padTouch(1, new TouchEvent(null, 10904, 0L, 0, 120, 40)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 2, 0));
        AppConnect.turned(new WheelButtonEvent(null, 0, 0L, 65, 0, 2, 0)); AppConnect.turned(new WheelButtonEvent(null, 0, 0L, 64, 1, 1, 0)); Thread.sleep(120);
        boolean noSw = count(got, "swipe y 0 2") == 0 && count(got, "swipe x 1 1") == 0 && count(got, "hold up") == 1;
        AppConnect.padTouch(2, new TouchEvent(null, 10905, 0L, 0, 32767, 32767)); Thread.sleep(120);
        ok("a lit arrow held: the pad's small swipes meanwhile are ignored, the arrow ends with the finger", noSw && count(got, "hold end") == 1); ack(o, got); got.clear();
        AppConnect.padTouch(1, new TouchEvent(null, 10904, 0L, 0, 220, 120)); AppConnect.joystick(new JoystickEvent(null, 0, 0L, 22, 4, 0));
        AppConnect.padTouch(1, new TouchEvent(null, 10904, 0L, 0, 120, 120)); Thread.sleep(120);   // a new touch, the release of the one before lost
        ok("a new touch while an arrow is still held (its release lost): the arrow is let go first", count(got, "hold dright") == 1 && count(got, "hold end") == 1);
        AppConnect.padTouch(2, new TouchEvent(null, 10905, 0L, 0, 32767, 32767)); Thread.sleep(120); ack(o, got); got.clear(); ack(o, got); got.clear();
        // turn-by-turn lines from aa-hu: Audi's cluster is not there on the PC, the connection must go on
        say(o, "nav status 1"); say(o, "nav turn 8 0 0 Main Street"); say(o, "nav dist 250 20"); say(o, "status phone=1 open=1"); Thread.sleep(200);
        ok("nav lines do not disturb the connection", AppConnect.isConnected() && AppConnect.isOpen());
        ok("key lines carry the key path stamps (for the log)", stamped > 10);
        ok("key lights: Android Auto in front, Audi's own light is held back (ours stays)", AppConnect.audiLight(2) && AppConnect.audiLight(0));
        java.lang.reflect.Field ak = AppConnect.class.getDeclaredField("audiKey"); ak.setAccessible(true);
        ok("  and Audi's last light is noted for leaving (all off = 0)", ak.getInt(null) == 0);
        Method street = Class.forName("org.mmi3gplus.appconnect.Cluster").getDeclaredMethod("street", new Class[] { String.class });
        say(o, "nav road Kungla"); Thread.sleep(200); String st1 = (String) street.invoke(null, new Object[] { "Audi Road" });
        say(o, "nav status 2"); Thread.sleep(200); String st2 = (String) street.invoke(null, new Object[] { "Audi Road" });
        ok("the cluster's current street: the phone's while Android Auto guides, Audi's navigation's after", "Kungla".equals(st1) && "Audi Road".equals(st2));
        java.lang.reflect.Field as = Class.forName("org.mmi3gplus.appconnect.Cluster").getDeclaredField("audiStreet"); as.setAccessible(true);
        ok("  and Audi's last street is kept to put back when guidance ends", "Audi Road".equals(as.get(null)));
        java.lang.reflect.Field dc = Class.forName("org.mmi3gplus.appconnect.Cluster").getDeclaredField("destChecked"); dc.setAccessible(true);
        dc.setInt(null, 0);
        de.audi.tghu.navi.app.rp.TripHandler$TripData offTrip = new de.audi.tghu.navi.app.rp.TripHandler$TripData();
        say(o, "nav status 1"); say(o, "nav dest 83086 3875"); Thread.sleep(200);
        ok("the cluster's destination from the phone: off without the file aa-cluster-dest", Class.forName("org.mmi3gplus.appconnect.Cluster").getDeclaredMethod("trip", new Class[] { de.audi.tghu.navi.app.rp.TripHandler$TripData.class }).invoke(null, new Object[] { offTrip }) == offTrip);
        dc.setInt(null, 1);                               // as with the file
        Method trip = Class.forName("org.mmi3gplus.appconnect.Cluster").getDeclaredMethod("trip", new Class[] { de.audi.tghu.navi.app.rp.TripHandler$TripData.class });
        de.audi.tghu.navi.app.rp.TripHandler$TripData audiTrip = new de.audi.tghu.navi.app.rp.TripHandler$TripData(); audiTrip.distanceToNextDestination = 5000; audiTrip.etaModeActive = false;
        de.audi.tghu.navi.app.rp.TripHandler$TripData tr1 = (de.audi.tghu.navi.app.rp.TripHandler$TripData) trip.invoke(null, new Object[] { audiTrip });
        ok("the cluster's destination: the phone's distance and time while Android Auto guides (the driver's time mode kept)", tr1 != audiTrip && tr1.distanceToNextDestination == 83086 && tr1.timeToNextDestination == 3875 && tr1.etaValid && !tr1.etaModeActive);
        say(o, "nav status 2"); Thread.sleep(200);
        ok("  and Audi's own after guidance", trip.invoke(null, new Object[] { audiTrip }) == audiTrip);
        say(o, "nav status 1"); say(o, "status phone=1 open=1"); Thread.sleep(150); ack(o, got); got.clear();
        AppConnect.pressed(key(17)); Thread.sleep(3500); ok("no answer for 3.5 s: still ours", AppConnect.pressed(key(17))); Thread.sleep(800);
        ok("no answer for 4.3 s: buttons are Audi's again", !AppConnect.pressed(key(17)) && !AppConnect.isOpen() && !turn(0));
        s.close(); ss.close(); Thread.sleep(300);
    }
    static volatile int stamped;                    // key lines that came with the key path stamps (aa-hu takes them off)
    static void say(OutputStream o, String l) throws IOException { o.write((l + "\n").getBytes()); o.flush(); }
    static void ack(OutputStream o, java.util.Vector g) throws Exception { String l = null; for (int i = 0; i < g.size(); i++) { String x = (String) g.get(i); if (x.indexOf(" seq ") > 0) l = x.substring(x.indexOf(" seq ") + 1); } if (l != null) say(o, l); Thread.sleep(50); }
    static boolean seen(java.util.Vector g, String l) { return count(g, l) > 0; }
    static int count(java.util.Vector g, String l) { int n = 0; for (int i = 0; i < g.size(); i++) if (((String) g.get(i)).endsWith(" " + l)) n++; return n; }
    static long when(java.util.Vector g, String l) { for (int i = 0; i < g.size(); i++) { String x = (String) g.get(i); if (x.endsWith(" " + l)) return Long.parseLong(x.substring(0, x.indexOf(' '))); } return -1; }
    static String log(File f) throws Exception { RandomAccessFile r = new RandomAccessFile(f, "r"); byte[] b = new byte[(int) r.length()]; r.readFully(b); r.close(); return new String(b); }

    public static void main(String[] a) throws Exception {
        ok("Audi's KeyEvent keeps the key number", code(17) == 17 && new WheelButtonEvent(null, 0, 0L, 17, 1, 1, 0).getKeyCode() == 17 && new WheelButtonEvent(null, 0, 0L, 17, 1, 1, 0).getDirection() == 1);
        ok("program not running: keys stay Audi's", !press(17) && !turn(0) && !press(15));
        ok("pictures: Audi's own numbers go to Audi's lookup (8700, 28214)", org.mmi3gplus.appconnect.Pictures.get(8700, null) == null && org.mmi3gplus.appconnect.Pictures.get(28214, null) == null);
        ok("  our number without its file (or Audi's graphics) falls back to Audi's lookup, no crash", org.mmi3gplus.appconnect.Pictures.get(28215, null) == null);
        ok("key lights: Android Auto not in front, Audi's own light goes through and is noted", !AppConnect.audiLight(5));
        Method rgi = Class.forName("org.mmi3gplus.appconnect.Cluster").getDeclaredMethod("rgi", new Class[] { int.class, int.class, int.class }); rgi.setAccessible(true);
        String[][] arrows = { { "8 0 0", "220 2 13 192" }, { "7 0 0", "220 2 13 64" }, { "36 0 0", "220 2 13 0" }, { "6 0 0", "220 2 13 224" }, { "9 0 0", "220 2 13 96" },
            { "11 0 0", "220 2 25 64" }, { "26 0 0", "220 3 19 192 255" }, { "24 0 0", "220 3 15 192 192" }, { "30 0 0", "220 2 29 0" }, { "39 0 0", "220 1 3" },
            { "35 2 180", "220 4 21 0 128 192" }, { "35 1 90", "220 3 21 192 128" }, { "35 3 270", "220 5 21 64 128 192 0" }, { "31 2 180", "220 3 21 0 192" }, { "0 0 0", "220 2 11 255" } };
        boolean arrowsOk = true;
        for (int i = 0; i < arrows.length; i++) {
            String[] q = arrows[i][0].split(" "); short[] r = (short[]) rgi.invoke(null, new Object[] { new Integer(q[0]), new Integer(q[1]), new Integer(q[2]) });
            StringBuffer b = new StringBuffer(); for (int k = 0; k < r.length; k++) b.append(k == 0 ? "" : " ").append(r[k]);
            if (!b.toString().equals(arrows[i][1])) { arrowsOk = false; System.out.println("    arrow " + arrows[i][0] + " -> " + b + ", wanted " + arrows[i][1]); }
        }
        ok("cluster arrows: turns, U-turn, fork, ramp, roundabouts, destination, unknown", arrowsOk);

        AppConnect.open(); ok("program not running: App-Connect does not open", !AppConnect.isOpen());
        File cfg = new File("aa.conf"), out = new File("aa-hu.txt"); cfg.delete();
        Process p = new ProcessBuilder(a[0], "--no-usb", "--loop", "--cert", new File(new File(a[0]).getParentFile(), "certs/jvc").getPath(), "--capture", ".", "--settings", cfg.getPath()).redirectErrorStream(true).redirectOutput(out).start();
        try {
            for (int i = 0; i < 60 && !AppConnect.isConnected(); i++) Thread.sleep(200);
            ok("connects by itself", AppConnect.isConnected());
            ok("closed: keys stay Audi's", !press(17) && !turn(1) && !press(9));
            AppConnect.sourceSelected(21413, 0); ok("Jukebox row does not open it", !AppConnect.isOpen());
            AppConnect.sourceSelected(21413, 1); Thread.sleep(400); ok("App-Connect row opens it", AppConnect.isOpen());
            ok("knob press is ours (Setup)", press(17) && AppConnect.released(key(17)) && !AppConnect.released(key(17)));
            ok("knob press switches the setting", press(17)); Thread.sleep(300);
            ok("setting saved: Android Auto off (Setup's first row since the two tiles)", log(cfg).indexOf("aa=0") >= 0);
            ok("pressed again: on", press(17)); Thread.sleep(300); ok("setting saved: Android Auto on", log(cfg).indexOf("aa=1") >= 0);
            ok("knob turn is ours", turn(0)); Thread.sleep(300);
            ok("volume is Audi's", !press(16) && AppConnect.isOpen());
            AppConnect.contextStart(3, 0); AppConnect.contextEnd(3, 0); Thread.sleep(300);
            ok("camera: keys are Audi's", !press(17) && !turn(0)); ok("camera: program is told", log(out).indexOf("reversing camera on") >= 0 && new File("aacover").exists());
            AppConnect.contextStart(0, 0); AppConnect.contextEnd(0, 0); Thread.sleep(900);
            ok("after the camera: open again", AppConnect.isOpen() && turn(0) && !new File("aacover").exists());
            AppConnect.contextStart(3, 1); ok("other display does not count", turn(0));
            AppConnect.contextStart(3, 3); AppConnect.contextEnd(3, 3); AppConnect.contextStart(0, 0); AppConnect.contextEnd(0, 0); Thread.sleep(300);
            ok("camera on terminal 3: a change on terminal 0 does not end it", !turn(0));
            AppConnect.contextStart(0, 3); AppConnect.contextEnd(0, 3); Thread.sleep(900); ok("camera on terminal 3 ends", turn(0) && !new File("aacover").exists());
            ok("BACK is Android Auto's back: the screen stays", press(15) && AppConnect.released(key(15)) && AppConnect.isOpen()); AppConnect.pressed(key(15)); Thread.sleep(1100); ok("BACK held for a second closes it, and is ours", AppConnect.released(key(15)) && !AppConnect.isOpen()); ok("then BACK is Audi's", !press(15));
            AppConnect.open(); Thread.sleep(300); ok("MEDIA short: ours, the phone's media app, Android Auto stays", press(2) && AppConnect.released(key(2)) && AppConnect.isOpen()); AppConnect.close(); Thread.sleep(300); ok("Android Auto not in front: MEDIA is Audi's", !press(2)); AppConnect.open(); Thread.sleep(300); AppConnect.pressed(key(5)); Thread.sleep(900); ok("NAV held: Android Auto closes for Audi's navigation", AppConnect.released(key(5)) && !AppConnect.isOpen()); AppConnect.open(); Thread.sleep(300); ok("RADIO closes and is Audi's", !press(1) && !AppConnect.isOpen());
            AppConnect.open(); Thread.sleep(300);
        } finally { p.destroy(); p.waitFor(); }
        Thread.sleep(500); ok("closed: the touchpad and the knob's sideways move are Audi's", !AppConnect.moved() && !AppConnect.pad(0) && !AppConnect.pad(1) && !AppConnect.pad(4) && !AppConnect.pad(2) && !AppConnect.pad(3) && !AppConnect.pressed(key(43)));
        ok("program died: keys are Audi's", !AppConnect.isOpen() && !press(17));

        fake();

        String[] files = { "mainGroups7.wlc", "mainGroupsNoNav.wlc" };
        Constructor k = Tile.class.getDeclaredConstructor(); k.setAccessible(true); AbstractButtonWidget[] b = new AbstractButtonWidget[12];
        for (int i = 0; i < 12; i++) b[i] = i == 11 ? (AbstractButtonWidget) k.newInstance() : new ButtonWidget(58, 132, 75, 50);
        for (int i = 0; i < 2; i++) {
            ObjectInputStream in = new ObjectInputStream(new FileInputStream(new File(a[1], files[i]))); WizardLayoutConfiguration c = (WizardLayoutConfiguration) in.readObject(); in.close();
            int[] before = c.getButtonPositions(); c.initialize(684, b, false); c.initialize(684, b, false); int[] after = c.getButtonPositions(); boolean same = true;
            int[] v = { 4, 2, 1, 0, 11, 10, 8, 7, 5 }, wd = { 71, 38, 74, 69, 75, 65, 65, 47, 84, 69, 69, 74 }, hg = { 53, 75, 47, 65, 47, 66, 66, 63, 71, 43, 65, 47 };
            for (int j = 0; j < 9; j++) { int q = v[j], r = v[(j + 1) % 9]; double dx = after[2 * q] + wd[q] / 2.0 - after[2 * r] - wd[r] / 2.0, dy = after[2 * q + 1] + hg[q] / 2.0 - after[2 * r + 1] - hg[r] / 2.0, g = Math.sqrt(dx * dx + dy * dy); same &= g > 115 && g < (q == 11 ? 172 : 136); }
            for (int j = 0; j < 12; j++) same &= after[2 * j] >= 58 && after[2 * j] + wd[j] <= 742;
            float[] h = c.getHighlightPositions(); same &= h[0] < h[11] && h[11] < h[10];
            ok(files[i] + ": nine gaps, inside the ring", same && after.length == 24 && c.getHighlightPositions().length == 12 && c.getHighlightFigureBaseWidths().length == 12 && c.getNumberOfItems() == 12);
        }
        ok("name: ours for our id only", "App connect".equals(Tile.text(Tile.TEXT_ID)) && Tile.text(7121) == null);
        ok("Audi's text factory has the hook", Class.forName("de.audi.tghu.system.hmi.d4.SystemScreenFactory", false, AppConnectTest.class.getClassLoader()).getDeclaredMethod("getText", new Class[] { int.class }) != null);
        System.exit(bad == 0 ? 0 : 1);
    }
}
