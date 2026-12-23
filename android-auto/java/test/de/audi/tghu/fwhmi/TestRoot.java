package de.audi.tghu.fwhmi;
import de.audi.atip.hmi.event.*;
/** PC test only: stands for Audi's root window and counts the paints that Audi's own event thread delivers to it. */
public class TestRoot extends IRootWindowImpl {
    private static int paints;
    TestRoot() { super(0); }
    protected void paintGUI() { }
    public void repaint() { }
    public de.audi.atip.hmi.view.Screen getCurrentScreen() { return null; }
    public void processEvent(ATIPEvent e) { if (e instanceof HidePartialPopupEvent && ((HidePartialPopupEvent) e).getPartialPopupID() == 1) synchronized (TestRoot.class) { paints++; } }
    public static synchronized int take() { int n = paints; paints = 0; return n; }
}
