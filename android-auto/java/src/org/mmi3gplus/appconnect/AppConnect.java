package org.mmi3gplus.appconnect;

import de.audi.tghu.fwhmi.EventQueue;
import de.audi.tghu.fwhmi.IRootWindowImpl;
import de.audi.atip.hmi.event.KeyEvent;
import de.audi.atip.hmi.event.WheelButtonEvent;
import de.audi.atip.hmi.model.IntegerListCell;
import de.audi.atip.hmi.model.ListCell;
import de.audi.atip.hmi.model.TextListCell;
import de.audi.atip.hmi.modelaccess.ListModelApp;
import de.audi.tghu.media.app.SourceController;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.Socket;
import java.util.Vector;

/**
 * App-Connect inside Audi's menu software: talks to the native program aa-hu (127.0.0.1:5300, text lines).
 * Every hook runs inside Audi's code, so none may throw, wait or talk to the network itself: a hook only puts a
 * word into a short queue. If aa-hu does not run, every hook does nothing and Audi's functions are as before.
 */
public final class AppConnect implements Runnable {
    static final int PORT = 5300;
    static final String SOURCE_NAME = "Android Auto";   // its row in Media > Source
    static final int SOURCE_LIST = 21413;          // Media > Source: Audi's "Jukebox" list, our row is its second
    /** KbdHandlerDSI key numbers. */
    static final int KNOB = 17, NW = 9, SW = 10, NE = 11, SE = 12, BACK = 15;
    /** The steering wheel voice button, and Audi's own key for holding it (KbdHandlerDSI: raw 19/50 -> 18, held -> 23). */
    static final int PTT = 18, PTT_HELD = 23;
    static final int KEY_PRESSED = 10401;          // Audi's event ids (KbdHandlerDSI)
    static final int PAD_1 = 43, PAD_6 = 48;       // the touchpad's six fields
    static final int CAMERA = 3, CAMERA2 = 27;     // display contexts of the reversing camera

    static final int MAX_KEYS = 12;                // waiting buttons: more are out of date
    static final long LOOK_AGAIN = 4000L;          // a small window is there: is it still?
    static final long SILENT = 4000L;              // no answer for this long: aa-hu hangs

    private static final Vector queue = new Vector();
    private static String view, cover;             // newest wish, never dropped: "show"/"hide", "cover"
    private static String sound, night, drive;     // the same for "sound on/off", "night 0/1" and "drive 0/1"
    private static String window;                  // the same for "window 0/1" (Windows)
    private static long menuAt;                    // when Audi's menu is to be painted again, 0 = not
    private static long again1, again2, uncoverAt; // when to send, 0 = not
    private static long yielded;
    private static int seq, answered;              // "seq N" sent / answered: what aa-hu has done already
    private static int viewSeq;                    // status lines before this answer are out of date
    private static long asked;                     // when the oldest unanswered seq was sent, 0 = none
    private static final boolean[] down = new boolean[64];
    private static boolean pttHeld;                // the voice button was held: it is Audi's voice control
    private static boolean pttReplay;              // the press we hand to Audi is on its way: let it through
    private static int pttTerminal;
    private static volatile boolean open, connected, camera;
    private static int cameras;                    // bit per terminal that shows the camera
    private static boolean started;
    private static volatile int shown;             // screens Audi has put on the main display
    private final boolean writer;

    private AppConnect(boolean writer) {
        this.writer = writer;
    }

    /** Starts the two threads, once. */
    public static void start() {
        synchronized (queue) {
            if (started) {
                return;
            }
            started = true;
        }
        for (int i = 0; i < 2; i++) {
            Thread t = new Thread(new AppConnect(i == 0), i == 0 ? "aa-send" : "aa-receive");
            t.setDaemon(true);
            t.setPriority(Thread.NORM_PRIORITY - 1);
            t.start();
        }
    }

    /** A button for Android Auto. */
    private static void send(String line) {
        synchronized (queue) {
            if (queue.size() < MAX_KEYS) {
                queue.addElement(line);
                queue.notifyAll();
            }
        }
    }

    /** Answer of the sound system (Sound). */
    static void sound(String line) {
        synchronized (queue) {
            sound = line;
            queue.notifyAll();
        }
    }

    /** Day or night (DayNight). */
    static void night(boolean on) {
        synchronized (queue) {
            night = on ? "night 1" : "night 0";
            queue.notifyAll();
        }
    }

    /** Driving or parked (Drive). */
    static void drive(boolean on) {
        synchronized (queue) {
            drive = on ? "drive 1" : "drive 0";
            queue.notifyAll();
        }
    }

    /** One of Audi's small windows is on its layer / is gone from it (Windows). */
    static void window(boolean on) {
        synchronized (queue) {
            window = on ? "window 1" : "window 0";
            menuAt = System.currentTimeMillis() + (on ? LOOK_AGAIN : windows() ? 400L : 0L);
            queue.notifyAll();
        }
    }

    /** A window that went without a last paint must not stay in front for ever. */
    static void windowAgain() {
        synchronized (queue) {
            if (menuAt == 0) {
                menuAt = System.currentTimeMillis() + LOOK_AGAIN;
            }
        }
    }

    /** May Audi's small windows stand alone on Audi's layer? */
    static boolean windows() {
        return open && connected && !camera;
    }

    /** Android Auto is left or covered while such a window is there: the menu is needed at once. */
    private static void menuNow() {
        if (Windows.menuMissing()) {
            synchronized (queue) {
                menuAt = System.currentTimeMillis();
                queue.notifyAll();
            }
        }
    }

    private static void view(String line) {
        synchronized (queue) {
            view = line;
            viewSeq = Integer.MAX_VALUE;           // until the writer has given it a number
            again1 = again2 = 0;
            queue.removeAllElements();             // buttons for the screen that is left
            queue.notifyAll();
        }
    }

    /** One of Audi's own controls is used: Android Auto steps back for a moment. */
    private static void yield() {
        if (open && !camera) {
            long now = System.currentTimeMillis();
            if (now - yielded > 500L || now < yielded) {
                yielded = now;
                send("yield");
            }
        }
    }

    /** aa-hu has not answered for too long: give the buttons back to Audi. (aa-hu itself brings Audi's screen back.) */
    private static boolean silent() {
        long t = asked;
        if (t == 0 || System.currentTimeMillis() - t < SILENT) {
            return false;
        }
        close();
        return true;
    }

    public static boolean isOpen() {
        return open;
    }

    /** 0 = Audi's menu has not drawn anything yet. */
    public static int screensShown() {
        return shown;
    }

    public static boolean isConnected() {
        return connected;
    }

    /** App-Connect selected in the main menu or in the source list. */
    public static void open() {
        start();
        if (connected) {
            open = true;
            view("show");
        }
    }

    public static void close() {
        open = false;                              // at once: the keys are Audi's again even if aa-hu hangs
        view("hide");
        menuNow();
    }

    // ---- hooks: keys. true = ours, Audi does not get the key

    public static boolean turned(WheelButtonEvent e) {
        try {
            start();
            if (!open || camera) {
                return false;
            }
            if (e.getKeyCode() != KNOB) {
                yield();
                return false;
            }
            if (silent()) {
                return false;
            }
            String s = e.getDirection() == WheelButtonEvent.LEFTTURN ? "left" : "right";
            int n = e.getClickCount();
            for (int i = 0; i < (n < 1 ? 1 : n > 6 ? 6 : n); i++) {
                send(s);
            }
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    public static boolean pressed(KeyEvent e) {
        try {
            start();
            int k = e.getKeyCode();
            if (k >= 0 && k < down.length) {
                down[k] = false;
            }
            if (k == PTT || k == PTT_HELD) {
                return voiceButton(k, e.getTerminalID());
            }
            if (!open && connected && isModuleKey(k)) {
                view("hide");                      // whatever we believe: Audi's screen is wanted, so ours goes
            }
            if (!open || camera) {
                return false;
            }
            if (silent()) {
                return false;
            }
            if (k >= PAD_1 && k <= PAD_6) {        // number fields of the touchpad: Audi's screen behind us would react
                down[k] = true;
                return true;
            }
            String s = null;
            switch (k) {                           // the user's own choice (2026-12-23)
                case KNOB: s = "ok"; break;
                case NW: s = "back"; break;
                case NE: s = "up"; break;
                case SW: s = "home"; break;
                case SE: s = "down"; break;
                case BACK: close(); down[k] = true; return true;
                default:
                    if (isModuleKey(k)) {          // MEDIA, NAV, CAR...: Audi's screen is wanted
                        close();
                    } else {
                        yield();
                    }
                    return false;
            }
            down[k] = true;
            send(s);
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    /**
     * Steering wheel voice button while a phone is connected (any screen): a short press starts the phone's assistant
     * when it is let go, held it is Audi's voice control as before. Without a phone it stays Audi's.
     */
    private static boolean voiceButton(int k, int terminal) {
        if (k == PTT_HELD) {
            if (down[PTT] && !pttHeld) {
                pttHeld = true;                    // Audi did not get the press: it gets it now, and its release later
                pttReplay = true;
                try {
                    EventQueue.getEventSink().postEvent(new KeyEvent(IRootWindowImpl.getInstance(pttTerminal), KEY_PRESSED,
                        System.currentTimeMillis(), PTT, pttTerminal));
                } catch (Throwable t) {
                    pttReplay = false;             // its voice control stays off this time
                }
            }
            return false;                          // the held key itself goes to Audi as always
        }
        if (pttReplay) {
            pttReplay = false;                     // our copy of the press: Audi's voice control starts
            return false;
        }
        pttTerminal = terminal;
        down[PTT] = false;
        if (!connected || silent()) {
            return false;
        }
        pttHeld = false;
        down[PTT] = true;
        return true;
    }

    /** The release belongs to whoever got the press. */
    public static boolean released(KeyEvent e) {
        try {
            int k = e.getKeyCode();
            if (k == PTT && down[PTT]) {
                down[PTT] = false;
                boolean held = pttHeld;
                pttHeld = false;
                if (held) {
                    return false;                  // Audi got the press, so it gets the release
                }
                if (connected) {
                    send("search");                // the phone's voice key: the assistant
                }
                return true;
            }
            if (k >= 0 && k < down.length && down[k]) {
                down[k] = false;
                return true;
            }
        } catch (Throwable t) {
            // Audi handles it
        }
        return false;
    }

    private static boolean padPressed = true, padNear = true;      // did Audi's screen get the beginning?

    /** Knob pushed sideways: not for the screen behind us. */
    public static boolean moved() {
        return open && !camera;
    }

    /** Touchpad, what = 0 finger near, 1 pressed, 2 released, 3 finger gone, 4 letters. An end goes where its beginning went. */
    public static boolean pad(int what) {
        boolean ours = open && !camera;
        switch (what) {
            case 0: padNear = !ours; return ours;
            case 1: padPressed = !ours; return ours;
            case 2: return !padPressed;
            case 3: return !padNear;
            default: return ours;
        }
    }

    /** The keys on which Audi itself leaves the current screen (KeyEventDistributor.a(int)). */
    static boolean isModuleKey(int k) {
        return k >= 1 && k <= 8 || k == 34 || k == 35 || k == 36 || k == 55 || k == 59;
    }

    // ---- hooks: what the screen shows

    /** Audi's terminals 0 and 3 are both the main screen (DisplayManager.getInternalDisplayID). */
    static boolean isMain(int terminal) {
        return terminal == 0 || terminal == 3;
    }

    private static synchronized boolean camera(int terminal, boolean on) {
        cameras = on ? cameras | 1 << terminal : cameras & ~(1 << terminal);
        return camera = cameras != 0;
    }

    /** Before Audi changes the display context. */
    public static void contextStart(int context, int display) {
        try {
            if (isMain(display) && isCamera(context)) {
                camera(display, true);
                start();
                synchronized (queue) {
                    cover = "cover";
                    uncoverAt = again1 = again2 = 0;
                    queue.notifyAll();
                }
                menuNow();
            }
        } catch (Throwable t) {
            // nothing
        }
    }

    /** After it: Audi has put its own picture on the screen, ours comes back if App-Connect is open. */
    public static void contextEnd(int context, int display) {
        try {
            if (!isMain(display) || isCamera(context)) {
                return;
            }
            shown++;
            boolean was = camera;
            if (camera(display, false)) {
                return;                            // the other terminal still shows it
            }
            long now = System.currentTimeMillis();
            synchronized (queue) {                 // buttons go on meanwhile; more changes only move the last one
                if (was) {
                    uncoverAt = now + 400L;
                    again2 = open ? now + 900L : 0;
                } else if (open && uncoverAt == 0) {
                    again1 = again1 == 0 ? now + 120L : again1;
                    again2 = now + 500L;
                } else {
                    return;
                }
                queue.notifyAll();
            }
        } catch (Throwable t) {
            // nothing
        }
    }

    static boolean isCamera(int context) {
        return context == CAMERA || context == CAMERA2;
    }

    // ---- hooks: Media > Source

    /** After Audi has filled its source lists. */
    public static void sources(SourceController c) {
        try {
            start();
            ListModelApp m = c.getListModel(SOURCE_LIST);
            if (m == null || m.getLength() != 1) { // no Jukebox: our row would be taken for it
                return;
            }
            m.setMaxRows(2);
            // as Audi's own row, [5] = usable. [4] picks the line style: 1 (Audi's) shows the name of source type [0], "Jukebox";
            // 2 shows the text of cell [1] (MediaScreenBag2, list 21413: line description 3, column mapping {8, 6, 1, 7})
            int[] v = { 11, 0, 68, 2, 2, 1, 0, 0, 0 };
            ListCell[] row = new ListCell[v.length];
            for (int i = 0; i < v.length; i++) {
                row[i] = i == 1 ? (ListCell) new TextListCell(SOURCE_NAME) : new IntegerListCell(v[i]);
            }
            m.addRow(row);
        } catch (Throwable t) {
            // the list stays Audi's
        }
    }

    /** A source was selected. Audi's own code ignores rows other than 0 in this list. */
    public static void sourceSelected(int model, int row) {
        try {
            if (model == SOURCE_LIST && row == 1) {
                open();
            }
        } catch (Throwable t) {
            // nothing
        }
    }

    // ---- connection

    private static Socket socket;

    public void run() {
        while (true) {
            try {
                if (writer) {
                    while (true) {
                        write();                   // the next batch at once; only an error waits below
                    }
                } else {
                    read();
                }
            } catch (Throwable t) {
                // try again below
            }
            if (!writer) {
                drop();
            }
            try {
                Thread.sleep(writer ? 200L : 2000L);
            } catch (InterruptedException e) {
                // go on
            }
        }
    }

    private static void drop() {
        Socket s;
        synchronized (queue) {
            connected = false;
            open = false;
            s = socket;
            socket = null;
            forget();
        }
        menuNow();
        Sound.wanted(false);                       // the program is gone: the music gets its volume back
        Cluster.end();
        try {
            if (s != null) {
                s.close();
            }
        } catch (Throwable t) {
            // gone anyway
        }
    }

    private static void forget() {
        queue.removeAllElements();
        view = cover = sound = window = null;
        again1 = again2 = uncoverAt = asked = 0;
        answered = seq;
        viewSeq = 0;
    }

    private static void read() throws Exception {
        Socket s = new Socket("127.0.0.1", PORT);
        try {
            s.setTcpNoDelay(true);                 // a button must not wait for the answer to the one before (~200 ms)
        } catch (Throwable t) {
            // slower, still works
        }
        BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream(), "ISO-8859-1"), 256);
        synchronized (queue) {
            socket = s;
            forget();
            queue.addElement(camera ? "cover" : "uncover");
            queue.addElement("status");
            night = DayNight.isNight() ? "night 1" : "night 0";
            drive = Drive.isDriving() ? "drive 1" : "drive 0";
            queue.notifyAll();
        }
        String line;
        while ((line = in.readLine()) != null) {
            if (line.startsWith("nav ")) {
                Cluster.line(line);
                continue;
            }
            if (line.startsWith("status ")) {
                if (line.indexOf(" phone=0") > 0) {
                    Cluster.end();
                }
                connected = true;
                Sound.wanted(line.indexOf(" sound=1") > 0);
                synchronized (queue) {
                    if (answered >= viewSeq) {
                        open = line.indexOf(" open=1") > 0;
                    }
                }
                if (!open) {
                    menuNow();                     // left on the phone
                }
            } else if (line.startsWith("seq ")) {
                synchronized (queue) {
                    answered = Integer.parseInt(line.substring(4).trim());
                    asked = answered >= seq ? 0 : System.currentTimeMillis();
                }
            }
        }
    }

    private static void write() throws Exception {
        StringBuffer b = new StringBuffer();
        Socket s;
        boolean menu = false;
        synchronized (queue) {
            while (true) {
                long now = System.currentTimeMillis(), next = 0;
                if (socket != null) {
                    if (cover != null) {
                        b.append(cover).append('\n');
                        cover = null;
                    }
                    if (sound != null) {
                        b.append(sound).append('\n');
                        sound = null;
                    }
                    if (window != null) {
                        b.append(window).append('\n');
                        window = null;
                    }
                    if (night != null) {
                        b.append(night).append('\n');
                        night = null;
                    }
                    if (drive != null) {
                        b.append(drive).append('\n');
                        drive = null;
                    }
                    if (view != null) {
                        b.append(view).append('\n');
                        view = null;
                        viewSeq = seq + 1;
                    }
                    if (due(uncoverAt, now)) {
                        b.append("uncover\n");
                        uncoverAt = 0;
                    }
                    if (due(again1, now) || due(again2, now)) {
                        b.append("again\n");
                        again2 = due(again2, now) ? 0 : again2;
                        again1 = 0;
                    }
                    for (int i = 0; i < queue.size(); i++) {
                        b.append((String) queue.elementAt(i)).append('\n');
                    }
                    queue.removeAllElements();
                    next = sooner(sooner(uncoverAt, again1), again2);
                }
                if (due(menuAt, now)) {
                    menuAt = 0;
                    menu = true;
                }
                if (menu || b.length() > 0) {
                    break;
                }
                next = sooner(next, menuAt);
                queue.wait(next == 0 ? 60000L : Math.max(1L, Math.min(1000L, next - now)));
            }
            s = null;
            if (b.length() > 0) {
                seq++;
                b.append("seq ").append(seq).append('\n');
                if (asked == 0) {
                    asked = System.currentTimeMillis();
                }
                s = socket;
            }
        }
        if (menu) {
            Windows.menuBack();
        }
        if (s == null) {
            return;
        }
        OutputStream out = s.getOutputStream();
        out.write(b.toString().getBytes("ISO-8859-1"));
        out.flush();
    }

    /** Also when the MMI's clock was set back meanwhile (it is, at start-up, by GPS time). */
    private static boolean due(long at, long now) {
        return at != 0 && (now >= at || at - now > LOOK_AGAIN + 1000L);
    }

    private static long sooner(long a, long b) {
        return a == 0 ? b : b == 0 ? a : Math.min(a, b);
    }
}
