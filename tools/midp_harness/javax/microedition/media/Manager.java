package javax.microedition.media;

import java.io.InputStream;
import javax.microedition.media.control.VolumeControl;

public class Manager {
    public static Player createPlayer(InputStream stream, String type) {
        return new Player() {
            int state = UNREALIZED;
            public void realize() { state = REALIZED; }
            public void prefetch() { state = PREFETCHED; }
            public void start() { state = STARTED; }
            public void stop() { state = PREFETCHED; }
            public void deallocate() { state = REALIZED; }
            public void close() { state = CLOSED; }
            public void setLoopCount(int count) {}
            public int getState() { return state; }
            public Control getControl(String controlType) {
                return new VolumeControl() {
                    int lvl = 100;
                    boolean muted = false;
                    public int setLevel(int level) { lvl = level; return lvl; }
                    public int getLevel() { return lvl; }
                    public void setMute(boolean mute) { muted = mute; }
                    public boolean isMuted() { return muted; }
                };
            }
            public Control[] getControls() { return new Control[0]; }
            public void addPlayerListener(PlayerListener listener) {}
            public void removePlayerListener(PlayerListener listener) {}
        };
    }
}
