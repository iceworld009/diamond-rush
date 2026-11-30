package javax.microedition.lcdui.game;

import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

public abstract class GameCanvas extends Canvas {
    public final Image screen = Image.createImage(240, 320);

    protected GameCanvas(boolean suppressKeyEvents) {}
    protected Graphics getGraphics() { return screen.getGraphics(); }
    public void flushGraphics() {}
    public void flushGraphics(int x, int y, int w, int h) {}
    public void repaint() {}
    public void serviceRepaints() {}
    protected void keyPressed(int keyCode) {}
    protected void keyReleased(int keyCode) {}
    protected void hideNotify() {}
    protected void showNotify() {}
}
