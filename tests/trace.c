#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void save_ppm(const struct dr_fb *fb, const char *path)
{
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", DR_FB_W, DR_FB_H);
    for (i = 0; i < DR_FB_W * DR_FB_H; ++i) {
        uint32_t p = fb->pixels[i];
        uint8_t rgb[3];
        rgb[0] = (uint8_t)((p >> 16) & 255);
        rgb[1] = (uint8_t)((p >> 8) & 255);
        rgb[2] = (uint8_t)(p & 255);
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void run_script(struct dr_game *g, const char *script_path,
                       const char *out_dir)
{
    FILE *f = fopen(script_path, "r");
    char line[128], path[256];
    int tick = 0;
    if (!f) {
        fprintf(stderr, "Cannot open script %s\n", script_path);
        return;
    }
    while (fgets(line, sizeof line, f)) {
        char cmd[32];
        int count = 0;
        if (sscanf(line, "%31s %d", cmd, &count) < 1)
            continue;
        if (strcmp(cmd, "SKIP_DIALOGUE") == 0) {
            int guard;
            for (guard = 0; guard < 20; ++guard) {
                uint32_t dk = (g->dialogue_id >= 0 && (guard & 1) == 0) ? DR_KEY_LSK : 0;
                dr_game_set_keys(g, dk);
                dr_game_tick(g, (uint64_t)tick * DR_TICK_MS);
                dr_game_render(g);
                tick++;
                if (g->dialogue_id < 0 && guard >= 3) break;
            }
            continue;
        }
        if (strcmp(cmd, "SNAP") == 0) {
            snprintf(path, sizeof path, "%s/snap_%03d.ppm", out_dir, count);
            dr_game_render(g);
            save_ppm(&g->fb, path);
            printf("SNAP %03d state=%d pos=(%d,%d) gems=%d red=%d lives=%d cam=(%d,%d)\n",
                   count, (int)g->state, g->px, g->py, g->gems, g->red_gems,
                   g->lives, g->cam_x, g->cam_y);
            continue;
        }
        {
            uint32_t k = 0;
            int i;
            if (strcmp(cmd, "UP") == 0) k = DR_KEY_UP;
            else if (strcmp(cmd, "DOWN") == 0) k = DR_KEY_DOWN;
            else if (strcmp(cmd, "LEFT") == 0) k = DR_KEY_LEFT;
            else if (strcmp(cmd, "RIGHT") == 0) k = DR_KEY_RIGHT;
            else if (strcmp(cmd, "FIRE") == 0) k = DR_KEY_FIRE;
            else if (strcmp(cmd, "LSK") == 0) k = DR_KEY_LSK;
            for (i = 0; i < count; ++i) {
                dr_game_set_keys(g, k);
                dr_game_tick(g, (uint64_t)tick * DR_TICK_MS);
                dr_game_render(g);
                tick++;
            }
        }
    }
    fclose(f);
    printf("FINAL ticks=%d state=%d pos=(%d,%d) gems=%d red=%d lives=%d cam=(%d,%d)\n",
           tick, (int)g->state, g->px, g->py, g->gems, g->red_gems,
           g->lives, g->cam_x, g->cam_y);
}

int main(int argc, char **argv)
{
    const char *packs_dir = argc > 1 ? argv[1] : "build/packs";
    const char *out_dir = argc > 2 ? argv[2] : "build/c_trace";
    const char *script_path = argc > 3 ? argv[3] : NULL;
    struct dr_game *g = calloc(1, sizeof *g);
    uint32_t keys = 0;
    int t;
    char path[256];

    if (!g || !dr_game_init(g, packs_dir)) {
        fprintf(stderr, "init failed\n");
        return 1;
    }

    if (script_path) {
        /* Capture Title & Menu screens first, then enter Room 13 and run script */
        g->state = DR_STATE_TITLE;
        g->frame = 12;
        dr_game_render(g);
        snprintf(path, sizeof path, "%s/title.ppm", out_dir);
        save_ppm(&g->fb, path);

        g->state = DR_STATE_MENU;
        dr_game_render(g);
        snprintf(path, sizeof path, "%s/menu.ppm", out_dir);
        save_ppm(&g->fb, path);

        g->state = DR_STATE_WORLD_SELECT;
        dr_game_render(g);
        snprintf(path, sizeof path, "%s/world_map.ppm", out_dir);
        save_ppm(&g->fb, path);

        g->state = DR_STATE_STAGE_MAP;
        dr_game_render(g);
        snprintf(path, sizeof path, "%s/stage_map.ppm", out_dir);
        save_ppm(&g->fb, path);

        if (!dr_game_load_room(g, 0, 13)) {
            fprintf(stderr, "load_room failed\n");
            return 1;
        }
        g->state = DR_STATE_PLAYING;
        run_script(g, script_path, out_dir);
        dr_game_free(g);
        free(g);
        return 0;
    }

    if (!dr_game_load_room(g, 0, 13)) {
        fprintf(stderr, "load_room failed\n");
        return 1;
    }
    g->state = DR_STATE_PLAYING;

    for (t = 0; t <= 62; ++t) {
        if (t == 25) keys |= DR_KEY_LEFT;
        if (t == 26) keys &= ~DR_KEY_LEFT;
        if (t == 31) keys |= DR_KEY_LEFT;
        if (t == 32) keys |= DR_KEY_FIRE;
        if (t == 33) keys &= ~DR_KEY_FIRE;
        if (t == 47) {
            keys &= ~DR_KEY_LEFT;
            keys |= DR_KEY_RIGHT;
        }
        if (t == 53) keys |= DR_KEY_FIRE;
        if (t == 54) keys &= ~DR_KEY_FIRE;
        if (t == 57) keys &= ~DR_KEY_RIGHT;

        dr_game_set_keys(g, keys);
        dr_game_tick(g, (uint64_t)t * DR_TICK_MS);
        dr_game_render(g);

        printf("T%02d pos=(%d,%d) aR=%2d k=%d face=%d turn=%d anim=%2d(f=%d,t=%d) cam=(%d,%d)\n",
               t, g->px, g->py, g->move_off, g->move_dir, g->facing_dir,
               g->turning, g->player_anim.anim, g->player_anim.frame,
               g->player_anim.timer, g->cam_x, g->cam_y);

        if (t == 0 || t == 24 || t == 25 || t == 32 || t == 36 || t == 48) {
            snprintf(path, sizeof path, "%s/t%02d.ppm", out_dir, t);
            save_ppm(&g->fb, path);
        }
    }

    dr_game_free(g);
    free(g);
    return 0;
}
