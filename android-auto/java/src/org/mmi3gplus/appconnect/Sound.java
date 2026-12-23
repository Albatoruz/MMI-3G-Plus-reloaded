package org.mmi3gplus.appconnect;

import de.audi.atip.audio.HMIAudioManagementListener;
import de.audi.atip.audio.HMIAudioManager;
import de.audi.atip.audio.HMIAudioService;

/**
 * Speech from Android Auto uses the connection of Audi's own navigation prompts: Audi's sound system turns the music down,
 * tells us when it has done so, and gives the music back afterwards. Volume = Audi's navigation volume.
 * aa-hu says "sound=1" while it needs the connection; it gets "sound on" or "sound off". No Audi method is called with our lock held.
 */
public final class Sound implements HMIAudioManagementListener {
    static final int CONNECTION = 117;             // NAVI_LOW_PRIO: as Audi's navigation, silent during phone calls
    static final int CLIENT = 13;                  // CLIENT_TTS_CAR: nothing in Audi's software uses this place
    private static final int FREE = 0, ASKED = 1, STARTED = 2, OURS = 3;

    private static final Sound me = new Sound();
    private static HMIAudioManager manager;
    private static HMIAudioService service;
    private static int state;
    private static boolean wanted;                 // what aa-hu said last
    private static boolean leaving;                // given back, Audi's "stopped" for it is still to come

    private Sound() {
    }

    /** Hook: end of the constructor of Audi's sound manager. */
    public static void manager(HMIAudioManager m) {
        synchronized (me) {
            manager = m;
        }
    }

    /** From every status line of aa-hu. */
    static void wanted(boolean on) {
        try {
            boolean give = false;
            synchronized (me) {
                if (on == wanted) {
                    return;
                }
                wanted = on;
                if (!on) {
                    give = state != FREE;
                    leaving |= give;
                    state = FREE;
                }
            }
            if (give) {
                service.releaseConnection(CONNECTION);
            } else if (on && !ask()) {
                AppConnect.sound("sound off");
            }
        } catch (Throwable t) {
            failed();
        }
    }

    private static boolean ask() {
        HMIAudioManager m;
        synchronized (me) {
            m = manager;
        }
        if (m == null) {
            return false;
        }
        if (service == null) {
            HMIAudioService s = m.getAudioService(CLIENT);
            m.registerListener(me, CLIENT);
            service = s;
        }
        int now = service.getStatus(CONNECTION);
        if (now != HMIAudioService.CONN_STOPPED && now != HMIAudioService.CONN_STOP_REQUESTED) {
            return false;                          // Audi's own navigation is speaking
        }
        synchronized (me) {
            leaving = now == HMIAudioService.CONN_STOP_REQUESTED;
            state = ASKED;
        }
        service.requestConnection(CONNECTION);
        return true;
    }

    private static void failed() {
        synchronized (me) {
            state = FREE;
        }
        AppConnect.sound("sound off");
    }

    // ---- Audi's answers, for every connection of the car

    public void startConnection(int c, int terminal, int group) {
        if (c != CONNECTION) {
            return;
        }
        synchronized (me) {
            if (state != ASKED) {
                return;
            }
            state = STARTED;
            leaving = false;
        }
        try {
            service.fadeToConnection(CONNECTION);
        } catch (Throwable t) {
            failed();
        }
    }

    public void fadedIn(int c, int terminal, int group) {
        if (c != CONNECTION) {
            return;
        }
        synchronized (me) {
            if (state != STARTED) {
                return;
            }
            state = OURS;
        }
        AppConnect.sound("sound on");
    }

    public void stopConnection(int c, int terminal, int group) {
        lost(c, false);
    }

    /** Something more important, a phone call for example. */
    public void pauseConnection(int c, int terminal, int group) {
        lost(c, true);
    }

    public void errorConnection(int c, int terminal, int error, int group) {
        lost(c, false);
    }

    private static void lost(int c, boolean give) {
        if (c != CONNECTION) {
            return;
        }
        synchronized (me) {
            if (leaving && state <= ASKED) {       // the end of the last one, not of the one just asked for
                leaving = false;
                return;
            }
            if (state == FREE) {
                return;
            }
            state = FREE;
            leaving = give;
        }
        AppConnect.sound("sound off");
        if (give) {
            try {
                service.releaseConnection(CONNECTION);
            } catch (Throwable t) {
                // Audi has it anyway
            }
        }
    }

    public void updateAMAvailable(boolean on) {
        if (!on) {
            lost(CONNECTION, false);
        }
    }

    public void asyncException(int n, String s, int n2) {
        // nothing
    }
}
