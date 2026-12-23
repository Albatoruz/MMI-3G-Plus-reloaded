package org.mmi3gplus.patcher;

import java.io.ByteArrayOutputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.Enumeration;
import java.util.HashSet;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import java.util.zip.ZipOutputStream;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.Type;
import org.objectweb.asm.tree.AbstractInsnNode;
import org.objectweb.asm.tree.ClassNode;
import org.objectweb.asm.tree.FieldInsnNode;
import org.objectweb.asm.tree.LdcInsnNode;
import org.objectweb.asm.tree.MethodInsnNode;
import org.objectweb.asm.tree.MethodNode;
import org.objectweb.asm.tree.VarInsnNode;
import org.objectweb.asm.tree.analysis.Analyzer;
import org.objectweb.asm.tree.analysis.BasicValue;
import org.objectweb.asm.tree.analysis.BasicVerifier;
import org.objectweb.asm.tree.analysis.Frame;
import org.objectweb.asm.tree.analysis.SourceInterpreter;
import org.objectweb.asm.tree.analysis.SourceValue;

/**
 * Second step of converting lsd.jxe: float constants.
 *
 * J9 keeps int and float constants alike (one 32-bit word, no type), so jxe2jar writes
 * every one of them as an int. Here each method is analysed: an "ldc <int>" whose value
 * reaches a place that takes a float (float arithmetic, compare or conversion, fstore,
 * freturn, fastore, a float field, a float argument) was a float, and is rewritten as
 * ldc <float> with the same 32 bits (Float.intBitsToFloat), so the value is exactly
 * J9's. Repeats until nothing changes (a float can pass through a local first).
 * Classes are rewritten only where something changed; all others are copied unchanged.
 *
 * Usage: java -cp asm*.jar;classes org.mmi3gplus.patcher.FixFloatConstants IN_JAR OUT_JAR
 */
public final class FixFloatConstants {

    public static void main(String[] args) throws Exception {
        ZipFile in = new ZipFile(args[0]);
        ZipOutputStream out = new ZipOutputStream(new FileOutputStream(args[1]));
        int classes = 0, changedClasses = 0, fixed = 0;
        for (Enumeration<? extends ZipEntry> e = in.entries(); e.hasMoreElements();) {
            ZipEntry ze = e.nextElement();
            byte[] data = read(in, ze);
            if (ze.getName().endsWith(".class")) {
                classes++;
                ClassNode cn = new ClassNode();
                new ClassReader(data).accept(cn, 0);
                int n = 0;
                for (MethodNode m : cn.methods) {
                    if ((m.access & (Opcodes.ACC_ABSTRACT | Opcodes.ACC_NATIVE)) == 0) {
                        n += fixMethod(cn.name, m);
                    }
                }
                if (n > 0) {
                    ClassWriter cw = new ClassWriter(ClassWriter.COMPUTE_MAXS);
                    cn.accept(cw);
                    data = cw.toByteArray();
                    changedClasses++;
                    fixed += n;
                }
            }
            out.putNextEntry(new ZipEntry(ze.getName()));
            out.write(data);
            out.closeEntry();
        }
        in.close();
        out.close();
        System.out.println("float constants: " + fixed + " fixed in " + changedClasses + " of " + classes + " classes");
    }

    static byte[] read(ZipFile jar, ZipEntry e) throws Exception {
        InputStream is = jar.getInputStream(e);
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        byte[] buf = new byte[8192];
        int k;
        while ((k = is.read(buf)) > 0) {
            bo.write(buf, 0, k);
        }
        is.close();
        return bo.toByteArray();
    }

    /** Fixes one method; returns how many ldc were turned into float constants. */
    static int fixMethod(String owner, MethodNode m) {
        int total = 0;
        for (int pass = 0; pass < 8; pass++) {
            if (verifies(owner, m)) {
                return total;
            }
            Frame<SourceValue>[] frames;
            try {
                frames = new Analyzer<SourceValue>(new SourceInterpreter()).analyze(owner, m);
            } catch (Exception ex) {
                return total;
            }
            Set<LdcInsnNode> toFloat = new HashSet<LdcInsnNode>();
            Set<Integer> floatLocals = new HashSet<Integer>();
            AbstractInsnNode[] insns = m.instructions.toArray();
            for (int i = 0; i < insns.length; i++) {
                Frame<SourceValue> f = frames[i];
                if (f == null) {
                    continue;
                }
                int[] depths = floatOperandDepths(insns[i]);
                for (int d : depths) {
                    collect(f, d, toFloat);
                }
                if (insns[i].getOpcode() == Opcodes.FSTORE) {
                    floatLocals.add(((VarInsnNode) insns[i]).var);
                }
            }
            // An int stored into a local that is elsewhere used as a float.
            for (int i = 0; i < insns.length; i++) {
                if (frames[i] != null && insns[i].getOpcode() == Opcodes.ISTORE
                        && floatLocals.contains(((VarInsnNode) insns[i]).var)) {
                    collect(frames[i], 0, toFloat);
                }
            }
            int changed = 0;
            for (LdcInsnNode ldc : toFloat) {
                if (ldc.cst instanceof Integer) {
                    ldc.cst = Float.valueOf(Float.intBitsToFloat(((Integer) ldc.cst).intValue()));
                    changed++;
                }
            }
            // An istore of a now-float value into a float local becomes fstore, and the
            // matching iload of such a local becomes fload.
            changed += retypeLocals(owner, m);
            if (changed == 0) {
                return total;
            }
            total += changed;
        }
        return total;
    }

    /** The ldc instructions that produced the stack value at depth d (0 = top). */
    static void collect(Frame<SourceValue> f, int depth, Set<LdcInsnNode> out) {
        int idx = f.getStackSize() - 1 - depth;
        if (idx < 0) {
            return;
        }
        SourceValue v = f.getStack(idx);
        for (AbstractInsnNode src : v.insns) {
            if (src instanceof LdcInsnNode && ((LdcInsnNode) src).cst instanceof Integer) {
                out.add((LdcInsnNode) src);
            }
        }
    }

    /** Stack depths (0 = top) of the operands this instruction takes as float. */
    static int[] floatOperandDepths(AbstractInsnNode insn) {
        switch (insn.getOpcode()) {
            case Opcodes.FADD: case Opcodes.FSUB: case Opcodes.FMUL: case Opcodes.FDIV:
            case Opcodes.FREM: case Opcodes.FCMPL: case Opcodes.FCMPG:
                return new int[] {0, 1};
            case Opcodes.FNEG: case Opcodes.F2I: case Opcodes.F2L: case Opcodes.F2D:
            case Opcodes.FRETURN: case Opcodes.FSTORE:
                return new int[] {0};
            case Opcodes.FASTORE:
                return new int[] {0};
            case Opcodes.PUTFIELD: case Opcodes.PUTSTATIC:
                return "F".equals(((FieldInsnNode) insn).desc) ? new int[] {0} : new int[0];
            case Opcodes.INVOKEVIRTUAL: case Opcodes.INVOKESPECIAL:
            case Opcodes.INVOKESTATIC: case Opcodes.INVOKEINTERFACE: {
                Type[] a = Type.getArgumentTypes(((MethodInsnNode) insn).desc);
                int[] tmp = new int[a.length];
                int n = 0, depth = 0;
                for (int k = a.length - 1; k >= 0; k--) {
                    if (a[k].getSort() == Type.FLOAT) {
                        tmp[n++] = depth;
                    }
                    depth += a[k].getSize() == 2 ? 2 : 1;
                }
                int[] r = new int[n];
                System.arraycopy(tmp, 0, r, 0, n);
                return r;
            }
            default:
                return new int[0];
        }
    }

    /** J9 has no separate fload/fstore problem in practice; kept for locals written by an
     * istore of a float constant: turn that istore into fstore when the local is read with
     * fload elsewhere. Returns the number of instructions changed. */
    static int retypeLocals(String owner, MethodNode m) {
        Set<Integer> floatRead = new HashSet<Integer>();
        for (AbstractInsnNode i = m.instructions.getFirst(); i != null; i = i.getNext()) {
            if (i.getOpcode() == Opcodes.FLOAD) {
                floatRead.add(((VarInsnNode) i).var);
            }
        }
        int n = 0;
        for (AbstractInsnNode i = m.instructions.getFirst(); i != null; i = i.getNext()) {
            if (i.getOpcode() == Opcodes.ISTORE && floatRead.contains(((VarInsnNode) i).var)) {
                AbstractInsnNode prev = i.getPrevious();
                if (prev instanceof LdcInsnNode && ((LdcInsnNode) prev).cst instanceof Float) {
                    ((VarInsnNode) i).setOpcode(Opcodes.FSTORE);
                    n++;
                }
            }
        }
        return n;
    }

    static boolean verifies(String owner, MethodNode m) {
        try {
            new Analyzer<BasicValue>(new BasicVerifier()).analyze(owner, m);
            return true;
        } catch (Exception e) {
            return false;
        }
    }
}
