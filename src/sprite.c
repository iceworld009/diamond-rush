#include "sprite.h"
#include "pack.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint8_t g_charmap[256];
static uint32_t g_decode_buf[256 * 256];

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void dr_fb_init(struct dr_fb *fb)
{
    memset(fb->pixels, 0, sizeof fb->pixels);
    dr_fb_reset_clip(fb);
}

void dr_fb_set_clip(struct dr_fb *fb, int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > DR_FB_W) w = DR_FB_W - x;
    if (y + h > DR_FB_H) h = DR_FB_H - y;
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    fb->clip_x = x;
    fb->clip_y = y;
    fb->clip_w = w;
    fb->clip_h = h;
}

void dr_fb_reset_clip(struct dr_fb *fb)
{
    fb->clip_x = 0;
    fb->clip_y = 0;
    fb->clip_w = DR_FB_W;
    fb->clip_h = DR_FB_H;
}

void dr_fb_fill_rect(struct dr_fb *fb, int x, int y, int w, int h, uint32_t rgb)
{
    int x0 = x < fb->clip_x ? fb->clip_x : x;
    int y0 = y < fb->clip_y ? fb->clip_y : y;
    int x1 = x + w > fb->clip_x + fb->clip_w ? fb->clip_x + fb->clip_w : x + w;
    int y1 = y + h > fb->clip_y + fb->clip_h ? fb->clip_y + fb->clip_h : y + h;
    uint32_t col = 0xFF000000u | (rgb & 0x00FFFFFFu);
    int r, c;
    for (r = y0; r < y1; ++r)
        for (c = x0; c < x1; ++c)
            fb->pixels[r * DR_FB_W + c] = col;
}

void dr_fb_draw_rect(struct dr_fb *fb, int x, int y, int w, int h, uint32_t rgb)
{
    dr_fb_fill_rect(fb, x, y, w + 1, 1, rgb);
    dr_fb_fill_rect(fb, x, y + h, w + 1, 1, rgb);
    dr_fb_fill_rect(fb, x, y, 1, h + 1, rgb);
    dr_fb_fill_rect(fb, x + w, y, 1, h + 1, rgb);
}

void dr_fb_draw_line(struct dr_fb *fb, int x0, int y0, int x1, int y1, uint32_t rgb)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    uint32_t col = 0xFF000000u | (rgb & 0x00FFFFFFu);
    for (;;) {
        if (x0 >= fb->clip_x && x0 < fb->clip_x + fb->clip_w &&
            y0 >= fb->clip_y && y0 < fb->clip_y + fb->clip_h)
            fb->pixels[y0 * DR_FB_W + x0] = col;
        if (x0 == x1 && y0 == y1)
            break;
        {
            int e2 = 2 * err;
            if (e2 > -dy) { err -= dy; x0 += sx; }
            if (e2 < dx)  { err += dx; y0 += sy; }
        }
    }
}

void dr_sprite_free(struct dr_sprite *sp)
{
    int i;
    if (!sp) return;
    free(sp->mod_wh);
    free(sp->fmodules);
    free(sp->frame_nmod);
    free(sp->frame_first);
    free(sp->frame_rect);
    free(sp->aframes);
    free(sp->anim_nframe);
    free(sp->anim_first);
    for (i = 0; i < 16; ++i)
        free(sp->palettes[i]);
    free(sp->mod_off);
    free(sp->pix_data);
    memset(sp, 0, sizeof *sp);
}

int dr_sprite_load(struct dr_sprite *sp, const uint8_t *data, size_t size)
{
    size_t pos = 6;
    int i, p;
    uint16_t pal_fmt;
    memset(sp, 0, sizeof *sp);
    if (!data || size < 16)
        return 0;

    /* 1. Modules (w, h) */
    if (pos + 2 > size) goto fail;
    sp->n_modules = rd16(data + pos); pos += 2;
    if (sp->n_modules > 0) {
        size_t n = (size_t)sp->n_modules * 2;
        if (pos + n > size) goto fail;
        sp->mod_wh = malloc(n);
        if (!sp->mod_wh) goto fail;
        memcpy(sp->mod_wh, data + pos, n);
        pos += n;
    }

    /* 2. Frame modules (4 bytes each) */
    if (pos + 2 > size) goto fail;
    sp->n_fmodules = rd16(data + pos); pos += 2;
    if (sp->n_fmodules > 0) {
        size_t n = (size_t)sp->n_fmodules * 4;
        if (pos + n > size) goto fail;
        sp->fmodules = malloc(n);
        if (!sp->fmodules) goto fail;
        memcpy(sp->fmodules, data + pos, n);
        pos += n;
    }

    /* 3. Frames */
    if (pos + 2 > size) goto fail;
    sp->n_frames = rd16(data + pos); pos += 2;
    if (sp->n_frames > 0) {
        size_t nf = (size_t)sp->n_frames;
        if (pos + nf * 8 > size) goto fail;
        sp->frame_nmod = malloc(nf);
        sp->frame_first = malloc(nf * sizeof(uint16_t));
        sp->frame_rect = malloc(nf * 4);
        if (!sp->frame_nmod || !sp->frame_first || !sp->frame_rect) goto fail;
        for (i = 0; i < sp->n_frames; ++i) {
            sp->frame_nmod[i] = data[pos++];
            pos++; /* unused byte */
            sp->frame_first[i] = rd16(data + pos); pos += 2;
        }
        memcpy(sp->frame_rect, data + pos, nf * 4);
        pos += nf * 4;
    }

    /* 4. Anim frames (5 bytes each) */
    if (pos + 2 > size) goto fail;
    sp->n_aframes = rd16(data + pos); pos += 2;
    if (sp->n_aframes > 0) {
        size_t n = (size_t)sp->n_aframes * 5;
        if (pos + n > size) goto fail;
        sp->aframes = malloc(n);
        if (!sp->aframes) goto fail;
        memcpy(sp->aframes, data + pos, n);
        pos += n;
    }

    /* 5. Anims */
    if (pos + 2 > size) goto fail;
    sp->n_anims = rd16(data + pos); pos += 2;
    if (sp->n_anims > 0) {
        size_t na = (size_t)sp->n_anims;
        if (pos + na * 4 > size) goto fail;
        sp->anim_nframe = malloc(na);
        sp->anim_first = malloc(na * sizeof(uint16_t));
        if (!sp->anim_nframe || !sp->anim_first) goto fail;
        for (i = 0; i < sp->n_anims; ++i) {
            sp->anim_nframe[i] = data[pos++];
            pos++;
            sp->anim_first[i] = rd16(data + pos); pos += 2;
        }
    }

    if (sp->n_modules <= 0)
        return 1;

    /* 6. Palettes */
    if (pos + 4 > size) goto fail;
    pal_fmt = rd16(data + pos); pos += 2;
    sp->n_palettes = data[pos++];
    sp->n_colors = data[pos++];
    if (sp->n_colors == 0) sp->n_colors = 256;
    if (sp->n_palettes > 16) goto fail;

    for (p = 0; p < sp->n_palettes; ++p) {
        sp->palettes[p] = malloc((size_t)sp->n_colors * sizeof(uint32_t));
        if (!sp->palettes[p]) goto fail;
        if (pal_fmt == 0x8888u) {
            if (pos + (size_t)sp->n_colors * 4 > size) goto fail;
            for (i = 0; i < sp->n_colors; ++i) {
                uint32_t v = rd32(data + pos); pos += 4;
                if ((v & 0xFF000000u) != 0xFF000000u) sp->has_alpha = 1;
                sp->palettes[p][i] = v;
            }
        } else if (pal_fmt == 0x4444u) {
            if (pos + (size_t)sp->n_colors * 2 > size) goto fail;
            for (i = 0; i < sp->n_colors; ++i) {
                uint32_t v = rd16(data + pos); pos += 2;
                if ((v & 0xF000u) != 0xF000u) sp->has_alpha = 1;
                sp->palettes[p][i] =
                    ((v & 0xF000u) << 16) | ((v & 0xF000u) << 12) |
                    ((v & 0x0F00u) << 12) | ((v & 0x0F00u) << 8) |
                    ((v & 0x00F0u) << 8)  | ((v & 0x00F0u) << 4) |
                    ((v & 0x000Fu) << 4)  |  (v & 0x000Fu);
            }
        } else if (pal_fmt == 0x5515u) {
            if (pos + (size_t)sp->n_colors * 2 > size) goto fail;
            for (i = 0; i < sp->n_colors; ++i) {
                uint32_t v = rd16(data + pos); pos += 2;
                uint32_t a = 0xFF000000u;
                if ((v & 0x8000u) != 0x8000u) { a = 0; sp->has_alpha = 1; }
                sp->palettes[p][i] = a |
                    ((v & 0x7C00u) << 9) |
                    ((v & 0x03E0u) << 6) |
                    ((v & 0x001Fu) << 3);
            }
        } else if (pal_fmt == 0x6505u) {
            if (pos + (size_t)sp->n_colors * 2 > size) goto fail;
            for (i = 0; i < sp->n_colors; ++i) {
                uint32_t v = rd16(data + pos); pos += 2;
                uint32_t a = 0xFF000000u;
                if (v == 0xF81Fu) { a = 0; sp->has_alpha = 1; }
                sp->palettes[p][i] = a |
                    ((v & 0xF800u) << 8) |
                    ((v & 0x07E0u) << 5) |
                    ((v & 0x001Fu) << 3);
            }
        } else {
            goto fail;
        }
    }

    /* 7. Pixel data */
    if (pos + 2 > size) goto fail;
    sp->encoding = rd16(data + pos); pos += 2;
    sp->mod_off = malloc((size_t)sp->n_modules * sizeof(uint16_t));
    if (!sp->mod_off) goto fail;
    {
        size_t scan = pos, total = 0;
        for (i = 0; i < sp->n_modules; ++i) {
            uint16_t sz;
            if (scan + 2 > size) goto fail;
            sz = rd16(data + scan);
            sp->mod_off[i] = (uint16_t)total;
            scan += 2 + sz;
            total += sz;
            if (scan > size) goto fail;
        }
        sp->pix_size = total;
        sp->pix_data = malloc(total ? total : 1);
        if (!sp->pix_data) goto fail;
        for (i = 0; i < sp->n_modules; ++i) {
            uint16_t sz = rd16(data + pos); pos += 2;
            memcpy(sp->pix_data + sp->mod_off[i], data + pos, sz);
            pos += sz;
        }
    }
    return 1;

fail:
    dr_sprite_free(sp);
    return 0;
}

int dr_sprite_load_pack(struct dr_sprite *sp, const uint8_t *pack_bytes, size_t pack_size,
                        size_t entry_index)
{
    struct dr_pack pk;
    const uint8_t *entry = NULL;
    size_t entry_size = 0;
    if (!dr_pack_open(&pk, pack_bytes, pack_size) ||
        !dr_pack_entry(&pk, entry_index, &entry, &entry_size))
        return 0;
    return dr_sprite_load(sp, entry, entry_size);
}

int dr_sprite_anim_frames(const struct dr_sprite *sp, int anim)
{
    if (!sp || anim < 0 || anim >= sp->n_anims) return 0;
    return sp->anim_nframe[anim];
}

int dr_sprite_aframe_time(const struct dr_sprite *sp, int anim, int aframe)
{
    int idx;
    if (!sp || anim < 0 || anim >= sp->n_anims) return 0;
    idx = (sp->anim_first[anim] + aframe) * 5;
    return sp->aframes[idx + 1];
}

static int decode_module(const struct dr_sprite *sp, int mod, uint32_t *out,
                         int *out_w, int *out_h)
{
    int w, h, total, dst = 0;
    const uint32_t *pal;
    const uint8_t *src;
    size_t off;
    if (!sp || !sp->pix_data || !sp->mod_off || mod < 0 || mod >= sp->n_modules)
        return 0;
    if (sp->cur_palette < 0 || sp->cur_palette >= sp->n_palettes || !sp->palettes[sp->cur_palette])
        return 0;
    w = sp->mod_wh[mod * 2];
    h = sp->mod_wh[mod * 2 + 1];
    if (w <= 0 || h <= 0) return 0;
    total = w * h;
    pal = sp->palettes[sp->cur_palette];
    off = sp->mod_off[mod];
    src = sp->pix_data;

    if (sp->encoding == 0x27f1u) {
        while (dst < total && off < sp->pix_size) {
            int b = src[off++];
            if (b > 127) {
                uint32_t c = pal[src[off++]];
                int cnt = b - 128;
                while (cnt-- > 0 && dst < total)
                    out[dst++] = c;
            } else {
                out[dst++] = pal[b];
            }
        }
    } else if (sp->encoding == 0x1600u) {
        while (dst < total && off < sp->pix_size) {
            uint8_t b = src[off++];
            out[dst++] = pal[(b >> 4) & 15];
            if (dst < total)
                out[dst++] = pal[b & 15];
        }
    } else if (sp->encoding == 0x0400u) {
        while (dst < total && off < sp->pix_size) {
            uint8_t b = src[off++];
            out[dst++] = pal[(b >> 6) & 3];
            if (dst < total) out[dst++] = pal[(b >> 4) & 3];
            if (dst < total) out[dst++] = pal[(b >> 2) & 3];
            if (dst < total) out[dst++] = pal[b & 3];
        }
    } else if (sp->encoding == 0x0200u) {
        while (dst < total && off < sp->pix_size) {
            uint8_t b = src[off++];
            int bit;
            for (bit = 7; bit >= 0 && dst < total; --bit)
                out[dst++] = pal[(b >> bit) & 1];
        }
    } else if (sp->encoding == 0x5602u) {
        while (dst < total && off < sp->pix_size)
            out[dst++] = pal[src[off++]];
    } else if (sp->encoding == 0x56f2u) {
        while (dst < total && off < sp->pix_size) {
            int b = src[off++];
            if (b > 127) {
                int cnt = b - 128;
                while (cnt-- > 0 && dst < total && off < sp->pix_size)
                    out[dst++] = pal[src[off++]];
            } else {
                uint32_t c = pal[src[off++]];
                while (b-- > 0 && dst < total)
                    out[dst++] = c;
            }
        }
    } else {
        return 0;
    }

    *out_w = w;
    *out_h = h;
    return 1;
}

void dr_sprite_draw_module(const struct dr_sprite *sp, struct dr_fb *fb,
                           int mod, int x, int y, int flags)
{
    int w, h, row, col;
    if (!decode_module(sp, mod, g_decode_buf, &w, &h))
        return;
    for (row = 0; row < h; ++row) {
        int dy = y + ((flags & 2) ? (h - 1 - row) : row);
        if (dy < fb->clip_y || dy >= fb->clip_y + fb->clip_h)
            continue;
        for (col = 0; col < w; ++col) {
            int dx = x + ((flags & 1) ? (w - 1 - col) : col);
            uint32_t px;
            unsigned a;
            if (dx < fb->clip_x || dx >= fb->clip_x + fb->clip_w)
                continue;
            px = g_decode_buf[row * w + col];
            a = px >> 24;
            if (a == 0)
                continue;
            if (a == 255 || !sp->has_alpha) {
                fb->pixels[dy * DR_FB_W + dx] = 0xFF000000u | (px & 0x00FFFFFFu);
            } else {
                uint32_t bg = fb->pixels[dy * DR_FB_W + dx];
                unsigned r = (((px >> 16) & 255) * a + ((bg >> 16) & 255) * (255 - a)) / 255;
                unsigned g = (((px >> 8) & 255) * a + ((bg >> 8) & 255) * (255 - a)) / 255;
                unsigned b = ((px & 255) * a + (bg & 255) * (255 - a)) / 255;
                fb->pixels[dy * DR_FB_W + dx] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
    }
}

void dr_sprite_draw_fmodule(const struct dr_sprite *sp, struct dr_fb *fb,
                            int frame, int fmod_idx, int x, int y, int flags)
{
    int idx, mod, mflags;
    int8_t ox, oy;
    if (!sp || frame < 0 || frame >= sp->n_frames) return;
    idx = (sp->frame_first[frame] + fmod_idx) * 4;
    mod = sp->fmodules[idx];
    ox = (int8_t)sp->fmodules[idx + 1];
    oy = (int8_t)sp->fmodules[idx + 2];
    mflags = sp->fmodules[idx + 3];
    x = (flags & 1) ? (x - ox - sp->mod_wh[mod * 2]) : (x + ox);
    y = (flags & 2) ? (y - oy - sp->mod_wh[mod * 2 + 1]) : (y + oy);
    dr_sprite_draw_module(sp, fb, mod, x, y, flags ^ (mflags & 15));
}

void dr_sprite_draw_frame(const struct dr_sprite *sp, struct dr_fb *fb,
                          int frame, int x, int y, int flags)
{
    int n, i;
    if (!sp || frame < 0 || frame >= sp->n_frames) return;
    n = sp->frame_nmod[frame];
    for (i = 0; i < n; ++i)
        dr_sprite_draw_fmodule(sp, fb, frame, i, x, y, flags);
}

void dr_sprite_draw_aframe(const struct dr_sprite *sp, struct dr_fb *fb,
                           int anim, int aframe, int x, int y, int flags)
{
    int idx, frame, aflags;
    int ox = 0, oy = 0;
    if (!sp || anim < 0 || anim >= sp->n_anims) return;
    idx = (sp->anim_first[anim] + aframe) * 5;
    frame = sp->aframes[idx];
    if (flags & 32) {
        int8_t ax = (int8_t)sp->aframes[idx + 2];
        int8_t ay = (int8_t)sp->aframes[idx + 3];
        ox = (flags & 1) ? ax : -ax;
        oy = (flags & 2) ? ay : -ay;
    }
    aflags = sp->aframes[idx + 4] & 15;
    dr_sprite_draw_frame(sp, fb, frame, x - ox, y - oy, flags ^ aflags);
}

void dr_sprite_set_charmap(const uint8_t map[256])
{
    memcpy(g_charmap, map, 256);
}

void dr_sprite_measure_str(const struct dr_sprite *sp, const char *s,
                           int start, int end, int *out_w, int *out_h)
{
    int w = 0, max_w = 0;
    int h = sp->mod_wh[1];
    int i, nmod0 = sp->frame_nmod[0];
    int8_t kern = (int8_t)sp->fmodules[1];
    if (start < 0) start = 0;
    if (end < 0) end = (int)strlen(s);
    for (i = start; i < end; ++i) {
        unsigned ch = (unsigned char)s[i];
        int g;
        if (ch > 32) {
            g = g_charmap[ch];
        } else if (ch == 32) {
            w += sp->mod_wh[0] + kern;
            continue;
        } else if (ch == '\n') {
            if (w > max_w) max_w = w;
            w = 0;
            h += sp->line_spacing + sp->mod_wh[1];
            continue;
        } else if (ch == 1) {
            ++i;
            continue;
        } else if (ch == 2) {
            ++i;
            if (i >= end) break;
            g = (unsigned char)s[i];
        } else {
            continue;
        }
        if (g >= nmod0) {
            int f = g - nmod0;
            w += sp->frame_rect[f * 4 + 2] - sp->frame_rect[f * 4] + kern;
        } else {
            int mod = sp->fmodules[g * 4];
            int8_t ox = (int8_t)sp->fmodules[g * 4 + 1];
            w += sp->mod_wh[mod * 2] - ox + kern;
        }
    }
    if (w > max_w) max_w = w;
    if (max_w > 0) max_w -= kern;
    if (out_w) *out_w = max_w;
    if (out_h) *out_h = h;
}

static void draw_str_range(struct dr_sprite *sp, struct dr_fb *fb,
                           const char *s, int start, int end, int x, int y, int anchor)
{
    int cx, cy, saved_pal, i, nmod0 = sp->frame_nmod[0];
    int8_t kern = (int8_t)sp->fmodules[1];
    y -= (int8_t)sp->fmodules[2];
    if (anchor & 43) {
        int tw, th;
        dr_sprite_measure_str(sp, s, start, end, &tw, &th);
        if (anchor & 8) x -= tw;
        else if (anchor & 1) x -= tw >> 1;
        if (anchor & 32) y -= th;
        else if (anchor & 2) y -= th >> 1;
    }
    cx = x;
    cy = y;
    saved_pal = sp->cur_palette;
    for (i = start; i < end; ++i) {
        unsigned ch = (unsigned char)s[i];
        int g;
        if (ch > 32) {
            g = g_charmap[ch];
        } else if (ch == 32) {
            cx += sp->mod_wh[0] + kern;
            continue;
        } else if (ch == '\n') {
            cx = x;
            cy += sp->line_spacing + sp->mod_wh[1];
            continue;
        } else if (ch == 1) {
            ++i;
            if (i < end) sp->cur_palette = (unsigned char)s[i];
            continue;
        } else if (ch == 2) {
            ++i;
            if (i >= end) break;
            g = (unsigned char)s[i];
        } else {
            continue;
        }
        if (g >= nmod0) {
            int f = g - nmod0;
            dr_sprite_draw_frame(sp, fb, f, cx, cy, 0);
            cx += sp->frame_rect[f * 4 + 2] - sp->frame_rect[f * 4] + kern;
        } else {
            int mod = sp->fmodules[g * 4];
            int8_t ox = (int8_t)sp->fmodules[g * 4 + 1];
            dr_sprite_draw_fmodule(sp, fb, 0, g, cx, cy, 0);
            cx += sp->mod_wh[mod * 2] - ox + kern;
        }
    }
    sp->cur_palette = saved_pal;
}

void dr_sprite_draw_str(struct dr_sprite *sp, struct dr_fb *fb,
                        const char *s, int x, int y, int anchor)
{
    draw_str_range(sp, fb, s, 0, (int)strlen(s), x, y, anchor);
}

void dr_sprite_draw_multiline(struct dr_sprite *sp, struct dr_fb *fb,
                              const char *s, int x, int y, int anchor)
{
    int ends[100], n = 0, len = (int)strlen(s), i, line_h;
    for (i = 0; i < len && n < 99; ++i)
        if (s[i] == '\n') ends[n++] = i;
    ends[n++] = len;
    line_h = sp->line_spacing + sp->mod_wh[1];
    if (anchor & 32) y -= line_h * (n - 1);
    else if (anchor & 2) y -= (line_h * (n - 1)) >> 1;
    for (i = 0; i < n; ++i) {
        int st = i > 0 ? ends[i - 1] + 1 : 0;
        draw_str_range(sp, fb, s, st, ends[i], x, y + i * line_h, anchor);
    }
}

void dr_anim_init(struct dr_anim *an, struct dr_sprite *sp, int x, int y,
                  struct dr_anim *parent)
{
    memset(an, 0, sizeof *an);
    an->x = x;
    an->y = y;
    an->sprite = sp;
    an->parent = parent;
    an->anim = -1;
}

void dr_anim_set(struct dr_anim *an, int anim)
{
    if (an->anim != anim) {
        an->anim = anim;
        an->frame = 0;
        an->timer = 0;
        an->dx = 0;
        an->dy = 0;
    }
}

void dr_anim_apply_delta(struct dr_anim *an)
{
    int idx;
    if (!an->sprite || an->anim < 0) return;
    idx = (an->sprite->anim_first[an->anim] + an->frame) * 5;
    an->dx = (int8_t)an->sprite->aframes[idx + 2];
    if (an->flags & 1) an->dx = -an->dx;
    an->dy = (int8_t)an->sprite->aframes[idx + 3];
    if (an->flags & 2) an->dy = -an->dy;
    an->x += an->dx;
    an->y += an->dy;
}

int dr_anim_is_done(const struct dr_anim *an)
{
    int t;
    if (!an->sprite || an->anim < 0) return 1;
    if (an->frame != dr_sprite_anim_frames(an->sprite, an->anim) - 1)
        return 0;
    t = dr_sprite_aframe_time(an->sprite, an->anim, an->frame);
    return t == 0 || an->timer == t - 1;
}

void dr_anim_draw(const struct dr_anim *an, struct dr_fb *fb)
{
    int x, y;
    const struct dr_anim *p;
    if (!an->sprite) return;
    x = an->x;
    y = an->y;
    for (p = an->parent; p; p = p->parent) {
        x += p->x;
        y += p->y;
    }
    if (an->timer >= 0 && an->anim >= 0) {
        dr_sprite_draw_aframe(an->sprite, fb, an->anim, an->frame, x, y, an->flags);
    } else if (an->anim >= 0) {
        dr_sprite_draw_module(an->sprite, fb, an->anim, x, y, an->flags);
    } else if (an->frame >= 0) {
        dr_sprite_draw_frame(an->sprite, fb, an->frame, x, y, an->flags);
    }
}

void dr_anim_update(struct dr_anim *an)
{
    int t;
    if (!an->sprite || an->timer < 0 || an->anim < 0) return;
    t = dr_sprite_aframe_time(an->sprite, an->anim, an->frame);
    if (t == 0) return;
    an->timer++;
    if (t > an->timer) return;
    an->timer = 0;
    an->frame++;
    if (an->frame >= dr_sprite_anim_frames(an->sprite, an->anim)) {
        an->frame = 0;
        an->dx = 0;
        an->dy = 0;
    }
}

static uint32_t rd32_be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static uint8_t paeth(uint8_t a, uint8_t b, uint8_t c)
{
    int p = (int)a + (int)b - (int)c;
    int pa = p > (int)a ? p - (int)a : (int)a - p;
    int pb = p > (int)b ? p - (int)b : (int)b - p;
    int pc = p > (int)c ? p - (int)c : (int)c - p;
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

void dr_img_free(struct dr_img *img)
{
    if (!img) return;
    free(img->pixels);
    img->pixels = NULL;
    img->width = img->height = 0;
}

int dr_img_load_png(struct dr_img *img, const uint8_t *data, size_t size)
{
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    uint32_t pal[256];
    uint8_t *idat = NULL, *raw = NULL;
    size_t idat_len = 0, idat_cap = 0, pos = 8;
    int w = 0, h = 0, ct = -1, bpp = 1, y, x;
    uLongf raw_len;

    memset(img, 0, sizeof *img);
    if (!data || size < 33 || memcmp(data, sig, 8) != 0)
        return 0;
    for (x = 0; x < 256; ++x)
        pal[x] = 0xFF000000u;

    while (pos + 12 <= size) {
        uint32_t len = rd32_be(data + pos);
        const uint8_t *type = data + pos + 4;
        const uint8_t *body = data + pos + 8;
        if (pos + 12 + len > size) goto fail;

        if (memcmp(type, "IHDR", 4) == 0 && len >= 13) {
            w = (int)rd32_be(body);
            h = (int)rd32_be(body + 4);
            ct = body[9];
            if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || body[8] != 8 || body[12] != 0)
                goto fail;
            if (ct == 3) bpp = 1;
            else if (ct == 2) bpp = 3;
            else if (ct == 6) bpp = 4;
            else goto fail;
        } else if (memcmp(type, "PLTE", 4) == 0) {
            int n = (int)(len / 3);
            if (n > 256) n = 256;
            for (x = 0; x < n; ++x)
                pal[x] = (pal[x] & 0xFF000000u) |
                         ((uint32_t)body[x * 3] << 16) |
                         ((uint32_t)body[x * 3 + 1] << 8) |
                          (uint32_t)body[x * 3 + 2];
        } else if (memcmp(type, "tRNS", 4) == 0 && ct == 3) {
            int n = (int)len > 256 ? 256 : (int)len;
            for (x = 0; x < n; ++x)
                pal[x] = (pal[x] & 0x00FFFFFFu) | ((uint32_t)body[x] << 24);
        } else if (memcmp(type, "IDAT", 4) == 0) {
            if (idat_len + len > idat_cap) {
                size_t nc = idat_cap ? idat_cap * 2 : 8192;
                uint8_t *nb;
                while (nc < idat_len + len) nc *= 2;
                nb = realloc(idat, nc);
                if (!nb) goto fail;
                idat = nb;
                idat_cap = nc;
            }
            memcpy(idat + idat_len, body, len);
            idat_len += len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + len;
    }

    if (w <= 0 || h <= 0 || !idat) goto fail;
    raw_len = (uLongf)((size_t)h * (1 + (size_t)w * (size_t)bpp));
    raw = malloc(raw_len);
    if (!raw || uncompress(raw, &raw_len, idat, (uLong)idat_len) != Z_OK)
        goto fail;

    img->pixels = malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!img->pixels) goto fail;
    img->width = w;
    img->height = h;

    {
        size_t stride = (size_t)w * (size_t)bpp;
        uint8_t *prev = calloc(stride, 1);
        uint8_t *cur = malloc(stride);
        if (!prev || !cur) { free(prev); free(cur); goto fail; }
        for (y = 0; y < h; ++y) {
            const uint8_t *src = raw + (size_t)y * (stride + 1);
            uint8_t flt = src[0];
            size_t i;
            for (i = 0; i < stride; ++i) {
                uint8_t a = i >= (size_t)bpp ? cur[i - (size_t)bpp] : 0;
                uint8_t b = prev[i];
                uint8_t c = i >= (size_t)bpp ? prev[i - (size_t)bpp] : 0;
                uint8_t v = src[i + 1];
                if (flt == 1) v = (uint8_t)(v + a);
                else if (flt == 2) v = (uint8_t)(v + b);
                else if (flt == 3) v = (uint8_t)(v + (((int)a + (int)b) >> 1));
                else if (flt == 4) v = (uint8_t)(v + paeth(a, b, c));
                cur[i] = v;
            }
            for (x = 0; x < w; ++x) {
                uint32_t col;
                if (ct == 3) {
                    col = pal[cur[x]];
                } else if (ct == 2) {
                    col = 0xFF000000u | ((uint32_t)cur[x * 3] << 16) |
                          ((uint32_t)cur[x * 3 + 1] << 8) | (uint32_t)cur[x * 3 + 2];
                } else {
                    col = ((uint32_t)cur[x * 4 + 3] << 24) |
                          ((uint32_t)cur[x * 4] << 16) |
                          ((uint32_t)cur[x * 4 + 1] << 8) | (uint32_t)cur[x * 4 + 2];
                }
                img->pixels[(size_t)y * (size_t)w + (size_t)x] = col;
            }
            memcpy(prev, cur, stride);
        }
        free(prev);
        free(cur);
    }

    free(raw);
    free(idat);
    return 1;

fail:
    free(raw);
    free(idat);
    dr_img_free(img);
    return 0;
}

int dr_img_load_pack(struct dr_img *img, const uint8_t *pack, size_t pack_size,
                     size_t entry_index)
{
    struct dr_pack pk;
    const uint8_t *entry = NULL;
    size_t entry_size = 0;
    if (!dr_pack_open(&pk, pack, pack_size) ||
        !dr_pack_entry(&pk, entry_index, &entry, &entry_size))
        return 0;
    return dr_img_load_png(img, entry, entry_size);
}

void dr_img_draw(const struct dr_img *img, struct dr_fb *fb,
                 int x, int y, int anchor)
{
    int r, c;
    if (!img || !img->pixels) return;
    if (anchor & 8) x -= img->width;
    else if (anchor & 1) x -= img->width >> 1;
    if (anchor & 32) y -= img->height;
    else if (anchor & 2) y -= img->height >> 1;
    for (r = 0; r < img->height; ++r) {
        int dy = y + r;
        if (dy < fb->clip_y || dy >= fb->clip_y + fb->clip_h) continue;
        for (c = 0; c < img->width; ++c) {
            int dx = x + c;
            uint32_t p;
            uint32_t a;
            if (dx < fb->clip_x || dx >= fb->clip_x + fb->clip_w) continue;
            p = img->pixels[(size_t)r * (size_t)img->width + (size_t)c];
            a = p >> 24;
            if (a == 0) continue;
            if (a == 255) {
                fb->pixels[dy * DR_FB_W + dx] = p;
            } else {
                uint32_t dst = fb->pixels[dy * DR_FB_W + dx];
                uint32_t ia = 255 - a;
                uint32_t rr = (((p >> 16) & 255) * a + ((dst >> 16) & 255) * ia) / 255;
                uint32_t gg = (((p >> 8) & 255) * a + ((dst >> 8) & 255) * ia) / 255;
                uint32_t bb = ((p & 255) * a + (dst & 255) * ia) / 255;
                fb->pixels[dy * DR_FB_W + dx] = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
            }
        }
    }
}
