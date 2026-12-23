import de.audi.atip.audio.*;
import java.io.*;
import java.lang.reflect.*;
import java.net.*;
import java.util.*;
import org.mmi3gplus.appconnect.*;

/** PC: Sound and DayNight with a pretend sound manager and a pretend aa-hu on port 5300. */
public class SoundTest {
    static int bad, status = 5; static Vector calls = new Vector(), got = new Vector(); static HMIAudioManagementListener l;
    static void ok(String w, boolean g) { System.out.println((g ? "  ok   " : "  FAIL ") + w + (g ? "" : " " + calls + got)); if (!g) bad++; }
    static boolean is(Vector v, String s) { boolean r = v.toString().equals("[" + s + "]"); return r; }
    static OutputStream o;
    static void set(int v) throws Exception { Method m = DayNight.class.getDeclaredMethod("setting", new Class[] { int.class }); m.setAccessible(true); m.invoke(null, new Object[] { new Integer(v) }); }
    static void st(int s) throws Exception { calls.clear(); got.clear(); o.write(("status phone=1 open=0 autostart=1 page=-1 row=0 cover=0 sound=" + s + "\n").getBytes()); o.flush(); Thread.sleep(120); }
    public static void main(String[] a) throws Exception {
        final HMIAudioService sv = (HMIAudioService) java.lang.reflect.Proxy.newProxyInstance(SoundTest.class.getClassLoader(), new Class[] { HMIAudioService.class }, new InvocationHandler() {
            public Object invoke(Object p, Method m, Object[] x) { String n = m.getName(); if (n.equals("getStatus")) return new Integer(status); calls.add(n.substring(0, 4) + x[0]); status = n.startsWith("req") ? 3 : n.startsWith("rel") ? 6 : status; return null; } });
        final HMIAudioManager mg = (HMIAudioManager) java.lang.reflect.Proxy.newProxyInstance(SoundTest.class.getClassLoader(), new Class[] { HMIAudioManager.class }, new InvocationHandler() {
            public Object invoke(Object p, Method m, Object[] x) { if (m.getName().equals("getAudioService")) return x[0].equals(new Integer(13)) ? sv : null; if (!x[1].equals(new Integer(13))) throw new Error(); l = (HMIAudioManagementListener) x[0]; l.updateAMAvailable(true); return null; } });
        DayNight.light(true, 1); ok("light on, automatic: night", DayNight.isNight());
        ServerSocket ss = new ServerSocket(5300, 5, InetAddress.getByName("127.0.0.1")); AppConnect.start(); Socket s = ss.accept(); o = s.getOutputStream();
        final BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream()));
        Thread t = new Thread() { public void run() { try { String q; while ((q = in.readLine()) != null) if (!q.startsWith("seq")) got.add(q); } catch (IOException e) { } } }; t.setDaemon(true); t.start();
        Thread.sleep(200); ok("a new connection is told: night", got.contains("night 1")); got.clear();
        set(0); Thread.sleep(60); ok("map set to day: day", is(got, "night 0")); got.clear(); DayNight.light(false, 1); DayNight.light(true, 1); Thread.sleep(60); ok("  the light does not matter then", got.isEmpty());
        set(1); Thread.sleep(60); ok("map set to night: night", is(got, "night 1")); got.clear(); set(2); DayNight.light(false, 0); Thread.sleep(60); ok("automatic, light still on; an invalid value does not count", got.isEmpty()); DayNight.light(false, 1); Thread.sleep(60); ok("light off: day", is(got, "night 0"));
        st(1); ok("no sound manager yet: refused", calls.isEmpty() && is(got, "sound off")); st(0);
        Sound.manager(mg);
        st(1); ok("speech: connection 117 is asked for", is(calls, "requ117") && got.isEmpty()); st(1); ok("  once", calls.isEmpty());
        l.startConnection(104, 0, 0); l.fadedIn(116, 0, 0); ok("  other connections do not matter", calls.isEmpty()); status = 2; l.startConnection(117, 0, 0); ok("started: the music goes down", is(calls, "fade117")); status = 0; l.fadedIn(117, 0, 0); Thread.sleep(60); ok("music is down: go", is(got, "sound on"));
        st(0); ok("spoken: given back", is(calls, "rele117") && got.isEmpty());
        st(1); ok("next one at once, before Audi's 'stopped'", is(calls, "requ117")); l.stopConnection(117, 0, 0); Thread.sleep(60); ok("  the late 'stopped' does not end it", got.isEmpty()); l.startConnection(117, 0, 0); l.fadedIn(117, 0, 0); Thread.sleep(60); ok("  go", is(got, "sound on"));
        calls.clear(); got.clear(); l.pauseConnection(117, 0, 0); Thread.sleep(60); ok("phone call: off, given back", is(got, "sound off") && is(calls, "rele117")); st(0); ok("  nothing twice", calls.isEmpty()); l.stopConnection(117, 0, 0); status = 5;
        st(1); calls.clear(); l.errorConnection(117, 0, 2, 0); Thread.sleep(60); ok("refused by Audi: off", is(got, "sound off") && calls.isEmpty()); st(0); status = 0;
        st(1); ok("Audi's own navigation speaks: we stay silent and touch nothing", is(got, "sound off") && calls.isEmpty()); st(0); ok("  also afterwards", calls.isEmpty()); l.fadedIn(117, 0, 0); l.startConnection(117, 0, 0); l.stopConnection(117, 0, 0); Thread.sleep(60); ok("  its prompts are not ours", calls.isEmpty() && got.isEmpty()); status = 5;
        st(1); l.startConnection(117, 0, 0); l.fadedIn(117, 0, 0); calls.clear(); s.close(); Thread.sleep(300); ok("aa-hu dies while speaking: the music gets its volume back", is(calls, "rele117"));
        System.exit(bad == 0 ? 0 : 1);
    }
}
