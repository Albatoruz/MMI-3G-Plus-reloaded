package org.mmi3gplus.appconnect;

import de.audi.tghu.fwhmi.EventQueue;
import de.audi.tghu.fwhmi.IRootWindowImpl;
import de.audi.atip.base.Framework;
import de.audi.atip.hmi.KbdService;
import de.audi.atip.hmi.event.JoystickEvent;
import de.audi.atip.hmi.event.KeyEvent;
import de.audi.atip.hmi.event.MoveEvent;
import de.audi.atip.hmi.event.TouchEvent;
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
    static final int VOLUME = 16, ROLLER_PRESS = 19, ROLLER = 20;
    static final int PAD_X = 64, PAD_Y = 65;      // the touchpad as an XY encoder (mode 16): direction 0 = right / down     // the volume knob, the steering wheel's left roller
    /** The steering wheel voice button, and Audi's own key for holding it (KbdHandlerDSI: raw 19/50 -> 18, held -> 23). */
    static final int PTT = 18, PTT_HELD = 23;
    static final int KEY_PRESSED = 10401, KEY_RELEASED = 10402;   // Audi's event ids (KbdHandlerDSI)
    static final int PAD_1 = 43, PAD_6 = 48;
    static final int JOY_N = 2, JOY_E = 4, JOY_S = 6, JOY_W = 8;   // JoystickEvent directions (diagonals 1, 3, 5, 7 are not used)       // the touchpad's six fields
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
    private static String closeWhy = "?";
    private static long backAt;                    // when BACK went down
    static final int MED = 2, TEL = 4, NAV = 5;    // KeyEvent.KEY_MED, KEY_TEL, KEY_NAV
    static final int MENU = 3;                     // the MENU key: Audi's main menu lights it (SystemSMM)
    static final long APP_HOLD_MS = 800;           // MEDIA / NAV held this long: Audi's own screen
    private static final long[] appAt = new long[8];
    private static final boolean[] passOn = new boolean[8];
    private static int appTerminal;

    /** A held MEDIA or NAV goes to Audi after all: its press (and release) again, let through once. */
    private static void passOn(int k) {
        try {
            passOn[k] = true;
            long now = System.currentTimeMillis();
            EventQueue.getEventSink().postEvent(new KeyEvent(IRootWindowImpl.getInstance(appTerminal), KEY_PRESSED, now, k, appTerminal));
            EventQueue.getEventSink().postEvent(new KeyEvent(IRootWindowImpl.getInstance(appTerminal), KEY_RELEASED, now, k, appTerminal));
        } catch (Throwable t) {
            passOn[k] = false;                     // Audi's screen does not come this time
        }
    }
    static final long BACK_HOLD_MS = 1000;         // for the log: what closed Android Auto
    /** Apple CarPlay answers on our port while it runs; its status line ends with " app=carplay". A held BACK then ends CarPlay ("quit",
     *  after close(): view() empties the queue) and App connect's tiles come back. A short BACK stays CarPlay's own back key. */
    private static volatile boolean carplayFront;
    private static boolean pttHeld;                // the voice button was held: it is Audi's voice control
    private static boolean pttReplay;              // the press we hand to Audi is on its way: let it through
    private static int pttTerminal;
    private static long pttAt;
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

    private static volatile long evWhen, evAt;     // the last key event: when Audi put it into its event queue, and when our hook got it

    /** For the key path log: Audi's time of this event and ours (the hooks call it first). */
    static void seen(Object e) {
        try {
            evAt = System.currentTimeMillis();
            evWhen = e instanceof de.audi.atip.hmi.event.ATIPEvent ? ((de.audi.atip.hmi.event.ATIPEvent) e).getPosted() : 0L;     // put into Audi's event queue
        } catch (Throwable t) {
            evWhen = 0L;
        }
    }

    /** A button for Android Auto. A line that follows a key event within 2 s carries the key path times (aa-hu strips them). */
    private static void send(String line) {
        long now = System.currentTimeMillis();
        if (evAt != 0 && now - evAt >= 0 && now - evAt < 2000L) {
            line = line + " ~w" + evWhen + " e" + evAt + " q" + now;
            evAt = 0;
        }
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
        closeWhy = "no answer from aa-hu for 4 s"; close();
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
            padOurs();
            lights();
        }
    }

    public static void close() {
        spy("close (" + closeWhy + ")");
        closeWhy = "?";
        open = false;                              // at once: the keys are Audi's again even if aa-hu hangs
        view("hide");
        menuNow();
        padBack();
        lightsBack();
    }

    // ---- hooks: keys. true = ours, Audi does not get the key

    /** While Android Auto is open: every key, turn and pad event into aa-hu's log ("App connect: ..."), to learn what the pad sends. */
    private static void spy(String what) {
        if (open) {
            synchronized (queue) {
                if (queue.size() < MAX_KEYS / 2) { // a log line never takes the place of a button
                    queue.addElement("note " + what);
                    queue.notifyAll();
                }
            }
        }
    }

    public static boolean turned(WheelButtonEvent e) {
        seen(e);
        try {
            start();
            spy("turn key " + e.getKeyCode() + " dir " + e.getDirection() + " clicks " + e.getClickCount());
            if (!open || camera) {
                return false;
            }
            int k = e.getKeyCode();
            if (k == PAD_X || k == PAD_Y) {         // the touchpad in mode 16: a swipe, as turns of two knobs
                if (padAt != 0) {
                    padJoy = true;                 // this touch was a swipe: it is no tap
                }
                if (padAt != 0 && lastJoy != 0) {
                    return true;                   // a lit arrow is held: the finger's small moves are no swipes (they fought the arrow, car 2026-12-26)
                }
                if (!silent()) {
                    send("swipe " + (k == PAD_X ? "x " : "y ") + e.getDirection() + " " + e.getClickCount());
                }
                return true;
            }
            if (k != KNOB) {
                if (k == VOLUME || k == ROLLER || k == ROLLER_PRESS) {
                    yield();                       // the volume knob and the wheel's roller stay Audi's
                    return false;
                }
                return true;                       // other turns (the touchpad as an encoder, mode 16) only go to our log for now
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
        seen(e);
        try {
            start();
            int k = e.getKeyCode();
            spy("press key " + k);
            if (k >= 0 && k < down.length) {
                down[k] = false;
            }
            if (k == PTT || k == PTT_HELD) {
                return voiceButton(k, e.getTerminalID());
            }
            if (k == MED || k == NAV || k == TEL) {
                if (passOn[k]) {
                    passOn[k] = false;             // our copy of a held MEDIA / NAV: Audi's own screen
                    return false;
                }
                if (open && connected && !camera && !silent()) {   // only with Android Auto in front (user 2026-12-26): else Audi's as always
                    appAt[k] = System.currentTimeMillis();     // short: the phone's app, held: Audi's screen (decided when it is let go)
                    appTerminal = e.getTerminalID();
                    down[k] = true;
                    return true;
                }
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
            switch (k) {                           // the user's own choice (2026-12-23; BACK on the real BACK button: 2026-12-26)
                case KNOB: s = "ok"; break;
                // as in the mmi3g-endgame project (user 2026-12-26: the same keys across Audi projects)
                case NW: s = "home"; place = NW; lights(); break;   // Android Auto's home key: its app menu (it has no key for the split screen)
                case NE: s = "search"; break;             // the assistant
                case SW: down[k] = true; return true;     // free: not to Audi's screen behind us
                case SE: down[k] = true; return true;     // free (endgame: Audi's sound menu); the music keys wait for the audio rework
                case BACK: s = "back"; backAt = System.currentTimeMillis(); break;   // held 1 s: Android Auto closes (on the release)
                default:
                    if (isModuleKey(k)) {          // MEDIA, NAV, CAR...: Audi's screen is wanted
                        closeWhy = "key " + k;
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
            if (down[PTT]) {
                pttHeld = true;                    // held: Audi's voice control, as a short tap of its own when the button is let go
                spy("voice button held: Audi's voice control on letting go");
                return true;                       // Audi's long-press key would make it a long press (car 2026-12-25: no voice control)
            }
            return false;
        }
        if (pttReplay) {
            pttReplay = false;                     // our short tap for Audi: its voice control starts
            return false;
        }
        pttTerminal = terminal;
        down[PTT] = false;
        if (!connected || silent()) {
            return false;
        }
        pttHeld = false;
        pttAt = System.currentTimeMillis();        // held is timed by us: Audi's long-press key does not reach us (car 2026-12-26)
        down[PTT] = true;
        return true;
    }

    private static boolean pttReplayUp;            // the release of our short tap for Audi: let it through
    private static void pttTap() {
        try {
            long now = System.currentTimeMillis();
            pttReplay = true; pttReplayUp = true;
            EventQueue.getEventSink().postEvent(new KeyEvent(IRootWindowImpl.getInstance(pttTerminal), KEY_PRESSED, now, PTT, pttTerminal));
            EventQueue.getEventSink().postEvent(new KeyEvent(IRootWindowImpl.getInstance(pttTerminal), KEY_RELEASED, now, PTT, pttTerminal));
            spy("voice button: a short tap handed to Audi");
        } catch (Throwable t) {
            pttReplay = false; pttReplayUp = false;     // its voice control stays off this time
        }
    }

    /** The release belongs to whoever got the press. */
    public static boolean released(KeyEvent e) {
        seen(e);
        try {
            int k = e.getKeyCode();
            if (k == PTT && pttReplayUp && !down[PTT]) {
                pttReplayUp = false;               // the release of our tap: Audi's
                return false;
            }
            if (k == PTT && down[PTT]) {
                down[PTT] = false;
                long t = System.currentTimeMillis() - pttAt;
                boolean held = pttHeld || (t >= APP_HOLD_MS && t < 60000);
                pttHeld = false;
                if (held) {
                    pttTap();                      // Audi gets a short tap: press and release, as without a phone
                    return true;
                }
                if (connected) {
                    send("search");                // the phone's voice key: the assistant
                }
                return true;
            }
            if ((k == MED || k == NAV || k == TEL) && down[k]) {
                down[k] = false;
                long held = System.currentTimeMillis() - appAt[k];
                if (held >= 0 && held < APP_HOLD_MS) {
                    if (!open) {
                        open();                    // from Audi's screens too: Android Auto comes to the front
                    }
                    send(k == MED ? "media" : k == NAV ? "navigation" : "tel");
                    place = k; lights();               // that key is lit, as Audi lights its own
                } else {
                    closeWhy = (k == MED ? "MEDIA" : k == NAV ? "NAV" : "TEL") + " held";
                    close();
                    passOn(k);                     // Audi's own screen, as its press would have opened it
                }
                return true;
            }
            if (k == BACK && down[BACK]) {
                down[BACK] = false;
                long held = System.currentTimeMillis() - backAt;
                if (open && held >= BACK_HOLD_MS && held < 60000) {
                    closeWhy = "BACK held";
                    close();                       // the way out by BACK: held for a second
                    if (carplayFront) {            // CarPlay in front: held BACK ends it (only with its marker: "quit" ends aa-hu too)
                        evAt = 0;                  // a plain "quit", without the key times
                        send("quit");
                        spy("BACK held in Apple CarPlay: quit");
                    }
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

    private static int lastJoy;                    // the direction the knob was last pushed, 0 = back in the middle

    /** The knob pushed sideways (the joystick of the A4/A5/A6 controls): Android Auto's direction keys, one per push. */
    public static boolean joystick(JoystickEvent e) {
        seen(e);
        try {
            start();
            if (!open || camera) {
                lastJoy = 0;
                return false;
            }
            if (silent()) {
                return false;
            }
            int d = e.getDirection();
            spy("joystick dir " + d + " key " + e.getKeyCode() + (padAt != 0 ? " (finger on the pad)" : ""));
            if (padAt != 0 && d != 0) {
                padJoy = true;                     // the touchpad made this direction from an edge press: its touch does nothing more
            }
            String s = d == JOY_N ? "up" : d == JOY_S ? "down" : d == JOY_W ? "dleft" : d == JOY_E ? "dright" : null;
            if (s != null && d != lastJoy) {
                send("hold " + s);                 // one step now, aa-hu repeats it while held
                lastJoy = d;
            } else if (s == null && lastJoy != 0) {
                send("hold end");                  // back in the middle (or a diagonal): no more steps
                lastJoy = 0;
            }
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    // ---- the touchpad's mode: in radio mode it shows and sends the six presets, not where the finger is

    static final int PAD_MODE_MAP = 16;            // KbdService.RECOGNIZERMODE_TP_ENCODER_XY: swipes as turns of two knobs, the lit arrows as directions (car 2026-12-26; 6 = map panning gave no swipes)
    private static int padSaved = -1, padMode;     // Audi's mode before ours (-1 = ours is not set), the one we set

    /** Android Auto is in front: the touchpad tells where the finger is. Another mode for a test: its number in aa-pad-mode beside aa.conf. */
    // ---- the key lights while Android Auto is in front (tester idea, 2026-12-27): as in Audi's menus, the key of the current place

    private static int place;                      // where we sent Android Auto: MED, NAV, TEL, NW (its app menu), 0 = not known
    private static int audiKey = -1;               // the hard key Audi itself lit last (0 = all off, -1 = not seen yet)
    private static boolean ourLight;               // our own call is on its way through Audi's keyboard

    /**
     * Hook at the start of Audi's FwKbdDSI.setHKIlluminationExclusive (key >= 0) and setHKIlluminationOff (key = 0): Audi's own key light
     * is noted, and while Android Auto is in front it is held back (ours stays). true = skip Audi's call.
     */
    public static boolean audiLight(int key) {
        if (ourLight) {
            return false;                          // ours: goes through
        }
        audiKey = key;
        return open && !camera;
    }


    /** Leaving Android Auto: the key Audi had lit comes back (Audi lights a key only when its screen changes: car 2026-12-27). */
    static void lightsBack() {
        try {
            KbdService k = Framework.getKeyboardService();
            if (k == null || audiKey < 0) {
                return;
            }
            ourLight = true;
            try {
                if (audiKey > 0) {
                    k.setHKIlluminationExclusive(0, audiKey, true);
                } else {
                    k.setHKIlluminationOff(0);
                }
            } finally {
                ourLight = false;
            }
        } catch (Throwable t) {
            // the lights stay as they are
        }
    }

    /** Audi's lights off (its MENU / MEDIA / Source key stayed lit), then the key of our place, as Audi's own apps light theirs. */
    static void lights() {
        try {
            KbdService k = Framework.getKeyboardService();
            if (k == null || !open || camera) {
                return;
            }
            ourLight = true;
            try {
                k.setSKIlluminationOff(0);
                if (place == MED || place == NAV || place == TEL) {
                    k.setHKIlluminationExclusive(0, place, true);     // this key on, the other hard keys off
                } else {
                    // never all hard keys off: the touchpad then goes dark and dead (car 2026-12-27); MENU, as Audi's main menu
                    k.setHKIlluminationExclusive(0, MENU, true);
                    if (place == NW) {
                        k.setSKIllumination(NW, true);
                    }
                }
            } finally {
                ourLight = false;
            }
        } catch (Throwable t) {
            // the lights stay as they are
        }
    }

    static void padOurs() {
        try {
            if (padMode == 0) {
                padMode = PAD_MODE_MAP;
                try {
                    java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(Cluster.DIR + "aa-pad-mode"));
                    padMode = Integer.parseInt(r.readLine().trim());
                    r.close();
                } catch (Throwable t) {
                    // the default
                }
            }
            KbdService k = Framework.getKeyboardService();
            int now = k.getRecognizerMode();
            if (now == padMode) {
                return;
            }
            if (padSaved < 0) {
                padSaved = now;
            }
            boolean ok = k.setRecognizerMode(padMode);
            send("note touchpad mode " + now + " -> " + padMode + (ok ? "" : " refused"));   // aa-hu writes it into its log
        } catch (Throwable t) {
            send("note touchpad mode not set: " + t);   // the pad stays as Audi has it
        }
    }

    /** Audi's screen again: its own touchpad mode back. */
    static void padBack() {
        try {
            if (padSaved >= 0) {
                int m = padSaved;
                padSaved = -1;
                Framework.getKeyboardService().setRecognizerMode(m);
            }
        } catch (Throwable t) {
            // Audi's next screen sets its own
        }
    }

    private static int padX, padY;
    private static long padAt, padMoveAt;
    private static boolean padJoy;

    /** The finger slides on the touchpad: its position for aa-hu (about 12 a second at most). */
    public static boolean padMoved(MoveEvent e) {
        seen(e);
        try {
            if (!open || camera) {
                return false;
            }
            long now = System.currentTimeMillis();
            if (now - padMoveAt >= 1000 || now < padMoveAt) {
                spy("pad move " + e.startX() + "," + e.startY() + " -> " + e.endX() + "," + e.endY());
            }
            if (now - padMoveAt >= 80 || now < padMoveAt) {
                padMoveAt = now;
                send("padmove " + e.endX() + " " + e.endY());
            }
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    /** The touchpad pressed (what 1) and released (2): where the finger was, so aa-hu can tell a tap from a swipe. */
    public static boolean padTouch(int what, TouchEvent e) {
        seen(e);
        boolean ours = pad(what);
        spy("pad " + (what == 1 ? "press" : "release") + " " + e.getX() + "," + e.getY() + " code " + e.getCode());
        try {
            if (ours && what == 1) {
                padX = e.getX();
                padY = e.getY();
                padAt = System.currentTimeMillis();
                padJoy = false;
                if (lastJoy != 0) {
                    send("hold end");              // the release of the touch before did not reach us: let that arrow go (car 2026-12-26: right stuck)
                }
                lastJoy = 0;                       // a new press of the same lit arrow counts again
            } else if (ours && what == 2 && padAt != 0) {
                if (lastJoy != 0) {
                    send("hold end");              // the finger is off the pad: the arrow is no longer held
                    lastJoy = 0;
                }
                long ms = System.currentTimeMillis() - padAt;
                padAt = 0;
                send("pad " + padX + " " + padY + " " + e.getX() + " " + e.getY() + " " + (ms > 99999 ? 99999 : ms) + (padJoy ? " 1" : " 0"));
            }
        } catch (Throwable t) {
            // the touch is only not used
        }
        return ours;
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
            if (open && !camera) {
                padOurs();                         // Audi's screen behind us may have set its own touchpad mode
                lights();                          // ... and its own key lights
            }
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
            // [6] = 1: the icon cell's group 1, our own picture (sourceIcons), only once the list's table has it; 0 is Audi's Jukebox icon
            int[] v = { 11, 0, 68, 2, 2, 1, iconsReady ? 1 : 0, 0, 0 };
            ListCell[] row = new ListCell[v.length];
            for (int i = 0; i < v.length; i++) {
                row[i] = i == 1 ? (ListCell) new TextListCell(SOURCE_NAME) : new IntegerListCell(v[i]);
            }
            m.addRow(row);
            sourceModel = m;
        } catch (Throwable t) {
            // the list stays Audi's
        }
    }

    /** Our pictures for Media > Source, in Audi's media image folder (the install puts them there): normal, disabled, selected. */
    static final int[] SOURCE_ICONS = { 8115, 28215, 28216, 28217 };
    private static boolean iconsReady;
    private static ListModelApp sourceModel;

    /** Audi's list 21413 was made: its picture table gets our group after Audi's four (indices 16-19), same as Audi's table otherwise. */
    public static void sourceIcons(de.audi.tghu.hmi.view.ListWidget w) {
        try {
            int[] audi = { 8115, 28081, 28081, 28081, 8115, 8115, 8115, 8115, 8115, 8885, 8886, 8887, 8115, 8700, 8888, 8889 };
            int[] b = new int[audi.length + SOURCE_ICONS.length];
            System.arraycopy(audi, 0, b, 0, audi.length);
            System.arraycopy(SOURCE_ICONS, 0, b, audi.length, SOURCE_ICONS.length);
            w.setBitmaps(b);
            iconsReady = true;
            ListModelApp m = sourceModel;          // our row came first: it gets our icon now
            if (m != null && m.getLength() == 2) {
                m.setCell(1, 6, new IntegerListCell(1));
            }
        } catch (Throwable t) {
            // Audi's table stays, and our row keeps the Jukebox icon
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
        padBack();
        lightsBack();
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
                carplayFront = line.indexOf(" app=carplay") > 0;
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
                    padBack();
                    lightsBack();
                } else {
                    padOurs();                     // opened by aa-hu itself (a phone came, App connect starts by itself)
                    lights();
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
                        String l = (String) queue.elementAt(i);
                        b.append(l);
                        if (l.indexOf(" ~w") > 0) {
                            b.append(" @").append(now);                  // when this batch was put together for the socket
                        }
                        b.append('\n');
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
