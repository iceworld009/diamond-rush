package javax.microedition.media;

public interface Player extends Controllable {
    int UNREALIZED = 100;
    int REALIZED = 200;
    int PREFETCHED = 300;
    int STARTED = 400;
    int CLOSED = 0;

    void realize();
    void prefetch();
    void start();
    void stop();
    void deallocate();
    void close();
    void setLoopCount(int count);
    int getState();
    Control getControl(String controlType);
    void addPlayerListener(PlayerListener listener);
    void removePlayerListener(PlayerListener listener);
}
