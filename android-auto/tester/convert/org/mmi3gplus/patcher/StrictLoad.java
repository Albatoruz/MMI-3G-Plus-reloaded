package org.mmi3gplus.patcher;

import java.io.File;
import java.io.FileOutputStream;
import java.io.PrintStream;
import java.net.URL;
import java.net.URLClassLoader;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.List;
import java.util.TreeMap;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Strict load test: loads classes in a real JVM (run it with -Xverify:all), so the JVM's
 * own class-format checker and verifier look at them. ASM's BasicVerifier (VerifyJar)
 * misses things the JVM rejects: wrong constant-pool entry types, bad attributes. That gap
 * let a broken RedrawContext reach the car (2026-12-17: black screen).
 *
 * Usage: [-Dstubs=DIR] StrictLoad FIRST_JAR SECOND_JAR REPORT [--init CLASS ...]
 *   Loads every non-java class of FIRST_JAR (with SECOND_JAR behind it) without running
 *   static initializers: catches class-format errors. With --init, also links and
 *   initializes the named classes: that runs the verifier on them.
 * Exit 1 when a class has a format or verify error.
 */
public final class StrictLoad {

    static boolean serious(Throwable t) {
        return t instanceof ClassFormatError || t instanceof VerifyError
                || t instanceof IncompatibleClassChangeError;
    }

    public static void main(String[] a) throws Exception {
        // -Dstubs=DIR: stand-ins for classes the unit has outside lsd.jxe (its graphics
        // library), so the verifier can check classes that use them. PC test only.
        String stubs = System.getProperty("stubs");
        URL[] urls = stubs == null
                ? new URL[] { new File(a[0]).toURI().toURL(), new File(a[1]).toURI().toURL() }
                : new URL[] { new File(a[0]).toURI().toURL(), new File(a[1]).toURI().toURL(), new File(stubs).toURI().toURL() };
        URLClassLoader cl = new URLClassLoader(urls, null);
        PrintStream rep = new PrintStream(new FileOutputStream(a[2]), true, "UTF-8");
        List<String> init = new ArrayList<String>();
        boolean initOnly = false;
        for (int i = 3; i < a.length; i++) {
            if (a[i].equals("--init")) {
                initOnly = true;
            } else if (initOnly) {
                init.add(a[i]);
            }
        }
        TreeMap<String, Integer> kinds = new TreeMap<String, Integer>();
        int loaded = 0, serious = 0;
        ZipFile z = new ZipFile(a[0]);
        for (Enumeration<? extends ZipEntry> e = z.entries(); e.hasMoreElements();) {
            String n = e.nextElement().getName();
            if (!n.endsWith(".class") || n.startsWith("java/") || n.startsWith("javax/")) {
                continue;
            }
            String cn = n.substring(0, n.length() - 6).replace('/', '.');
            try {
                Class.forName(cn, false, cl);
                loaded++;
            } catch (Throwable t) {
                String k = t.getClass().getSimpleName();
                Integer c = kinds.get(k);
                kinds.put(k, c == null ? 1 : c + 1);
                if (serious(t)) {
                    serious++;
                    rep.println("LOAD " + k + " " + cn + ": " + t.getMessage());
                }
            }
        }
        z.close();
        System.out.println("loaded " + loaded + " classes; load problems by kind: " + kinds + "; format errors: " + serious);
        int bad = 0;
        for (String cn : init) {
            try {
                Class.forName(cn, true, cl);
                System.out.println("  link+init OK   " + cn);
            } catch (Throwable t) {
                Throwable r = t;
                while (r.getCause() != null && r.getCause() != r) {
                    r = r.getCause();
                }
                boolean s = serious(t) || serious(r);
                if (s) {
                    bad++;
                }
                System.out.println("  link+init " + (s ? "FAILED " : "note   ") + cn + ": " + t + (r != t ? " / " + r : ""));
                rep.println("INIT " + cn + ": " + t + (r != t ? " / " + r : ""));
            }
        }
        rep.close();
        System.exit(serious + bad > 0 ? 1 : 0);
    }
}
