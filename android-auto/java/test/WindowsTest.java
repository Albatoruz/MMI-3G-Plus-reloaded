import de.audi.tghu.fwhmi.EventQueue;
import de.audi.atip.hmi.event.*;
import de.audi.tghu.hmi.view.Layout;
import fi.hybrid.hwg.*;
import java.io.*;
import java.net.*;
import java.util.*;
import org.mmi3gplus.appconnect.*;

/** PC: Audi's small windows over Android Auto. aa-hu, Audi's drawing tree and its paint thread are played by this test. */
public class WindowsTest {
    static int bad;
    static void ok(String what, boolean good) { System.out.println((good ? "  ok   " : "  FAIL ") + what); if (!good) bad++; }
    static final Composite all = new Composite(), menu = new Composite(), pop = new Composite(), pop2 = new Composite(), item = new Composite();
    static final Composite[] part = { menu, null, null, null, pop, null, pop2, null, null, null, null, null };
    static final Vector got = new Vector(); static OutputStream o; static Socket s; static ServerSocket ss;
    static final Composite both = new Composite(), left = new Composite(), right = new Composite(); static final int[] parent = { 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, 3, 0 };
    static final Layout layout = (Layout) java.lang.reflect.Proxy.newProxyInstance(WindowsTest.class.getClassLoader(), new Class[] { Layout.class }, new java.lang.reflect.InvocationHandler() {
        public Object invoke(Object p, java.lang.reflect.Method m, Object[] v) { return m.getReturnType() == int.class ? new Integer(((Integer) v[0]).intValue() == 23 ? 30 : 5) : null; } });
    /** Audi draws; the answer: all = with the menu, otherwise the window(s) alone (pop when there is none). */
    static Composite paint() {
        Composite c = Windows.pick(all, part, parent, layout, 0); Windows.swapped(0);
        int m = 0; for (int i = 0; i < c.in.size(); i++) if (c.in.elementAt(i) == menu) { m++; if (((Integer) c.depths.elementAt(i)).intValue() != 30) m += 10; }
        if (c != all || m > 1 || !c.in.contains(pop) || !c.in.contains(pop2)) { System.out.println("  FAIL tree is wrong"); bad++; }
        boolean a = pop.in.size() > 0, b = pop2.in.size() > 0; return m == 1 ? all : a && b ? both : b ? pop2 : pop;
    }
    static void slide(int i, Composite c, int x) { if (part[i] == null) { part[i] = c; c.w = 300; if (!c.in.contains(item)) c.addDrawable(item, 0); all.addDrawable(c, 5); } c.setPosition(x, 80); }
    static void out(int i) { all.removeDrawable(part[i]); part[i] = null; }
    static int asked() throws Exception { nap(60); return de.audi.tghu.fwhmi.TestRoot.take(); }
    static int count(String l) { int n = 0; synchronized (got) { for (int i = 0; i < got.size(); i++) if (got.get(i).equals(l)) n++; } return n; }
    static void say(String l) throws IOException { o.write((l + "\n").getBytes()); o.flush(); }
    static void nap(int ms) throws Exception { Thread.sleep(ms); }
    static void link() throws Exception {
        s = ss.accept(); o = s.getOutputStream(); final BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream()));
        Thread t = new Thread() { public void run() { try { String l; while ((l = in.readLine()) != null) { got.add(l); if (l.startsWith("seq ")) say(l); } } catch (IOException e) { } } }; t.setDaemon(true); t.start();
        say("status phone=1 open=0"); nap(200);
    }
    static void open() throws Exception { AppConnect.open(); nap(100); say("status phone=1 open=1"); nap(150); got.clear(); asked(); }

    public static void main(String[] a) throws Exception {
        java.lang.reflect.Field u = sun.misc.Unsafe.class.getDeclaredField("theUnsafe"); u.setAccessible(true);      // Audi's root window, which cannot be built on a PC
        java.lang.reflect.Field d = de.audi.tghu.fwhmi.IRootWindowImpl.class.getDeclaredField("d"); d.setAccessible(true);
        d.set(null, ((sun.misc.Unsafe) u.get(null)).allocateInstance(de.audi.tghu.fwhmi.TestRoot.class));
        all.addDrawable(menu, 30); all.addDrawable(pop, 4); all.addDrawable(pop2, 6);
        ok("program not running: Audi's own drawing", paint() == all); pop.addDrawable(item, 0); ok("  also with a window", paint() == all); pop.clearDrawables();
        ss = new ServerSocket(5300, 5, InetAddress.getByName("127.0.0.1")); AppConnect.start(); link();
        pop.addDrawable(item, 0); ok("Android Auto closed: menu and window as ever", paint() == all); nap(100); ok("  nothing is sent", count("window 1") == 0 && asked() == 0); pop.clearDrawables();
        open(); ok("open, no window: the menu stays on its layer", paint() == all); nap(60); ok("  nothing is sent", count("window 1") + count("window 0") == 0);
        pop.addDrawable(item, 0); ok("volume: only the window is drawn", paint() == pop); paint(); paint(); nap(80); ok("  told once", count("window 1") == 1);
        ok("  the other display is left alone", Windows.pick(new Composite(), part, parent, layout, 1) != null && paint() == pop);
        pop.clearDrawables(); ok("window gone: layer stays empty", paint() == pop && paint() == pop); nap(80); ok("  told once", count("window 0") == 1); ok("  the menu is not painted too early", asked() == 0);
        nap(500); ok("  then one paint is asked for", asked() == 1); ok("  and it is the menu", paint() == all); nap(500); ok("  and that was all", asked() == 0 && count("window 0") == 1);
        // climate and seats: containers of their own that slide in
        got.clear(); slide(8, left, -300); ok("climate waits beside the screen: menu stays", paint() == all); slide(8, left, -120); ok("  slides in: alone, without the menu", paint() == pop); slide(8, left, -20); paint(); nap(80); ok("  told once", count("window 1") == 1);
        slide(9, right, 520); ok("  the other side as well", paint() == pop); slide(8, left, -300); paint(); nap(60); ok("  left one gone, right one still there", count("window 0") == 0); out(8);
        pop.addDrawable(item, 0); ok("  volume as well", paint() == pop); pop.clearDrawables(); slide(9, right, 800); ok("  slid out: empty", paint() == pop); out(9); nap(80); ok("  told once", count("window 0") == 1); nap(500); ok("  one paint, menu back", asked() == 1 && paint() == all);
        got.clear(); slide(8, left, 0); parent[8] = 3; ok("a container inside the menu is no window", paint() == all); parent[8] = -1; out(8);
        slide(8, left, -20); paint(); nap(60); out(8); asked(); nap(4100); ok("window gone without a last paint: found after 4 s", asked() == 1 && paint() == pop); nap(500); ok("  menu back", asked() == 1 && paint() == all && count("window 0") == 1);
        slide(8, left, -20); paint(); nap(60); asked(); nap(4100); ok("window that stays: looked at, stays", asked() == 1 && paint() == pop && count("window 0") == 1); nap(4100); ok("  and again", asked() == 1); out(8); paint(); nap(500); asked(); paint();
        slide(8, left, -20); paint(); all.clearDrawables(); Composite menu2 = new Composite(); part[0] = menu2; all.addDrawable(menu2, 30); all.addDrawable(pop, 4); all.addDrawable(pop2, 6); all.addDrawable(left, 5);
        Windows.pick(all, part, parent, layout, 0); ok("Audi builds its tree anew: the new menu goes out", !all.in.contains(menu2) && !all.in.contains(menu)); part[0] = menu; all.addDrawable(menu, 30); paint(); out(8); paint(); nap(600); asked(); ok("  and all is right again", paint() == all && !all.in.contains(menu2));
        got.clear(); pop2.addDrawable(item, 0); ok("climate and seats (second container)", paint() == pop2); pop.addDrawable(item, 0); ok("both together", paint() == both); pop.clearDrawables(); ok("back to the other", paint() == pop2); nap(60); ok("  still told once", count("window 1") == 1 && count("window 0") == 0);
        pop2.clearDrawables(); paint(); nap(100); pop.addDrawable(item, 0); ok("next window right after the last", paint() == pop); nap(600); ok("  no menu paint in between", asked() == 0 && paint() == pop); ok("  in the right order", got.lastIndexOf("window 1") > got.lastIndexOf("window 0"));
        AppConnect.close(); nap(100); ok("closed with a window: paint asked for at once", asked() >= 1); ok("  menu and window", paint() == all); nap(150); asked(); paint(); nap(150); ok("  and it comes to rest", asked() == 0); pop.clearDrawables();
        open(); pop.addDrawable(item, 0); paint(); nap(60); AppConnect.contextStart(3, 0); nap(100); ok("reversing camera with a window: paint at once, camera's own screen", asked() >= 1 && paint() == all); nap(100); ok("  told", count("window 0") == 1);
        AppConnect.contextEnd(0, 0); nap(100); ok("after the camera: window alone again", paint() == pop); pop.clearDrawables(); paint(); nap(600); asked(); paint();
        got.clear(); pop.addDrawable(item, 0); paint(); nap(60); asked(); say("status phone=1 open=0"); nap(150); ok("left on the phone: paint at once, menu", asked() >= 1 && paint() == all); pop.clearDrawables(); paint(); nap(100);
        open(); pop.addDrawable(item, 0); paint(); nap(60); asked(); s.close(); nap(200); ok("our program dies with a window: paint at once, menu", asked() >= 1 && paint() == all); pop.clearDrawables();
        part[4] = null; ok("no container yet: Audi's own drawing", paint() == all); ok("  too few containers as well", Windows.pick(all, new Composite[2], new int[2], layout, 0) == all && paint() == all); part[4] = pop;
        link(); open(); Random r = new Random(5); int wrong = 0, again = 0;
        for (int i = 0; i < 400; i++) { switch (r.nextInt(6)) { case 0: pop.clearDrawables(); pop.addDrawable(item, 0); break; case 1: pop.clearDrawables(); break; case 2: pop2.clearDrawables(); pop2.addDrawable(item, 0); break; case 3: pop2.clearDrawables(); break; case 4: AppConnect.contextStart(i % 2 == 0 ? 3 : 0, 0); break; default: AppConnect.contextEnd(0, 0); }
            boolean w = pop.getAllDrawables().length + pop2.getAllDrawables().length > 0; Composite c = paint(); if (w && c == all && !AppConnect.isOpen()) wrong += 0; else if (w && c == all) again++; nap(5); }
        AppConnect.contextEnd(0, 0); pop.clearDrawables(); pop2.clearDrawables(); paint(); nap(700); asked(); ok("400 random steps: at the end the menu is back", wrong == 0 && paint() == all); nap(100); ok("  and aa-hu knows", got.lastIndexOf("window 0") > got.lastIndexOf("window 1"));
        System.out.println(bad == 0 ? "RESULT ok" : "RESULT " + bad + " BAD"); System.exit(bad == 0 ? 0 : 1);
    }
}
