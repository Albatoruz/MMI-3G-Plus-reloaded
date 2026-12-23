package org.mmi3gplus.patcher;

import java.util.Enumeration;
import java.util.TreeMap;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.tree.ClassNode;
import org.objectweb.asm.tree.MethodNode;
import org.objectweb.asm.tree.analysis.Analyzer;
import org.objectweb.asm.tree.analysis.BasicValue;
import org.objectweb.asm.tree.analysis.BasicVerifier;

/**
 * Checks how faithful the converted lsd.jar is: runs ASM's BasicVerifier on every method
 * of every class (stack and local use, types of instructions). A class we patch must
 * pass; this shows which classes are safe to patch.
 *
 * Usage: java -cp asm*.jar;classes org.mmi3gplus.patcher.VerifyJar LSD_JAR [PREFIX]
 */
public final class VerifyJar {

    public static void main(String[] args) throws Exception {
        ZipFile jar = new ZipFile(args[0]);
        String prefix = args.length > 1 ? args[1] : "";
        int classes = 0, badClasses = 0, methods = 0, badMethods = 0;
        TreeMap<String, Integer> reasons = new TreeMap<String, Integer>();
        StringBuilder examples = new StringBuilder();
        for (Enumeration<? extends ZipEntry> e = jar.entries(); e.hasMoreElements();) {
            ZipEntry ze = e.nextElement();
            if (!ze.getName().endsWith(".class") || !ze.getName().startsWith(prefix)) {
                continue;
            }
            classes++;
            boolean bad = false;
            try {
                ClassNode cn = new ClassNode();
                new ClassReader(jar.getInputStream(ze)).accept(cn, 0);
                for (MethodNode m : cn.methods) {
                    if ((m.access & (Opcodes.ACC_ABSTRACT | Opcodes.ACC_NATIVE)) != 0) {
                        continue;
                    }
                    methods++;
                    try {
                        new Analyzer<BasicValue>(new BasicVerifier()).analyze(cn.name, m);
                    } catch (Exception ex) {
                        badMethods++;
                        bad = true;
                        String r = String.valueOf(ex.getMessage()).replaceAll("[0-9]+", "N");
                        int cut = r.indexOf(':');
                        r = cut > 0 && cut < 60 ? r.substring(cut + 1).trim() : r;
                        if (r.length() > 90) {
                            r = r.substring(0, 90);
                        }
                        Integer n = reasons.get(r);
                        reasons.put(r, n == null ? 1 : n + 1);
                        if (examples.length() < 1500) {
                            examples.append("  ").append(cn.name).append('.').append(m.name).append(m.desc)
                                    .append(": ").append(ex.getMessage()).append('\n');
                        }
                    }
                }
            } catch (Exception ex) {
                bad = true;
                Integer n = reasons.get("unreadable class");
                reasons.put("unreadable class", n == null ? 1 : n + 1);
            }
            if (bad) {
                badClasses++;
            }
        }
        jar.close();
        System.out.println("classes: " + classes + ", failing: " + badClasses
                + "; methods: " + methods + ", failing: " + badMethods);
        for (String r : reasons.keySet()) {
            System.out.println("  " + reasons.get(r) + " x " + r);
        }
        if (examples.length() > 0) {
            System.out.println("examples:");
            System.out.print(examples);
        }
    }
}
