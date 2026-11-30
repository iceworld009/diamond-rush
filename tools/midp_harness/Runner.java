import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

/**
 * Deterministic tick-by-tick runner for the original Diamond Rush JAR.
 * Boots straight into Angkor Room 13 (or runs full boot) and traces
 * exact movement, turning, animations, and 240x320 RGB frames.
 */
public class Runner {
    private static Field findField(Class<?> cls, String name, Class<?> type) throws Exception {
        for (Field f : cls.getDeclaredFields()) {
            if (f.getName().equals(name) && f.getType().equals(type)) {
                f.setAccessible(true);
                return f;
            }
        }
        throw new NoSuchFieldException(name + " of " + type);
    }

    private static void savePPM(Image img, String path) throws Exception {
        try (FileOutputStream out = new FileOutputStream(path)) {
            out.write(("P6\n" + img.width + " " + img.height + "\n255\n").getBytes("ASCII"));
            byte[] buf = new byte[img.width * img.height * 3];
            for (int i = 0; i < img.rgb.length; ++i) {
                int p = img.rgb[i];
                buf[i * 3]     = (byte)((p >> 16) & 255);
                buf[i * 3 + 1] = (byte)((p >> 8) & 255);
                buf[i * 3 + 2] = (byte)(p & 255);
            }
            out.write(buf);
        }
    }

    public static void main(String[] args) throws Exception {
        String outDir = args.length > 0 ? args[0] : "build/java_trace";
        new java.io.File(outDir).mkdirs();

        System.out.println("ui.f stream=" + "".getClass().getResourceAsStream("/ui.f"));
        Class<?> clsMidlet = Class.forName("GloftDIRU");
        Object midlet = clsMidlet.getDeclaredConstructor().newInstance();
        Field fDisp = findField(clsMidlet, "a", javax.microedition.lcdui.Display.class);
        fDisp.set(midlet, javax.microedition.lcdui.Display.getDisplay((javax.microedition.midlet.MIDlet)midlet));
        Class<?> clsI = Class.forName("i");
        Field fInst = findField(clsMidlet, "a", clsI);
        Object game = fInst.get(midlet);
        Field fState = findField(clsI, "l", byte.class);
        Field fAe = findField(clsI, "ae", boolean.class);
        fAe.setBoolean(game, true);
        Thread.sleep(60);
        System.out.println("Initial state: " + fState.getByte(null));

        Method mH = null;
        for (Method m : clsI.getDeclaredMethods()) {
            if (m.getName().equals("h") && m.getReturnType().equals(void.class) &&
                m.getParameterCount() == 0) {
                mH = m;
                mH.setAccessible(true);
                break;
            }
        }
        Method mRender = null;
        for (Method m : clsI.getDeclaredMethods()) {
            if (m.getName().equals("a") && m.getReturnType().equals(void.class) &&
                m.getParameterCount() == 1 && m.getParameterTypes()[0].equals(Graphics.class)) {
                mRender = m;
                mRender.setAccessible(true);
                break;
            }
        }
        Method mKeyPressed = clsI.getDeclaredMethod("keyPressed", int.class);
        mKeyPressed.setAccessible(true);
        Method mKeyReleased = clsI.getDeclaredMethod("keyReleased", int.class);
        mKeyReleased.setAccessible(true);

        Field fFrame = findField(clsI, "aN", int.class);
        Field fW     = findField(clsI, "W", int.class);
        Field fAP    = findField(clsI, "aP", int.class);
        Field fAQ    = findField(clsI, "aQ", int.class);
        Field fAR    = findField(clsI, "aR", int.class);
        Field fAS    = findField(clsI, "aS", int.class);
        Field fK     = findField(clsI, "k", byte.class);
        Field fJ     = findField(clsI, "j", byte.class);
        Field fAn    = findField(clsI, "an", int.class);
        Field fCamX  = findField(clsI, "ar", int.class);
        Field fCamY  = findField(clsI, "as", int.class);
        Field fB     = findField(clsI, "b", boolean.class);
        Field fAk    = findField(clsI, "ak", boolean.class);
        Field fCl    = findField(clsI, "cl", int.class);
        Field fAt    = findField(clsI, "at", int.class);
        Field fAu    = findField(clsI, "au", int.class);
        Field fTimeH = findField(clsI, "h", long.class);
        Field fActors = findField(clsI, "a", Class.forName("[Lg;"));
        Class<?> clsG = Class.forName("g");
        Field fGf = findField(clsG, "f", int.class);
        Field fGg = findField(clsG, "g", int.class);
        Field fGh = findField(clsG, "h", int.class);

        javax.microedition.lcdui.game.GameCanvas canvas =
            (javax.microedition.lcdui.game.GameCanvas) game;

        // Boot through splash -> sound -> preload -> title -> menu -> New Game -> Room 13
        int tick = 0;
        byte lastSt = -99;
        while (tick < 400) {
            byte st = fState.getByte(null);
            if (st != lastSt) {
                System.out.println("Boot tick " + tick + " -> state " + st);
                lastSt = st;
            }
            if (st == 6) {
                fFrame.setInt(null, 100);
            } else if (st == 7 || st == 30 || st == 4) {
                fTimeH.setLong(game, 0L);
                if ((tick & 3) == 0) mKeyPressed.invoke(game, -5);
                else if ((tick & 3) == 1) mKeyReleased.invoke(game, -5);
            }
            if (tick < 3) System.out.println("  pre-h tick=" + tick + " st=" + st + " aN=" + fFrame.getInt(null));
            try {
                mH.invoke(game);
            } catch (Exception ex) {
                ex.printStackTrace();
                System.exit(1);
            }
            if (tick < 3) System.out.println("  post-h tick=" + tick + " st=" + fState.getByte(null) + " aN=" + fFrame.getInt(null));
            fFrame.setInt(null, fFrame.getInt(null) + 1);
            fTimeH.setLong(game, 0L);
            if (fState.getByte(null) != 0) {
                Graphics g = canvas.screen.getGraphics();
                try { mRender.invoke(game, g); } catch (Exception ex) {
                    if (tick < 2) ex.printStackTrace();
                }
                if (fState.getByte(null) == 30 && fFrame.getInt(null) % 20 >= 10)
                    savePPM(canvas.screen, outDir + "/java_title.ppm");
                if (fState.getByte(null) == 4 && st == 4)
                    savePPM(canvas.screen, outDir + "/java_menu.ppm");
            }
            tick++;
            if (fState.getByte(null) == 1) break;
        }

        Field fAv    = findField(clsI, "av", int.class);
        Field fAw    = findField(clsI, "aw", int.class);
        Field fAp    = findField(clsI, "ap", int.class);
        Field fAq    = findField(clsI, "aq", int.class);
        Field fGems  = findField(clsI, "aZ", int.class);
        Field fRed   = findField(clsI, "bb", int.class);
        Field fLives = findField(clsI, "ao", int.class);
        Field fDlg   = findField(clsI, "a", Class.forName("c"));
        System.out.println("Reached gameplay at boot tick " + tick +
            " world=" + fAp.getInt(game) + " room=" + fAq.getInt(game) +
            " size=" + fAv.getInt(game) + "x" + fAw.getInt(game) +
            " pos=(" + fAP.getInt(game) + "," + fAQ.getInt(game) + ")" +
            " an=" + fAn.getInt(game));

        if (args.length > 1) {
            // Scripted playthrough mode (runs in parallel with C99 c-trace)
            java.util.List<String> lines = java.nio.file.Files.readAllLines(java.nio.file.Path.of(args[1]));
            int stTick = 0;
            int activeKey = 0;
            for (String raw : lines) {
                String line = raw.trim();
                if (line.isEmpty() || line.startsWith("#")) continue;
                String[] parts = line.split("\\s+");
                String cmd = parts[0];
                int count = parts.length > 1 ? Integer.parseInt(parts[1]) : 0;
                if (cmd.equals("SKIP_DIALOGUE")) {
                    if (activeKey != 0) { mKeyReleased.invoke(game, activeKey); activeKey = 0; }
                    for (int guard = 0; guard < 120; ++guard) {
                        Object dlg = fDlg.get(game);
                        if (dlg == null && guard >= 4) break;
                        if (dlg != null && (guard & 1) == 0) mKeyPressed.invoke(game, -6);
                        else mKeyReleased.invoke(game, -6);
                        try { mH.invoke(game); } catch (Exception ex) { ex.printStackTrace(); System.exit(1); }
                        fFrame.setInt(null, fFrame.getInt(null) + 1);
                        Graphics g = canvas.screen.getGraphics();
                        try { mRender.invoke(game, g); } catch (Exception ignore) {}
                        stTick++;
                    }
                    mKeyReleased.invoke(game, -6);
                    continue;
                }
                if (cmd.equals("SNAP")) {
                    savePPM(canvas.screen, String.format("%s/snap_%03d.ppm", outDir, count));
                    System.out.printf("SNAP %03d state=%d pos=(%d,%d) gems=%d red=%d lives=%d cam=(%d,%d)%n",
                        count, (int)fState.getByte(null), fAP.getInt(game), fAQ.getInt(game),
                        fGems.getInt(game), fRed.getInt(game), fLives.getInt(game),
                        fCamX.getInt(game), fCamY.getInt(game));
                    continue;
                }
                int key = 0;
                if (cmd.equals("UP")) key = -1;
                else if (cmd.equals("DOWN")) key = -2;
                else if (cmd.equals("LEFT")) key = -3;
                else if (cmd.equals("RIGHT")) key = -4;
                else if (cmd.equals("FIRE")) key = -5;
                else if (cmd.equals("LSK")) key = -6;
                if (activeKey != 0 && activeKey != key) {
                    mKeyReleased.invoke(game, activeKey);
                    activeKey = 0;
                }
                if (key != 0 && key != activeKey) {
                    mKeyPressed.invoke(game, key);
                    activeKey = key;
                }
                for (int i = 0; i < count; ++i) {
                    try {
                        mH.invoke(game);
                    } catch (Exception ex) {
                        ex.printStackTrace();
                        System.exit(1);
                    }
                    fFrame.setInt(null, fFrame.getInt(null) + 1);
                    Graphics g = canvas.screen.getGraphics();
                    try { mRender.invoke(game, g); } catch (Exception ignore) {}
                    stTick++;
                }
            }
            if (activeKey != 0) mKeyReleased.invoke(game, activeKey);
            System.out.printf("FINAL ticks=%d state=%d pos=(%d,%d) gems=%d red=%d lives=%d cam=(%d,%d)%n",
                stTick, (int)fState.getByte(null), fAP.getInt(game), fAQ.getInt(game),
                fGems.getInt(game), fRed.getInt(game), fLives.getInt(game),
                fCamX.getInt(game), fCamY.getInt(game));
            System.exit(0);
        }

        // Now run deterministic trace in Angkor Room 13:
        // Ticks 0..24: no input (intro walk to (5,4), gate slam, checkpoint)
        // Tick 25: tap LEFT (1 tick) -> check rotate-in-place!
        // Tick 26..30: no input -> verify stays at (5,4)
        // Tick 31..46: hold LEFT (16 ticks) -> verify smooth walk & animation!
        // Tick 47..52: switch to RIGHT (6 ticks) while walking -> check turn vs move!
        // Tick 53..56: press FIRE during movement!
        // Tick 57..62: no input
        for (int t = 0; t <= 62; ++t) {
            if (t == 25) mKeyPressed.invoke(game, -3);  // Left
            if (t == 26) mKeyReleased.invoke(game, -3);
            if (t == 31) mKeyPressed.invoke(game, -3);  // Hold Left
            if (t == 32) mKeyPressed.invoke(game, -5);  // Action/Fire DURING movement!
            if (t == 33) mKeyReleased.invoke(game, -5);
            if (t == 47) {
                mKeyReleased.invoke(game, -3);
                mKeyPressed.invoke(game, -4);           // Switch to Right
            }
            if (t == 53) mKeyPressed.invoke(game, -5);  // Action/Fire during move
            if (t == 54) mKeyReleased.invoke(game, -5);
            if (t == 57) mKeyReleased.invoke(game, -4);

            mH.invoke(game);
            fFrame.setInt(null, fFrame.getInt(null) + 1);
            Graphics g = canvas.screen.getGraphics();
            mRender.invoke(game, g);

            Object[] actors = (Object[]) fActors.get(null);
            int anim = actors != null && actors[0] != null ? fGf.getInt(actors[0]) : -1;
            int af   = actors != null && actors[0] != null ? fGg.getInt(actors[0]) : -1;
            int at   = actors != null && actors[0] != null ? fGh.getInt(actors[0]) : -1;
            int aS   = fAS.getInt(game);

            System.out.printf("T%02d pos=(%d,%d) aR=%2d k=%d j=%d face=%d turn=%d anim=%2d(f=%d,t=%d) cam=(%d,%d) b=%b W=%d ak=%b cl=%d at=%d au=%d%n",
                t, fAP.getInt(game), fAQ.getInt(game), fAR.getInt(game),
                fK.getByte(game), fJ.getByte(game), aS & 7, (aS & 0x1000) != 0 ? 1 : 0,
                anim, af, at, fCamX.getInt(game), fCamY.getInt(game), fB.getBoolean(game),
                fW.getInt(null), fAk.getBoolean(null), fCl.getInt(game), fAt.getInt(game), fAu.getInt(game));

            if (t == 0 || t == 24 || t == 25 || t == 32 || t == 36 || t == 48) {
                savePPM(canvas.screen, String.format("%s/t%02d.ppm", outDir, t));
            }
        }
        System.exit(0);
    }
}
