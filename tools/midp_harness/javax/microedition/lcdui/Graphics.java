package javax.microedition.lcdui;

public class Graphics {
    public static final int HCENTER = 1, VCENTER = 2, LEFT = 4, RIGHT = 8, TOP = 16, BOTTOM = 32;
    public final Image target;
    public int tx = 0, ty = 0;
    public int cx = 0, cy = 0, cw, ch;
    public int color = 0xFF000000;

    public Graphics(Image img) {
        this.target = img;
        this.cw = img.width;
        this.ch = img.height;
    }

    public void translate(int x, int y) { tx += x; ty += y; }
    public int getTranslateX() { return tx; }
    public int getTranslateY() { return ty; }
    public int getClipX() { return cx - tx; }
    public int getClipY() { return cy - ty; }
    public int getClipWidth() { return cw; }
    public int getClipHeight() { return ch; }

    public void setClip(int x, int y, int w, int h) {
        int ax = x + tx, ay = y + ty;
        if (ax < 0) { w += ax; ax = 0; }
        if (ay < 0) { h += ay; ay = 0; }
        if (ax + w > target.width) w = target.width - ax;
        if (ay + h > target.height) h = target.height - ay;
        cx = ax; cy = ay;
        cw = Math.max(0, w); ch = Math.max(0, h);
    }

    public void clipRect(int x, int y, int w, int h) {
        int x0 = Math.max(cx, x + tx);
        int y0 = Math.max(cy, y + ty);
        int x1 = Math.min(cx + cw, x + tx + w);
        int y1 = Math.min(cy + ch, y + ty + h);
        cx = x0; cy = y0;
        cw = Math.max(0, x1 - x0);
        ch = Math.max(0, y1 - y0);
    }

    public void setColor(int rgb) { color = 0xFF000000 | (rgb & 0x00FFFFFF); }
    public void setColor(int r, int g, int b) { color = 0xFF000000 | ((r & 255) << 16) | ((g & 255) << 8) | (b & 255); }

    private void putPixel(int x, int y, int argb) {
        if (x < cx || x >= cx + cw || y < cy || y >= cy + ch) return;
        int a = (argb >>> 24) & 255;
        if (a == 0) return;
        int idx = y * target.width + x;
        if (a == 255) {
            target.rgb[idx] = argb;
        } else {
            int dst = target.rgb[idx];
            int ia = 255 - a;
            int r = (((argb >> 16) & 255) * a + ((dst >> 16) & 255) * ia) / 255;
            int g = (((argb >> 8) & 255) * a + ((dst >> 8) & 255) * ia) / 255;
            int b = ((argb & 255) * a + (dst & 255) * ia) / 255;
            target.rgb[idx] = 0xFF000000 | (r << 16) | (g << 8) | b;
        }
    }

    public void fillRect(int x, int y, int w, int h) {
        int x0 = Math.max(cx, x + tx), y0 = Math.max(cy, y + ty);
        int x1 = Math.min(cx + cw, x + tx + w), y1 = Math.min(cy + ch, y + ty + h);
        for (int r = y0; r < y1; ++r)
            for (int c = x0; c < x1; ++c)
                target.rgb[r * target.width + c] = color;
    }

    public void drawRect(int x, int y, int w, int h) {
        fillRect(x, y, w + 1, 1);
        fillRect(x, y + h, w + 1, 1);
        fillRect(x, y, 1, h + 1);
        fillRect(x + w, y, 1, h + 1);
    }

    public void fillRoundRect(int x, int y, int w, int h, int aw, int ah) { fillRect(x, y, w, h); }
    public void drawRoundRect(int x, int y, int w, int h, int aw, int ah) { drawRect(x, y, w, h); }

    public void drawLine(int x0, int y0, int x1, int y1) {
        x0 += tx; y0 += ty; x1 += tx; y1 += ty;
        int dx = Math.abs(x1 - x0), dy = Math.abs(y1 - y0);
        int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy;
        while (true) {
            putPixel(x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 > -dy) { err -= dy; x0 += sx; }
            if (e2 < dx) { err += dx; y0 += sy; }
        }
    }

    public void drawRGB(int[] rgbData, int offset, int scanlength, int x, int y,
                        int width, int height, boolean processAlpha) {
        x += tx; y += ty;
        for (int r = 0; r < height; ++r) {
            for (int c = 0; c < width; ++c) {
                int p = rgbData[offset + r * scanlength + c];
                if (!processAlpha) p |= 0xFF000000;
                putPixel(x + c, y + r, p);
            }
        }
    }

    public void drawImage(Image img, int x, int y, int anchor) {
        if (img == null) return;
        drawRegion(img, 0, 0, img.width, img.height, 0, x, y, anchor);
    }

    public void drawRegion(Image src, int x_src, int y_src, int w, int h,
                           int transform, int x_dest, int y_dest, int anchor) {
        if (src == null) return;
        boolean swap = (transform >= 4);
        int dw = swap ? h : w;
        int dh = swap ? w : h;
        if ((anchor & RIGHT) != 0) x_dest -= dw;
        else if ((anchor & HCENTER) != 0) x_dest -= dw / 2;
        if ((anchor & BOTTOM) != 0) y_dest -= dh;
        else if ((anchor & VCENTER) != 0) y_dest -= dh / 2;
        x_dest += tx; y_dest += ty;

        for (int r = 0; r < h; ++r) {
            for (int c = 0; c < w; ++c) {
                int sx = x_src + c, sy = y_src + r;
                if (sx < 0 || sx >= src.width || sy < 0 || sy >= src.height) continue;
                int p = src.rgb[sy * src.width + sx];
                int dc = c, dr = r;
                switch (transform) {
                    case 1: dr = h - 1 - r; break;
                    case 2: dc = w - 1 - c; break;
                    case 3: dc = w - 1 - c; dr = h - 1 - r; break;
                    case 4: dc = r; dr = c; break;
                    case 5: dc = h - 1 - r; dr = c; break;
                    case 6: dc = r; dr = w - 1 - c; break;
                    case 7: dc = h - 1 - r; dr = w - 1 - c; break;
                    default: break;
                }
                putPixel(x_dest + dc, y_dest + dr, p);
            }
        }
    }
}
