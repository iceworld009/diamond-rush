package javax.microedition.lcdui;

import javax.microedition.midlet.MIDlet;

public class Display {
    private static final Display INSTANCE = new Display();
    public Displayable current;

    public static Display getDisplay(MIDlet m) { return INSTANCE; }
    public void setCurrent(Displayable d) { current = d; }
    public Displayable getCurrent() { return current; }
    public boolean vibrate(int duration) { return false; }
}
