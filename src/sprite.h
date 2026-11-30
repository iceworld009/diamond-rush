#ifndef DR_SPRITE_H
#define DR_SPRITE_H

#include <stddef.h>
#include <stdint.h>

enum { DR_FB_W = 240, DR_FB_H = 320 };

/* Software 240x320 ARGB8888 framebuffer + MIDP Graphics clip state. */
struct dr_fb {
    uint32_t pixels[DR_FB_W * DR_FB_H];
    int clip_x, clip_y, clip_w, clip_h;
};

void dr_fb_init(struct dr_fb *fb);
void dr_fb_set_clip(struct dr_fb *fb, int x, int y, int w, int h);
void dr_fb_reset_clip(struct dr_fb *fb);
void dr_fb_fill_rect(struct dr_fb *fb, int x, int y, int w, int h, uint32_t rgb);
void dr_fb_draw_rect(struct dr_fb *fb, int x, int y, int w, int h, uint32_t rgb);
void dr_fb_draw_line(struct dr_fb *fb, int x0, int y0, int x1, int y1, uint32_t rgb);

/* 1:1 port of Gameloft ASprite (a.class). */
struct dr_sprite {
    int n_modules;
    uint8_t *mod_wh;         /* 2 bytes per module: w, h */

    int n_fmodules;
    uint8_t *fmodules;       /* 4 bytes per fmodule: mod, ox, oy, flags */

    int n_frames;
    uint8_t *frame_nmod;     /* 1 byte per frame */
    uint16_t *frame_first;   /* 2 bytes per frame */
    uint8_t *frame_rect;     /* 4 bytes per frame: x, y, w, h */

    int n_aframes;
    uint8_t *aframes;        /* 5 bytes per aframe: frame, time, ox, oy, flags */

    int n_anims;
    uint8_t *anim_nframe;    /* 1 byte per anim */
    uint16_t *anim_first;    /* 2 bytes per anim */

    int n_palettes;
    int n_colors;
    int cur_palette;
    int has_alpha;
    uint32_t *palettes[16];

    uint16_t encoding;
    uint16_t *mod_off;
    uint8_t *pix_data;
    size_t pix_size;

    int line_spacing;        /* a.e */
};

/* 1:1 port of ASpriteInstance (g.class). */
struct dr_anim {
    int x, y;                /* g.a, g.b */
    int dx, dy;              /* g.c, g.d */
    int flags;               /* g.e */
    struct dr_sprite *sprite;/* g.a */
    int anim;                /* g.f */
    int frame;               /* g.g */
    int timer;               /* g.h */
    struct dr_anim *parent;  /* g.a (parent) */
};

int dr_sprite_load(struct dr_sprite *sp, const uint8_t *data, size_t size);
void dr_sprite_free(struct dr_sprite *sp);
int dr_sprite_load_pack(struct dr_sprite *sp, const uint8_t *pack, size_t pack_size,
                        size_t entry_index);

int dr_sprite_anim_frames(const struct dr_sprite *sp, int anim);
int dr_sprite_aframe_time(const struct dr_sprite *sp, int anim, int aframe);

void dr_sprite_draw_module(const struct dr_sprite *sp, struct dr_fb *fb,
                           int mod, int x, int y, int flags);
void dr_sprite_draw_fmodule(const struct dr_sprite *sp, struct dr_fb *fb,
                            int frame, int fmod_idx, int x, int y, int flags);
void dr_sprite_draw_frame(const struct dr_sprite *sp, struct dr_fb *fb,
                          int frame, int x, int y, int flags);
void dr_sprite_draw_aframe(const struct dr_sprite *sp, struct dr_fb *fb,
                           int anim, int aframe, int x, int y, int flags);

/* Bitmap font helpers (a.h charmap + a.a(Graphics, String, ...)). */
void dr_sprite_set_charmap(const uint8_t map[256]);
void dr_sprite_measure_str(const struct dr_sprite *sp, const char *s,
                           int start, int end, int *out_w, int *out_h);
void dr_sprite_draw_str(struct dr_sprite *sp, struct dr_fb *fb,
                        const char *s, int x, int y, int anchor);
void dr_sprite_draw_multiline(struct dr_sprite *sp, struct dr_fb *fb,
                              const char *s, int x, int y, int anchor);

/* Decoded ARGB8888 PNG image (used for spl.f title/menu artwork). */
struct dr_img {
    int width, height;
    uint32_t *pixels;
};

int dr_img_load_png(struct dr_img *img, const uint8_t *data, size_t size);
int dr_img_load_pack(struct dr_img *img, const uint8_t *pack, size_t pack_size,
                     size_t entry_index);
void dr_img_free(struct dr_img *img);
void dr_img_draw(const struct dr_img *img, struct dr_fb *fb,
                 int x, int y, int anchor);

/* ASpriteInstance (g.class) helpers. */
void dr_anim_init(struct dr_anim *an, struct dr_sprite *sp, int x, int y,
                  struct dr_anim *parent);
void dr_anim_set(struct dr_anim *an, int anim);
void dr_anim_apply_delta(struct dr_anim *an);
int dr_anim_is_done(const struct dr_anim *an);
void dr_anim_draw(const struct dr_anim *an, struct dr_fb *fb);
void dr_anim_update(struct dr_anim *an);

#endif
