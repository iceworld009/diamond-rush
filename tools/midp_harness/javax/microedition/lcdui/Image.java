package javax.microedition.lcdui;

import java.awt.image.BufferedImage;
import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.io.InputStream;
import javax.imageio.ImageIO;

public class Image {
    public final int width;
    public final int height;
    public final int[] rgb;
    public final boolean hasAlpha;

    public Image(int w, int h, int[] data, boolean alpha) {
        this.width = w;
        this.height = h;
        this.rgb = data;
        this.hasAlpha = alpha;
    }

    public static Image createImage(int w, int h) {
        int[] data = new int[w * h];
        java.util.Arrays.fill(data, 0xFFFFFFFF);
        return new Image(w, h, data, false);
    }

    public static Image createRGBImage(int[] rgb, int w, int h, boolean processAlpha) {
        int[] copy = new int[w * h];
        for (int i = 0; i < w * h; ++i)
            copy[i] = processAlpha ? rgb[i] : (0xFF000000 | (rgb[i] & 0x00FFFFFF));
        return new Image(w, h, copy, processAlpha);
    }

    public static Image createImage(byte[] data, int off, int len) throws IOException {
        BufferedImage bi = ImageIO.read(new ByteArrayInputStream(data, off, len));
        if (bi == null) throw new IOException("Cannot decode image");
        int w = bi.getWidth(), h = bi.getHeight();
        int[] pixels = new int[w * h];
        bi.getRGB(0, 0, w, h, pixels, 0, w);
        return new Image(w, h, pixels, bi.getColorModel().hasAlpha());
    }

    public static Image createImage(String name) throws IOException {
        InputStream in = Image.class.getResourceAsStream(name);
        if (in == null) throw new IOException("Missing resource: " + name);
        byte[] all = in.readAllBytes();
        in.close();
        return createImage(all, 0, all.length);
    }

    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public Graphics getGraphics() { return new Graphics(this); }
}
