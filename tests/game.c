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
    tick_n(g, 110, 0);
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

    /* 5. Green snake (19): mallet stuns, then snake resumes original patrol direction */
    assert(dr_game_load_room(g, 0, 3));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    g->mallet_level = 1;
    /* Green snake at (8,5) starts with fl=2 (Right); (11,5) is solid wall */
    assert(g->tiles[5][8] == 19);
    g->px = 7; g->py = 5; g->facing_dir = 2; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, DR_KEY_FIRE);
    tick_n(g, 12, 0); /* finish mallet swing -> snake at x=9 stunned (13..14) */
    {
        int sx = (g->tiles[5][9] == 19) ? 9 : 8;
        assert(g->tiles[5][sx] == 19 && ((g->flags[5][sx] >> 3) & 0x1F) >= 12);
        tick_n(g, 56, 0); /* stun wears off -> resumes moving Right into x=10! */
        assert(g->tiles[5][10] == 19 && ((g->flags[5][10] >> 12) & 7) == 2);
    }

    /* 6. Red snake (43) & Wall-crawling Fireball (11) in Stage 5 (Angkor room 4):
     * - Fireball at (47,14) orbits around brush/walls
     * - Red snake at (24,6): hit 1 & 2 stun + trigger angry chase toward player; hit 3 kills! */
    assert(dr_game_load_room(g, 0, 4));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    g->mallet_level = 1;
    assert(g->tiles[14][47] == 11);
    g->px = 45; g->py = 14; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 15, 0);
    assert(g->tiles[14][47] == -1); /* fireball crawled off (47,14) */
    {
        int fb_found = 0, fy, fx;
        for (fy = 12; fy <= 17; ++fy)
            for (fx = 44; fx <= 50; ++fx)
                if (g->tiles[fy][fx] == 11) fb_found = 1;
        assert(fb_found == 1);
    }

    /* Red snake at (24,6) starts moving Right (2); hit from Left, then stand ABOVE at (24,3)
     * (off its horizontal route!) and verify it chases UP after stun expires! */
    assert(dr_game_load_room(g, 0, 4));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    g->mallet_level = 1;
    assert(g->tiles[6][24] == 43);
    g->px = 23; g->py = 6; g->facing_dir = 2; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, DR_KEY_FIRE);
    tick_n(g, 12, 0);
    {
        int rx0 = (g->tiles[6][25] == 43) ? 25 : 24;
        assert(g->tiles[6][rx0] == 43 && ((g->flags[6][rx0] >> 3) & 0x1F) > 0);
        /* Move player off-route to (23, 5) while snake is stunned */
        g->px = 23; g->py = 5;
        tick_n(g, 60, 0); /* stun expires -> angry chase moves snake UP from y=6 to y=5! */
        {
            int ry = -1, y, x;
            for (y = 3; y <= 6; ++y)
                for (x = 22; x <= 27; ++x)
                    if (g->tiles[y][x] == 43) ry = y;
            assert(ry == 5 || ry == 4 || ry == 3);
        }
    }
    /* Hit 2 & Hit 3 on red snake -> 2nd hit stuns again, 3rd hit kills it! */
    assert(dr_game_load_room(g, 0, 4));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    g->mallet_level = 1;
    /* Isolate snake at (24,6) facing wall (25,6) so all 3 mallet swings land on (24,6) */
    g->tiles[5][24] = 80; g->tiles[7][24] = 80; g->tiles[6][25] = 80;
    g->px = 23; g->py = 6; g->facing_dir = 2; g->move_off = 0; g->move_dir = 0;
    /* Hit 1: stuns (armor 0x10000 -> 0x08000) */
    g->flags[6][24] = (g->flags[6][24] & ~0xFF) | 4;
    g->offset[6][24] = 21;
    tick_n(g, 1, DR_KEY_FIRE); tick_n(g, 15, 0);
    assert(g->tiles[6][24] == 43 && ((g->flags[6][24] >> 3) & 0x1F) > 0);
    g->flags[6][24] = (g->flags[6][24] & ~0xFF) | 4;
    g->offset[6][24] = 21;
    /* Hit 2: stuns again (armor 0x08000 -> 0x00000) */
    tick_n(g, 1, DR_KEY_FIRE); tick_n(g, 15, 0);
    assert(g->tiles[6][24] == 43 && ((g->flags[6][24] >> 3) & 0x1F) > 0);
    g->flags[6][24] = (g->flags[6][24] & ~0xFF) | 4;
    g->offset[6][24] = 21;
    /* Hit 3: armor == 0 -> killed with smoke puff! */
    tick_n(g, 1, DR_KEY_FIRE); tick_n(g, 15, 0);
    assert(g->tiles[6][24] == -1);

    /* 7. Stage 7 (Angkor room 6, directly before Secret 1):
     * - Fireball (tile 11) at (7,31) crawls out instead of blocking boulders invisibly
     * - Clearing brush around (6..7, 30) lets boulders/diamonds fall to floor y=32
     * - Stepping on obj 26 at (12,28) locks gates (11,28) & (18,32) until red snake (14,31) dies */
    assert(dr_game_load_room(g, 0, 6));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    assert(g->tiles[31][7] == 11);
    g->px = 9; g->py = 32; g->move_off = 0; g->move_dir = 0;
    /* Clear leaves at (6,30) and (7,30) near the chest at (4,32) */
    g->tiles[30][6] = -1;
    g->tiles[30][7] = -1;
    g->wake[29][6] = 48;
    g->wake[29][7] = 48;
    tick_n(g, 60, 0);
    /* Column 7 must not have a boulder stuck floating at y=30 above an empty y=31/y=32! */
    assert(!(g->tiles[30][7] == 0 && g->tiles[31][7] == -1 && g->tiles[32][7] == -1));
    assert(g->tiles[32][6] == 0 || g->tiles[32][7] == 0 || g->tiles[32][7] == 1);

    /* Stage 7 red-snake puzzle arena at (11..18, 28..32) */
    assert(dr_game_load_room(g, 0, 6));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    assert(g->puzzle_rem[0] == 1);
    g->px = 12; g->py = 28; g->facing_dir = 2; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 110, 0);
    assert(g->puzzle_zone == 0);
    assert((((g->obj[28][11] >> 12) & 0x0F) == 0)); /* entrance gate slammed */
    assert((((g->obj[32][18] >> 12) & 0x0F) == 0)); /* exit gate closed */
    /* Drop boulder onto red snake on row 31 -> unlocks both gates! */
    {
        int sx = 14, k;
        for (k = 13; k <= 17; ++k)
            if (g->tiles[31][k] == 43) sx = k;
        g->px = 13; g->py = 31;
        g->tiles[31][sx - 1] = 80; g->tiles[31][sx + 1] = 80;
        g->tiles[30][sx] = 0; g->flags[30][sx] = 3; g->offset[30][sx] = 0; g->wake[30][sx] = 48;
    }
    tick_n(g, 10, 0);
    assert(g->puzzle_rem[0] == 0);
    assert((((g->obj[28][11] >> 12) & 0x0F) != 0));
    assert((((g->obj[32][18] >> 12) & 0x0F) != 0));

    /* Angkor Wat boss "The Great Anaconda" (w0.bin room 8) end-to-end */
    assert(dr_game_load_room(g, 0, 8));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    assert(g->boss_mode == 4 && g->boss_hp == 3 && g->boss_state == 0);
    assert(g->puzzle_str[0] == 93);
    g->hp = 99;
    g->px = 9; g->py = 5; g->facing_dir = 2; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 110, 0);
    assert(g->puzzle_zone == 0);
    assert((((g->obj[5][18] >> 12) & 0x0F) == 0)); /* exit gate slammed */
    assert(g->puzzle_msg_id == 93);
    g->px = 14; g->py = 5; g->move_off = 0; g->move_dir = 0;
    {
        int k, hits = 0;
        for (k = 0; k < 3 && g->boss_hp > 0; ++k) {
            int guard;
            for (guard = 0; guard < 800 && g->boss_state != 2; ++guard) {
                g->px = 4; g->py = 5; g->move_off = 0; g->move_dir = 0;
                if (g->boss_state == 0) g->px = 10 + 4;
                tick_n(g, 1, 0);
            }
            assert(g->boss_state == 2);
            {
                int bx = 10 + g->boss_slot * (g->boss_slot > 0 ? 3 : 2);
                g->tiles[7][bx] = 0; g->flags[7][bx] = 0; g->offset[7][bx] = 0;
            }
            tick_n(g, 1, 0);
            hits++;
            assert(g->boss_hp == 3 - hits);
            assert(g->boss_state == 3);
        }
        assert(g->boss_hp == 0);
        assert((((g->obj[5][18] >> 12) & 0x0F) == 0)); /* still closed during death */
        tick_n(g, 150, 0);
        assert(g->boss_state == 8);
        assert(g->puzzle_rem[0] == 0);
        assert((((g->obj[5][18] >> 12) & 0x0F) != 0)); /* exit gate opened */
    }
    /* Silver chest (27,6): Fire Crystal -> medallion slot 0 */
    assert(g->tiles[6][27] == 53);
    g->px = 27; g->py = 6; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 150, 0);
    assert(g->state == DR_STATE_MEDALLION);
    assert(g->medallion_slot == 0);
    assert(g->boss_gems & 1);

    /* Regression: stage-map navigation never wraps (UP/DOWN/LEFT/RIGHT only move in-direction) */
    {
        int wd, st, d;
        static const uint32_t dk[4] = { DR_KEY_UP, DR_KEY_DOWN, DR_KEY_LEFT, DR_KEY_RIGHT };
        for (wd = 0; wd < 3; ++wd) {
            const struct dr_world_map *wm = &g->stage_maps[wd];
            for (st = 0; st < wm->count; ++st) {
                for (d = 0; d < 4; ++d) {
                    const struct dr_map_node *a, *b;
                    g->state = DR_STATE_STAGE_MAP;
                    g->select_world = wd;
                    g->select_stage = st;
                    tick_n(g, 1, dk[d]);
                    tick_n(g, 1, 0);
                    a = &wm->stages[st];
                    b = &wm->stages[g->select_stage];
                    if (g->select_stage != st) {
                        assert(d == 0 ? b->gy < a->gy : d == 1 ? b->gy > a->gy :
                               d == 2 ? b->gx < a->gx : b->gx > a->gx);
                    }
                }
            }
        }
    }

    /* Regression: walking UP into a resting gem collects it instead of passing through */
    assert(dr_game_load_room(g, 0, 3));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    {
        int xx, yy, before;
        for (yy = 3; yy <= 8; ++yy)
            for (xx = 3; xx <= 7; ++xx) {
                g->tiles[yy][xx] = 80; g->obj[yy][xx] = -1;
                g->flags[yy][xx] = 0; g->offset[yy][xx] = 0;
            }
        g->tiles[5][5] = 1; g->tiles[6][5] = -1; g->tiles[7][5] = 80;
        g->wake[5][5] = 48;
        g->px = 5; g->py = 6; g->move_off = 0; g->move_dir = 0;
        before = g->gems;
        tick_n(g, 1, 0);
        tick_n(g, 12, DR_KEY_UP);
        assert(g->gems == before + 1);
    }

    /* Regression: boss crystal medallion flight ends flush and moves on after the sparkle */
    g->state = DR_STATE_MEDALLION;
    g->medallion_slot = 1;
    g->state_timer = 0;
    tick_n(g, 200, 0);
    assert(g->state == DR_STATE_WORLD_SELECT && g->select_world == 2);

    /* Angkor Room 5 (w0.bin room 5, 30x75) rising-fire escape end-to-end */
    assert(dr_game_load_room(g, 0, 5));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    assert(g->room_mode == 1 && g->fire_y == 816 && g->fire_step == 0);
    assert(g->sp_fire_wall.n_anims == 3 && g->sp_fire_statue.n_anims == 3);
    /* Step 0 -> 1: boulder rests on floor button (18, 63) */
    g->tiles[63][18] = 0; g->offset[63][18] = 0;
    tick_n(g, 1, 0);
    assert(g->fire_step == 1 && g->shake > 100);
    /* Step 1 -> 2: step onto obj==1 strip at y=53 (flood-clears x=18..22) */
    g->px = 20; g->py = 54; g->facing_dir = 1; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 4, DR_KEY_UP);
    tick_n(g, 1, 0);
    assert(g->py == 53 && g->fire_step == 2);
    assert((g->obj[53][18] & 0xFF) == 0xFF && (g->obj[53][22] & 0xFF) == 0xFF);
    /* Reach Checkpoint 1 at (19, 41) */
    g->px = 20; g->py = 41; g->facing_dir = 4; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 4, DR_KEY_LEFT);
    tick_n(g, 1, 0);
    assert(g->cp_x == 19 && g->cp_y == 41 && g->cp_fire_step == 2 && g->cp_fire_y == 816);
    /* Step onto (14, 37) -> SID 3 walks UP to (14, 36), collapses pillars, starts rising fire! */
    g->px = 14; g->py = 37; g->facing_dir = 1; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert(g->dialogue_id == 3);
    tick_n(g, 95, 0);
    assert(g->dialogue_id == -1);
    assert(g->py == 36 && g->fire_step == 3);
    assert(g->fire_statue_anim.anim == 2 && g->fire_wall_anim.anim == 0);
    assert(g->fire_y > 816 && g->shake > 10);
    /* Stay in shaft (px < 17) -> rising fire catches player, dies & restores Checkpoint 1 */
    g->lives = 5;
    tick_n(g, 160, 0);
    assert(g->px == 19 && g->py == 41 && g->fire_step == 2 && g->fire_y == 816);
    /* Second attempt: climb past y=36 (no SID 3 replay) and escape to top corridor (px >= 17) */
    g->px = 14; g->py = 37; g->facing_dir = 1; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 4, DR_KEY_UP);
    assert(g->dialogue_id == -1 && g->py == 36 && g->fire_step == 3);
    g->px = 18; g->py = 5; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1000, 0);
    assert(g->fire_y == 1704 && g->hp > 0);

    /* Regression: player fire-burn animation (o.f[1] a[3]) triggers on fire hit */
    assert(dr_game_load_room(g, 0, 6));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    assert(g->sp_player_burn.n_anims == 1);
    g->hp = 4; g->invuln_ticks = 0;
    /* Place player onto fireball at (7, 31) */
    g->px = 7; g->py = 31; g->move_off = 0; g->move_dir = 0;
    tick_n(g, 1, 0);
    assert(g->hp == 3 && g->burning == 1 && g->player_burn_anim.anim == 0);
    g->px = 9; g->py = 32;
    tick_n(g, 18, 0);
    assert(g->burning == 0);

    /* Regression 1: foreground vine (obj >= 80) contributes pixels & draws OVER player */
    assert(dr_game_load_room(g, 0, 4));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    {
        uint32_t bg_px[24 * 24], pl_px[24 * 24], vn_px[24 * 24];
        int rx, ry, vine_diff = 0, over_player_diff = 0;
        g->px = 5; g->py = 5; g->move_off = 0; g->move_dir = 0; g->invuln_ticks = 0;
        g->tiles[5][5] = -1; g->obj[5][5] = -1;
        g->cam_x = g->cam_tx = 0; g->cam_y = g->cam_ty = 0;
        g->seal_vanish = 1;
        dr_game_render(g);
        for (ry = 0; ry < 24; ++ry)
            for (rx = 0; rx < 24; ++rx)
                bg_px[ry * 24 + rx] = g->fb.pixels[(DR_VIEW_Y + 5 * 24 + ry) * DR_FB_W + 5 * 24 + rx];
        g->seal_vanish = 0;
        dr_game_render(g);
        for (ry = 0; ry < 24; ++ry)
            for (rx = 0; rx < 24; ++rx)
                pl_px[ry * 24 + rx] = g->fb.pixels[(DR_VIEW_Y + 5 * 24 + ry) * DR_FB_W + 5 * 24 + rx];
        g->obj[5][5] = 118; /* foreground vine cover frame 38 */
        dr_game_render(g);
        for (ry = 0; ry < 24; ++ry)
            for (rx = 0; rx < 24; ++rx) {
                vn_px[ry * 24 + rx] = g->fb.pixels[(DR_VIEW_Y + 5 * 24 + ry) * DR_FB_W + 5 * 24 + rx];
                if (vn_px[ry * 24 + rx] != bg_px[ry * 24 + rx]) vine_diff++;
                if (vn_px[ry * 24 + rx] != pl_px[ry * 24 + rx]) over_player_diff++;
            }
        assert(vine_diff > 50);
        assert(over_player_diff > 20);
    }

    /* Regression 2: consecutive chest SFX (3 -> 4, preemption by next chest, & end_tick release) */
    assert(dr_game_load_room(g, 0, 3));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    dr_audio_set_enabled(&g->audio, 1);
    dr_audio_stop(&g->audio);
    {
        int16_t pcm[4096];
        int loops, xx, yy;
        for (yy = 2; yy <= 8; ++yy)
            for (xx = 2; xx <= 9; ++xx) {
                g->tiles[yy][xx] = -1; g->obj[yy][xx] = -1;
                g->flags[yy][xx] = 0; g->offset[yy][xx] = 0; g->wake[yy][xx] = 0;
            }
        g->tiles[5][5] = 41; g->flags[5][5] = 5; g->obj[5][5] = 33;
        g->tiles[5][6] = 41; g->flags[5][6] = 5; g->obj[5][6] = 33;
        g->px = 5; g->py = 5; g->move_off = 0; g->move_dir = 0;
        g->last_chest_ms = 0;
        tick_n(g, 1, 0);
        assert(g->audio.current_id == 3); /* SFX_CHEST_OPEN */
        for (loops = 0; loops < 80 && g->player_anim.frame < 12; ++loops)
            tick_n(g, 1, 0);
        tick_n(g, 1, 0);
        assert(g->audio.current_id == 4); /* SFX_CHEST_REWARD (prio 30) */
        /* Finish Chest 1 celebration while SFX 4 is still active, then step onto Chest 2 */
        for (loops = 0; loops < 80 && g->player_anim.anim >= 4; ++loops)
            tick_n(g, 1, 0);
        assert(g->player_anim.anim < 4);
        assert(g->audio.current_id == 4);
        g->px = 6; g->py = 5; g->move_off = 0; g->move_dir = 0;
        tick_n(g, 1, 0);
        /* Chest 2 MUST preempt lingering SFX 4 instead of being muted! */
        assert(g->audio.current_id == 3);
        /* Render audio past MIDI end_tick -> releases current_id/current_prio */
        for (loops = 0; loops < 120 && g->audio.current_id != -1; ++loops)
            dr_audio_render(&g->audio, pcm, 2048);
        assert(g->audio.current_id == -1 && g->audio.current_prio == 0);
    }

    /* Regression 3: key-unlock anim 18 (right) & anim 17 (left) overhead key + spinning lock */
    assert(dr_game_load_room(g, 0, 2));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    {
        int xx, yy, diff_r = 0, diff_l = 0;
        uint32_t snap[24 * 36];
        for (yy = 3; yy <= 8; ++yy)
            for (xx = 2; xx <= 9; ++xx) {
                g->tiles[yy][xx] = -1; g->obj[yy][xx] = -1;
                g->flags[yy][xx] = 0; g->offset[yy][xx] = 0;
            }
        /* Lock at (5,5) id=2 (red lock obj 9), closed gate at (8,5) id=2 req=1 */
        g->tiles[5][5] = 31;
        g->obj[5][5] = (2 << 8) | 9;
        g->obj[5][8] = (((2 << 8) | 1) << 8) | 7;
        g->rkeys = 1;
        g->px = 4; g->py = 5; g->facing_dir = 2; g->move_off = 0; g->move_dir = 0;
        g->cam_x = g->cam_tx = 0; g->cam_y = g->cam_ty = 0;
        tick_n(g, 1, 0);
        assert(g->key_unlock_anim == 18 && g->player_anim.frame == 0 && g->rkeys == 1);
        /* Verify overhead key at frame 0 contributes pixels above player */
        dr_game_render(g);
        for (yy = 0; yy < 36; ++yy)
            for (xx = 0; xx < 24; ++xx)
                snap[yy * 24 + xx] = g->fb.pixels[(DR_VIEW_Y + 4 * 24 + yy) * DR_FB_W + 4 * 24 + xx];
        g->pickup_tile = -1;
        dr_game_render(g);
        for (yy = 0; yy < 36; ++yy)
            for (xx = 0; xx < 24; ++xx)
                if (snap[yy * 24 + xx] != g->fb.pixels[(DR_VIEW_Y + 4 * 24 + yy) * DR_FB_W + 4 * 24 + xx])
                    diff_r++;
        g->pickup_tile = 4;
        assert(diff_r > 15);
        /* Advance to frame 1 -> key spent, lock 0x10000 + spinning 0x20000, gate opening */
        tick_n(g, 11, 0);
        assert(g->rkeys == 0 && (g->obj[5][5] & 0x10000) != 0 && (g->obj[5][5] & 0x20000) != 0);
        tick_n(g, 15, 0);
        assert(g->key_unlock_anim == 0 && ((g->obj[5][8] >> 12) & 0x0F) == 3);

        /* Left-side key unlock (anim 17): player at (6,5), blue lock obj 8 at (5,5) */
        g->obj[5][5] = (3 << 8) | 8;
        g->obj[5][8] = (((3 << 8) | 1) << 8) | 7;
        g->bkeys = 1;
        g->px = 6; g->py = 5; g->facing_dir = 4; g->move_off = 0; g->move_dir = 0;
        tick_n(g, 1, 0);
        assert(g->key_unlock_anim == 17 && g->player_anim.frame == 0 && g->bkeys == 1);
        dr_game_render(g);
        for (yy = 0; yy < 36; ++yy)
            for (xx = 0; xx < 24; ++xx)
                snap[yy * 24 + xx] = g->fb.pixels[(DR_VIEW_Y + 4 * 24 + yy) * DR_FB_W + 6 * 24 + xx];
        g->pickup_tile = -1;
        dr_game_render(g);
        for (yy = 0; yy < 36; ++yy)
            for (xx = 0; xx < 24; ++xx)
                if (snap[yy * 24 + xx] != g->fb.pixels[(DR_VIEW_Y + 4 * 24 + yy) * DR_FB_W + 6 * 24 + xx])
                    diff_l++;
        g->pickup_tile = 5;
        assert(diff_l > 15);
        tick_n(g, 20, 0);
        assert(g->bkeys == 0 && g->key_unlock_anim == 0 && (g->obj[5][5] & 0x10000) != 0);
    }

    /* Regression 4: diagonal gem roll wakes & tips onto side cell once blocker disappears */
    assert(dr_game_load_room(g, 0, 3));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    {
        int xx, yy;
        for (yy = 2; yy <= 8; ++yy)
            for (xx = 2; xx <= 9; ++xx) {
                g->tiles[yy][xx] = 80; g->obj[yy][xx] = -1;
                g->flags[yy][xx] = 0; g->offset[yy][xx] = 0; g->wake[yy][xx] = 0;
            }
        /* Gem at (5,4) resting on boulder (5,5); left (4,4)/(4,5) walled;
         * right (6,4) open, (6,5) initially blocked by stationary wall/stone -> cleared! */
        g->tiles[4][5] = 1;  g->wake[4][5] = 48;
        g->tiles[5][5] = 0;
        g->tiles[4][6] = -1;
        g->tiles[5][6] = 30; g->offset[5][6] = 0; /* intact weak stone blocking diagonal roll */
        g->px = 3; g->py = 4; g->move_off = 0; g->move_dir = 0;
        tick_n(g, 25, 0);
        /* Gem must still be resting at (5,4) with wake drained to 0 */
        assert(g->tiles[4][5] == 1 && g->wake[4][5] == 0);
        /* Shatter weak stone at (6,5) -> disappears -> gem at (5,4) must roll diagonally into (6,5)! */
        g->offset[5][6] = 1;
        tick_n(g, 40, 0);
        assert(g->tiles[4][5] == -1 && g->tiles[5][6] == 1);
    }

    /* Regression 5: world-1 fire/ice phase driver (i.c() + i.be(), i.java:7692-7904).
     * Standing on a fire source (tile 18) starts a ce/cf cycle; crossing ce==5
     * swaps the 15/16 <-> 34/35 tile families. No state is injected. */
    assert(dr_game_load_room(g, 1, 4));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    g->px = 22;
    g->py = 5;
    g->move_off = 0;
    g->move_dir = 0;
    g->turning = 0;
    assert(g->tiles[5][22] == 18);
    {
        int xx, yy;
        int b34 = 0, b35 = 0, b15 = 0, b16 = 0;
        int a34, a35, a15, a16;
        for (yy = 0; yy < g->height; ++yy)
            for (xx = 0; xx < g->width; ++xx) {
                if (g->tiles[yy][xx] == 34) b34++;
                else if (g->tiles[yy][xx] == 35) b35++;
                else if (g->tiles[yy][xx] == 15) b15++;
                else if (g->tiles[yy][xx] == 16) b16++;
            }
        assert(b34 > 0 && b35 > 0);
        tick_n(g, 1, 0);
        assert(g->fire_phase_dir != 0);
        tick_n(g, 14, 0);
        assert(g->fire_phase >= 5);
        a34 = a35 = a15 = a16 = 0;
        for (yy = 0; yy < g->height; ++yy)
            for (xx = 0; xx < g->width; ++xx) {
                if (g->tiles[yy][xx] == 34) a34++;
                else if (g->tiles[yy][xx] == 35) a35++;
                else if (g->tiles[yy][xx] == 15) a15++;
                else if (g->tiles[yy][xx] == 16) a16++;
            }
        /* The midpoint sweep must have converted the interior 34/35 into 15/16
         * (the outermost row/column is excluded, exactly like i.java). */
        assert(a34 <= b34 && a35 <= b35);
        assert(a34 + a35 < b34 + b35);
        assert(a15 - b15 == b34 - a34);
        assert(a16 - b16 == b35 - a35);
        assert(a15 > b15 && a16 > b16);
    }

    /* Regression 6: fire-tile sprite identity + tile-37 timer framing.
     * These are the exact gen2/gen3 entries backing i.a[14/15/17/27/28/29/32]. */
    assert(g->sp_fire_flame.n_frames == 5 && g->sp_fire_flame.n_palettes == 2);
    assert(g->sp_ice_shard.n_modules == 4);
    assert(g->sp_w2_ember.n_frames == 7);
    assert(g->sp_w2_flame.n_anims == 11);
    assert(g->sp_w2_demon.n_anims == 18);
    assert(g->sp_w2_blue.n_frames == 3);
    assert(dr_game_load_room(g, 1, 5));
    g->state = DR_STATE_PLAYING;
    g->intro_steps = 0;
    {
        int xx, yy, fx = -1, fy = -1;
        int yy2, xx2, diff = 0;
        uint32_t snap37[24 * 24];
        for (yy = 0; yy < g->height && fx < 0; ++yy)
            for (xx = 0; xx < g->width; ++xx)
                if (g->tiles[yy][xx] == 37) { fx = xx; fy = yy; break; }
        assert(fx >= 0);
        g->cam_x = fx * DR_TILE_PX - 108;
        if (g->cam_x < 0) g->cam_x = 0;
        g->cam_y = fy * DR_TILE_PX - 84;
        if (g->cam_y < 0) g->cam_y = 0;
        g->offset[fy][fx] = 1; /* frame 0 */
        dr_game_render(g);
        for (yy2 = 0; yy2 < 24; ++yy2)
            for (xx2 = 0; xx2 < 24; ++xx2)
                snap37[yy2 * 24 + xx2] =
                    g->fb.pixels[(fy * 24 - g->cam_y + DR_VIEW_Y + yy2) * DR_FB_W +
                                 (fx * 24 - g->cam_x + xx2)];
        g->offset[fy][fx] = 8; /* (8-1)*3/8 = frame 2 */
        dr_game_render(g);
        for (yy2 = 0; yy2 < 24; ++yy2)
            for (xx2 = 0; xx2 < 24; ++xx2)
                if (snap37[yy2 * 24 + xx2] !=
                    g->fb.pixels[(fy * 24 - g->cam_y + DR_VIEW_Y + yy2) * DR_FB_W +
                                 (fx * 24 - g->cam_x + xx2)])
                    diff++;
        assert(diff > 10);
    }

    dr_game_free(g);
    free(g);
    printf("Game tests passed (intro/checkpoint/pause + all %d rooms across 3 worlds)\n",
           total_rooms);
    return 0;
}
