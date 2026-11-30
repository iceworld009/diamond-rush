package javax.microedition.midlet;

public abstract class MIDlet {
    public abstract void startApp() throws MIDletStateChangeException;
    public abstract void pauseApp();
    public abstract void destroyApp(boolean unconditional) throws MIDletStateChangeException;
    public final void notifyDestroyed() {}
    public final void notifyPaused() {}
    public final String getAppProperty(String key) { return "1.2.0"; }
    public final boolean platformRequest(String url) { return false; }
}
