#include "pack.h"
#include "sprite.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static uint8_t *read_all(const char *path, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    long end;
    uint8_t *buf;
    if (!f || fseek(f, 0, SEEK_END) || (end = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET))
        return NULL;
    buf = malloc((size_t)end);
    if (!buf || fread(buf, 1, (size_t)end, f) != (size_t)end) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_size = (size_t)end;
    return buf;
}

int main(int argc, char **argv)
{
    struct dr_fb fb;
    int arg, total_sprites = 0;
    dr_fb_init(&fb);
    for (arg = 1; arg < argc; ++arg) {
        struct dr_pack pk;
        size_t sz = 0, i;
        uint8_t *data = read_all(argv[arg], &sz);
        assert(data != NULL);
        assert(dr_pack_open(&pk, data, sz));
        for (i = 0; i < pk.count; ++i) {
            struct dr_sprite sp;
            assert(dr_sprite_load_pack(&sp, data, sz, i));
            if (sp.n_frames > 0)
                dr_sprite_draw_frame(&sp, &fb, 0, 10, 10, 0);
            else if (sp.n_modules > 0)
                dr_sprite_draw_module(&sp, &fb, 0, 10, 10, 0);
            dr_sprite_free(&sp);
            ++total_sprites;
        }
        free(data);
    }
    printf("Sprite tests passed (%d decoded sprite entries across %d packs)\n",
           total_sprites, argc - 1);
    return 0;
}
