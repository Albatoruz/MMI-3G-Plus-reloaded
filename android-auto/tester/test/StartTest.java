import java.io.File;
import org.mmi3gplus.appconnect.*;

/** PC: the starter reports "ok" only after 10 s AND a menu screen on the main display. */
public class StartTest {
    public static void main(String[] a) throws Exception {
        File f = new File("boot.ok"); f.delete(); System.setProperty("mmi3gplus.alivefile", f.getPath());
        new Start().start(null); Thread.sleep(11500); boolean early = f.exists();
        AppConnect.contextEnd(3, 0); AppConnect.contextEnd(0, 2); Thread.sleep(1500); boolean other = f.exists();       // camera, instrument cluster
        AppConnect.contextEnd(0, 0); Thread.sleep(1500); boolean ok = f.length() == 3 && !new File("boot.ok.tmp").exists();
        System.out.println((!early ? "  ok  " : "  FAIL") + " no report without a menu screen\n" + (!other ? "  ok  " : "  FAIL") + " camera and cluster do not count\n" + (ok ? "  ok  " : "  FAIL") + " report after the first menu screen");
        System.exit(!early && !other && ok ? 0 : 1);
    }
}
