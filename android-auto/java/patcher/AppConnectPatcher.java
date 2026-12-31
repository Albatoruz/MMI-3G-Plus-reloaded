import java.io.*;
import java.util.*;
import java.util.zip.*;
import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;
import org.objectweb.asm.tree.analysis.*;

/** App-Connect's hooks in Audi's classes: AppConnectPatcher LSD_JAR OUT_DIR. Every changed method is verified. */
public class AppConnectPatcher implements Opcodes {
    static final String OURS = "org/mmi3gplus/appconnect/", AC = "org/mmi3gplus/appconnect/AppConnect", TILE = "org/mmi3gplus/appconnect/Tile";
    static final String KEYS = "de/audi/tghu/fwhmi/KeyEventDistributor", KE = "Lde/audi/atip/hmi/event/KeyEvent;",
        WE = "Lde/audi/atip/hmi/event/WheelButtonEvent;", DISP = "de/audi/tghu/fwhmi/DisplayManager",
        SRC = "de/audi/tghu/media/app/SourceController", SEL = "de/audi/tghu/media/app/r",
        BAG = "de/audi/tghu/system/hmi/d4/SystemScreenBag1", RING = "de/audi/tghu/hmi/view/d4/WizardWidgetD4",
        LAY = "de/audi/tghu/hmi/view/d4/WizardLayoutConfiguration", PAINTS = "[[Lfi/hybrid/a2dg/SolidPaint;", FONTS = "[Lde/audi/tghu/hmi/view/ATIPFont;";

    static ZipFile jar; static Map<String, ClassNode> done = new LinkedHashMap<String, ClassNode>();

    static ClassNode cls(String n) throws IOException {
        ClassNode c = done.get(n);
        if (c == null) {
            ZipEntry e = jar.getEntry(n + ".class");
            if (e == null) throw new IllegalStateException("no class " + n);
            c = new ClassNode(); new ClassReader(jar.getInputStream(e)).accept(c, 0);
            if (c.version != 48) throw new IllegalStateException(n + ": class version " + c.version);
            done.put(n, c);
        }
        return c;
    }
    static MethodNode method(String c, String name, String desc) throws IOException {
        for (MethodNode m : cls(c).methods) if (m.name.equals(name) && m.desc.equals(desc)) return m;
        throw new IllegalStateException("no method " + c + "." + name + desc);
    }
    static InsnList list(AbstractInsnNode... a) { InsnList l = new InsnList(); for (AbstractInsnNode i : a) l.add(i); return l; }
    static MethodInsnNode call(String o, String n, String d) { return new MethodInsnNode(INVOKESTATIC, o, n, d, false); }
    static VarInsnNode var(int op, int i) { return new VarInsnNode(op, i); }
    /** is o one of c's super classes (a call of a grandparent's method with invokespecial is valid too) */
    static boolean ancestor(ClassNode c, String o) {
        try {
            for (String s = c.superName; s != null && !s.equals("java/lang/Object"); ) {
                if (s.equals(o)) return true;
                ClassNode d = done.get(s);
                if (d == null) {                          // read only: not marked for the output jar
                    ZipEntry e = jar.getEntry(s + ".class"); if (e == null) return false;
                    d = new ClassNode(); new ClassReader(jar.getInputStream(e)).accept(d, ClassReader.SKIP_CODE);
                }
                s = d.superName;
            }
        } catch (Exception e) {
            // a class outside the jar: no
        }
        return false;
    }
    static void stack(MethodNode m, int n) { m.maxStack += n; }

    /** if (hook(event)) return; */
    static void guard(String name, String ev, String hook) throws IOException {
        MethodNode m = method(KEYS, name, "(" + ev + ")V"); LabelNode go = new LabelNode();
        m.instructions.insert(list(var(ALOAD, 1), call(AC, hook, "(" + ev + ")Z"), new JumpInsnNode(IFEQ, go), new InsnNode(RETURN), go)); stack(m, 1);
    }
    /** if (AppConnect.padTouch(what, event)) return; the touchpad's press and release with their position */
    static void touch(String name, int what) throws IOException {
        String te = "Lde/audi/atip/hmi/event/TouchEvent;";
        MethodNode m = method(KEYS, name, "(" + te + ")V"); LabelNode go = new LabelNode();
        m.instructions.insert(list(new InsnNode(ICONST_0 + what), var(ALOAD, 1), call(AC, "padTouch", "(I" + te + ")Z"), new JumpInsnNode(IFEQ, go), new InsnNode(RETURN), go));
        stack(m, 2);
    }
    /** Nothing for Audi's screen while Android Auto is in front of it. */
    static void block(String name, String ev, int what) throws IOException {
        MethodNode m = method(KEYS, name, "(" + ev + ")V"); LabelNode go = new LabelNode(); InsnList l = new InsnList();
        if (what >= 0) l.add(new InsnNode(ICONST_0 + what));
        l.add(call(AC, what < 0 ? "moved" : "pad", what < 0 ? "()Z" : "(I)Z")); l.add(new JumpInsnNode(IFEQ, go)); l.add(new InsnNode(RETURN)); l.add(go);
        m.instructions.insert(l); stack(m, 1);
    }
    static int atReturns(MethodNode m, java.util.function.Supplier<InsnList> code) {
        int n = 0;
        for (AbstractInsnNode i : m.instructions.toArray()) if (i.getOpcode() == RETURN) { m.instructions.insertBefore(i, code.get()); n++; }
        if (n == 0) throw new IllegalStateException("no return in " + m.name);
        stack(m, 3); return n;
    }

    public static void main(String[] a) throws Exception {
        jar = new ZipFile(a[0]);
        guard("keyTurned", WE, "turned"); guard("keyPressed", KE, "pressed"); guard("keyReleased", KE, "released");
        guard("keyMoved", "Lde/audi/atip/hmi/event/JoystickEvent;", "joystick");          // the knob pushed sideways: Android Auto's direction keys
        guard("touchPadPositionMoved", "Lde/audi/atip/hmi/event/MoveEvent;", "padMoved");   // the finger slides on the touchpad
        String[] pad = { "touchPadApproached", "touchPadPressed", "touchPadReleased", "touchPadAbandoned", "touchPadCharactersRecognized" };
        for (int i = 0; i < pad.length; i++) {
            if (i == 1 || i == 2) touch(pad[i], i);          // pressed / released: with the finger's position (a swipe or a tap)
            else block(pad[i], "Lde/audi/atip/hmi/event/TouchEvent;", i);
        }

        MethodNode m = method(DISP, "switchContext", "(IILde/audi/atip/hmi/IDisplayListener;)V".replace("de/audi/atip/hmi/IDisplayListener", listener()));
        atReturns(m, () -> list(var(ILOAD, 1), var(ILOAD, 2), call(AC, "contextEnd", "(II)V")));
        m.instructions.insert(list(var(ILOAD, 1), var(ILOAD, 2), call(AC, "contextStart", "(II)V")));

        m = method(SRC, "a", "(I)V");
        atReturns(m, () -> list(var(ALOAD, 0), call(AC, "sources", "(L" + SRC + ";)V")));
        m = method(SEL, "itemSelected", "(IIII)V");
        m.instructions.insert(list(var(ILOAD, 1), var(ILOAD, 2), call(AC, "sourceSelected", "(II)V"))); stack(m, 2);

        m = method(LAY, "initialize", "(I[Lde/audi/tghu/hmi/view/AbstractButtonWidget;Z)V");
        m.instructions.insert(list(var(ALOAD, 0), var(ALOAD, 2), call(TILE, "layout", "(L" + LAY + ";[Lde/audi/tghu/hmi/view/AbstractButtonWidget;)V"))); stack(m, 2);
        ring(); names();

        // sound: Audi's sound manager introduces itself. day/night: the car's light signal
        m = method("de/audi/tghu/tone/app/audio/HMIAudioManagerImpl", "<init>", "(Lde/audi/tghu/tone/app/ToneModelBank;)V");
        atReturns(m, () -> list(var(ALOAD, 0), call(OURS + "Sound", "manager", "(Lde/audi/atip/audio/HMIAudioManager;)V"))); stack(m, 1);
        m = method("de/audi/tghu/navi/app/a", "updateExternLightActive", "(ZI)V");
        m.instructions.insert(list(var(ILOAD, 1), var(ILOAD, 2), call(OURS + "DayNight", "light", "(ZI)V"))); stack(m, 2);
        cluster();
        // driving or parked: the speed above which Audi locks its TV pictures
        m = method("de/audi/atip/sysapp/SysApp", "updateTVVelocityThreshold", "(ZI)V");
        m.instructions.insert(list(var(ILOAD, 1), var(ILOAD, 2), call(OURS + "Drive", "video", "(ZI)V"))); stack(m, 2);
        windows(); sourceIcon();

        for (ClassNode c : done.values()) for (MethodNode x : c.methods) for (AbstractInsnNode i : x.instructions.toArray())
            if (i.getOpcode() == INVOKESPECIAL) {
                // Audi's compiler for the MMI turned calls of Object's final methods into invokespecial: no real verifier takes that
                MethodInsnNode q = (MethodInsnNode) i;
                if (q.owner.equals("java/lang/Object") && (q.name.equals("wait") || q.name.startsWith("notify") || q.name.equals("getClass"))) q.setOpcode(INVOKEVIRTUAL);
                else if (!q.name.equals("<init>") && !q.owner.equals(c.name) && !ancestor(c, q.owner)) throw new IllegalStateException(c.name + "." + x.name + ": special call of " + q.owner + "." + q.name);
            }
        ClassNode[] all = done.values().toArray(new ClassNode[0]);
        for (ClassNode c : all) {
            ClassWriter w = new ClassWriter(ClassWriter.COMPUTE_MAXS); c.accept(w); byte[] b = w.toByteArray();
            ClassNode r = new ClassNode(); new ClassReader(b).accept(r, 0);
            for (MethodNode x : r.methods) if ((x.access & (ACC_ABSTRACT | ACC_NATIVE)) == 0) new Analyzer<BasicValue>(new BasicVerifier()).analyze(r.name, x);
            File f = new File(a[1], c.name + ".class"); f.getParentFile().mkdirs();
            FileOutputStream o = new FileOutputStream(f); o.write(b); o.close();
            System.out.println("  patched and verified " + c.name);
        }
    }
    /** Media > Source, list 21413: after Audi's setModelID(21413), AppConnect.sourceIcons(list) adds our icon's picture group to its table. */
    static void sourceIcon() throws IOException {
        String bag = "de/audi/tghu/media/hmi/d4/MediaScreenBag2", lw = "de/audi/tghu/hmi/view/ListWidget"; int n = 0;
        for (MethodNode m : cls(bag).methods) {
            for (AbstractInsnNode i : m.instructions.toArray()) {
                if (!(i instanceof MethodInsnNode) || !((MethodInsnNode) i).name.equals("setModelID")) continue;
                AbstractInsnNode v = i.getPrevious(), r = v == null ? null : v.getPrevious();
                boolean ours = (v instanceof IntInsnNode && ((IntInsnNode) v).operand == 21413) || (v instanceof LdcInsnNode && Integer.valueOf(21413).equals(((LdcInsnNode) v).cst));
                if (!ours) continue;
                if (!(r instanceof VarInsnNode) || r.getOpcode() != ALOAD || !(((MethodInsnNode) i).owner.equals(lw) || ((MethodInsnNode) i).owner.equals("de/audi/tghu/hmi/view/AbstractWidget")) || !m.name.equals("mediaSourcesMain")) throw new IllegalStateException("list 21413 is built differently");
                m.instructions.insert(i, list(var(ALOAD, ((VarInsnNode) r).var), call(AC, "sourceIcons", "(L" + lw + ";)V"))); stack(m, 1); n++;
            }
        }
        if (n != 1) throw new IllegalStateException(n + " lists 21413");
        // Audi's own key lights: noted, and held back while Android Auto is in front (AppConnect.audiLight)
        String kb = "de/audi/tghu/fwkbd/FwKbdDSI";
        MethodNode lx = method(kb, "setHKIlluminationExclusive", "(IIZ)V"); LabelNode go1 = new LabelNode();
        lx.instructions.insert(list(var(ILOAD, 2), call(AC, "audiLight", "(I)Z"), new JumpInsnNode(IFEQ, go1), new InsnNode(RETURN), go1)); stack(lx, 1);
        MethodNode lo = method(kb, "setHKIlluminationOff", "(I)V"); LabelNode go2 = new LabelNode();
        lo.instructions.insert(list(new InsnNode(ICONST_0), call(AC, "audiLight", "(I)Z"), new JumpInsnNode(IFEQ, go2), new InsnNode(RETURN), go2)); stack(lo, 1);
        // Audi finds pictures by number only among its own: HWGManager.getBitmap asks Pictures first (our numbers, our files)
        String h = "de/audi/tghu/hmi/view/HWGManager", bm = "Lfi/hybrid/hwg/Bitmap;";
        MethodNode g = method(h, "getBitmap", "(IIIZI)" + bm); LabelNode audi = new LabelNode();
        g.instructions.insert(list(var(ILOAD, 1), var(ALOAD, 0), call(OURS + "Pictures", "get", "(IL" + h + ";)" + bm), new InsnNode(DUP),
            new JumpInsnNode(IFNULL, audi), new InsnNode(ARETURN), audi, new InsnNode(POP))); stack(g, 2);
    }

    /** draw(): graphics.draw(rootComposite) becomes graphics.draw(Windows.pick(rootComposite, containers, their parents, layout, terminal)). */
    static void windows() throws IOException {
        String h = "de/audi/tghu/hmi/view/HWGManager", w = OURS + "Windows", comp = "Lfi/hybrid/hwg/Composite;"; int n = 0;
        MethodNode m = method(h, "draw", "()V");
        for (AbstractInsnNode i : m.instructions.toArray()) {
            if (!(i instanceof MethodInsnNode) || !((MethodInsnNode) i).owner.equals("fi/hybrid/hwg/Graphics") || !((MethodInsnNode) i).name.equals("draw")) continue;
            AbstractInsnNode f = i.getPrevious();
            if (!(f instanceof FieldInsnNode) || !((FieldInsnNode) f).name.equals("rootComposite")) throw new IllegalStateException("draw is built differently");
            m.instructions.insertBefore(i, list(var(ALOAD, 0), new FieldInsnNode(GETFIELD, h, "c", "[" + comp), var(ALOAD, 0), new FieldInsnNode(GETFIELD, h, "b", "[I"),
                var(ALOAD, 0), new FieldInsnNode(GETFIELD, h, "layout", "Lde/audi/tghu/hmi/view/Layout;"), var(ALOAD, 0), new FieldInsnNode(GETFIELD, h, "terminalID", "I"),
                call(w, "pick", "(" + comp + "[" + comp + "[ILde/audi/tghu/hmi/view/Layout;I)" + comp))); n++;
        }
        if (n != 1) throw new IllegalStateException(n + " draws"); stack(m, 5);
        m = method(h, "swapBuffers", "()V");
        atReturns(m, () -> list(var(ALOAD, 0), new FieldInsnNode(GETFIELD, h, "terminalID", "I"), call(w, "swapped", "(I)V")));
    }
    /** Android Auto's turn-by-turn in Audi's cluster: Audi's guidance state and distance are asked through Cluster first. */
    static void cluster() throws IOException {
        String cs = "de/audi/tghu/navi/app/cluster/ClusterService", vm = "de/audi/tghu/navi/app/cluster/ClusterViewMode",
            rc = "de/audi/tghu/navi/app/command/DSIResponseContainer", cl = OURS + "Cluster", dn = "Lorg/dsi/ifc/navigation/DistanceToNextManeuver;";
        after(method(cs, "c", "()V"), rc, "isRgActive", call(cl, "rg", "(Z)Z"));
        after(method(vm, "refreshRGState", "()V"), rc, "isRgActive", call(cl, "rg", "(Z)Z"));
        after(method(cs, "refreshDistanceToNextManeuver", "()V"), rc, "getDistanceToNextManeuver", call(cl, "distance", "(" + dn + ")" + dn));
        String td = "Lde/audi/tghu/navi/app/rp/TripHandler$TripData;";          // distance and arrival time to the destination
        after(method(cs, "refreshTravelParameters", "()V"), "de/audi/tghu/navi/app/rp/TripHandler", "getTripData", call(cl, "trip", "(" + td + ")" + td));
        MethodNode s = method(cs, "updateCurrentStreet", "(Ljava/lang/String;)V");     // the street: ours while Android Auto guides
        s.instructions.insert(list(var(ALOAD, 1), call(cl, "street", "(Ljava/lang/String;)Ljava/lang/String;"), var(ASTORE, 1))); stack(s, 1);
        MethodNode m = method(cs, "updateRGIString", "([S)V");
        m.instructions.insert(list(var(ALOAD, 1), call(cl, "record", "([S)V"))); stack(m, 1);
    }
    /** our call right after the one call of owner.name in m (its result goes through ours) */
    static void after(MethodNode m, String owner, String name, MethodInsnNode ours) {
        int n = 0;
        for (AbstractInsnNode i : m.instructions.toArray())
            if (i instanceof MethodInsnNode && ((MethodInsnNode) i).owner.equals(owner) && ((MethodInsnNode) i).name.equals(name)) { m.instructions.insert(i, ours); n++; }
        if (n != 1) throw new IllegalStateException(m.name + ": " + n + " calls of " + name);
    }
    /** the listener type in switchContext's signature, taken from the class itself */
    static String listener() throws IOException {
        for (MethodNode m : cls(DISP).methods) if (m.name.equals("switchContext") && m.desc.startsWith("(IIL")) return m.desc.substring(4, m.desc.indexOf(';'));
        throw new IllegalStateException("switchContext not found");
    }
    /** SystemScreenFactory gets its own getText: our name for our id, else Audi's. */
    static void names() throws IOException {
        String f = "de/audi/tghu/system/hmi/d4/SystemScreenFactory", d = "(I)Ljava/lang/String;"; ClassNode c = cls(f);
        for (MethodNode x : c.methods) if (x.name.equals("getText") && x.desc.equals(d)) throw new IllegalStateException("getText is there already");
        MethodNode m = new MethodNode(ACC_PUBLIC, "getText", d, null, null); LabelNode audi = new LabelNode();
        m.instructions.add(list(var(ILOAD, 1), call(TILE, "text", d), new InsnNode(DUP), new JumpInsnNode(IFNULL, audi), new InsnNode(ARETURN), audi, new InsnNode(POP),
            var(ALOAD, 0), var(ILOAD, 1), new MethodInsnNode(INVOKESPECIAL, c.superName, "getText", d, false), new InsnNode(ARETURN)));
        m.maxStack = 2; m.maxLocals = 2; c.methods.add(m);
    }
    /** new WizardWidgetD4(11, ...) in the main menu becomes 12, and our tile is added after Audi's last button. */
    static void ring() throws IOException {
        MethodNode m = null;
        for (MethodNode x : cls(BAG).methods) if (x.name.equals("mainGroupsWizard")) m = x;
        AbstractInsnNode size = null, init = null, last = null; int slot = -1, adds = 0, inits = 0;
        for (AbstractInsnNode i : m.instructions.toArray()) {
            if (i instanceof MethodInsnNode) {
                MethodInsnNode c = (MethodInsnNode) i;
                if (c.owner.equals(RING) && c.name.equals("<init>")) {
                    inits++; init = i; AbstractInsnNode q = i;
                    for (int k = 0; k < 5; k++) q = q.getPrevious();
                    size = q; AbstractInsnNode n = i.getNext();
                    while (n.getOpcode() != ASTORE) n = n.getNext();
                    slot = ((VarInsnNode) n).var;
                }
                if (init != null && c.name.equals("add") && c.desc.contains("Button")) { adds++; last = i; }
            }
        }
        if (inits != 1 || adds != 11 || !(size instanceof IntInsnNode) || ((IntInsnNode) size).operand != 11)
            throw new IllegalStateException("main menu is built differently: " + inits + " rings, " + adds + " buttons");
        ((IntInsnNode) size).operand = 12;
        m.instructions.insert(last, list(var(ALOAD, slot),
            new IntInsnNode(BIPUSH, 8), call("de/audi/tghu/system/hmi/d4/SystemScreenFactory", "a", "(I)" + PAINTS),
            new InsnNode(ICONST_0), var(ILOAD, 1), call("de/audi/tghu/system/hmi/d4/FontFactory", "getFonts", "(II)" + FONTS),
            call(TILE, "addTo", "(L" + RING + ";" + PAINTS + FONTS + ")V")));
        stack(m, 4);
    }
}
