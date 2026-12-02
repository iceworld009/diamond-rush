import java.io.*;
import java.lang.reflect.*;
import javax.microedition.lcdui.*;
import javax.microedition.lcdui.game.GameCanvas;
import javax.microedition.midlet.MIDlet;

/* Boot the original JAR into a room, force the mm0.f fire sprites to load,
 * set the Room 5 (i==1) fire state, render one frame, write a PPM. */
public class FireShot {
    static Field findField(Class<?> c, String name, Class<?> type) throws Exception {
        for (Field f : c.getDeclaredFields()) {
            if (f.getName().equals(name) && f.getType().equals(type)) {
                f.setAccessible(true);
                return f;
            }
        }
        throw new NoSuchFieldException(name + " " + type);
    }

    static void savePPM(Image img, String path) throws Exception {
        FileOutputStream out = new FileOutputStream(path);
        out.write(("P6\n" + img.width + " " + img.height + "\n255\n").getBytes("ASCII"));
        byte[] rgb = new byte[img.width * img.height * 3];
        for (int i = 0; i < img.rgb.length; ++i) {
            int p = img.rgb[i];
            rgb[i * 3] = (byte) ((p >> 16) & 255);
            rgb[i * 3 + 1] = (byte) ((p >> 8) & 255);
            rgb[i * 3 + 2] = (byte) (p & 255);
        }
        out.write(rgb);
        out.close();
    }

    public static void main(String[] args) throws Exception {
        int w = Integer.parseInt(args[0]);
        int r = Integer.parseInt(args[1]);
        int px = Integer.parseInt(args[2]);
        int py = Integer.parseInt(args[3]);
        int fireY = Integer.parseInt(args[4]);
        int step = Integer.parseInt(args[5]);
        String outPath = args[6];

        Class<?> mid = Class.forName("GloftDIRU");
        Object app = mid.getDeclaredConstructor().newInstance();
        Field disp = findField(mid, "a", Display.class);
        disp.set(app, Display.getDisplay((MIDlet) app));

        Class<?> ic = Class.forName("i");
        Object g = findField(mid, "a", ic).get(app);
        Field state = findField(ic, "l", Byte.TYPE);
        findField(ic, "ae", Boolean.TYPE).setBoolean(g, true);
        Thread.sleep(60);

        Method tick = null, paint = null, roomLoad = null;
        for (Method m : ic.getDeclaredMethods()) {
            if (m.getName().equals("h") && m.getReturnType().equals(Void.TYPE) && m.getParameterCount() == 0) tick = m;
            if (m.getName().equals("a") && m.getReturnType().equals(Void.TYPE) && m.getParameterCount() == 1
                    && m.getParameterTypes()[0].equals(Graphics.class)) paint = m;
            if (m.getName().equals("M") && m.getParameterCount() == 0) roomLoad = m;
        }
        if (tick == null || paint == null || roomLoad == null) throw new RuntimeException("missing methods");
        tick.setAccessible(true);
        paint.setAccessible(true);
        roomLoad.setAccessible(true);

        Method keyPressed = ic.getDeclaredMethod("keyPressed", Integer.TYPE);
        Method keyReleased = ic.getDeclaredMethod("keyReleased", Integer.TYPE);
        keyPressed.setAccessible(true);
        keyReleased.setAccessible(true);

        Field aN = findField(ic, "aN", Integer.TYPE);
        Field aP = findField(ic, "aP", Integer.TYPE);
        Field aQ = findField(ic, "aQ", Integer.TYPE);
        Field aR = findField(ic, "aR", Integer.TYPE);
        Field ap = findField(ic, "ap", Integer.TYPE);
        Field aq = findField(ic, "aq", Integer.TYPE);
        Field ar = findField(ic, "ar", Integer.TYPE);
        Field as = findField(ic, "as", Integer.TYPE);
        Field at = findField(ic, "at", Integer.TYPE);
        Field au = findField(ic, "au", Integer.TYPE);
        Field hLong = findField(ic, "h", Long.TYPE);
        Field aa = findField(ic, "aa", Integer.TYPE);
        Field ab = findField(ic, "ab", Integer.TYPE);
        Field bj = findField(ic, "bj", Integer.TYPE);
        Field actors = findField(ic, "a", Class.forName("[Lg;"));

        GameCanvas gc = (GameCanvas) g;
        byte last = -99;
        for (int t = 0; t < 400; ++t) {
            byte st = state.getByte(null);
            if (st != last) {
                System.out.println("boot tick " + t + " -> state " + st);
                last = st;
            }
            if (st == 6) aN.setInt(null, 100);
            if (st == 7 || st == 30 || st == 4) {
                hLong.setLong(g, 0L);
                if ((t & 3) == 0) keyPressed.invoke(g, -5);
                else if ((t & 3) == 1) keyReleased.invoke(g, -5);
            }
            tick.invoke(g);
            aN.setInt(null, aN.getInt(null) + 1);
            hLong.setLong(g, 0L);
            if (state.getByte(null) != 0) {
                try {
                    paint.invoke(g, gc.screen.getGraphics());
                } catch (Exception ignored) {}
            }
            if (state.getByte(null) == 1) break;
        }
        System.out.println("booted world=" + ap.getInt(g) + " room=" + aq.getInt(g));

        ap.setInt(g, w);
        aq.setInt(g, r);
        roomLoad.invoke(g);
        state.setByte(null, (byte) 1);
        aP.setInt(g, px);
        aQ.setInt(g, py);
        aR.setInt(g, 0);
        int camX = Math.max(0, px * 24 - 108);
        int camY = Math.max(0, py * 24 - 120);
        ar.setInt(g, camX);
        as.setInt(g, camY);
        at.setInt(g, camX);
        au.setInt(g, camY);

        /* Force the staged mm0.f loader: i(0), i(1), i(2) -> a[1], a[2], a[27]. */
        try {
            Method loadFire = ic.getDeclaredMethod("i", Integer.TYPE);
            loadFire.setAccessible(true);
            loadFire.invoke(g, 0);
            loadFire.invoke(g, 1);
            loadFire.invoke(g, 2);
        } catch (Exception e) {
            System.out.println("mm0 loader failed: " + e);
        }

        aa.setInt(g, fireY);
        ab.setInt(g, step);
        bj.setInt(g, 60);
        aN.setInt(null, 200);
        Object[] arr = (Object[]) actors.get(null);
        if (arr != null && arr.length > 2 && arr[2] != null) {
            Method setAnim = arr[2].getClass().getMethod("a", Integer.TYPE);
            setAnim.invoke(arr[2], 2);
            int f = findField(arr[2].getClass(), "f", Integer.TYPE).getInt(arr[2]);
            System.out.println("a[2].f=" + f);
        } else {
            System.out.println("a[2] is null (mm0 not loaded)");
        }

        Graphics gr = gc.screen.getGraphics();
        paint.invoke(g, gr);
        savePPM(gc.screen, outPath);
        System.out.println("wrote " + outPath + " aa=" + aa.getInt(g) + " ab=" + ab.getInt(g));
        System.exit(0);
    }
}
