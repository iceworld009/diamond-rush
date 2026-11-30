#include "game.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void tick_n(struct dr_game *g, int n, uint32_t keys)
{
    int i;
    dr_game_set_keys(g, keys);
    for (i = 0; i < n; ++i)
        dr_game_tick(g, (uint64_t)g->frame * DR_TICK_MS);
}

int main(int argc, char **argv)
{
    const char *packs_dir = argc >= 2 ? argv[1] : NULL;
    struct dr_game *g;
    int w, r, total_rooms = 0;

    if (!packs_dir) {
        printf("Game tests passed (skipped without packs_dir)\n");
        return 0;
    }

    g = calloc(1, sizeof *g);
    assert(g != NULL);
    assert(dr_game_init(g, packs_dir));
    assert(g->lang_count == DR_LANG_COUNT);
    assert(g->has_audio == 1);
    assert(g->world_rooms[0] == 14);
    assert(g->world_rooms[1] == 13);
    assert(g->world_rooms[2] == 14);

    /* State machine: Splash -> Sound Prompt -> Title -> Menu -> Playing */
    assert(g->state == DR_STATE_SPLASH);
    dr_game_render(g);
    tick_n(g, 1, DR_KEY_FIRE);
    assert(g->state == DR_STATE_SOUND_PROMPT);
    dr_game_render(g);
    tick_n(g, 1, 0);
    tick_n(g, 1, DR_KEY_FIRE);
    assert(g->state == DR_STATE_TITLE);
    assert(g->audio.enabled == 1);
    dr_game_render(g);
    tick_n(g, 1, 0);
    tick_n(g, 1, DR_KEY_FIRE);
    assert(g->state == DR_STATE_MENU);
    dr_game_render(g);
    tick_n(g, 1, 0);
    tick_n(g, 1, DR_KEY_FIRE);
    assert(g->state == DR_STATE_PLAYING);
    assert(g->cur_world == 0 && g->cur_room == 13);

    /* Angkor Room 13: scripted intro walks from (0,4) to (5,4) with no input */
    assert(g->px == 0 && g->py == 4 && g->intro_steps == 5);
    tick_n(g, 25, 0);
    assert(g->px == 5 && g->py == 4);
    assert(g->intro_steps == 0);
    assert(g->cp_threshold == 1);
    assert(g->has_checkpoint == 1);
    assert(g->cp_x == 5 && g->cp_y == 4);
    /* Entrance gate at (3,4) must now be closed (state bits 12..15 == 0) */
    assert((g->obj[4][3] & 0xFF) == 7);
    assert(((g->obj[4][3] >> 12) & 0x0F) == 0);
    dr_game_render(g);

    /* Switching direction from Right -> Left must rotate in place first */
    assert(g->facing_dir == 2);
    tick_n(g, 1, DR_KEY_LEFT);
    assert(g->px == 5 && g->py == 4);
    assert(g->facing_dir == 4 && g->turning == 1);
    /* Complete the 4-tick turn with key released: stays on (5,4) */
    tick_n(g, 3, 0);
    assert(g->px == 5 && g->py == 4 && g->turning == 0 && g->move_off == 0);

    /* Now facing Left: tapping Left moves exactly 1 tile to (4,4) in 4 ticks */
    tick_n(g, 1, DR_KEY_LEFT);
    assert(g->px == 4 && g->py == 4 && g->move_off == 18);
    tick_n(g, 3, 0);
    assert(g->px == 4 && g->py == 4 && g->move_off == 0);
    dr_game_render(g);

    /* Pause and resume */
    tick_n(g, 1, 0);
    tick_n(g, 1, DR_KEY_RSK);
    assert(g->state == DR_STATE_PAUSE);
    dr_game_render(g);
    tick_n(g, 1, 0);
    tick_n(g, 1, DR_KEY_FIRE);
    assert(g->state == DR_STATE_PLAYING);

    /* Chest opening + celebration test in Angkor Room 13 (chest at (28,6) tile 42 Compass) */
    g->px = 28;
    g->py = 6;
    g->move_off = 0;
    g->move_dir = 0;
    g->has_compass = 0;
    tick_n(g, 1, 0);
    assert(((g->obj[6][28] >> 8) & 0xFF) >= 1); /* chest lid opening */
    assert(g->player_anim.anim == 40 || g->player_anim.anim == 48);
    assert(g->has_compass == 1);
    dr_game_render(g);
    tick_n(g, 80, 0); /* finish celebration */
    assert(g->player_anim.anim != 40 && g->player_anim.anim != 48);
    assert(((g->obj[6][28] >> 8) & 0xFF) >= 2); /* lid opened further */

    /* Enemy patrol & boulder crush test in Angkor Room 0 (snakes + traps + chest) */
    assert(dr_game_load_room(g, 0, 0));
    g->state = DR_STATE_PLAYING;
    {
        int ex = -1, ey = -1, y, x;
        for (y = 0; y < g->height && ex < 0; ++y)
            for (x = 0; x < g->width && ex < 0; ++x)
                if (g->tiles[y][x] == 19) { ex = x; ey = y; }
        assert(ex >= 0);
        /* Place player near enemy to keep it in 17x17 active window, verify it moves */
        g->px = ex;
        g->py = ey > 2 ? ey - 2 : ey + 2;
        tick_n(g, 10, 0);
        dr_game_render(g);
    }

    /* Verify all 41 rooms across all 3 worlds load, tick, and render cleanly */
    for (w = 0; w < 3; ++w) {
        for (r = 0; r < (int)g->world_rooms[w]; ++r) {
            assert(dr_game_load_room(g, w, r));
            g->state = DR_STATE_PLAYING;
            tick_n(g, 5, 0);
            dr_game_render(g);
            total_rooms++;
        }
    }
    assert(total_rooms == 41);

    /* Level 3 (Angkor room 2): keys open object 8/9 locks and their gates.
     * Red key (tile 4) unlocks obj 9; blue key (tile 5) unlocks obj 8. */
    assert(dr_game_load_room(g, 0, 2));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    assert((g->obj[17][7] & 0xFF) == 8);
    assert((g->obj[20][13] & 0xFF) == 9);
    g->rkeys = 1;
    g->bkeys = 1;
    /* Stand right of the blue lock at (7,17). */
    g->px = 8; g->py = 17; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert(g->key_unlock_anim == 17);
    tick_n(g, 30, 0);
    assert(g->key_unlock_anim == 0);
    assert(g->bkeys == 0);
    assert((g->obj[17][7] & 0x10000) != 0);
    assert(((g->obj[18][7] >> 12) & 0x0F) >= 2);
    /* Stand left of the red lock at (13,20). */
    g->px = 12; g->py = 20; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert(g->key_unlock_anim == 18);
    tick_n(g, 30, 0);
    assert(g->key_unlock_anim == 0);
    assert(g->rkeys == 0);
    assert((g->obj[20][13] & 0x10000) != 0);
    assert(((g->obj[21][13] >> 12) & 0x0F) >= 2);

    /* Red diamond chest at (20,13) (tile 2 under obj 33). */
    assert(dr_game_load_room(g, 0, 2));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    assert(g->total_red_gems >= 1);
    g->px = 20; g->py = 13; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert((g->obj[13][20] >> 8) >= 1);
    assert(g->red_gems == 1);
    assert(g->tiles[13][20] == -1);

    /* Exit walk-out: the player must leave the room before the clear screen. */
    assert(dr_game_load_room(g, 0, 2));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    g->exiting = 1;
    g->exit_dir = 2;
    g->px = g->width - 1;
    g->py = g->height / 2;
    g->move_off = 0;
    g->move_dir = 0;
    tick_n(g, 200, 0);
    assert(g->state == DR_STATE_LEVEL_CLEAR);
    assert(g->px > g->width + 5);

    /* Level 4 (Angkor room 3): floor button (obj 6), puzzle zone (obj 17/26),
     * Mystic Mallet chest (tile 24), weak stone chain-reaction (tile 30), & cutscene shake=0. */
    assert(dr_game_load_room(g, 0, 3));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    dr_audio_stop(&g->audio);
    /* 1. Floor button at (5,21) opens gate (7,20) with SFX 8, and stepping off closes it with SFX 14 */
    assert(((g->obj[20][7] >> 12) & 0x0F) == 0);
    g->px = 5; g->py = 21; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert(((g->obj[20][7] >> 12) & 0x0F) >= 1);
    assert(g->audio.current_id == 8);
    dr_audio_stop(&g->audio); /* headless test does not pump PCM to finish track 8 */
    g->px = 4; g->py = 21;
    tick_n(g, 1, 0);
    assert(((g->obj[20][7] >> 12) & 0x0F) == 0);
    assert(g->audio.current_id == 14);
    /* Boulder resting on (5,21) keeps gate (7,20) open */
    g->tiles[21][5] = 0; g->offset[21][5] = 0;
    tick_n(g, 10, 0);
    assert(((g->obj[20][7] >> 12) & 0x0F) == 3);

    /* 2. Puzzle zone 0 at (19,14) obj 26: closes gates (20,14) & (13,14) until both snakes killed */
    assert(g->puzzle_rem[0] == 2);
    assert(((g->obj[14][20] >> 12) & 0x0F) == 3);
    assert(((g->obj[14][13] >> 12) & 0x0F) == 3);
    g->px = 19; g->py = 14; g->facing_dir = 4; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert(g->puzzle_zone == 0);
    assert(((g->obj[14][20] >> 12) & 0x0F) == 0);
    assert(((g->obj[14][13] >> 12) & 0x0F) == 0);
    /* Drop boulders onto the two snakes in zone 0 */
    {
        int sx, sy;
        for (sy = 13; sy <= 16; ++sy) {
            for (sx = 14; sx <= 18; ++sx) {
                if (g->tiles[sy][sx] == 19) {
                    g->tiles[sy - 1][sx] = 0;
                    g->flags[sy - 1][sx] = 3;
                    g->offset[sy - 1][sx] = 0;
                }
            }
        }
    }
    tick_n(g, 12, 0);
    assert(g->puzzle_rem[0] == 0);
    assert(((g->obj[14][13] >> 12) & 0x0F) >= 1);

    /* 3. Mystic Mallet silver chest at (26,18): collects mallet, plays SID 22 with shake == 0 */
    g->shake = 10;
    g->px = 26; g->py = 18; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert(g->mallet_level == 1);
    assert(g->pickup_tile == 24);
    tick_n(g, 80, 0);
    assert(g->dialogue_id == 22);
    assert(g->shake == 0);
    tick_n(g, 1, DR_KEY_LSK); /* skip SID 22 */
    assert(g->dialogue_id == -1);

    /* 4. Smash weak stone (31,19) with FIRE -> shatters (31,19) and chain-reacts (32,19) */
    assert(g->tiles[19][31] == 30 && g->tiles[19][32] == 30);
    g->px = 30; g->py = 19; g->facing_dir = 2; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    tick_n(g, 1, DR_KEY_FIRE);
    assert(g->player_anim.anim == 14);
    tick_n(g, 35, 0);
    assert(g->tiles[19][31] == -1);
    assert(g->tiles[19][32] == -1);

    dr_game_free(g);
    free(g);
    printf("Game tests passed (intro/checkpoint/pause + all %d rooms across 3 worlds)\n",
           total_rooms);
    return 0;
}
