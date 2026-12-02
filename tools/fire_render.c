#include "game.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    int world = atoi(argv[1]), room = atoi(argv[2]);
    int px = atoi(argv[3]), py = atoi(argv[4]);
    int fire_y = atoi(argv[5]), step = atoi(argv[6]);
    const char *out = argv[7];
    struct dr_game *g = calloc(1, sizeof *g);
    FILE *f;
    int x, y;

    if (!dr_game_init(g, "build/packs")) return 1;
    if (!dr_game_load_room(g, world, room)) return 2;
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    g->px = px; g->py = py;
    g->move_off = 0; g->move_dir = 0; g->turning = 0;
    g->cam_x = g->cam_tx = px * 24 - 108;
    g->cam_y = g->cam_ty = py * 24 - 120;
    if (g->cam_x < 0) g->cam_x = g->cam_tx = 0;
    if (g->cam_y < 0) g->cam_y = g->cam_ty = 0;
    g->fire_y = fire_y;
    g->fire_step = step;
    g->frame = 200;
    g->shake = 60;
    dr_anim_set(&g->fire_statue_anim, 2);
    dr_anim_set(&g->fire_wall_anim, 2);
    dr_anim_set(&g->player_anim, 1);

    dr_game_render(g);

    f = fopen(out, "wb");
    if (!f) return 3;
    fprintf(f, "P6\n%d %d\n255\n", DR_FB_W, DR_FB_H);
    for (y = 0; y < DR_FB_H; ++y)
        for (x = 0; x < DR_FB_W; ++x) {
            uint32_t p = g->fb.pixels[y * DR_FB_W + x];
            unsigned char rgb[3];
            rgb[0] = (unsigned char)((p >> 16) & 255);
            rgb[1] = (unsigned char)((p >> 8) & 255);
            rgb[2] = (unsigned char)(p & 255);
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
    printf("wrote %s (mode=%d fire_y=%d)\n", out, g->room_mode, g->fire_y);
    return 0;
}
