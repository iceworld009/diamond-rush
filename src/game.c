#include "game.h"
#include "checkpoint.h"
#include "pack.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Direction lookup table from i.java:17480 (1=Up, 2=Right, 3=Down, 4=Left).
 * g[dir] points BACK toward the previous tile for interpolation (aR * g[dir]).
 * Forward step is dx = -g[dir], dy = -g[dir + 8]. */
static const int8_t DIR_G[16] = {
    0, 0, -1, 0, 1, 0, 0, 0,
    0, 1,  0, -1, 0, 0, 0, 0
};

/* Exact 1:1 Sound IDs from h.class / i.java (this.C(id)) */
enum {
    SFX_SLIDE        = 0,  /* ice slide / menu toggle (i.java:7698, 1810) */
    SFX_GATE         = 1,  /* gate slam / puzzle lock (i.java:11662, 12697) */
    SFX_DEATH        = 2,  /* player death / retry (i.java:7441, 8682) */
    SFX_CHEST_OPEN   = 3,  /* chest lid opening (i.java:13936) */
    SFX_CHEST_REWARD = 4,  /* chest reward fanfare (i.java:8795) */
    SFX_HURT         = 5,  /* player hurt (i.java:563) */
    SFX_SMASH        = 6,  /* hammer smash (i.java:7583) */
    SFX_SWITCH       = 7,  /* floor plate / switch (i.java:12624) */
    SFX_ROCK_PUSH    = 8,  /* boulder / trap (i.java:8652, 11698) */
    SFX_CHECKPT      = 9,  /* checkpoint activated (i.java:7920) */
    SFX_CRUSH        = 10, /* enemy crushed / explosion (i.java:13161) */
    SFX_FUSE         = 11, /* tile 30 triggered (i.java:7559, 7749, 12511) */
    /* NOTE: diamond / item pickups play NO sound in the original
     * (i.java:14441 r() and 12719 bQ() never call C()). */
    SFX_BOULDER      = 14, /* boulder landing thud (i.java:14342) */
    MUS_CLEAR        = 15, /* stage clear / ending fanfare (i.java:734) */
    MUS_WORLD_BASE   = 16, /* 16=Angkor, 17=Bavaria, 18=Tibet (i.java:1666) */
    MUS_TITLE        = 19, /* title / main menu music (i.java:7518) */
    MUS_GAME_OVER    = 20  /* game over music */
};

static uint8_t *read_file_all(const char *path, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    long end;
    uint8_t *buf;
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (end = ftell(f)) <= 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = malloc((size_t)end);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)end, f) != (size_t)end) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_size = (size_t)end;
    return buf;
}

static int load_pack_sprite(const char *dir, const char *file, size_t entry,
                            struct dr_sprite *sp)
{
    char path[640];
    size_t sz = 0;
    uint8_t *data;
    int ok;
    snprintf(path, sizeof path, "%s/%s", dir, file);
    data = read_file_all(path, &sz);
    if (!data)
        return 0;
    ok = dr_sprite_load_pack(sp, data, sz, entry);
    free(data);
    return ok;
}

static void load_stage_map(const char *dir, const char *filename,
                           struct dr_world_map *out)
{
    char path[640];
    size_t sz = 0, pos = 3;
    uint8_t *raw;
    int n_nodes, i;
    memset(out, 0, sizeof *out);
    snprintf(path, sizeof path, "%s/%s", dir, filename);
    raw = read_file_all(path, &sz);
    if (!raw || sz < 4) {
        free(raw);
        return;
    }
    n_nodes = raw[2];
    for (i = 0; i < n_nodes && pos + 5 <= sz; ++i) {
        int gx = raw[pos++];
        int gy = raw[pos++];
        int kind = raw[pos++];
        int room_id = raw[pos++];
        int n_nb = raw[pos++];
        int k;
        if (pos + (size_t)n_nb * 2 > sz) break;
        if (out->count < 24) {
            struct dr_map_node *nd = &out->stages[out->count++];
            nd->gx = gx;
            nd->gy = gy;
            nd->kind = kind;
            nd->room_id = room_id;
            nd->n_nbs = n_nb < 6 ? n_nb : 6;
            for (k = 0; k < n_nb; ++k) {
                int nx = raw[pos++];
                int ny = raw[pos++];
                if (k < 6) {
                    nd->nbs[k][0] = nx;
                    nd->nbs[k][1] = ny;
                }
            }
        } else {
            pos += (size_t)n_nb * 2;
        }
    }
    free(raw);
}

static int load_pack_img(const char *dir, const char *file, size_t entry,
                         struct dr_img *img)
{
    char path[640];
    size_t sz = 0;
    uint8_t *data;
    int ok;
    snprintf(path, sizeof path, "%s/%s", dir, file);
    data = read_file_all(path, &sz);
    if (!data)
        return 0;
    ok = dr_img_load_pack(img, data, sz, entry);
    free(data);
    return ok;
}

static int load_world_gfx(struct dr_game *g, int world)
{
    char file[16];
    if (world < 0 || world > 2)
        return 0;
    if (g->loaded_world_gfx == world)
        return 1;
    dr_sprite_free(&g->sp_boulder);
    dr_sprite_free(&g->sp_leaves);
    dr_sprite_free(&g->sp_terrain);
    dr_sprite_free(&g->sp_bg);
    snprintf(file, sizeof file, "%d.f", world);
    if (!load_pack_sprite(g->packs_dir, file, 0, &g->sp_boulder) ||
        !load_pack_sprite(g->packs_dir, file, 1, &g->sp_leaves) ||
        !load_pack_sprite(g->packs_dir, file, 2, &g->sp_terrain) ||
        !load_pack_sprite(g->packs_dir, file, 3, &g->sp_bg))
        return 0;
    if (g->sp_gate.n_palettes > world)
        g->sp_gate.cur_palette = world;
    if (g->sp_explosion.n_palettes > 1)
        g->sp_explosion.cur_palette = (world == 2) ? 1 : 0;
    dr_sprite_free(&g->sp_statue);
    if (world == 0)
        load_pack_sprite(g->packs_dir, "gen0.f", 4, &g->sp_statue);
    else if (world == 1)
        load_pack_sprite(g->packs_dir, "gen2.f", 1, &g->sp_statue);
    g->loaded_world_gfx = world;
    return 1;
}

static int load_lang(struct dr_game *g, const char *dir)
{
    char path[640];
    size_t sz = 0, entry_sz = 0, pos = 0;
    uint8_t *raw;
    const uint8_t *entry = NULL;
    struct dr_pack pk;
    int n = 0;
    snprintf(path, sizeof path, "%s/lang.f", dir);
    raw = read_file_all(path, &sz);
    if (!raw)
        return 0;
    if (!dr_pack_open(&pk, raw, sz) || !dr_pack_entry(&pk, 0, &entry, &entry_sz)) {
        free(raw);
        return 0;
    }
    g->lang_buf = malloc(entry_sz + 1);
    if (!g->lang_buf) {
        free(raw);
        return 0;
    }
    memcpy(g->lang_buf, entry, entry_sz);
    g->lang_buf[entry_sz] = 0;
    free(raw);
    while (pos < entry_sz && n < DR_LANG_COUNT) {
        g->lang[n++] = (const char *)(g->lang_buf + pos);
        while (pos < entry_sz && g->lang_buf[pos] != 0)
            ++pos;
        ++pos;
    }
    g->lang_count = n;
    return n > 0;
}

static const char *lang_str(const struct dr_game *g, int idx, const char *fallback)
{
    if (idx >= 0 && idx < g->lang_count && g->lang[idx] && g->lang[idx][0])
        return g->lang[idx];
    return fallback;
}

static void play_sfx(struct dr_game *g, int id, uint64_t now_ms)
{
    if (g->has_audio)
        dr_audio_play(&g->audio, id, now_ms);
}

/* i.java:8601 d(x, y, anim): particle ring buffer drawing cm.f[7] anim `anim`.
 * Anims: 0 red gem, 1 blue key / enemy kill, 2 red key, 3 diamond, 4 heart, 5 misc. */
static void spawn_fx(struct dr_game *g, int x, int y, int anim)
{
    struct dr_fx *f = &g->fx[g->fx_head & (DR_MAX_FX - 1)];
    if (anim < 0)
        return;
    g->fx_head = (g->fx_head + 1) & (DR_MAX_FX - 1);
    f->active = 1;
    f->x = x;
    f->y = y;
    f->frame = 0;
    f->anim = anim;
}

static void wake_cell(struct dr_game *g, int x, int y, int8_t val)
{
    if (x >= 0 && x < g->width && y >= 0 && y < g->height) {
        if (g->wake[y][x] < val)
            g->wake[y][x] = val;
    }
}

static void wake_around(struct dr_game *g, int x, int y)
{
    int dy, dx;
    for (dy = -2; dy <= 2; ++dy)
        for (dx = -2; dx <= 2; ++dx)
            wake_cell(g, x + dx, y + dy, 48);
}

static int is_falling_kind(int8_t t)
{
    return t == 0 || t == 1 || t == 8 || t == 9 || t == 47;
}

static int is_rounded(const struct dr_game *g, int x, int y)
{
    int8_t t;
    if (x < 0 || x >= g->width || y < 0 || y >= g->height)
        return 0;
    t = g->tiles[y][x];
    return t == 0 || t == 1 || t == 8 || t == 9;
}

static int is_gate_closed(const struct dr_game *g, int x, int y)
{
    int32_t o;
    int state;
    if (x < 0 || x >= g->width || y < 0 || y >= g->height)
        return 0;
    o = g->obj[y][x];
    if ((o & 0xFF) != 7)
        return 0;
    state = ((o >> 8) & 0xF0) >> 4;
    return state == 0;
}

static int cell_free_for_rock(const struct dr_game *g, int x, int y)
{
    int okind;
    if (x < 0 || x >= g->width || y < 0 || y >= g->height)
        return 0;
    if (g->tiles[y][x] != -1)
        return 0;
    okind = g->obj[y][x] & 0xFF;
    if (okind == 14 || okind == 33 || okind == 5 || okind == 28)
        return 0;
    if (is_gate_closed(g, x, y))
        return 0;
    return 1;
}

static void save_checkpoint(struct dr_game *g)
{
    int y;
    for (y = 0; y < g->height; ++y) {
        memcpy(g->cp_tiles[y], g->tiles[y], (size_t)g->width);
        memcpy(g->cp_obj[y], g->obj[y], (size_t)g->width * sizeof(int32_t));
        memcpy(g->cp_flags[y], g->flags[y], (size_t)g->width * sizeof(int32_t));
    }
    g->cp_x = g->px;
    g->cp_y = g->py;
    g->cp_gems = g->gems;
    g->cp_red_gems = g->red_gems;
    g->cp_rkeys = g->rkeys;
    g->cp_bkeys = g->bkeys;
    g->cp_lock_gems = g->lock_gems;
    g->cp_mallet_level = g->mallet_level;
    g->cp_puzzle_zone = g->puzzle_zone;
    memcpy(g->cp_puzzle_rem, g->puzzle_rem, sizeof g->cp_puzzle_rem);
    g->cp_fire_y = g->fire_y;
    g->cp_fire_step = g->fire_step;
    g->has_checkpoint = 1;
}

/* i.java:2996-3000, 2630-2638: Angkor Room 5 rising-fire escape init */
static void fire_escape_reset(struct dr_game *g)
{
    g->room_mode = 0;
    g->fire_y = 0;
    g->fire_step = 0;
    g->fire_phase = 0;
    g->fire_phase_dir = 0;
    if (g->cur_world != 0 || g->cur_room != 5)
        return;
    g->room_mode = 1;
    g->fire_y = 816;
    g->fire_step = 0;
    dr_anim_init(&g->fire_wall_anim, &g->sp_fire_wall, 0, 0, NULL);
    dr_anim_set(&g->fire_wall_anim, 2);
    dr_anim_init(&g->fire_statue_anim, &g->sp_fire_statue, 0, 0, NULL);
    dr_anim_set(&g->fire_statue_anim, 0);
}

/* i.java:3007-3020 / bx(): Angkor Wat boss arena init (w0.bin room 8) */
static void boss_reset(struct dr_game *g)
{
    int x, y;
    g->boss_mode = 0;
    g->boss_state = 0;
    g->boss_prev_state = 0;
    g->boss_timer = 0;
    g->boss_sub = 0;
    g->boss_hp = 0;
    g->boss_slot = 0;
    g->boss_breath_on = 0;
    g->boss_hit_player = 0;
    g->boss_skip_tick = 0;
    g->boss_block_x = -1;
    g->boss_block_y = -1;
    if (g->cur_world != 0 || g->cur_room != 8)
        return;
    for (y = 0; y < g->height; ++y)
        for (x = 0; x < g->width; ++x)
            if (g->tiles[y][x] == 50)
                g->tiles[y][x] = -1;
    g->boss_mode = 4;
    g->boss_hp = 3;
    dr_anim_init(&g->boss_anim, &g->sp_boss, 0, 0, NULL);
    dr_anim_set(&g->boss_anim, 0);
    dr_anim_init(&g->boss_breath_anim, &g->sp_trap_jet, 0, 0, NULL);
    dr_anim_set(&g->boss_breath_anim, 2);
}

static int boss_gx(const struct dr_game *g)
{
    return 10 + g->boss_slot * (2 + (g->boss_slot > 0 ? 1 : 0));
}

/* i.java:5469-5523 au(): boss world Y per state */
static int boss_wy(const struct dr_game *g)
{
    int n;
    switch (g->boss_state) {
    case 1:  n = g->boss_timer; break;
    case 2: case 3: case 7: n = 40; break;
    case 4:  n = 40 - (g->boss_timer << 2); break;
    case 5:  n = 15; break;
    case 9: case 10: case 11: n = 15 + g->boss_timer * 18; break;
    default: n = -1000; break;
    }
    return 256 - n;
}

static int boss_oy(const struct dr_game *g)
{
    const struct dr_sprite *sp = &g->sp_boss;
    int a = g->boss_anim.anim;
    if (!sp->n_anims || a < 0 || a >= sp->n_anims || !sp->aframes)
        return 0;
    return (int8_t)sp->aframes[(sp->anim_first[a] + g->boss_anim.frame) * 5 + 3];
}

/* i.java:9585-9592 h() */
static int boss_top_tile(const struct dr_game *g)
{
    return (boss_wy(g) - 40 - boss_oy(g)) / 24;
}

static void snap_camera(struct dr_game *g)
{
    int max_x = g->width * DR_TILE_PX - DR_FB_W;
    int max_y = g->height * DR_TILE_PX - DR_VIEW_H;
    int cx = g->px * DR_TILE_PX - 108;
    int cy = g->py * DR_TILE_PX - 108;
    if (max_x < 0) max_x = 0;
    if (max_y < 0) max_y = 0;
    if (cx < 0) cx = 0;
    if (cx > max_x) cx = max_x;
    if (cy < 0) cy = 0;
    if (cy > max_y) cy = max_y;
    g->cam_x = g->cam_tx = cx;
    g->cam_y = g->cam_ty = cy;
}

static void update_camera(struct dr_game *g)
{
    int max_x = g->width * DR_TILE_PX - DR_FB_W;
    int max_y = g->height * DR_TILE_PX - DR_VIEW_H;
    int dir = g->turning ? 0 : g->move_dir;
    int px = g->px * DR_TILE_PX + g->move_off * DIR_G[dir];
    int py = g->py * DR_TILE_PX + g->move_off * DIR_G[dir + 8] + DR_VIEW_Y;
    if (max_x < 0) max_x = 0;
    if (max_y < 0) max_y = 0;

    /* i.java:7985-7990: `ak` keeps the camera parked at the cutscene's final
     * position until the player actually starts moving. */
    if (g->cam_freeze) {
        if (g->move_dir != 0)
            g->cam_freeze = 0;
        else
            return;
    }

    if (px < g->cam_tx + 96) {
        g->cam_tx = (g->cam_tx - 96 + px) >> 1;
        if (g->cam_tx < 0) g->cam_tx = 0;
    } else if (px > g->cam_tx + 120) {
        g->cam_tx = (g->cam_tx - 120 + px) >> 1;
        if (g->cam_tx > max_x) g->cam_tx = max_x;
    }
    if (py < g->cam_ty + 96) {
        g->cam_ty = (g->cam_ty - 96 + py) >> 1;
        if (g->cam_ty < 0) g->cam_ty = 0;
    } else if (py > g->cam_ty + 160) {
        g->cam_ty = (g->cam_ty - 160 + py) >> 1;
        if (g->cam_ty > max_y) g->cam_ty = max_y;
    }
    g->cam_x = g->cam_tx;
    g->cam_y = g->cam_ty;
    if (g->cam_x < 0) g->cam_x = 0;
    if (g->cam_x > max_x) g->cam_x = max_x;
    if (g->cam_y < 0) g->cam_y = 0;
    if (g->cam_y > max_y) g->cam_y = max_y;
}

static int start_cutscene(struct dr_game *g, int sid);

void dr_game_restore_checkpoint(struct dr_game *g)
{
    int y, x;
    if (!g->has_checkpoint)
        return;
    /* Tutorial Room 13 forced-reset cleanup (cg() i.java:14031-14046) */
    if (g->cur_world == 0 && g->cur_room == 13) {
        if (g->tut_reset_mode == 13) {
            g->cp_obj[7][37] = -1;
            g->cp_obj[5][39] = -1;
        } else if (g->tut_reset_mode == 16) {
            g->cp_obj[7][46] = -1;
            g->cp_obj[7][50] = -1;
        }
    }
    for (y = 0; y < g->height; ++y) {
        memcpy(g->tiles[y], g->cp_tiles[y], (size_t)g->width);
        memcpy(g->obj[y], g->cp_obj[y], (size_t)g->width * sizeof(int32_t));
        memcpy(g->flags[y], g->cp_flags[y], (size_t)g->width * sizeof(int32_t));
        memset(g->offset[y], 0, (size_t)g->width);
        for (x = 0; x < g->width; ++x)
            g->wake[y][x] = is_falling_kind(g->tiles[y][x]) ? 48 : 0;
    }
    g->px = g->cp_x;
    g->py = g->cp_y;
    g->gems = g->cp_gems;
    g->red_gems = g->cp_red_gems;
    g->rkeys = g->cp_rkeys;
    g->bkeys = g->cp_bkeys;
    g->lock_gems = g->cp_lock_gems;
    g->mallet_level = g->cp_mallet_level;
    g->mallet_hit_done = 0;
    g->puzzle_zone = g->cp_puzzle_zone;
    memcpy(g->puzzle_rem, g->cp_puzzle_rem, sizeof g->puzzle_rem);
    g->puzzle_cam_state = 0;
    g->puzzle_cam_timer = 0;
    g->puzzle_msg_id = -1;
    g->puzzle_msg_ticks = 0;
    g->move_off = 0;
    g->move_dir = 0;
    g->facing_dir = 2;
    g->turning = 0;
    g->turn_cooldown = 0;
    g->pushing = 0;
    g->push_timer = 6;
    g->hp = g->max_hp;
    g->invuln_ticks = 20;
    g->dead_ticks = 0;
    g->exiting = 0;
    g->cam_freeze = 0;
    g->key_unlock_anim = 0;
    g->key_unlock_consumed = 0;
    g->pending_cp = 0;
    g->burning = 0;
    g->tut_star_arrow = 0;
    g->shake = 0;
    boss_reset(g);
    if (g->room_mode == 1) {
        g->fire_y = g->cp_fire_y;
        g->fire_step = g->cp_fire_step;
        if (g->fire_step < 3) {
            dr_anim_set(&g->fire_statue_anim, 0);
            dr_anim_set(&g->fire_wall_anim, 2);
        }
    }
    dr_anim_set(&g->player_anim, 1);
    snap_camera(g);
    if (g->cur_world == 0 && g->cur_room == 13) {
        if (g->tut_reset_mode == 13) {
            g->tut_reset_mode = 0;
            start_cutscene(g, 15);
        } else if (g->tut_reset_mode == 16) {
            g->tut_reset_mode = 0;
            start_cutscene(g, 17);
        }
    }
}

int dr_game_load_room(struct dr_game *g, int world, int room_idx)
{
    struct dr_room room;
    int x, y, found_spawn = 0;
    int switch_counts[256];
    if (world < 0 || world > 2 || !g->world_data[world])
        return 0;
    if (!dr_world_read(g->world_data[world], g->world_size[world],
                       (size_t)room_idx, &room, NULL))
        return 0;
    if (room.width > DR_MAX_W || room.height > DR_MAX_H)
        return 0;
    if (!load_world_gfx(g, world))
        return 0;

    g->cur_world = world;
    g->cur_room = room_idx;
    g->width = room.width;
    g->height = room.height;
    memset(g->tiles, -1, sizeof g->tiles);
    memset(g->offset, 0, sizeof g->offset);
    memset(g->wake, 0, sizeof g->wake);
    memset(g->obj, -1, sizeof g->obj);
    memset(g->flags, 0, sizeof g->flags);
    memset(g->fx, 0, sizeof g->fx);
    memset(switch_counts, 0, sizeof switch_counts);

    g->px = 1;
    g->py = 1;
    g->intro_steps = 0;
    g->move_off = 0;
    g->move_dir = 0;
    g->facing_dir = 2;
    g->turning = 0;
    g->turn_cooldown = 0;
    g->pushing = 0;
    g->push_timer = 6;
    g->hp = g->max_hp = 4;
    g->invuln_ticks = 0;
    g->dead_ticks = 0;
    g->exiting = 0;
    g->exit_dir = 2;
    g->cam_freeze = 0;
    g->key_unlock_anim = 0;
    g->key_unlock_consumed = 0;
    g->pending_cp = 0;
    g->cp_threshold = 0;
    g->cp_banner_until = 0;
    g->room_banner_until = g->frame + 60;
    g->gems = 0;
    g->red_gems = 0;
    g->total_gems = 0;
    g->total_red_gems = 0;
    g->stage_hits = 0;
    g->stage_retries = 0;
    g->rkeys = 0;
    g->bkeys = 0;
    g->mallet_hit_done = 0;
    /* Grant progression mallet when jumping straight to later stages */
    if (world == 2 && room_idx > 5) {
        if (g->mallet_level < 8) g->mallet_level = 8;
    } else if (world == 2 || (world == 1 && room_idx > 2)) {
        if (g->mallet_level < 2) g->mallet_level = 2;
    } else if (world == 1 || (world == 0 && room_idx > 3 && room_idx != 13)) {
        if (g->mallet_level < 1) g->mallet_level = 1;
    } else if (world == 0 && (room_idx < 3 || room_idx == 13)) {
        g->mallet_level = 0;
    }
    g->puzzle_zone = -1;
    memset(g->puzzle_rem, 0, sizeof g->puzzle_rem);
    memset(g->puzzle_str, 59, sizeof g->puzzle_str);
    g->puzzle_cam_state = 0;
    g->puzzle_cam_timer = 0;
    g->puzzle_cam_speed = 8;
    g->puzzle_focus_x = -1;
    g->puzzle_focus_y = -1;
    g->puzzle_pan_x = 0;
    g->puzzle_pan_y = 0;
    g->puzzle_msg_id = -1;
    g->puzzle_msg_ticks = 0;
    g->pickup_tile = -1;
    g->pickup_count = 0;
    g->chest_sfx_played = 0;
    g->chest_fx_anim = -1;
    g->lock_x = -1;
    g->lock_y = -1;
    g->lock_gems = 0;
    g->seal_vanish = 0;
    g->tut_reset_mode = 0;
    g->tut_star_arrow = 0;
    g->tut_star_seen = 0;
    g->burning = 0;
    g->cs_walk_started = 0;
    g->dialogue_id = -1;
    g->compass_dir = 4;
    g->cp_count = 0;
    g->exit_x = g->width - 2;
    g->exit_y = g->height / 2;
    memset(g->cp_coords, 0, sizeof g->cp_coords);
    g->shake = 0;
    g->has_checkpoint = 0;

    /* Pass 1: count switches per gate ID (bD() lines 10963-11028) */
    for (y = 0; y < g->height; ++y) {
        for (x = 0; x < g->width; ++x) {
            size_t idx = (size_t)y * room.width + (size_t)x;
            uint8_t o = room.objects[idx];
            uint8_t fl = room.flags[idx];
            if (o == 6 || o == 8 || o == 9)
                switch_counts[fl]++;
        }
    }

    /* Pass 2: unpack 3 layers (bD() lines 10854-11508) */
    for (y = 0; y < g->height; ++y) {
        for (x = 0; x < g->width; ++x) {
            size_t idx = (size_t)y * room.width + (size_t)x;
            int8_t tile = (int8_t)room.tiles[idx];
            uint8_t fl = room.flags[idx];
            uint8_t o = room.objects[idx];

            g->tiles[y][x] = tile;
            if (o == 255) {
                g->obj[y][x] = -1;
            } else if (o == 4) {
                g->obj[y][x] = ((int32_t)fl << 8) | 4;
                if (fl < 16) {
                    g->cp_coords[fl][0] = x;
                    g->cp_coords[fl][1] = y;
                    if ((int)fl + 1 > g->cp_count)
                        g->cp_count = (int)fl + 1;
                }
            } else if (o == 5 || o == 28) {
                g->obj[y][x] = ((int32_t)fl << 8) | o;
                g->exit_dir = fl ? (int)fl : 2;
                if (o == 5) {
                    g->exit_x = x;
                    g->exit_y = y;
                }
            } else if (o == 6 || o == 8 || o == 9) {
                g->obj[y][x] = ((int32_t)fl << 8) | o;
            } else if (o == 7) {
                int up_17 = (y > 0 && room.objects[(size_t)(y - 1) * room.width + (size_t)x] == 17);
                int dn_17 = (y + 1 < g->height &&
                             room.objects[(size_t)(y + 1) * room.width + (size_t)x] == 17 &&
                             (x + 1 >= g->width || room.objects[idx + 1] != 26) &&
                             (x == 0 || room.objects[idx - 1] != 26));
                if (fl == 255 || up_17 || dn_17) {
                    /* Switchless / puzzle-zone gate (bD() 11382-11390): starts open (state 3),
                     * slammed by obj 26 and reopened by w(cm) when enemies are cleared */
                    int gid = (fl == 255) ? 0 : fl;
                    g->obj[y][x] = (((int32_t)gid << 8) | 0x30) << 8 | 7;
                } else {
                    int req = switch_counts[fl];
                    if (req > 15) req = 15;
                    /* Bits 16..23: gate ID, bits 12..15: open state (0=closed),
                     * bits 8..11: required switches, bits 0..7: 7 */
                    g->obj[y][x] = (((int32_t)fl << 8) | req) << 8 | 7;
                }
            } else if (o == 14 || o == 33) {
                /* Unopened chest: high byte 0 = closed (i.java:10933-10951) */
                g->obj[y][x] = (int32_t)o;
            } else {
                g->obj[y][x] = ((int32_t)fl << 8) | o;
            }

            if (tile == 79) {
                /* Scripted intro spawn (i.java:11207-11215) */
                g->tiles[y][x] = -1;
                g->px = 0;
                g->py = y;
                g->intro_steps = x;
                found_spawn = 1;
            } else if (tile == 2) {
                /* Big red diamond (i.java:11022-11032); usually under a chest.
                 * Counts towards the stage total even before it is collected. */
                g->total_red_gems++;
            } else if (is_falling_kind(tile)) {
                g->wake[y][x] = 48;
                if (tile == 1)
                    g->total_gems++;
            } else if (tile == 11) {
                /* Wall-crawling fireball (bD() 11217-11221): fl==1 -> clockwise bit 4 (16) */
                g->flags[y][x] = (fl == 1) ? 16 : 0;
                g->wake[y][x] = 48;
            } else if (tile == 19 || tile == 43) {
                /* Green snake/spider (19) & Red snake/spider (43) (bD() 11230-11245):
                 * Initial patrol dir 1..4 (saved in bits 12..14 too so stun resumes route),
                 * plus bit 16 (0x10000 = 2 mallet hits before death) on red enemy 43. */
                int dir = (fl >= 1 && fl <= 4) ? (int)fl : 2;
                g->flags[y][x] = dir | (dir << 12) | ((tile == 43) ? 0x10000 : 0);
                g->wake[y][x] = 48;
            } else if (tile == 28) {
                /* Spear trap (bD() 11192-11205): >10 = fast spear (bit 3) */
                g->flags[y][x] = (fl > 10) ? ((int32_t)(fl / 11) | 8) : (int32_t)fl;
            } else if (tile == 49 && g->cur_world == 2) {
                /* Tibet Yeti patrol */
                int dir = (fl >= 1 && fl <= 4) ? (int)fl : 2;
                g->flags[y][x] = dir;
                g->wake[y][x] = 48;
            } else if (tile == 12) {
                /* Diamond lock door (bD() 11134-11139: Q=x, R=y, P=fl) */
                g->lock_x = x;
                g->lock_y = y;
                g->lock_gems = (int)fl;
            } else if (tile == 41) {
                g->total_gems += fl > 0 ? (int)fl : 1;
                g->flags[y][x] = fl > 0 ? (int32_t)fl : 1;
            }
        }
    }

    /* Pass 3: wire obj 17 puzzle clear-zones (bD() lines 10888-10931, 11387-11389) */
    for (y = 1; y < g->height; ++y) {
        for (x = 0; x < g->width; ++x) {
            size_t idx = (size_t)y * room.width + (size_t)x;
            uint8_t o = room.objects[idx];
            uint8_t fl = room.flags[idx];
            if (o != 17)
                continue;
            if ((g->obj[y - 1][x] & 0xFF) == 14 || (g->obj[y - 1][x] & 0xFF) == 33) {
                /* Locked reward chest (0xFF00): unlocked by w(cm) when zone cleared */
                g->obj[y - 1][x] = 0xFF00 | (g->obj[y - 1][x] & 0xFF);
            }
            {
                int8_t up_t = g->tiles[y - 1][x];
                if (up_t == 19 || up_t == 36 || up_t == 43 ||
                    up_t == 45 || up_t == 46 || up_t == 49) {
                    if (fl < 32) {
                        g->puzzle_rem[fl]++;
                        if (up_t == 36) {
                            if (g->puzzle_str[fl] == 59)
                                g->puzzle_str[fl] = 58; /* "LIGHT THE TORCH!" */
                        } else if (world == 0 && room_idx == 8) {
                            g->puzzle_str[fl] = 93; /* "Defeat the Great Anaconda!" */
                        } else if (world == 1 && room_idx == 9) {
                            g->puzzle_str[fl] = 94; /* "Defeat the Evil Teutonic Knight!" */
                        } else if (world == 2 && room_idx == 10) {
                            g->puzzle_str[fl] = 95; /* "Defeat the Yeti!" */
                        } else {
                            g->puzzle_str[fl] = 57; /* "DEFEAT EVERYONE!" */
                        }
                    }
                    g->obj[y][x] = -1;
                }
            }
            if (y + 1 < g->height && (g->obj[y + 1][x] & 0xFF) == 7) {
                /* Top marker above gate consumed after setting gate open */
                g->obj[y][x] = -1;
            }
        }
    }

    if (found_spawn && g->intro_steps >= 2) {
        /* Entrance gate behind intro spawn: starts fully open (state 3 -> frame 2),
         * slams shut when intro_steps reaches 0 (i.java:11487: (-193 << 8) | 7). */
        int gx = g->intro_steps - 2;
        if (gx >= 0 && gx < g->width)
            g->obj[g->py][gx] = (0x30 << 8) | 7;
    } else if (!found_spawn) {
        /* Fallback spawn for rooms without tile 79: first checkpoint or open cell */
        int done = 0;
        for (y = 0; y < g->height && !done; ++y) {
            for (x = 0; x < g->width && !done; ++x) {
                if ((g->obj[y][x] & 0xFF) == 4) {
                    g->px = x;
                    g->py = y;
                    done = 1;
                }
            }
        }
        for (y = 1; y < g->height - 1 && !done; ++y) {
            for (x = 1; x < g->width - 1 && !done; ++x) {
                if (g->tiles[y][x] == -1) {
                    g->px = x;
                    g->py = y;
                    done = 1;
                }
            }
        }
    }

    boss_reset(g);
    fire_escape_reset(g);
    dr_anim_init(&g->player_anim, &g->sp_player, 0, 0, NULL);
    dr_anim_set(&g->player_anim, 1); /* idle right */
    if (g->sp_player_burn.n_anims > 0) {
        dr_anim_init(&g->player_burn_anim, &g->sp_player_burn, 0, 0, NULL);
        dr_anim_set(&g->player_burn_anim, 0);
    }
    if (g->sp_trap_jet.n_anims > 0) {
        dr_anim_init(&g->trap_anim, &g->sp_trap_jet, 0, 0, NULL);
        dr_anim_set(&g->trap_anim, 0);
    }
    snap_camera(g);
    save_checkpoint(g);
    return 1;
}

int dr_game_init(struct dr_game *g, const char *packs_dir)
{
    char path[640];
    size_t sz = 0;
    uint8_t *buf;
    int w;

    memset(g, 0, sizeof *g);
    g->loaded_world_gfx = -1;
    dr_fb_init(&g->fb);
    snprintf(g->packs_dir, sizeof g->packs_dir, "%s", packs_dir);

    /* Charmap (mc) */
    snprintf(path, sizeof path, "%s/mc", packs_dir);
    buf = read_file_all(path, &sz);
    if (buf && sz >= 256)
        dr_sprite_set_charmap(buf);
    free(buf);

    /* Localized strings */
    load_lang(g, packs_dir);

    /* Audio (snd.f) */
    snprintf(path, sizeof path, "%s/snd.f", packs_dir);
    buf = read_file_all(path, &sz);
    if (buf) {
        g->has_audio = dr_audio_init(&g->audio, buf, sz);
        free(buf);
    }

    /* Core & common sprites */
    if (!load_pack_sprite(packs_dir, "ui.f", 0, &g->sp_logo) ||
        !load_pack_sprite(packs_dir, "ui.f", 1, &g->sp_font) ||
        !load_pack_sprite(packs_dir, "ui.f", 2, &g->sp_hud) ||
        !load_pack_sprite(packs_dir, "ui.f", 3, &g->sp_ui) ||
        !load_pack_sprite(packs_dir, "o.f", 0, &g->sp_player) ||
        !load_pack_sprite(packs_dir, "cm.f", 0, &g->sp_exit) ||
        !load_pack_sprite(packs_dir, "cm.f", 1, &g->sp_gate) ||
        !load_pack_sprite(packs_dir, "cm.f", 2, &g->sp_diamond) ||
        !load_pack_sprite(packs_dir, "cm.f", 3, &g->sp_dust) ||
        !load_pack_sprite(packs_dir, "cm.f", 4, &g->sp_heart) ||
        !load_pack_sprite(packs_dir, "cm.f", 5, &g->sp_lock) ||
        !load_pack_sprite(packs_dir, "cm.f", 6, &g->sp_checkpoint) ||
        !load_pack_sprite(packs_dir, "cm.f", 7, &g->sp_fx)) {
        dr_game_free(g);
        return 0;
    }

    /* Original title & menu PNGs (spl.f[0..2]) */
    load_pack_img(packs_dir, "spl.f", 0, &g->img_title_bg);
    load_pack_img(packs_dir, "spl.f", 1, &g->img_title_logo);
    load_pack_img(packs_dir, "spl.f", 2, &g->img_title_copy);
    load_pack_sprite(packs_dir, "ui.f", 4, &g->sp_perfect);

    /* Original World Map & Stage Select sprites (mmv.f, ms.f, map_*.out) */
    load_pack_sprite(packs_dir, "mmv.f", 0, &g->sp_world_map);
    load_pack_sprite(packs_dir, "mmv.f", 1, &g->sp_world_gem[0]);
    load_pack_sprite(packs_dir, "mmv.f", 2, &g->sp_world_gem[1]);
    load_pack_sprite(packs_dir, "mmv.f", 3, &g->sp_world_gem[2]);
    load_pack_sprite(packs_dir, "mmv.f", 4, &g->sp_map_cursor);
    load_pack_sprite(packs_dir, "ms.f", 0, &g->sp_stage_pins);
    load_pack_sprite(packs_dir, "ms.f", 1, &g->sp_stage_scroll);
    load_pack_sprite(packs_dir, "ms.f", 2, &g->sp_stage_bg[0]);
    load_pack_sprite(packs_dir, "ms.f", 3, &g->sp_stage_bg[1]);
    load_pack_sprite(packs_dir, "ms.f", 4, &g->sp_stage_bg[2]);
    load_stage_map(packs_dir, "map_angkor.out", &g->stage_maps[0]);
    load_stage_map(packs_dir, "map_scotland.out", &g->stage_maps[1]);
    load_stage_map(packs_dir, "map_tibet.out", &g->stage_maps[2]);

    /* Optional generic sprites (best-effort) */
    load_pack_sprite(packs_dir, "o.f", 1, &g->sp_player_burn);
    load_pack_sprite(packs_dir, "gen0.f", 2, &g->sp_keys);
    load_pack_sprite(packs_dir, "gen0.f", 3, &g->sp_crumble);
    load_pack_sprite(packs_dir, "gen0.f", 4, &g->sp_statue);
    load_pack_sprite(packs_dir, "gen0.f", 7, &g->sp_explosion);
    load_pack_sprite(packs_dir, "gen0.f", 8, &g->sp_bomb);
    load_pack_sprite(packs_dir, "gen0.f", 9, &g->sp_spikes);
    load_pack_sprite(packs_dir, "gen1.f", 0, &g->sp_trap_jet);
    load_pack_sprite(packs_dir, "gen1.f", 1, &g->sp_spear);
    load_pack_sprite(packs_dir, "gen1.f", 4, &g->sp_fireball);
    load_pack_sprite(packs_dir, "gen1.f", 5, &g->sp_spider);
    load_pack_sprite(packs_dir, "gen1.f", 7, &g->sp_snake);
    load_pack_sprite(packs_dir, "gen1.f", 9, &g->sp_mallet_item);
    load_pack_sprite(packs_dir, "gen2.f", 2, &g->sp_chest_silver);
    load_pack_sprite(packs_dir, "gen2.f", 8, &g->sp_switches);
    load_pack_sprite(packs_dir, "gen2.f", 9, &g->sp_button);
    load_pack_sprite(packs_dir, "gen3.f", 0, &g->sp_arrow);
    load_pack_sprite(packs_dir, "gen3.f", 1, &g->sp_compass_item);
    load_pack_sprite(packs_dir, "gen3.f", 3, &g->sp_chest);
    load_pack_sprite(packs_dir, "gen4.f", 1, &g->sp_yeti);
    load_pack_sprite(packs_dir, "b0.f", 0, &g->sp_boss);
    load_pack_sprite(packs_dir, "b0.f", 1, &g->sp_boss_extra);
    load_pack_sprite(packs_dir, "mm0.f", 0, &g->sp_fire_wall);
    load_pack_sprite(packs_dir, "mm0.f", 1, &g->sp_fire_statue);
    load_pack_sprite(packs_dir, "mm0.f", 2, &g->sp_fire_spark);
    load_pack_sprite(packs_dir, "gen2.f", 4, &g->sp_fire_flame);
    load_pack_sprite(packs_dir, "gen2.f", 5, &g->sp_ice_shard);
    load_pack_sprite(packs_dir, "gen3.f", 4, &g->sp_w2_ember);
    load_pack_sprite(packs_dir, "gen3.f", 5, &g->sp_w2_flame);
    load_pack_sprite(packs_dir, "gen3.f", 7, &g->sp_w2_demon);
    load_pack_sprite(packs_dir, "gen3.f", 2, &g->sp_w2_blue);

    /* Load demo.f cutscene scripts & demoSpr.bin portrait sprites (c.java) */
    snprintf(path, sizeof path, "%s/demo.f", packs_dir);
    g->demo_data = read_file_all(path, &g->demo_size);
    {
        size_t dsz = 0, dpos = 2;
        uint8_t *dspr;
        snprintf(path, sizeof path, "%s/demoSpr.bin", packs_dir);
        dspr = read_file_all(path, &dsz);
        if (dspr && dsz >= 2) {
            int n_ds = dspr[0] | (dspr[1] << 8);
            int di;
            for (di = 0; di < n_ds && dpos + 6 <= dsz; ++di) {
                int sid = dspr[dpos] | (dspr[dpos + 1] << 8);
                uint32_t slen = (uint32_t)dspr[dpos + 2] |
                                ((uint32_t)dspr[dpos + 3] << 8) |
                                ((uint32_t)dspr[dpos + 4] << 16) |
                                ((uint32_t)dspr[dpos + 5] << 24);
                dpos += 6;
                if (dpos + slen > dsz) break;
                if (sid >= 0 && sid < 3)
                    dr_sprite_load(&g->sp_demo[sid], dspr + dpos, slen);
                dpos += slen;
            }
        }
        free(dspr);
    }

    /* Load world binaries w0.bin, w1.bin, w2.bin */
    for (w = 0; w < 3; ++w) {
        snprintf(path, sizeof path, "%s/w%d.bin", packs_dir, w);
        g->world_data[w] = read_file_all(path, &g->world_size[w]);
        if (g->world_data[w])
            dr_world_read(g->world_data[w], g->world_size[w], 0, NULL,
                          &g->world_rooms[w]);
    }
    if (!g->world_data[0]) {
        dr_game_free(g);
        return 0;
    }

    g->lives = 5;
    g->max_hp = 4;
    g->hp = 4;
    g->state = DR_STATE_SPLASH;
    g->sound_choice = 0; /* 0 = Yes, 1 = No */
    return 1;
}

void dr_game_free(struct dr_game *g)
{
    int w;
    if (!g) return;
    if (g->has_audio)
        dr_audio_free(&g->audio);
    free(g->lang_buf);
    for (w = 0; w < 3; ++w)
        free(g->world_data[w]);
    dr_sprite_free(&g->sp_logo);
    dr_sprite_free(&g->sp_font);
    dr_sprite_free(&g->sp_hud);
    dr_sprite_free(&g->sp_ui);
    dr_sprite_free(&g->sp_player);
    dr_sprite_free(&g->sp_player_burn);
    dr_sprite_free(&g->sp_exit);
    dr_sprite_free(&g->sp_gate);
    dr_sprite_free(&g->sp_diamond);
    dr_sprite_free(&g->sp_dust);
    dr_sprite_free(&g->sp_heart);
    dr_sprite_free(&g->sp_lock);
    dr_sprite_free(&g->sp_checkpoint);
    dr_sprite_free(&g->sp_fx);
    dr_sprite_free(&g->sp_boulder);
    dr_sprite_free(&g->sp_leaves);
    dr_sprite_free(&g->sp_terrain);
    dr_sprite_free(&g->sp_bg);
    dr_img_free(&g->img_title_bg);
    dr_img_free(&g->img_title_logo);
    dr_img_free(&g->img_title_copy);
    dr_sprite_free(&g->sp_perfect);
    dr_sprite_free(&g->sp_world_map);
    dr_sprite_free(&g->sp_world_gem[0]);
    dr_sprite_free(&g->sp_world_gem[1]);
    dr_sprite_free(&g->sp_world_gem[2]);
    dr_sprite_free(&g->sp_map_cursor);
    dr_sprite_free(&g->sp_stage_pins);
    dr_sprite_free(&g->sp_stage_scroll);
    dr_sprite_free(&g->sp_stage_bg[0]);
    dr_sprite_free(&g->sp_stage_bg[1]);
    dr_sprite_free(&g->sp_stage_bg[2]);
    dr_sprite_free(&g->sp_keys);
    dr_sprite_free(&g->sp_crumble);
    dr_sprite_free(&g->sp_statue);
    dr_sprite_free(&g->sp_mallet_item);
    dr_sprite_free(&g->sp_arrow);
    dr_sprite_free(&g->sp_explosion);
    dr_sprite_free(&g->sp_bomb);
    dr_sprite_free(&g->sp_demo[0]);
    dr_sprite_free(&g->sp_demo[1]);
    dr_sprite_free(&g->sp_demo[2]);
    free(g->demo_data);
    dr_sprite_free(&g->sp_spikes);
    dr_sprite_free(&g->sp_trap_jet);
    dr_sprite_free(&g->sp_spear);
    dr_sprite_free(&g->sp_fireball);
    dr_sprite_free(&g->sp_spider);
    dr_sprite_free(&g->sp_snake);
    dr_sprite_free(&g->sp_chest_silver);
    dr_sprite_free(&g->sp_switches);
    dr_sprite_free(&g->sp_button);
    dr_sprite_free(&g->sp_compass_item);
    dr_sprite_free(&g->sp_chest);
    dr_sprite_free(&g->sp_yeti);
    dr_sprite_free(&g->sp_boss);
    dr_sprite_free(&g->sp_boss_extra);
    dr_sprite_free(&g->sp_fire_wall);
    dr_sprite_free(&g->sp_fire_statue);
    dr_sprite_free(&g->sp_fire_spark);
    dr_sprite_free(&g->sp_fire_flame);
    dr_sprite_free(&g->sp_ice_shard);
    dr_sprite_free(&g->sp_w2_ember);
    dr_sprite_free(&g->sp_w2_flame);
    dr_sprite_free(&g->sp_w2_demon);
    dr_sprite_free(&g->sp_w2_blue);
    memset(g, 0, sizeof *g);
}

void dr_game_set_keys(struct dr_game *g, uint32_t keys)
{
    g->keys = keys;
}

static void damage_player(struct dr_game *g, int dmg, uint64_t now_ms)
{
    if (g->invuln_ticks > 0 || g->dead_ticks > 0)
        return;
    g->hp -= dmg;
    g->stage_hits++;
    if (g->hp < 0)
        g->hp = 0;
    if (g->hp == 0) {
        g->stage_retries++;
        play_sfx(g, SFX_DEATH, now_ms);
        g->dead_ticks = 20;
        dr_anim_set(&g->player_anim, 10);
    } else {
        play_sfx(g, SFX_HURT, now_ms);
        g->invuln_ticks = 20;
        dr_anim_set(&g->player_anim, 10);
    }
}

/* 1:1 port of i.a(dmg, 64, dir) -> n(1000) (i.java:538-578, 6602-6605):
 * Fire hazards switch the player sprite to o.f[1] (a[3], aS |= 0x4000). */
static void burn_player(struct dr_game *g, int dmg, uint64_t now_ms)
{
    if (g->invuln_ticks > 0 || g->dead_ticks > 0)
        return;
    if (g->player_anim.anim == 40 || g->player_anim.anim == 48)
        return;
    g->hp -= dmg;
    g->stage_hits++;
    if (g->hp < 0)
        g->hp = 0;
    if (g->hp == 0) {
        g->stage_retries++;
        play_sfx(g, SFX_DEATH, now_ms);
        g->dead_ticks = 20;
    } else {
        play_sfx(g, SFX_HURT, now_ms);
        g->invuln_ticks = 20;
    }
    if (g->sp_player_burn.n_anims > 0) {
        g->burning = 1;
        g->player_burn_anim.anim = -1;
        dr_anim_set(&g->player_burn_anim, 0);
        g->move_dir = 0;
        g->turning = 0;
        g->pushing = 0;
    } else {
        dr_anim_set(&g->player_anim, 10);
    }
}

/* 1:1 port of i.p(x, y) + i.bS() + i.w(cm) (i.java:11697-11717, 13179-13190, 13644-13647):
 * Starts enemy-death smoke puff (obj bits 28..31) and decrements active obj 17 puzzle zone. */
static void kill_enemy_at(struct dr_game *g, int x, int y, uint64_t now_ms)
{
    g->tiles[y][x] = -1;
    g->flags[y][x] = 0;
    g->offset[y][x] = 0;
    g->obj[y][x] = (g->obj[y][x] & 0x0FFFFFFF) | (int32_t)(1u << 28);
    wake_around(g, x, y);
    play_sfx(g, SFX_CRUSH, now_ms);

    if (g->boss_mode == 4 && g->boss_hp > 0)
        return;

    if (g->puzzle_zone >= 0 && g->puzzle_zone < 32 &&
        g->puzzle_rem[g->puzzle_zone] > 0) {
        g->puzzle_rem[g->puzzle_zone]--;
        if (g->puzzle_rem[g->puzzle_zone] <= 0) {
            int zx, zy;
            g->puzzle_rem[g->puzzle_zone] = 0;
            play_sfx(g, SFX_ROCK_PUSH, now_ms);
            for (zy = 1; zy < g->height; ++zy) {
                for (zx = 0; zx < g->width; ++zx) {
                    int32_t zo = g->obj[zy][zx];
                    if ((zo & 0xFF) != 17 || ((zo >> 8) & 0xFF) != g->puzzle_zone)
                        continue;
                    {
                        int32_t uo = g->obj[zy - 1][zx];
                        int uk = uo & 0xFF;
                        if (uk == 7 && ((uo >> 12) & 0x0F) == 0) {
                            g->obj[zy - 1][zx] = (uo & ~0xF000) | 0x1000;
                            wake_around(g, zx, zy - 1);
                        } else if (uk == 14 || uk == 33) {
                            g->obj[zy - 1][zx] = uk; /* unlock reward chest */
                        }
                    }
                }
            }
            g->puzzle_zone = -1;
        }
    }
}

/* 1:1 port of i.j(x, y) gate slam (i.java:8663-8697) */
static void slam_gate(struct dr_game *g, int x, int y, uint64_t now_ms)
{
    int32_t o;
    if (x < 0 || x >= g->width || y < 0 || y >= g->height)
        return;
    o = g->obj[y][x];
    if ((o & 0xFF) != 7 || ((o >> 12) & 0x0F) == 0)
        return;
    play_sfx(g, SFX_BOULDER, now_ms);
    g->obj[y][x] = o & ~0xF000;
    if (g->px == x && g->py == y) {
        g->invuln_ticks = 0;
        damage_player(g, g->hp > 0 ? g->hp : g->max_hp, now_ms);
    } else {
        int8_t t = g->tiles[y][x];
        if (t == 0 || t == 1 || t == 19 || t == 43 || t == 45) {
            wake_around(g, x, y);
            kill_enemy_at(g, x, y, now_ms);
        }
    }
}

/* 1:1 port of bM(), r(id), s(id), cd() floor-button & switch gates (i.java:8626-8704, 12590-12605, 13838-13859) */
static void update_gates(struct dr_game *g, uint64_t now_ms)
{
    int pressed_cnt[256];
    int has_button[256];
    int x, y;
    memset(pressed_cnt, 0, sizeof pressed_cnt);
    memset(has_button, 0, sizeof has_button);

    for (y = 0; y < g->height; ++y) {
        for (x = 0; x < g->width; ++x) {
            int32_t o = g->obj[y][x];
            int kind = o & 0xFF;
            if (kind == 6) {
                int id = (o >> 8) & 0xFF;
                int8_t t = g->tiles[y][x];
                int has_obj = is_falling_kind(t) || t == 48;
                int off = g->offset[y][x];
                has_button[id] = 1;
                if (!has_obj && x == g->px && y == g->py) {
                    has_obj = 1;
                    off = g->turning ? 0 : g->move_off;
                }
                if (has_obj && off < 12)
                    pressed_cnt[id]++;
            } else if ((kind == 8 || kind == 9) && (o & 0x10000)) {
                int id = (o >> 8) & 0xFF;
                pressed_cnt[id]++;
            }
        }
    }

    for (y = 0; y < g->height; ++y) {
        for (x = 0; x < g->width; ++x) {
            int32_t o = g->obj[y][x];
            if ((o & 0xFF) != 7)
                continue;
            {
                int id = (o >> 16) & 0xFF;
                int req = (o >> 8) & 0x0F;
                int state = (o >> 12) & 0x0F;
                if (req > 0) {
                    if (pressed_cnt[id] >= req && state == 0) {
                        /* r(id) -> open gate (state 1 -> 2 -> 3) with SFX_ROCK_PUSH (8),
                         * and spin inserted keys (0x20000) on matching keyholes (8643-8646) */
                        int lx, ly;
                        state = 1;
                        g->obj[y][x] = (o & ~0xF000) | (state << 12);
                        wake_around(g, x, y);
                        play_sfx(g, SFX_ROCK_PUSH, now_ms);
                        for (ly = 0; ly < g->height; ++ly) {
                            for (lx = 0; lx < g->width; ++lx) {
                                int32_t lo = g->obj[ly][lx];
                                int lk = lo & 0xFF;
                                if ((lk == 8 || lk == 9) && ((lo >> 8) & 0xFF) == id)
                                    g->obj[ly][lx] = lo | 0x20000;
                            }
                        }
                    } else if (pressed_cnt[id] < req && has_button[id] && state != 0) {
                        /* s(id) -> j(x, y): floor-button released -> slam gate shut (14) */
                        slam_gate(g, x, y, now_ms);
                        continue;
                    }
                }
                /* cd(): advance opening animation 1 -> 2 -> 3 every 3 frames */
                state = (g->obj[y][x] >> 12) & 0x0F;
                if (state > 0 && state < 3 && (g->frame % 3u) == 0) {
                    g->obj[y][x] = (g->obj[y][x] & ~0xF000) | ((state + 1) << 12);
                    wake_around(g, x, y);
                    if (state == 2) {
                        int lx, ly;
                        for (ly = 0; ly < g->height; ++ly) {
                            for (lx = 0; lx < g->width; ++lx) {
                                int32_t lo = g->obj[ly][lx];
                                int lk = lo & 0xFF;
                                if ((lk == 8 || lk == 9) && ((lo >> 8) & 0xFF) == id)
                                    g->obj[ly][lx] = lo & ~0x20000;
                            }
                        }
                    }
                }
            }
        }
    }
}

static void unlock_diamond_door(struct dr_game *g, int count)
{
    if (g->lock_gems > 0) {
        g->lock_gems -= count;
        if (g->lock_gems <= 0) {
            g->lock_gems = 0;
            if (g->lock_x >= 0 && g->lock_y >= 0 &&
                g->tiles[g->lock_y][g->lock_x] == 12) {
                g->tiles[g->lock_y][g->lock_x] = -1;
                wake_around(g, g->lock_x, g->lock_y);
            }
        }
    }
}

/* Particle anim shown above the player when a chest item is handed out
 * (i.java:12719 bQ() -> 12829 d(aP, aQ - 1, n)). */
static int chest_item_fx(int item)
{
    switch (item) {
    case 2:  return 0; /* red gem */
    case 5:  return 1; /* blue key */
    case 4:  return 2; /* red key */
    case 41: return 3; /* diamonds */
    case 7:  return 4; /* heart */
    default: return -1;
    }
}

static void collect_item_tile(struct dr_game *g, int x, int y,
                              int is_chest, uint64_t now_ms)
{
    int8_t t = g->tiles[y][x];
    int item = t;
    (void)now_ms;
    switch (t) {
    case 1: /* Diamond: i.java:14441 r(): d(x, y, 3), no sound */
        g->tiles[y][x] = -1;
        g->gems++;
        unlock_diamond_door(g, 1);
        spawn_fx(g, x * DR_TILE_PX, y * DR_TILE_PX, 3);
        wake_around(g, x, y);
        return;
    case 2: /* Big red gem */
        g->red_gems++;
        break;
    case 4: /* Red key */
        g->rkeys++;
        break;
    case 5: /* Blue key */
        g->bkeys++;
        break;
    case 6: /* Extra life (1-up) */
        if (g->lives < 99) {
            g->lives++;
        } else {
            g->hp = g->max_hp;
            item = 7;
        }
        break;
    case 7: /* Full heal heart (or +10 gems if full HP, i.java:12926) */
        if (g->hp >= g->max_hp) {
            g->gems += 10;
            unlock_diamond_door(g, 10);
            item = 41;
            if (is_chest) g->pickup_count = 10;
        } else {
            g->hp = g->max_hp;
        }
        break;
    case 10: /* Leaves / brush */
    case 31: /* Clearable dirt */
    case 49:
        g->tiles[y][x] = -1;
        wake_around(g, x, y);
        return;
    case 24: /* Mystic Mallet (i.java:13203 y(24) -> i[9]=1, bm=22) */
        if (g->mallet_level < 1) g->mallet_level = 1;
        break;
    case 27: /* Stone Hammer (i.java:13211 y(27) -> i[9]=2, bm=23) */
        if (g->mallet_level < 2) g->mallet_level = 2;
        break;
    case 26: /* Strong Hammer (i.java:13219 y(26) -> i[9]=8, bm=25) */
        if (g->mallet_level < 8) g->mallet_level = 8;
        break;
    case 40: /* Torch (i.java:12855 x(40) -> bm=24) */
        break;
    case 41: { /* Gem pile */
        int cnt = g->flags[y][x] > 0 ? (int)g->flags[y][x] : 1;
        g->gems += cnt;
        unlock_diamond_door(g, cnt);
        if (is_chest) g->pickup_count = cnt;
        break;
    }
    case 42: /* Compass (i.java:12863, bQ(): this.n = true) */
        g->has_compass = 1;
        break;
    case 51: /* Boss crystals (i.java:12800-12824) */
    case 52:
    case 53:
        break;
    default:
        return;
    }
    g->tiles[y][x] = -1;
    wake_around(g, x, y);
    if (is_chest) {
        g->pickup_tile = item;
        if (item != 41)
            g->pickup_count = 0;
        /* particle is spawned by the chest freeze at the bQ() frame */
        g->chest_fx_anim = chest_item_fx(item);
    } else {
        spawn_fx(g, g->px * DR_TILE_PX, (g->py - 1) * DR_TILE_PX, chest_item_fx(item));
    }
}

static void collect_at_player(struct dr_game *g, uint64_t now_ms)
{
    int x = g->px, y = g->py;
    int32_t o = g->obj[y][x];
    int okind = o & 0xFF;

    /* Objects 8/9 are key locks, not switches: they are opened from an
     * adjacent tile by cc() (i.java:13803-13835). */

    /* Closed chest items are opened & collected by tick_chests() (i.z()) */
    if ((okind == 14 || okind == 33) && ((o >> 8) == 0))
        return;

    collect_item_tile(g, x, y, 0, now_ms);
}

/* i.java:13803 cc(): stand horizontally next to an object 8/9 lock and, if
 * the matching key is held, turn towards it and start the key-insert animation.
 * Returns 1 when the animation was started. */
static int try_start_key_unlock(struct dr_game *g)
{
    int side;
    if (g->key_unlock_anim || g->exiting || g->dead_ticks > 0)
        return 0;
    if (g->move_off > 6)
        return 0;
    if (g->player_anim.anim == 17 || g->player_anim.anim == 18)
        return 0;

    for (side = 1; side >= -1; side -= 2) {
        int lx = g->px + side;
        int ly = g->py;
        int32_t o;
        int kind;
        if (lx < 0 || lx >= g->width || ly < 0 || ly >= g->height)
            continue;
        o = g->obj[ly][lx];
        kind = o & 0xFF;
        if (kind != 8 && kind != 9)
            continue;
        if (o & 0x10000)
            continue;               /* already unlocked */
        if (kind == 9 ? (g->rkeys <= 0) : (g->bkeys <= 0))
            continue;
        if (g->sp_player.n_anims <= ((side > 0) ? 18 : 17))
            continue;

        g->move_dir = 0;
        g->turning = 0;
        g->pushing = 0;
        g->facing_dir = (side > 0) ? 2 : 4;
        g->key_unlock_anim = (side > 0) ? 18 : 17;
        g->key_unlock_x = lx;
        g->key_unlock_y = ly;
        g->key_unlock_consumed = 0;
        g->pickup_tile = (kind == 9) ? 4 : 5;
        g->pickup_count = 0;
        dr_anim_set(&g->player_anim, g->key_unlock_anim);
        return 1;
    }
    return 0;
}

/* 1:1 port of i.b(x, y, kind) (i.java:10321-10329): flood-clear connected obj tiles */
static void clear_connected_obj(struct dr_game *g, int x, int y, int kind)
{
    if (x < 0 || x >= g->width || y < 0 || y >= g->height)
        return;
    if ((g->obj[y][x] & 0xFF) != kind)
        return;
    g->obj[y][x] = -1;
    clear_connected_obj(g, x - 1, y, kind);
    clear_connected_obj(g, x + 1, y, kind);
    clear_connected_obj(g, x, y - 1, kind);
    clear_connected_obj(g, x, y + 1, kind);
}

/* 1:1 port of i.a(int dx, int dy, boolean probeOnly) */
static int try_move(struct dr_game *g, int dir, uint64_t now_ms)
{
    int dx = -DIR_G[dir];
    int dy = -DIR_G[dir + 8];
    int tx = g->px + dx;
    int ty = g->py + dy;
    int8_t t;
    int32_t o;
    int okind;

    if (tx < 0 || tx >= g->width || ty < 0 || ty >= g->height)
        return 0;

    o = g->obj[ty][tx];
    okind = o & 0xFF;

    if (is_gate_closed(g, tx, ty))
        return 0;

    t = g->tiles[ty][tx];
    if (t >= 80)
        return 0;

    /* Locked doors are objects 8/9 on a solid tile (see cc() below); terrain
     * 14/16 are ordinary walkable/solid tiles, not key doors (i.java:10470+). */
    if (is_falling_kind(t) && t != 1) {
        /* Boulder push (i.java:10527-10554): horizontal only. aX counts down
         * 7 ticks before the first push; it is only reset to 6 while the
         * player stands still (i.java:8085-8091), so a continuous push
         * moves the boulder every tile without stopping. */
        int bx = tx + dx;
        int by = ty;
        if (g->boss_mode == 4) {
            int bgx = 10 + g->boss_slot * (2 + (g->boss_slot > 0 ? 1 : 0));
            if ((bx == bgx || bx == bgx + 1) && by >= boss_top_tile(g)) {
                g->pushing = 1;
                return 0;
            }
        }
        if (dy != 0 || !cell_free_for_rock(g, bx, by) ||
            (ty + 1 < g->height && cell_free_for_rock(g, tx, ty + 1)))
            return 0;
        g->pushing = 1;
        if (--g->push_timer >= 0)
            return 0;
        g->tiles[by][bx] = t;
        g->tiles[ty][tx] = -1;
        g->offset[by][bx] = 24; /* tick_physics decrements by 6 -> 18, synced with move_off */
        g->flags[by][bx] = (dx > 0 ? 2 : 4) | (dx > 0 ? 1024 : 2048) |
                           (int32_t)0x80000000u;
        g->flags[ty][tx] = 0;
        wake_around(g, bx, by);
        wake_around(g, tx, ty);
        play_sfx(g, SFX_BOULDER, now_ms);
    } else if (t != -1 && t != 1 && t != 2 && t != 4 && t != 5 &&
               t != 6 && t != 7 && t != 10 && t != 11 && t != 14 && t != 19 &&
               t != 24 && t != 26 && t != 27 && t != 33 && t != 40 &&
               t != 41 && t != 42 && t != 43 && t != 45 &&
               t != 50 && t != 51 && t != 52 && t != 53) {
        /* Other solid / unwalkable tiles (i.java:10490-10565) */
        return 0;
    }

    /* Angkor Room 5 rumble/fire-wall step trigger (i.java:10397-10402) */
    if (okind == 1) {
        g->shake = 120;
        g->fire_step++;
        clear_connected_obj(g, tx, ty, 1);
    }

    /* Checkpoint probe (exact match with src/checkpoint.c & i.java) */
    if (okind == 4) {
        struct dr_checkpoint cp;
        cp.next_id = (unsigned)g->cp_threshold;
        cp.banner_until = g->cp_banner_until;
        cp.visited = 0;
        if (dr_checkpoint_probe(&cp, 4, (uint8_t)((o >> 8) & 0xFF), 0, g->frame)) {
            g->cp_threshold = (int)cp.next_id;
            g->cp_banner_until = cp.banner_until;
            g->pending_cp = 1;
            play_sfx(g, SFX_CHECKPT, now_ms);
        }
    }

    /* Exit trigger */
    if (okind == 5 || okind == 28) {
        g->exiting = 1;
    }

    wake_around(g, g->px, g->py);
    wake_around(g, tx, ty);
    g->px = tx;
    g->py = ty;
    g->move_off = 18;
    g->move_dir = dir;
    g->facing_dir = dir;
    return 1;
}

/* 1:1 port of bF() + ch() boulder & falling diamond physics */
static void tick_physics(struct dr_game *g, uint64_t now_ms)
{
    int y_min = g->py - 8, y_max = g->py + 8;
    int x_min = g->px - 8, x_max = g->px + 8;
    int x, y;
    if (y_min < 0) y_min = 0;
    if (y_max >= g->height) y_max = g->height - 1;
    if (x_min < 0) x_min = 0;
    if (x_max >= g->width) x_max = g->width - 1;

    /* Bottom-to-top, left-to-right scan (i.java:11722) */
    for (y = y_max; y >= y_min; --y) {
        for (x = x_min; x <= x_max; ++x) {
            int8_t t = g->tiles[y][x];
            int32_t fl;
            int dir;

            if (g->wake[y][x] > 0) {
                g->wake[y][x] = (int8_t)(g->wake[y][x] - 6);
                if (g->wake[y][x] < 0) g->wake[y][x] = 0;
            }
            /* Advance enemy-death smoke puff (bR() i.java:13155-13177: obj bits 28..31, 1..14) */
            {
                uint32_t smoke = ((uint32_t)g->obj[y][x] >> 28) & 0xFu;
                if (smoke > 0 && smoke < 15u && (g->frame & 1u) == 0) {
                    int nf = (g->sp_dust.n_anims > 0)
                           ? dr_sprite_anim_frames(&g->sp_dust, 0) : 0;
                    smoke++;
                    if ((int)smoke > nf) {
                        g->obj[y][x] = ((g->obj[y][x] & 0xFF) == 0xFF)
                                     ? -1 : (g->obj[y][x] & 0x0FFFFFFF);
                    } else {
                        g->obj[y][x] = (g->obj[y][x] & 0x0FFFFFFF) |
                                       (int32_t)(smoke << 28);
                    }
                }
            }
            if (!is_falling_kind(t))
                continue;

            fl = g->flags[y][x];
            dir = fl & 7;

            /* 1:1 i.java:14188-14191 (i.a(...) + r(x,y)):
             * Sub-tile 24x24 bounding-box pickup for diamonds (tile 1) so walking
             * UP into a resting/falling gem collects it instead of crossing paths! */
            if (t == 1 && !g->exiting && g->dead_ticks <= 0) {
                int pdir = g->turning ? 0 : g->move_dir;
                int rdir = (fl & 512) ? 0 : dir;
                int roff = (fl & 512) ? 0 : g->offset[y][x];
                int rx = x * DR_TILE_PX + DIR_G[rdir] * roff;
                int ry = y * DR_TILE_PX + DIR_G[rdir + 8] * roff;
                int ppx = g->px * DR_TILE_PX + DIR_G[pdir] * g->move_off;
                int ppy = g->py * DR_TILE_PX + DIR_G[pdir + 8] * g->move_off;
                int adx = rx - ppx;
                int ady = ry - ppy;
                if (adx < 0) adx = -adx;
                if (ady < 0) ady = -ady;
                if (adx < DR_TILE_PX && ady < DR_TILE_PX) {
                    g->tiles[y][x] = -1;
                    g->flags[y][x] = 0;
                    g->offset[y][x] = 0;
                    g->gems++;
                    unlock_diamond_door(g, 1);
                    spawn_fx(g, x * DR_TILE_PX, y * DR_TILE_PX, 3);
                    wake_around(g, x, y);
                    continue;
                }
            }

            /* 1:1 i.java:14365-14419: tipping off a rounded ledge (bit 9 = 512) */
            if (fl & 512) {
                int side = (dir == 4) ? -1 : (dir == 2 ? 1 : 0);
                int nx = x + side;
                if (y + 1 < g->height && cell_free_for_rock(g, x, y + 1) &&
                    !(g->px == x && g->py == y + 1)) {
                    int off = g->offset[y][x] - 6;
                    if (off <= 0) {
                        off = 0;
                        g->flags[y][x] = fl & ~(512 | 7);
                    }
                    g->offset[y][x] = (int8_t)off;
                    g->wake[y][x] = 24;
                } else if (side != 0 &&
                    cell_free_for_rock(g, nx, y) &&
                    !(g->px == nx && g->py == y) &&
                    cell_free_for_rock(g, nx, y + 1) &&
                    !(g->px == nx && g->py == y + 1) &&
                    (g->flags[y + 1][x] & 512) == 0) {
                    int off = g->offset[y][x];
                    /* Slow hesitation 0..5 (1px per 4 ticks), then 6..12 (1px/tick) */
                    if (off >= 6 || (g->frame & 3) == 0)
                        off++;
                    if (off >= 12) {
                        g->tiles[y][x] = -1;
                        g->flags[y][x] = 0;
                        g->offset[y][x] = 0;
                        g->tiles[y + 1][nx] = t;
                        g->offset[y + 1][nx] = 12;
                        g->flags[y + 1][nx] = ((fl & ~519) | 3) | (int32_t)0x80000000u;
                        wake_around(g, x, y);
                        wake_around(g, nx, y + 1);
                    } else {
                        g->offset[y][x] = (int8_t)off;
                        g->wake[y][x] = 24;
                    }
                } else {
                    int off = g->offset[y][x] - 6;
                    if (off <= 0) {
                        off = 0;
                        g->flags[y][x] = fl & ~(512 | 7);
                    }
                    g->offset[y][x] = (int8_t)off;
                    g->wake[y][x] = 24;
                }
                continue;
            }

            if (g->offset[y][x] > 0) {
                g->offset[y][x] = (int8_t)(g->offset[y][x] - 6);
                if (g->offset[y][x] < 0) g->offset[y][x] = 0;
                /* Advance roll animation bits 3..5 at offset 12 and 0 (i.java:14319-14334) */
                if ((g->offset[y][x] == 0 || g->offset[y][x] == 12) &&
                    (fl & (1024 | 2048))) {
                    int rot = ((fl >> 3) & 7);
                    rot = (fl & 1024) ? ((rot + 1) & 7) : ((rot + 7) & 7);
                    fl = (fl & ~0x38) | (rot << 3);
                }
                g->flags[y][x] = fl;
                g->wake[y][x] = 48;
                continue;
            }

            /* Check falling straight down */
            if (y + 1 < g->height) {
                int player_below = (g->px == x && g->py == y + 1);
                int8_t below = g->tiles[y + 1][x];
                if (dir == 3 && t != 1 &&
                    (below == 19 || below == 43 || below == 49)) {
                    /* 1:1 i.java:12501-12508 + p(x,y+1) + bR():
                     * Delete enemy, start sp_dust (a[13]) smoke puff in obj bits 28..31,
                     * play SFX_CRUSH, decrement puzzle_rem, and let the boulder fall through! */
                    kill_enemy_at(g, x, y + 1, now_ms);
                    below = -1;
                } else if (dir == 3 && t != 1 && below == 30 && g->offset[y + 1][x] == 0) {
                    /* 1:1 i.java:12510-12513: falling boulder shatters weak stone block (30) */
                    play_sfx(g, SFX_FUSE, now_ms);
                    g->offset[y + 1][x] = 1;
                    g->wake[y + 1][x] = 24;
                }
                if (cell_free_for_rock(g, x, y + 1) && !player_below &&
                    !(g->px == x && g->py == y)) {
                    int fall_cnt = ((fl >> 17) & 0x1F) + 1;
                    g->tiles[y + 1][x] = t;
                    g->tiles[y][x] = -1;
                    g->offset[y + 1][x] = 18;
                    g->flags[y + 1][x] = (fl & 0x38) | 3 |
                                         ((fall_cnt & 0x1F) << 17) |
                                         (int32_t)0x80000000u;
                    g->flags[y][x] = 0;
                    wake_around(g, x, y);
                    wake_around(g, x, y + 1);
                    continue;
                }
                /* Falling onto player */
                if (dir == 3 && player_below) {
                    if (t == 1) {
                        /* Diamond collected */
                        g->tiles[y][x] = -1;
                        g->flags[y][x] = 0;
                        g->gems++;
                        unlock_diamond_door(g, 1);
                        spawn_fx(g, x * DR_TILE_PX, y * DR_TILE_PX, 3);
                        wake_around(g, x, y);
                    } else {
                        /* Boulder crushes player */
                        damage_player(g, 2, now_ms);
                        g->flags[y][x] = fl & ~7;
                        g->shake = 10;
                    }
                    continue;
                }
            }

            /* Landed after falling */
            if (dir == 3) {
                int fall_cnt = (fl >> 17) & 0x1F;
                if (fall_cnt >= 2) {
                    if (t == 8) {
                        /* 1:1 i.java:14260-14264: crumbling rock (tile 8) explodes on impact */
                        g->tiles[y][x] = 54;
                        g->offset[y][x] = 0;
                        g->flags[y][x] = 0;
                        wake_around(g, x, y);
                        continue;
                    }
                    if (y + 1 < g->height && g->tiles[y + 1][x] == 8) {
                        /* 1:1 i.java:14266-14270: falling rock shatters tile 8 below */
                        g->tiles[y + 1][x] = 54;
                        g->offset[y + 1][x] = 0;
                        g->flags[y + 1][x] = 0;
                        wake_around(g, x, y + 1);
                    }
                }
                g->flags[y][x] = fl & ~(7 | 0x3E0000);
                if (g->dialogue_id < 0)
                    g->shake = 10;
                play_sfx(g, SFX_BOULDER, now_ms);
                continue;
            }
            if (dir == 2 || dir == 4) {
                g->flags[y][x] = fl & ~(7 | 1024 | 2048);
                continue;
            }

            /* Roll off rounded objects (1:1 i.java:14273-14293: start tipping bit 512).
             * Checked unconditionally inside the active +-8 tile viewport so any gem/boulder
             * whose diagonal blocker disappears always rolls immediately! */
            if (is_rounded(g, x, y + 1) && g->offset[y + 1][x] <= 0) {
                int side;
                for (side = -1; side <= 1; side += 2) {
                    int nx = x + side;
                    if (cell_free_for_rock(g, nx, y) &&
                        cell_free_for_rock(g, nx, y + 1) &&
                        !(g->px == nx && g->py == y) &&
                        !(g->px == nx && g->py == y + 1)) {
                        g->offset[y][x] = 1;
                        g->wake[y][x] = 24;
                        g->flags[y][x] = (fl & ~(7 | 1024 | 2048)) |
                                         (side < 0 ? 4 : 2) |
                                         (side < 0 ? 2048 : 1024) | 512;
                        break;
                    }
                }
            }
        }
    }
}

/* 1:1 port of i.z(int) chest opening & lid animation (i.java:13916-13944) */
static void tick_chests(struct dr_game *g, uint64_t now_ms)
{
    int y_min = g->py - 8, y_max = g->py + 8;
    int x_min = g->px - 8, x_max = g->px + 8;
    int x, y;
    if (y_min < 0) y_min = 0;
    if (y_max >= g->height) y_max = g->height - 1;
    if (x_min < 0) x_min = 0;
    if (x_max >= g->width) x_max = g->width - 1;

    for (y = y_min; y <= y_max; ++y) {
        for (x = x_min; x <= x_max; ++x) {
            int32_t o = g->obj[y][x];
            int kind = o & 0xFF;
            int st;
            const struct dr_sprite *sp;
            if (kind != 14 && kind != 33)
                continue;
            sp = (kind == 14) ? &g->sp_chest_silver : &g->sp_chest;
            st = (o >> 8) & 0xFF;
            if (st == 0) {
                if (g->px == x && g->py == y && g->move_off <= 0) {
                    int anim = (now_ms >= g->last_chest_ms + 5000u ||
                                g->last_chest_ms == 0) ? 40 : 48;
                    g->last_chest_ms = now_ms;
                    g->chest_sfx_played = 0;
                    g->obj[y][x] = (1 << 8) | kind;
                    g->move_dir = 0;
                    g->turning = 0;
                    if (anim < g->sp_player.n_anims)
                        dr_anim_set(&g->player_anim, anim);
                    /* Allow consecutive chests to play their opening sound even if the
                     * previous chest's priority-30 reward fanfare (id 4) is still tailing */
                    if (g->has_audio && g->audio.current_id == SFX_CHEST_REWARD)
                        dr_audio_stop(&g->audio);
                    play_sfx(g, SFX_CHEST_OPEN, now_ms);
                    collect_item_tile(g, x, y, 1, now_ms);
                }
            } else if (((g->frame >> 1) & 1) == 0 && sp->n_anims > 0) {
                int max_f = dr_sprite_anim_frames(sp, 0) - 1;
                if (st < max_f)
                    g->obj[y][x] = ((st + 1) << 8) | kind;
            }
        }
    }
}

/* 1:1 port of i.g(x, y) (i.java:12234-12238): walkable cell for enemies & fireballs */
static int enemy_can_enter(const struct dr_game *g, int x, int y)
{
    int32_t o;
    int okind;
    if (x < 0 || x >= g->width || y < 0 || y >= g->height)
        return 0;
    if (g->tiles[y][x] != -1)
        return 0;
    o = g->obj[y][x];
    okind = o & 0xFF;
    if (okind == 14 || okind == 33 || okind == 4 || okind == 32)
        return 0;
    if (is_gate_closed(g, x, y))
        return 0;
    return 1;
}

/* 1:1 port of i.a(x, y, tx, ty, true) (i.java:12950-12999): red-snake chase/homing step */
static int snake_seek_dir(const struct dr_game *g, int x, int y, int tx, int ty)
{
    int dx = x - tx;
    int dy = y - ty;
    int adx = dx > 0 ? dx : -dx;
    int ady = dy > 0 ? dy : -dy;
    int dir = 0;

    if (adx > ady) {
        if (dx > 0) dir = 4;
        else if (dx < 0) dir = 2;
        if (dir != 0 && !enemy_can_enter(g, x - DIR_G[dir], y))
            dir = 0;
    }
    if (dir == 0) {
        if (dy > 0) dir = 1;
        else if (dy < 0) dir = 3;
        if (dir != 0 && !enemy_can_enter(g, x, y - DIR_G[8 + dir])) {
            dir = 0;
            if (dx > 0) dir = 4;
            else if (dx < 0) dir = 2;
            if (dir != 0 && !enemy_can_enter(g, x - DIR_G[dir], y))
                dir = 0;
        }
    }
    return dir;
}

static int opposite_dir(int dir)
{
    static const int opp[5] = { 0, 3, 4, 1, 2 };
    return (dir >= 1 && dir <= 4) ? opp[dir] : 2;
}

/* 1:1 port of spider (19), snake (43), spikes (22/23), and explosion (30) */
static void spear_timing(uint32_t frame, int fast, int *out_ext, int *out_segs)
{
    int ext;
    if (!fast) {
        int t = (int)(frame % 89u);
        if (t < 15) ext = 0;
        else if (t < 45) ext = 48 * (t - 15) / 30;
        else if (t < 60) ext = 48;
        else ext = 48 - 48 * (t - 60) / 30;
    } else {
        int t = (int)(frame % 44u);
        if (t < 7) ext = 0;
        else if (t < 22) ext = 48 * (t - 7) / 15;
        else if (t < 30) ext = 48;
        else ext = 48 - 48 * (t - 30) / 15;
    }
    if (ext < 0) ext = 0;
    *out_ext = ext;
    *out_segs = (ext > 0) ? ((ext - 1) / 24 + 2) : 1;
}

static void tick_enemies(struct dr_game *g, uint64_t now_ms)
{
    int y_min = g->py - 8, y_max = g->py + 8;
    int x_min = g->px - 8, x_max = g->px + 8;
    int pdir = g->turning ? 0 : g->move_dir;
    int ppx = g->px * DR_TILE_PX + DIR_G[pdir] * g->move_off;
    int ppy = g->py * DR_TILE_PX + DIR_G[pdir + 8] * g->move_off;
    uint8_t moved_this_tick[DR_MAX_H][DR_MAX_W];
    int x, y;

    if (y_min < 0) y_min = 0;
    if (y_max >= g->height) y_max = g->height - 1;
    if (x_min < 0) x_min = 0;
    if (x_max >= g->width) x_max = g->width - 1;
    memset(moved_this_tick, 0, sizeof moved_this_tick);

    if (g->sp_trap_jet.n_anims > 0)
        dr_anim_update(&g->trap_anim);

    for (y = y_min; y <= y_max; ++y) {
        for (x = x_min; x <= x_max; ++x) {
            int8_t t = g->tiles[y][x];
            if (moved_this_tick[y][x])
                continue;

            if (t == 30) {
                /* 1:1 bT() (i.java:13235-13257): weak stone / barrel.
                 * Intact while offset == 0; once hit (offset >= 1), advances 1..16,
                 * chain-reacts cardinal neighbors at offset == 4, disappears at 16. */
                int n = g->offset[y][x];
                if (n > 0) {
                    if (n == 4) {
                        int j;
                        for (j = 1; j <= 4; ++j) {
                            int nx = x + DIR_G[j];
                            int ny = y + DIR_G[j + 8];
                            if (nx >= 0 && nx < g->width && ny >= 0 && ny < g->height &&
                                g->tiles[ny][nx] == 30 && g->offset[ny][nx] == 0) {
                                g->offset[ny][nx] = 1;
                                g->wake[ny][nx] = 24;
                                if (ny > y || (ny == y && nx > x))
                                    moved_this_tick[ny][nx] = 1;
                            }
                        }
                    } else if (n >= 16) {
                        g->tiles[y][x] = -1;
                        g->offset[y][x] = 0;
                        g->flags[y][x] = 0;
                        wake_around(g, x, y);
                        continue;
                    }
                    g->offset[y][x] = (int8_t)(n + 1);
                    g->wake[y][x] = 24;
                }
                continue;
            }

            if (t == 54) {
                /* 1:1 bN() (i.java:12610-12672): crumbling explosion (gen0.f[3] a[7]) */
                int n = g->offset[y][x] + 1;
                int tot = 0, k;
                int nf = dr_sprite_anim_frames(&g->sp_crumble, 0);
                for (k = 0; k < nf; ++k)
                    tot += dr_sprite_aframe_time(&g->sp_crumble, 0, k);
                if (tot <= 0) tot = 12;
                if (n >= tot) {
                    g->tiles[y][x] = -1;
                    g->offset[y][x] = 0;
                    g->flags[y][x] = 0;
                    wake_around(g, x, y);
                    continue;
                }
                if (n == 1) {
                    play_sfx(g, SFX_SWITCH, now_ms);
                    wake_around(g, x, y);
                } else if (n == (tot >> 1)) {
                    int dy2, dx2;
                    for (dy2 = -1; dy2 <= 1; ++dy2) {
                        for (dx2 = -1; dx2 <= 1; ++dx2) {
                            int nx = x + dx2, ny = y + dy2;
                            int8_t nt;
                            if (nx < 0 || nx >= g->width || ny < 0 || ny >= g->height)
                                continue;
                            nt = g->tiles[ny][nx];
                            if (nt == 30 || nt == 37) {
                                if (g->offset[ny][nx] == 0) {
                                    g->offset[ny][nx] = 1;
                                    wake_around(g, nx, ny);
                                }
                            } else if (nt == 19 || nt == 43 || nt == 49) {
                                kill_enemy_at(g, nx, ny, now_ms);
                                wake_around(g, nx, ny);
                            } else if (nt == 8 && !(nx == x && ny == y)) {
                                g->tiles[ny][nx] = 54;
                                g->offset[ny][nx] = 0;
                                g->flags[ny][nx] = 0;
                                wake_around(g, nx, ny);
                                if (ny > y || (ny == y && nx > x))
                                    moved_this_tick[ny][nx] = 1;
                            }
                            if (g->px == nx && g->py == ny)
                                burn_player(g, 1, now_ms);
                        }
                    }
                }
                g->offset[y][x] = (int8_t)n;
                g->wake[y][x] = 24;
                continue;
            }

            if (t == 11) {
                /* 1:1 bV() (i.java:13274-13418): wall-crawling fireball */
                int32_t fl = g->flags[y][x];
                int fade = (fl >> 8) & 0x0F;
                if (fade != 0) {
                    if (fade >= 4) {
                        g->tiles[y][x] = -1;
                        g->flags[y][x] = 0;
                        g->offset[y][x] = 0;
                        wake_around(g, x, y);
                    } else if (((g->frame >> 1) & 1u) == 0) {
                        g->flags[y][x] = fl + 256;
                    }
                    continue;
                }
                if (g->offset[y][x] <= 4) {
                    int cw = (fl & 16) != 0;
                    int dir = fl & 7;
                    g->wake[y][x] = 24;
                    if (dir == 0) {
                        /* Pick initial wall-crawl direction from adjacent solid tile */
                        int ndir = 0;
                        if (x > 0 && g->tiles[y][x - 1] >= 0)
                            ndir = cw ? 1 : 3;
                        else if (y + 1 < g->height && g->tiles[y + 1][x] >= 0)
                            ndir = cw ? 2 : 4;
                        if (x + 1 < g->width && g->tiles[y][x + 1] >= 0)
                            ndir = cw ? 3 : 1;
                        if (y + 1 < g->height && g->tiles[y + 1][x] >= 0)
                            ndir = cw ? 4 : 2;
                        if (ndir == 0 && y > 0 && g->tiles[y - 1][x] >= 0)
                            ndir = cw ? 2 : 4;
                        if (ndir == 0)
                            ndir = cw ? 2 : 4;
                        g->flags[y][x] = (fl & ~7) | ndir;
                    } else {
                        int fx = 0, fy = 0, wx = 0, wy = 0, turn_wall = 0, turn_in = 0;
                        switch (dir) {
                        case 3:
                            wx = cw ? 1 : -1;
                            turn_wall = cw ? 2 : 4;
                            turn_in = cw ? 4 : 2;
                            fy = 1;
                            break;
                        case 2:
                            wy = cw ? -1 : 1;
                            turn_wall = cw ? 1 : 3;
                            turn_in = cw ? 3 : 1;
                            fx = 1;
                            break;
                        case 1:
                            wx = cw ? -1 : 1;
                            turn_wall = cw ? 4 : 2;
                            turn_in = cw ? 2 : 4;
                            fy = -1;
                            break;
                        case 4:
                            wy = cw ? 1 : -1;
                            turn_wall = cw ? 3 : 1;
                            turn_in = cw ? 1 : 3;
                            fx = -1;
                            break;
                        }
                        if (enemy_can_enter(g, x + fx, y + fy) &&
                            enemy_can_enter(g, x + wx, y + wy) &&
                            enemy_can_enter(g, x + wx - fx, y + wy - fy)) {
                            /* Floating in open air: keep moving straight */
                            if (g->offset[y][x] <= 0) {
                                int nx = x + fx, ny = y + fy;
                                g->tiles[ny][nx] = 11;
                                g->flags[ny][nx] = fl;
                                g->offset[ny][nx] = 18;
                                g->tiles[y][x] = -1;
                                g->flags[y][x] = 0;
                                g->offset[y][x] = 0;
                                moved_this_tick[ny][nx] = 1;
                                wake_around(g, x, y);
                                if (g->px == nx && g->py == ny)
                                    burn_player(g, 1, now_ms);
                                continue;
                            }
                        } else if (enemy_can_enter(g, x + wx, y + wy)) {
                            /* Wrap around outer corner of wall */
                            int nx = x + wx, ny = y + wy;
                            g->tiles[ny][nx] = 11;
                            g->flags[ny][nx] = (fl & ~7) | turn_wall;
                            g->offset[ny][nx] = 18;
                            g->tiles[y][x] = -1;
                            g->flags[y][x] = 0;
                            g->offset[y][x] = 0;
                            moved_this_tick[ny][nx] = 1;
                            wake_around(g, x, y);
                            if (g->px == nx && g->py == ny)
                                burn_player(g, 1, now_ms);
                            continue;
                        } else if (enemy_can_enter(g, x + fx, y + fy)) {
                            /* Continue straight along wall */
                            if (g->offset[y][x] <= 0) {
                                int nx = x + fx, ny = y + fy;
                                g->tiles[ny][nx] = 11;
                                g->flags[ny][nx] = fl;
                                g->offset[ny][nx] = 18;
                                g->tiles[y][x] = -1;
                                g->flags[y][x] = 0;
                                g->offset[y][x] = 0;
                                moved_this_tick[ny][nx] = 1;
                                wake_around(g, x, y);
                                if (g->px == nx && g->py == ny)
                                    burn_player(g, 1, now_ms);
                                continue;
                            }
                        } else {
                            /* Hit inner corner: turn away from obstacle */
                            g->flags[y][x] = (fl & ~7) | turn_in;
                        }
                    }
                    wake_around(g, x, y);
                }
                if (g->px == x && g->py == y)
                    burn_player(g, 1, now_ms);
                if (g->offset[y][x] > 0) {
                    g->offset[y][x] = (int8_t)(g->offset[y][x] - 5);
                    if (g->offset[y][x] < 0) g->offset[y][x] = 0;
                }
                continue;
            }

            if (t == 36) {
                /* 1:1 bO() + bd() (i.java:12674-12686, 7728-7744): gunpowder bomb triggered
                 * when fireball (11) passes directly above (y - 1) */
                if (g->offset[y][x] == 0) {
                    if (y > 0 && g->tiles[y - 1][x] == 11) {
                        g->offset[y][x] = 1;
                        if (g->puzzle_zone >= 0 && g->puzzle_zone < 32 &&
                            g->puzzle_rem[g->puzzle_zone] > 0) {
                            /* bS() count decrement for bomb puzzle rooms */
                            g->puzzle_rem[g->puzzle_zone]--;
                            if (g->puzzle_rem[g->puzzle_zone] <= 0) {
                                int zx, zy;
                                play_sfx(g, SFX_ROCK_PUSH, now_ms);
                                for (zy = 1; zy < g->height; ++zy) {
                                    for (zx = 0; zx < g->width; ++zx) {
                                        int32_t zo = g->obj[zy][zx];
                                        if ((zo & 0xFF) == 17 && ((zo >> 8) & 0xFF) == g->puzzle_zone) {
                                            int32_t uo = g->obj[zy - 1][zx];
                                            int uk = uo & 0xFF;
                                            if (uk == 7 && ((uo >> 12) & 0x0F) == 0)
                                                g->obj[zy - 1][zx] = (uo & ~0xF000) | 0x1000;
                                            else if (uk == 14 || uk == 33)
                                                g->obj[zy - 1][zx] = uk;
                                        }
                                    }
                                }
                                g->puzzle_zone = -1;
                            }
                        }
                    }
                } else {
                    if (y > 0 && g->px == x && g->py == y - 1)
                        burn_player(g, 1, now_ms);
                }
                continue;
            }

            if (t == 22 || t == 23) {
                /* Wall flame/dart trap (i.java:11728-11731, 12705-12717):
                 * 22 shoots RIGHT (+1), 23 shoots LEFT (-1) */
                int tf = g->trap_anim.frame;
                int reach = (tf == 0) ? 0 : (tf <= 10 ? 1 : (tf <= 20 ? 2 : 3));
                int step = (t == 23) ? -1 : 1;
                int j;
                for (j = 0; j <= reach; ++j) {
                    if (g->px == x + j * step && g->py == y) {
                        burn_player(g, 1, now_ms);
                        break;
                    }
                }
                continue;
            }

            if (t == 28) {
                /* Spear trap (i.java:13779-13801): 2 HP damage at tip */
                int32_t fl = g->flags[y][x];
                int dir = ((fl & 7) == 3) ? 1 : -1;
                int ext = 0, segs = 1;
                spear_timing(g->frame, (fl & 8) != 0, &ext, &segs);
                if (ext > 0) {
                    int ny = y + (segs - 1) * dir;
                    if (g->px == x && g->py == ny)
                        damage_player(g, 2, now_ms);
                }
                continue;
            }

            if (t != 19 && t != 43)
                continue;

            {
                /* 1:1 e(byte) (i.java:13005-13153):
                 * - Green snake/spider (19): stunned on mallet hit, then resumes patrol route.
                 * - Red snake/spider (43): stunned on mallet hit, then chases player for 12
                 *   steps (bits 8..11 = 0xC00, step offset 18), then returns home (bits 17..30)
                 *   and resumes its patrol route; 3rd mallet hit kills it. */
                int32_t fl = g->flags[y][x];
                int dir = fl & 7;
                int stun = (fl >> 3) & 0x1F;
                int ex, ey, dx, dy;

                /* 1:1 i.i(x, y) (i.java:13023-13026, 13946-13951): boulder/falling-diamond crush */
                if (y > 0 && g->offset[y - 1][x] <= 6 && is_rounded(g, x, y - 1) &&
                    (((g->flags[y - 1][x] & 7) == 3) ||
                     ((g->obj[y][x] & 0xFF) != 16 && g->tiles[y - 1][x] != 1))) {
                    kill_enemy_at(g, x, y, now_ms);
                    wake_around(g, x, y);
                    continue;
                }

                if (stun > 0) {
                    if ((g->frame & 3u) == 0) {
                        stun--;
                        fl = (fl & ~0xF8) | (stun << 3);
                        if (t == 43 && stun == 0) {
                            /* Wake up angry -> 12-step fast chase toward player! */
                            fl = (fl & ~0xF00) | 0xC00;
                        }
                        g->flags[y][x] = fl;
                    }
                    g->offset[y][x] = 0;
                    continue;
                }

                if (g->offset[y][x] > 0) {
                    g->offset[y][x] = (int8_t)(g->offset[y][x] - 3);
                    if (g->offset[y][x] < 0) g->offset[y][x] = 0;
                } else {
                    int chase = (t == 43) ? ((fl >> 8) & 0x0F) : 0;
                    int step_dx = 0, step_dy = 0, step_off = 21;

                    if (chase > 0) {
                        /* Angry red snake: actively chase player! (i.java:13037-13050) */
                        int sdir = snake_seek_dir(g, x, y, g->px, g->py);
                        fl -= 256;
                        dir = sdir;
                        fl = (fl & ~7) | dir;
                        if (sdir != 0) {
                            step_dx = -DIR_G[sdir];
                            step_dy = -DIR_G[sdir + 8];
                            step_off = 18;
                        }
                    } else if ((fl & 0xFE0000) != 0) {
                        /* Chase ended: walk back to home tile before resuming route (13052-13069) */
                        int hx = (fl >> 17) & 0x7F;
                        int hy = (fl >> 24) & 0x7F;
                        if (x == hx && y == hy) {
                            fl &= ~0x7FFE0000;
                            dir = (fl < 0) ? 1 : 2;
                            fl = (fl & ~7) | dir | (dir << 12);
                        } else {
                            int sdir = snake_seek_dir(g, x, y, hx, hy);
                            dir = sdir;
                            fl = (fl & ~7) | dir;
                            if (sdir != 0) {
                                step_dx = -DIR_G[sdir];
                                step_dy = -DIR_G[sdir + 8];
                            }
                        }
                    } else if (dir == 0) {
                        /* Resume saved patrol direction from bits 12..14 (13070-13082) */
                        int saved_dir = (fl >> 12) & 7;
                        if (saved_dir < 1 || saved_dir > 4) saved_dir = 2;
                        dir = saved_dir;
                        fl = (fl & ~7) | dir;
                        if (enemy_can_enter(g, x - DIR_G[dir], y - DIR_G[dir + 8])) {
                            step_dx = -DIR_G[dir];
                            step_dy = -DIR_G[dir + 8];
                        }
                    } else {
                        /* Normal patrol step; reverse & store in bits 12..14 if blocked */
                        int nx = x - DIR_G[dir];
                        int ny = y - DIR_G[dir + 8];
                        if (enemy_can_enter(g, nx, ny)) {
                            step_dx = -DIR_G[dir];
                            step_dy = -DIR_G[dir + 8];
                            fl = (fl & ~0x7000) | (dir << 12);
                        } else {
                            int rev = opposite_dir(dir);
                            fl = (fl & ~(7 | 0x7000)) | (rev << 12);
                            dir = 0;
                        }
                    }

                    if (step_dx != 0 || step_dy != 0) {
                        int nx = x + step_dx, ny = y + step_dy;
                        g->tiles[y][x] = -1;
                        g->flags[y][x] = 0;
                        g->tiles[ny][nx] = t;
                        g->flags[ny][nx] = fl;
                        g->offset[ny][nx] = (int8_t)step_off;
                        moved_this_tick[ny][nx] = 1;
                        wake_around(g, x, y);
                        ex = nx * DR_TILE_PX + DIR_G[dir] * step_off;
                        ey = ny * DR_TILE_PX + DIR_G[dir + 8] * step_off;
                        dx = ex - ppx; if (dx < 0) dx = -dx;
                        dy = ey - ppy; if (dy < 0) dy = -dy;
                        if (dx < 18 && dy < 18) {
                            damage_player(g, 1, now_ms);
                            if (t == 43 && ((fl >> 8) & 0x0F) != 0)
                                g->flags[ny][nx] &= ~0xF00;
                        }
                        continue;
                    }
                    g->flags[y][x] = fl;
                }

                /* Player bounding-box collision check (i.java:13146) */
                ex = x * DR_TILE_PX + DIR_G[dir] * g->offset[y][x];
                ey = y * DR_TILE_PX + DIR_G[dir + 8] * g->offset[y][x];
                dx = ex - ppx; if (dx < 0) dx = -dx;
                dy = ey - ppy; if (dy < 0) dy = -dy;
                if (dx < 18 && dy < 18) {
                    damage_player(g, 1, now_ms);
                    if (t == 43 && ((fl >> 8) & 0x0F) != 0)
                        g->flags[y][x] &= ~0xF00;
                }
            }
        }
    }
}

/* 1:1 port of i.bp() (i.java:9113-9189): 16-direction compass needle */
static void update_compass(struct dr_game *g)
{
    int tx = g->exit_x, ty = g->exit_y;
    int dx, dy, r, dir;
    if (g->cp_threshold < g->cp_count && g->cp_threshold < 16) {
        tx = g->cp_coords[g->cp_threshold][0];
        ty = g->cp_coords[g->cp_threshold][1];
    }
    dx = tx - g->px;
    dy = ty - g->py;
    if (dy == 0) {
        dir = (dx < 0) ? 12 : 4;
    } else if (dx == 0) {
        dir = (dy < 0) ? 0 : 8;
    } else {
        r = dx * 128 / dy;
        if (r > 0) {
            if (r < 128) dir = (dx > 0) ? 7 : 15;
            else if (r > 128) dir = (dx > 0) ? 5 : 13;
            else dir = (dx > 0) ? 6 : 14;
        } else {
            if (r > -128) dir = (dx < 0) ? 9 : 1;
            else if (r < -128) dir = (dx < 0) ? 11 : 3;
            else dir = (dx < 0) ? 10 : 2;
        }
    }
    g->compass_dir = dir;
}

/* --- 1:1 c.java Cutscene & Tutorial Script Engine (demo.f + demoSpr.bin) --- */

static int16_t cs_i16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int32_t cs_i32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static size_t cs_op_len(const uint8_t *p, size_t rem)
{
    if (rem == 0) return 0;
    switch (p[0]) {
    case 0:  return rem >= 2 ? 2 : rem;
    case 1: case 9: case 13: return rem >= 7 ? 7 : rem;
    case 2:  return rem >= 6 ? (size_t)(6 + (uint16_t)cs_i16(p + 4)) : rem;
    case 4:  return rem >= 15 ? 15 : rem;
    case 5:  return rem >= 6 ? 6 : rem;
    case 6:  return rem >= 5 ? 5 : rem;
    case 10: return rem >= 2 ? 2 : rem;
    case 11: case 12: return rem >= 5 ? 5 : rem;
    case 16: case 17: return rem >= 4 ? 4 : rem;
    case 18: return rem >= 5 ? 5 : rem;
    case 25: return rem >= 7 ? 7 : rem;
    case 26: return rem >= 9 ? 9 : rem;
    case 27: return rem >= 3 ? (size_t)(3 + (uint16_t)cs_i16(p + 1)) : rem;
    default: return 1;
    }
}

static int start_cutscene(struct dr_game *g, int sid)
{
    struct dr_pack pk;
    const uint8_t *b = NULL;
    size_t bsz = 0, pos = 2;
    if (!g->demo_data || !dr_pack_open(&pk, g->demo_data, g->demo_size) ||
        !dr_pack_entry(&pk, 0, &b, &bsz) || bsz < 4)
        return 0;
    while (pos + 8 <= bsz) {
        int id = (uint16_t)cs_i16(b + pos);
        int nsteps = (uint16_t)cs_i16(b + pos + 2);
        uint32_t slen = (uint32_t)cs_i32(b + pos + 4);
        pos += 8;
        if (pos + slen > bsz) break;
        if (id == sid && slen >= 2) {
            int nspr = (uint16_t)cs_i16(b + pos);
            size_t off = (size_t)(2 + 2 * nspr);
            if (off <= slen && slen - off <= sizeof g->cs_script) {
                memcpy(g->cs_script, b + pos + off, slen - off);
                g->cs_script_len = slen - off;
                g->cs_pos = 0;
                g->cs_step = 0;
                g->cs_nsteps = nsteps;
                g->cs_tick = 0;
                g->cs_done_mask = 0;
                g->cs_walk_started = 0;
                g->cs_show_face = 0;
                g->cs_emo = -1;
                g->cs_flash_cnt = 0;
                g->cs_box_x = -226;
                g->cs_line = 0;
                g->dialogue_id = sid;
                g->move_dir = 0;
                g->move_off = 0;
                g->turning = 0;
                g->pushing = 0;
                g->push_timer = 6;
                g->shake = 0;
                return 1;
            }
        }
        pos += slen;
    }
    return 0;
}

static int wrap_cs_text(const struct dr_sprite *font, const char *s, int slen,
                        int max_w, int line_s[16], int line_e[16])
{
    int n = 0, i = 0, start = 0, last_sp = -1;
    while (i <= slen && n < 16) {
        if (i == slen || s[i] == '\n') {
            line_s[n] = start;
            line_e[n] = i;
            n++;
            start = i + 1;
            last_sp = -1;
            i++;
            continue;
        }
        if (s[i] == ' ') last_sp = i;
        {
            int w = 0;
            dr_sprite_measure_str(font, s, start, i + 1, &w, NULL);
            if (w > max_w && i > start) {
                if (last_sp > start) {
                    line_s[n] = start;
                    line_e[n] = last_sp;
                    n++;
                    start = last_sp + 1;
                    i = start;
                    last_sp = -1;
                    continue;
                }
                line_s[n] = start;
                line_e[n] = i;
                n++;
                start = i;
                last_sp = -1;
            }
        }
        i++;
    }
    return n;
}

/* 1:1 port of i.bz() (i.java:10162-10215): Angkor Room 5 rising-fire shaft */
static void tick_fire_escape(struct dr_game *g, uint64_t now_ms)
{
    if (g->room_mode != 1 || g->sp_fire_statue.n_anims <= 0 ||
        g->sp_fire_wall.n_anims <= 0)
        return;

    /* Step 0 -> 1: boulder rests on floor button (18, 63) */
    if (g->height > 63 && g->width > 18 &&
        g->tiles[63][18] == 0 && g->offset[63][18] <= 0 && g->fire_step == 0) {
        g->shake = 120;
        g->fire_step++;
    }

    if (g->fire_step == 3) {
        if (g->fire_statue_anim.anim == 0) {
            dr_anim_set(&g->fire_statue_anim, 1);
        } else if (g->fire_statue_anim.anim == 1 &&
                   dr_anim_is_done(&g->fire_statue_anim)) {
            dr_anim_set(&g->fire_statue_anim, 2);
            if (g->py == g->height - 4)
                g->fire_y = 817;
        }
    } else if (g->fire_statue_anim.anim != 0) {
        dr_anim_set(&g->fire_statue_anim, 0);
    }

    dr_anim_update(&g->fire_statue_anim);

    if (g->fire_statue_anim.anim == 2) {
        dr_anim_update(&g->fire_wall_anim);
        if (g->shake <= 10)
            g->shake = 60;
        if (g->fire_wall_anim.anim == 0) {
            if ((g->dialogue_id < 0 || g->fire_y < 46) && g->fire_y < 1704) {
                int min_y = g->height * DR_TILE_PX - (g->cam_y + DR_VIEW_H);
                g->fire_y++;
                if (g->fire_y < min_y)
                    g->fire_y = min_y;
                if (g->fire_y > 1704)
                    g->fire_y = 1704;
            }
            if (g->height * DR_TILE_PX - g->fire_y <= g->py * DR_TILE_PX + 18 &&
                g->px < 17) {
                g->invuln_ticks = 0;
                burn_player(g, g->hp > 0 ? g->hp : g->max_hp, now_ms);
                return;
            }
        } else if (dr_anim_is_done(&g->fire_wall_anim)) {
            dr_anim_set(&g->fire_wall_anim, 0);
        }
    }
}

static void finish_cutscene(struct dr_game *g, uint64_t now_ms)
{
    int done_id = g->dialogue_id;
    int d = (g->facing_dir >= 1 && g->facing_dir <= 4) ? g->facing_dir : 2;
    g->dialogue_id = -1;
    g->cs_show_face = 0;
    g->cs_emo = -1;
    g->cs_flash_cnt = 0;
    g->move_dir = 0;
    g->move_off = 0;
    g->turning = 0;
    g->pushing = 0;
    g->push_timer = 6;
    g->burning = 0;
    if (!(g->room_mode == 1 && g->fire_step >= 3))
        g->shake = 0;
    dr_anim_set(&g->player_anim, d - 1);
    snap_camera(g);
    /* i.java:7973-7984 (bE() case 4): freeze the view until the next move. */
    g->cam_freeze = 1;
    /* End of Tutorial Room 13 (br() i.java:9221-9229): trigger Medallion Gem scene! */
    if (g->cur_world == 0 && g->cur_room == 13 &&
        (done_id == 28 || ((g->px == 60 || g->px == 61) && g->py == 3))) {
        play_sfx(g, MUS_CLEAR, now_ms);
        g->medallion_slot = -1;
        g->state = DR_STATE_MEDALLION;
        g->state_timer = 0;
    }
}

static void tick_cutscene(struct dr_game *g, uint64_t now_ms)
{
    size_t pos = g->cs_pos;
    int sub_cnt = 1, k;

    /* Skip cutscene on LSK (Tab) or RSK (Esc), applying remaining room mutations */
    if (g->pressed & (DR_KEY_LSK | DR_KEY_RSK)) {
        while (pos < g->cs_script_len) {
            const uint8_t *p = g->cs_script + pos;
            size_t len = cs_op_len(p, g->cs_script_len - pos);
            if (len == 0) break;
            if (p[0] == 25 && len >= 7) {
                int x = cs_i16(p + 1), y = cs_i16(p + 3);
                uint8_t o = p[5], fl = p[6];
                if (x >= 0 && x < g->width && y >= 0 && y < g->height)
                    g->obj[y][x] = (o == 255) ? -1 : (((int32_t)fl << 8) | o);
            } else if (p[0] == 26 && len >= 9) {
                int x = cs_i16(p + 1), y = cs_i16(p + 3);
                if (x >= 0 && x < g->width && y >= 0 && y < g->height)
                    g->flags[y][x] = cs_i32(p + 5);
            }
            pos += len;
        }
        if (g->cur_world == 0 && g->cur_room == 13) {
            if (g->dialogue_id == 28) {
                g->px = 60;
                g->py = 3;
                g->move_off = 0;
                g->seal_vanish = 1;
            } else if (g->dialogue_id == 13) {
                /* Skipping SID 13 still drops the boulder into (40,8) to force reset */
                g->tiles[5][38] = -1;
                g->tiles[5][39] = -1;
                g->tiles[8][40] = 0;
                g->flags[8][40] = 0;
                g->px = 39;
                g->py = 5;
                g->move_off = 0;
            } else if (g->dialogue_id == 16) {
                /* Skipping SID 16 still traps player past fallen boulders to force * reset */
                g->tiles[5][44] = -1; g->tiles[5][45] = -1;
                g->tiles[6][44] = 0;  g->tiles[6][45] = 0;
                g->tiles[7][44] = 0;  g->tiles[7][45] = 0;
                g->px = 48;
                g->py = 5;
                g->move_off = 0;
            }
        } else if (g->cur_world == 0 && g->cur_room == 5 && g->dialogue_id == 3) {
            /* Skipping SID 3 completes the step onto y=36 and starts the fire wall */
            if (g->py == 37) {
                g->py = 36;
                g->move_off = 0;
                if ((g->obj[36][g->px] & 0xFF) == 1) {
                    g->fire_step++;
                    clear_connected_obj(g, g->px, 36, 1);
                }
            }
            if (g->fire_step >= 3) {
                dr_anim_set(&g->fire_statue_anim, 2);
                dr_anim_set(&g->fire_wall_anim, 0);
                g->shake = 60;
            }
        }
        finish_cutscene(g, now_ms);
        return;
    }

    if (pos >= g->cs_script_len) {
        finish_cutscene(g, now_ms);
        return;
    }

    if (g->cs_script[pos] == 0 && pos + 2 <= g->cs_script_len) {
        sub_cnt = g->cs_script[pos + 1];
        if (sub_cnt < 1) sub_cnt = 1;
        if (sub_cnt > 8) sub_cnt = 8;
        pos += 2;
    }

    for (k = 0; k < sub_cnt && pos < g->cs_script_len; ++k) {
        const uint8_t *p = g->cs_script + pos;
        size_t rem = g->cs_script_len - pos;
        size_t len = cs_op_len(p, rem);
        int done = (g->cs_done_mask & (1u << k)) != 0;
        if (len == 0) break;

        if (!done) {
            switch (p[0]) {
            case 1: { /* Smooth camera pan (tx, ty, ticks) */
                int tx = cs_i16(p + 1) * DR_TILE_PX - 108;
                int ty = cs_i16(p + 3) * DR_TILE_PX - 108;
                int ticks = cs_i16(p + 5);
                int max_x = g->width * DR_TILE_PX - DR_FB_W;
                int max_y = g->height * DR_TILE_PX - DR_VIEW_H;
                if (max_x < 0) max_x = 0;
                if (max_y < 0) max_y = 0;
                if (ticks <= 0) ticks = 1;
                if (g->cs_tick == 0) {
                    g->cs_cam_sx = g->cam_x;
                    g->cs_cam_sy = g->cam_y;
                }
                {
                    int t = g->cs_tick < ticks ? g->cs_tick + 1 : ticks;
                    g->cam_x = g->cs_cam_sx + (tx - g->cs_cam_sx) * t / ticks;
                    g->cam_y = g->cs_cam_sy + (ty - g->cs_cam_sy) * t / ticks;
                    if (g->cam_x < 0) g->cam_x = 0;
                    if (g->cam_x > max_x) g->cam_x = max_x;
                    if (g->cam_y < 0) g->cam_y = 0;
                    if (g->cam_y > max_y) g->cam_y = max_y;
                    g->cam_tx = g->cam_x;
                    g->cam_ty = g->cam_y;
                }
                if (g->cs_tick + 1 >= ticks) done = 1;
                break;
            }
            case 2: { /* Sliding dialogue box (nlines, box_y, str) */
                int nlines = p[1] ? p[1] : 2;
                int slen = (uint16_t)cs_i16(p + 4);
                int ls[16], le[16], total;
                g->cs_box_y = cs_i16(p + 2);
                if (g->cs_tick == 0) {
                    g->cs_box_x = -226;
                    g->cs_line = 0;
                }
                if (g->cs_box_x < 7) {
                    g->cs_box_x += 30;
                    if (g->cs_box_x > 7) g->cs_box_x = 7;
                } else if (g->pressed & DR_KEY_FIRE) {
                    total = wrap_cs_text(&g->sp_font, (const char *)(p + 6),
                                         slen, 218, ls, le);
                    g->cs_line += nlines;
                    if (g->cs_line >= total) done = 1;
                }
                break;
            }
            case 27: { /* Centered tutorial tip box */
                int slen = (uint16_t)cs_i16(p + 1);
                int ls[16], le[16], total;
                if (g->cs_tick == 0) g->cs_line = 0;
                if (g->pressed & DR_KEY_FIRE) {
                    total = wrap_cs_text(&g->sp_font, (const char *)(p + 3),
                                         slen, 192, ls, le);
                    g->cs_line += 2;
                    if (g->cs_line >= total) done = 1;
                }
                break;
            }
            case 6: /* Wait ticks */
                if (g->cs_tick >= cs_i32(p + 1)) done = 1;
                break;
            case 10: { /* Walk/push 1 tile in dir (c.java:1154-1188) */
                int dir = p[1];
                if (!g->cs_walk_started && g->move_off <= 0) {
                    g->facing_dir = dir;
                    g->move_dir = dir;
                    g->pushing = 0;
                    if (try_move(g, dir, now_ms)) {
                        g->cs_walk_started = 1;
                        dr_anim_set(&g->player_anim,
                                    g->pushing ? (dir == 2 ? 8 : 9) : (3 + dir));
                    } else if (g->pushing) {
                        /* Hold dir during 7-tick boulder push windup! */
                        dr_anim_set(&g->player_anim, dir == 2 ? 8 : 9);
                    } else {
                        done = 1;
                    }
                } else if (g->move_off > 0) {
                    g->move_off -= 6;
                    if (g->cur_world == 0 && g->cur_room == 13 &&
                        g->px == 61 && g->py == 3 && g->move_off == 6) {
                        spawn_fx(g, g->px * DR_TILE_PX, g->py * DR_TILE_PX, 5);
                        g->seal_vanish = 1;
                    }
                    if (g->move_off <= 0) {
                        g->move_off = 0;
                        g->move_dir = 0;
                        g->cs_walk_started = 0;
                        collect_at_player(g, now_ms);
                        dr_anim_set(&g->player_anim, (dir >= 1 && dir <= 4) ? dir - 1 : 1);
                        done = 1;
                    }
                } else {
                    g->cs_walk_started = 0;
                    done = 1;
                }
                update_camera(g);
                break;
            }
            case 11:
                g->cs_face = cs_i16(p + 1);
                g->cs_bg = cs_i16(p + 3);
                done = 1;
                break;
            case 12:
                g->cs_cx = cs_i16(p + 1);
                g->cs_cy = cs_i16(p + 3) + DR_VIEW_Y;
                g->cs_show_face = 1;
                if (g->cs_tick >= 5) done = 1;
                break;
            case 14:
                g->cs_show_face = 1;
                done = 1;
                break;
            case 15:
                g->cs_show_face = 0;
                g->cs_emo = -1;
                done = 1;
                break;
            case 16:
            case 17: {
                int emo = cs_i16(p + 1);
                int cnt = p[3];
                g->cs_emo = ((g->cs_tick >> 1) & 1) ? -1 : emo;
                if (g->cs_tick >= cnt * 2) {
                    g->cs_emo = (p[0] == 16) ? emo : -1;
                    done = 1;
                }
                break;
            }
            case 18: {
                int cnt = p[1];
                g->cs_flash_col = ((uint32_t)p[2] << 16) |
                                  ((uint32_t)p[3] << 8) | p[4];
                g->cs_flash_cnt = ((g->cs_tick & 1) == 0) ? 1 : 0;
                if (g->cs_tick >= cnt * 2) {
                    g->cs_flash_cnt = 0;
                    done = 1;
                }
                break;
            }
            case 25: {
                int x = cs_i16(p + 1), y = cs_i16(p + 3);
                uint8_t o = p[5], fl = p[6];
                if (x >= 0 && x < g->width && y >= 0 && y < g->height)
                    g->obj[y][x] = (o == 255) ? -1 : (((int32_t)fl << 8) | o);
                done = 1;
                break;
            }
            case 26: {
                int x = cs_i16(p + 1), y = cs_i16(p + 3);
                if (x >= 0 && x < g->width && y >= 0 && y < g->height)
                    g->flags[y][x] = cs_i32(p + 5);
                done = 1;
                break;
            }
            default:
                done = 1;
                break;
            }
            if (done)
                g->cs_done_mask |= (1u << k);
        }
        pos += len;
    }

    g->cs_tick++;
    if (g->cs_done_mask == ((1u << sub_cnt) - 1u)) {
        g->cs_pos = pos;
        g->cs_step++;
        g->cs_tick = 0;
        g->cs_done_mask = 0;
        g->cs_walk_started = 0;
        if (g->cs_pos >= g->cs_script_len)
            finish_cutscene(g, now_ms);
    }

    tick_fire_escape(g, now_ms);
    tick_chests(g, now_ms);
    tick_physics(g, now_ms);
    update_gates(g, now_ms);
    dr_anim_update(&g->player_anim);
}

static void apply_mallet_hit(struct dr_game *g, uint64_t now_ms)
{
    /* 1:1 i.f(int, int) (i.java:7534-7642): Mystic Mallet / Stone / Strong Hammer */
    static const int off_x[5] = { 0, 1, -1, 0, 0 };
    static const int off_y[5] = { 0, 0, 0, 1, -1 };
    int d = (g->facing_dir >= 1 && g->facing_dir <= 4) ? g->facing_dir : 2;
    int tx = g->px - DIR_G[d];
    int ty = g->py - DIR_G[d + 8];
    int block_hit = 0;
    int recoil = 0;
    int8_t t;
    int32_t o;

    if (tx < 0 || tx >= g->width || ty < 0 || ty >= g->height)
        return;

    t = g->tiles[ty][tx];
    o = g->obj[ty][tx];

    if (t == 30) {
        block_hit = 1;
        if (g->offset[ty][tx] == 0) {
            play_sfx(g, SFX_FUSE, now_ms);
            g->offset[ty][tx] = 1;
            g->wake[ty][tx] = 24;
        }
    } else if (t == 0) {
        if (g->mallet_level >= 8) {
            /* Strong Hammer shatters solid boulders (h() 7748) */
            block_hit = 1;
            play_sfx(g, SFX_FUSE, now_ms);
            g->tiles[ty][tx] = -1;
            g->flags[ty][tx] = 0;
            g->offset[ty][tx] = 0;
            g->obj[ty][tx] = (g->obj[ty][tx] & 0x0FFFFFFF) | (int32_t)(1u << 28);
            wake_around(g, tx, ty);
        } else {
            recoil = 1;
        }
    } else if (t == 8 && g->mallet_level >= 2) {
        block_hit = 1;
        g->tiles[ty][tx] = 54;
        g->offset[ty][tx] = 0;
        g->flags[ty][tx] = 0;
        wake_around(g, tx, ty);
    } else if (t == 16 || t >= 80 || ((o & 0xFF) == 7 && is_gate_closed(g, tx, ty))) {
        block_hit = 1;
        recoil = 1;
    }

    if (recoil) {
        /* Solid wall / boulder recoil (i.java:7581-7585: C(6), anim 41 + dir - 1) */
        play_sfx(g, SFX_SMASH, now_ms);
        if (41 + d - 1 < g->sp_player.n_anims)
            dr_anim_set(&g->player_anim, 41 + d - 1);
    }

    if (!block_hit) {
        int j;
        int ppx = tx * DR_TILE_PX, ppy = ty * DR_TILE_PX;
        for (j = 0; j < 5; ++j) {
            int nx = tx + off_x[j];
            int ny = ty + off_y[j];
            int8_t nt;
            if (nx < 0 || nx >= g->width || ny < 0 || ny >= g->height)
                continue;
            nt = g->tiles[ny][nx];
            if (nt == 19 || nt == 43) {
                int32_t fl = g->flags[ny][nx];
                int edir = fl & 7;
                int eoff = (edir == 0) ? 0 : g->offset[ny][nx];
                int ex = nx * DR_TILE_PX + DIR_G[edir] * eoff;
                int ey = ny * DR_TILE_PX + DIR_G[edir + 8] * eoff;
                int adx = ex - ppx, ady = ey - ppy;
                if (adx < 0) adx = -adx;
                if (ady < 0) ady = -ady;
                if (adx < 24 && ady < 24) {
                    g->mallet_hit_done = 1;
                    if (g->mallet_level >= 8) {
                        kill_enemy_at(g, nx, ny, now_ms);
                    } else if ((fl & 0xF8) == 0) {
                        /* 1:1 c(by, nx, ny) (i.java:7713-7726):
                         * Green snake (19): stuns (`0x78`), keeping patrol dir in bits 12..14.
                         * Red snake (43): decrements 2-hit armor (`0x18000`) & records home
                         * coords (`bits 17..30`) for post-stun chase; dies on 3rd mallet hit! */
                        int cur_dir = fl & 7;
                        if (cur_dir >= 1 && cur_dir <= 4 && ((fl >> 12) & 7) == 0)
                            fl |= (cur_dir << 12);
                        if (nt == 43) {
                            if ((fl & 0x18000) == 0) {
                                kill_enemy_at(g, nx, ny, now_ms);
                                continue;
                            }
                            fl -= 32768;
                            fl = (fl & ~0x7FFE0000) | ((nx & 0x7F) << 17) | ((ny & 0x7F) << 24);
                            if (cur_dir == 1 || cur_dir == 3)
                                fl |= (int32_t)0x80000000u;
                            else
                                fl &= 0x7FFFFFFF;
                        }
                        play_sfx(g, SFX_CRUSH, now_ms);
                        /* i.java:7713-7726 keeps bits 0..2 (dir); only bits 3..7
                         * are replaced with the stun value 0x78. */
                        g->flags[ny][nx] = (fl & ~0xF8) | 0x78;
                        g->offset[ny][nx] = 0;
                    }
                }
            }
        }
    }
}

/* --- Angkor Wat boss "The Great Anaconda" (i.java bu() 9623-9822 + helpers) --- */

static void boss_clear_block(struct dr_game *g)
{
    if (g->boss_block_x >= 0 && g->boss_block_y >= 0) {
        g->tiles[g->boss_block_y][g->boss_block_x] = -1;
        g->tiles[g->boss_block_y][g->boss_block_x + 1] = -1;
    }
    g->boss_block_x = -1;
    g->boss_block_y = -1;
}

static void boss_set_block(struct dr_game *g, int x, int y)
{
    g->tiles[y][x] = 50;
    g->tiles[y][x + 1] = 50;
    g->boss_block_x = x;
    g->boss_block_y = y;
}

static void boss_shatter(struct dr_game *g, int x, int y, uint64_t now_ms)
{
    g->tiles[y][x] = -1;
    g->flags[y][x] = 0;
    g->offset[y][x] = 0;
    g->obj[y][x] = (g->obj[y][x] & 0x0FFFFFFF) | (int32_t)(1u << 28);
    wake_around(g, x, y);
    play_sfx(g, SFX_CRUSH, now_ms);
}

/* i.java:9565 c(x, y) and 9594 d(): shatter boulders overlapping the body */
static int boss_hit_boulders(struct dr_game *g, int y0, int y1, uint64_t now_ms)
{
    int gx = boss_gx(g), x, y, hit = 0;
    if (y0 < 0) y0 = 0;
    if (y1 >= g->height) y1 = g->height - 1;
    for (x = gx; x <= gx + 1; ++x)
        for (y = y0; y <= y1; ++y)
            if (g->tiles[y][x] == 0) {
                boss_shatter(g, x, y, now_ms);
                hit = 1;
            }
    return hit;
}

/* i.java:9535 bt(): body contact damage */
static void boss_body_hit(struct dr_game *g, uint64_t now_ms)
{
    int gx = boss_gx(g);
    if ((g->px == gx || g->px == gx + 1) && !g->boss_hit_player) {
        int wy = boss_wy(g), oy = boss_oy(g);
        int pdir = g->turning ? 0 : g->move_dir;
        int ppy = g->py * DR_TILE_PX + DIR_G[pdir + 8] * g->move_off;
        if (ppy > wy - 40 - oy && ppy < wy + 256 - oy)
            damage_player(g, 1, now_ms);
    }
}

static int boss_next_slot(const struct dr_game *g)
{
    int n = g->px - 10;
    int s = n / 3;
    if (n == s * 3 + 2)
        s += (int)((g->frame % 50u) / 25u);
    if (s < 0) s = 0;
    if (s > 2) s = 2;
    return s;
}

static void boss_open_exit(struct dr_game *g, uint64_t now_ms)
{
    int zx, zy;
    g->puzzle_rem[0] = 0;
    play_sfx(g, SFX_ROCK_PUSH, now_ms);
    for (zy = 1; zy < g->height; ++zy) {
        for (zx = 0; zx < g->width; ++zx) {
            int32_t zo = g->obj[zy][zx];
            if ((zo & 0xFF) == 17 && ((zo >> 8) & 0xFF) == 0) {
                int32_t uo = g->obj[zy - 1][zx];
                int uk = uo & 0xFF;
                if (uk == 7 && ((uo >> 12) & 0x0F) == 0) {
                    g->obj[zy - 1][zx] = (uo & ~0xF000) | 0x1000;
                    wake_around(g, zx, zy - 1);
                } else if (uk == 14 || uk == 33) {
                    g->obj[zy - 1][zx] = uk;
                }
            }
        }
    }
    g->puzzle_zone = -1;
}

static void tick_angkor_boss(struct dr_game *g, uint64_t now_ms)
{
    int gx = boss_gx(g), want = -1, want_br = -1, x;
    int8_t *t2 = g->tiles[2];

    if (g->px >= 0 && g->px < g->width && g->py >= 0 && g->py < g->height &&
        g->tiles[g->py][g->px] == 50 && g->move_off < 12 && !g->boss_hit_player)
        damage_player(g, 1, now_ms);

    g->boss_timer++;
    if (t2[12] == -1) t2[12] = 31;
    if (t2[15] == -1) t2[15] = 31;

    switch (g->boss_state) {
    case 0:
        if (g->px >= 10) {
            g->boss_state = 6;
            g->boss_timer = 0;
        }
        break;
    case 6:
        if (g->boss_timer > 10) {
            g->boss_state = 1;
            want = 2;
            g->boss_timer = 0;
        }
        break;
    case 1:
        if (g->boss_timer > 40) {
            g->boss_state = 2;
            g->boss_timer = 0;
        } else if (g->boss_timer > 20) {
            boss_hit_boulders(g, 7, 8, now_ms);
            boss_set_block(g, gx, 8);
        }
        break;
    case 7:
        boss_clear_block(g);
        if (g->boss_timer > 80) {
            g->boss_state = 8;
            boss_open_exit(g, now_ms);
        }
        if ((g->boss_timer & 111) == 1)
            play_sfx(g, SFX_SWITCH, now_ms);
        break;
    case 3:
        if (g->boss_timer <= 40)
            break;
        if (g->boss_hp > 0) {
            if (g->boss_prev_state == 10) {
                g->boss_state = 9;
                g->boss_timer = 0;
            } else if (g->boss_prev_state == 2 || g->boss_prev_state == 1) {
                g->boss_state = 4;
                g->boss_timer = 0;
                want = 2;
            }
        } else {
            g->boss_state = 7;
            g->boss_timer = 0;
        }
        break;
    case 2:
        if (boss_hit_boulders(g, 7, 8, now_ms)) {
            g->boss_hp--;
            boss_clear_block(g);
            g->boss_prev_state = g->boss_state;
            g->boss_state = 3;
            want = 3;
            play_sfx(g, SFX_CRUSH, now_ms);
        }
        if (g->boss_timer > 15 && g->boss_anim.anim != 6)
            want = 6;
        if (g->boss_timer > 30) {
            g->boss_state = 4;
            g->boss_timer = 0;
            want = 0;
            boss_clear_block(g);
        }
        break;
    case 4: {
        int limit = (g->boss_hp <= 1) ? 5 : 10;
        if (g->boss_timer >= limit) {
            g->boss_state = 5;
            g->boss_timer = 0;
            want = 4;
        } else if (g->boss_timer > (limit >> 1) && g->boss_anim.anim != 1) {
            want = 1;
        }
        boss_hit_boulders(g, boss_top_tile(g), 10, now_ms);
        boss_body_hit(g, now_ms);
        break;
    }
    case 5:
        if (boss_wy(g) - 40 - boss_oy(g) <= 112) {
            /* bw(): ceiling shake + drop fresh boulders on the pillars */
            g->shake = 30;
            for (x = 12; x <= 15; x += 3)
                if (g->tiles[5][x] == -1)
                    g->tiles[2][x] = 0;
            g->boss_state = 10;
            boss_set_block(g, gx, 4);
        }
        boss_hit_boulders(g, boss_top_tile(g), 10, now_ms);
        boss_body_hit(g, now_ms);
        break;
    case 9:
        g->boss_timer -= 2;
        boss_body_hit(g, now_ms);
        if (boss_wy(g) - 40 - boss_oy(g) >= 280) {
            g->boss_state = 6;
            g->boss_timer = 0;
            g->boss_slot = boss_next_slot(g);
        }
        break;
    case 10:
        g->boss_timer--;
        boss_body_hit(g, now_ms);
        g->boss_sub++;
        if (g->boss_sub == 28)
            want = 7;
        if (g->boss_sub >= 50) {
            g->boss_sub = 0;
            g->boss_state = 11;
            boss_clear_block(g);
            want = 8;
            want_br = 2;
            g->boss_breath_on = 1;
        }
        break;
    case 11:
        g->boss_timer--;
        g->boss_sub++;
        if (g->boss_sub >= 12) {
            g->boss_sub = 0;
            g->boss_state = 9;
            want = 4;
            g->boss_hit_player = 0;
            g->boss_breath_on = 0;
        } else if (!g->boss_hit_player && g->py == 4 &&
                   g->px >= gx - 3 && g->px <= gx + 4) {
            burn_player(g, 1, now_ms);
            g->boss_hit_player = 1;
        }
        break;
    default:
        break;
    }

    if (want == -1) dr_anim_update(&g->boss_anim);
    else dr_anim_set(&g->boss_anim, want);
    if (g->boss_breath_on) {
        if (want_br == -1) dr_anim_update(&g->boss_breath_anim);
        else dr_anim_set(&g->boss_breath_anim, want_br);
    }
}

static int pan_camera_toward(struct dr_game *g, int tx, int ty, int speed)
{
    int max_x = g->width * DR_TILE_PX - DR_FB_W;
    int max_y = g->height * DR_TILE_PX - DR_VIEW_H;
    if (max_x < 0) max_x = 0;
    if (max_y < 0) max_y = 0;
    if (tx < 0) tx = 0;
    if (tx > max_x) tx = max_x;
    if (ty < 0) ty = 0;
    if (ty > max_y) ty = max_y;

    if (g->cam_x < tx) {
        g->cam_x += speed;
        if (g->cam_x > tx) g->cam_x = tx;
    } else if (g->cam_x > tx) {
        g->cam_x -= speed;
        if (g->cam_x < tx) g->cam_x = tx;
    }
    if (g->cam_y < ty) {
        g->cam_y += speed;
        if (g->cam_y > ty) g->cam_y = ty;
    } else if (g->cam_y > ty) {
        g->cam_y -= speed;
        if (g->cam_y < ty) g->cam_y = ty;
    }
    g->cam_tx = g->cam_x;
    g->cam_ty = g->cam_y;
    return g->cam_x == tx && g->cam_y == ty;
}

static int anim_frame_at(const struct dr_sprite *sp, int anim, int t)
{
    int nf = dr_sprite_anim_frames(sp, anim);
    int k, rem;
    if (nf <= 0)
        return 0;
    if (t < 0)
        t = 0;
    rem = t;
    for (k = 0; k < nf; ++k) {
        int ft = dr_sprite_aframe_time(sp, anim, k);
        if (ft <= 0)
            ft = 1;
        if (rem < ft)
            return k;
        rem -= ft;
    }
    return nf - 1;
}

/* 1:1 be() phase-5 sweep (i.java:7866-7904): swap the two fire/ice tile
 * families while the global fire phase crosses the midpoint. */
static void w1_fire_swap(struct dr_game *g)
{
    int x, y;
    for (y = 1; y + 1 < g->height; ++y) {
        for (x = 1; x + 1 < g->width; ++x) {
            int8_t t = g->tiles[y][x];
            if (t == 15) {
                g->tiles[y][x] = 34;
                wake_around(g, x, y);
            } else if (t == 16) {
                g->tiles[y][x] = 35;
                wake_around(g, x, y);
            } else if (t == 34) {
                g->tiles[y][x] = 15;
                wake_around(g, x, y);
            } else if (t == 35) {
                g->tiles[y][x] = 16;
                wake_around(g, x, y);
            }
        }
    }
}

/* 1:1 ce/cf driver (i.java:7844-7863): advance every other tick; stop at the
 * endpoints (0/9) and swap the fire/ice tiles when crossing 5. */
static void w1_fire_tick(struct dr_game *g, uint64_t now_ms)
{
    (void)now_ms;
    if (g->cur_world != 1 || g->fire_phase_dir == 0)
        return;
    if (g->frame & 2)
        return;
    g->fire_phase += g->fire_phase_dir;
    if (g->fire_phase <= 0) {
        g->fire_phase = 0;
        g->fire_phase_dir = 0;
    } else if (g->fire_phase >= 9) {
        g->fire_phase = 9;
        g->fire_phase_dir = 0;
    } else if (g->fire_phase == 5) {
        w1_fire_swap(g);
    }
}

/* 1:1 c() (i.java:7692-7711): standing on a fire source starts a phase cycle.
 * `start_world` is the room's hazard mode (i.x == 3); only world 1 uses it. */
static void w1_fire_trigger(struct dr_game *g, uint64_t now_ms)
{
    int8_t n;
    if (g->px < 0 || g->px >= g->width || g->py < 0 || g->py >= g->height)
        return;
    n = g->tiles[g->py][g->px];
    if (g->fire_phase_dir == 0 && n != 15 && n != 16) {
        play_sfx(g, SFX_SLIDE, now_ms);
        g->fire_phase_dir = (g->fire_phase <= 0) ? 1 : -1;
    }
}

static void tick_gameplay(struct dr_game *g, uint64_t now_ms)
{
    int i;

    if (g->shake > 0)
        g->shake--;

    if (g->puzzle_msg_ticks > 0) {
        g->puzzle_msg_ticks--;
        if (g->puzzle_msg_ticks == 0)
            g->puzzle_msg_id = -1;
    }

    if (g->dialogue_id >= 0) {
        /* Update particle FX during cutscenes too (e.g. Room 13 seal vanish!) */
        for (i = 0; i < DR_MAX_FX; ++i) {
            int nf;
            if (!g->fx[i].active) continue;
            nf = (g->fx[i].anim < g->sp_fx.n_anims)
               ? dr_sprite_anim_frames(&g->sp_fx, g->fx[i].anim) : 0;
            g->fx[i].frame++;
            if (g->fx[i].frame >= nf) g->fx[i].active = 0;
        }
        tick_cutscene(g, now_ms);
        return;
    }

    if (g->pressed & DR_KEY_RSK) {
        g->state = DR_STATE_PAUSE;
        g->pause_row = 0;
        return;
    }

    if (g->invuln_ticks > 0)
        g->invuln_ticks--;

    w1_fire_tick(g, now_ms);

    /* Update particle FX (i.java:7827-7839: b[T]++ until >= a[9].a(c[T])) */
    for (i = 0; i < DR_MAX_FX; ++i) {
        int nf;
        if (!g->fx[i].active)
            continue;
        nf = (g->fx[i].anim < g->sp_fx.n_anims) ? dr_sprite_anim_frames(&g->sp_fx, g->fx[i].anim) : 0;
        g->fx[i].frame++;
        if (g->fx[i].frame >= nf)
            g->fx[i].active = 0;
    }

    /* Death sequence */
    if (g->dead_ticks > 0) {
        g->dead_ticks--;
        if (g->burning && g->sp_player_burn.n_anims > 0) {
            if (!dr_anim_is_done(&g->player_burn_anim))
                dr_anim_update(&g->player_burn_anim);
        } else {
            dr_anim_update(&g->player_anim);
        }
        if (g->dead_ticks == 0) {
            g->lives--;
            if (g->lives >= 0) {
                dr_game_restore_checkpoint(g);
            } else {
                g->state = DR_STATE_GAME_OVER;
                g->state_timer = 0;
                play_sfx(g, MUS_GAME_OVER, now_ms);
            }
        }
        return;
    }

    /* Suicide shortcut (*) */
    if (g->pressed & DR_KEY_STAR) {
        damage_player(g, g->hp, now_ms);
        return;
    }

    if (g->room_mode == 1 && !g->exiting && g->puzzle_cam_state == 0) {
        tick_fire_escape(g, now_ms);
        if (g->dead_ticks > 0)
            return;
    }
    if (g->boss_mode == 4 && !g->exiting && g->puzzle_cam_state == 0)
        tick_angkor_boss(g, now_ms);

    /* 1:1 bE() (i.java:7973-7984, 11617-11659): puzzle riddle camera focus pan,
     * on-camera exit gate slam, and objective banner ("DEFEAT EVERYONE!", etc.) */
    if (g->puzzle_cam_state != 0) {
        if (g->move_off > 0) {
            g->move_off -= 6;
            if (g->move_off < 0) g->move_off = 0;
        }
        switch (g->puzzle_cam_state) {
        case 1:
            if (pan_camera_toward(g, g->puzzle_pan_x, g->puzzle_pan_y, 8)) {
                g->puzzle_cam_state = 2;
                g->puzzle_cam_timer = 40;
            }
            break;
        case 2:
            g->puzzle_cam_timer--;
            if (g->puzzle_cam_timer == 30 &&
                g->puzzle_focus_x >= 0 && g->puzzle_focus_y >= 0 &&
                (g->obj[g->puzzle_focus_y][g->puzzle_focus_x] & 0xFF) == 7) {
                slam_gate(g, g->puzzle_focus_x, g->puzzle_focus_y, now_ms);
            }
            if (g->puzzle_cam_timer <= 0) {
                g->puzzle_cam_state = 3;
                g->puzzle_pan_x = g->px * DR_TILE_PX - 108;
                g->puzzle_pan_y = g->py * DR_TILE_PX - 108;
                if (g->puzzle_zone >= 0 && g->puzzle_zone < 32) {
                    g->puzzle_msg_id = g->puzzle_str[g->puzzle_zone];
                    g->puzzle_msg_ticks = 80;
                }
            }
            break;
        case 3:
            if (pan_camera_toward(g, g->puzzle_pan_x, g->puzzle_pan_y, 5)) {
                g->puzzle_cam_state = 4;
                g->puzzle_cam_timer = 20;
            }
            break;
        case 4:
            g->puzzle_cam_timer--;
            if (g->puzzle_cam_timer <= 0) {
                g->puzzle_cam_state = 0;
                g->cam_freeze = 1;
            }
            break;
        default:
            g->puzzle_cam_state = 0;
            break;
        }
        tick_chests(g, now_ms);
        tick_physics(g, now_ms);
        update_gates(g, now_ms);
        update_compass(g);
        return;
    }

    /* Chest celebration freeze (i.java:8006: anim 40 or 48, 8795: C(4) fanfare) */
    if (g->player_anim.anim == 40 || g->player_anim.anim == 48) {
        int sfx_f = (g->player_anim.anim == 40) ? 12 : 6;
        if (!g->chest_sfx_played && g->player_anim.frame >= sfx_f) {
            g->chest_sfx_played = 1;
            play_sfx(g, SFX_CHEST_REWARD, now_ms);
        }
        if (g->chest_fx_anim >= 0 &&
            g->player_anim.frame >= (g->player_anim.anim == 40 ? 13 : 6)) {
            spawn_fx(g, g->px * DR_TILE_PX, (g->py - 1) * DR_TILE_PX, g->chest_fx_anim);
            g->chest_fx_anim = -1;
        }
        if (dr_anim_is_done(&g->player_anim)) {
            int d = g->facing_dir ? g->facing_dir : 2;
            int item = g->pickup_tile;
            g->pickup_tile = -1;
            g->pickup_count = 0;
            g->chest_sfx_played = 0;
            dr_anim_set(&g->player_anim, d - 1);
            /* Special item chest cutscenes (bQ() i.java:12724-12754) */
            if (item == 42) start_cutscene(g, 11);
            else if (item == 24) start_cutscene(g, 22);
            else if (item == 27) start_cutscene(g, 23);
            else if (item == 40) start_cutscene(g, 24);
            else if (item == 26) start_cutscene(g, 25);
            else if (item >= 51 && item <= 53) {
                /* bQ() i.java:12800-12824: boss crystal -> medallion slot */
                g->medallion_slot = (item == 53) ? 0 : (item == 51 ? 1 : 2);
                g->boss_gems |= (uint8_t)(1u << g->medallion_slot);
                play_sfx(g, MUS_CLEAR, now_ms);
                g->state = DR_STATE_MEDALLION;
                g->state_timer = 0;
            }
        } else {
            dr_anim_update(&g->player_anim);
        }
        tick_chests(g, now_ms);
        tick_physics(g, now_ms);
        tick_enemies(g, now_ms);
        update_gates(g, now_ms);
        update_compass(g);
        update_camera(g);
        return;
    }

    /* 1:1 i.ba() + i.be() movement, turning, and animation (i.java:7136, 7985-8160).
     *
     * Key rules verified against original JAR bytecode trace:
     * 1. Input dir `want_dir` is read from keys (1=U, 2=R, 3=D, 4=L).
     * 2. Turn-in-place (`turning = 1`, `aS & 0x1000`) ONLY triggers when the
     *    player is STOPPED (`move_dir == 0`) and presses a new direction
     *    different from `facing_dir`. While already moving (`move_dir != 0`),
     *    switching directions moves immediately without an in-place turn.
     * 3. `if (move_dir == 0 || move_off <= 0)` starts a new move/turn (`aR=18`),
     *    otherwise the `else` branch decrements `move_off -= 6` (exact 4 ticks
     *    per tile: 18 -> 12 -> 6 -> 0).
     * 4. Walk animation (`4..7`) is NOT reset to idle on `move_off == 0`; it
     *    only switches to idle (`0..3`) when `move_dir == 0` (stopped). */
    /* Tutorial Room 13 forced-* arrow prompt at (46, 7) (bA() 10226-10229) */
    if (g->cur_world == 0 && g->cur_room == 13 &&
        !g->tut_star_seen && g->move_off <= 0 && g->px == 46 && g->py == 7) {
        g->tut_star_arrow = 1;
        g->tut_star_seen = 1;
    }

    /* Fire-burn animation (o.f[1] a[3], i.java:8074, 8718-8732) */
    if (g->burning) {
        if (g->move_off > 0) {
            g->move_off -= 6;
            if (g->move_off < 0) g->move_off = 0;
        }
        if (dr_anim_is_done(&g->player_burn_anim)) {
            int d = (g->facing_dir >= 1 && g->facing_dir <= 4) ? g->facing_dir : 2;
            g->burning = 0;
            dr_anim_set(&g->player_anim, d - 1);
        } else {
            dr_anim_update(&g->player_burn_anim);
        }
        tick_chests(g, now_ms);
        tick_physics(g, now_ms);
        tick_enemies(g, now_ms);
        update_gates(g, now_ms);
        update_compass(g);
        update_camera(g);
        return;
    }

    /* Key-in-lock animation (i.java:8942-8962):
     * aframe 0 (10 ticks): hold key overhead (y - 12);
     * aframe 1 (7 ticks): reach left (17) or right (18) into lock, spend key,
     * mark lock unlocked (0x10000), and trigger gate opening + spinning key! */
    if (g->key_unlock_anim) {
        if (g->move_off > 0) {
            g->move_off -= 6;
            if (g->move_off < 0) g->move_off = 0;
        }
        if (g->player_anim.frame > 0 && !g->key_unlock_consumed) {
            int32_t *lo = &g->obj[g->key_unlock_y][g->key_unlock_x];
            int kind = *lo & 0xFF;
            if (kind == 9) {
                if (g->rkeys > 0) g->rkeys--;
            } else {
                if (g->bkeys > 0) g->bkeys--;
            }
            *lo |= 0x10000;
            g->key_unlock_consumed = 1;
            g->pickup_tile = -1;
        }
        if (dr_anim_is_done(&g->player_anim)) {
            g->key_unlock_anim = 0;
            g->key_unlock_consumed = 0;
            g->pickup_tile = -1;
            g->move_off = 0;
            dr_anim_set(&g->player_anim, (g->facing_dir ? g->facing_dir : 2) - 1);
        } else {
            dr_anim_update(&g->player_anim);
        }
        tick_chests(g, now_ms);
        tick_physics(g, now_ms);
        tick_enemies(g, now_ms);
        update_gates(g, now_ms);
        update_compass(g);
        update_camera(g);
        return;
    }

    /* Mystic Mallet / Hammer swing & recoil (i.java:8735-8748, 8906-8929) */
    if ((g->player_anim.anim >= 13 && g->player_anim.anim <= 16) ||
        (g->player_anim.anim >= 41 && g->player_anim.anim <= 46)) {
        if (g->player_anim.anim >= 13 && g->player_anim.anim <= 16 &&
            !g->mallet_hit_done &&
            g->player_anim.frame == 2 && g->player_anim.timer == 0) {
            apply_mallet_hit(g, now_ms);
        }
        if (dr_anim_is_done(&g->player_anim)) {
            int d = (g->facing_dir >= 1 && g->facing_dir <= 4) ? g->facing_dir : 2;
            g->mallet_hit_done = 0;
            g->move_dir = 0;
            g->move_off = 0;
            dr_anim_set(&g->player_anim, d - 1);
        } else {
            dr_anim_update(&g->player_anim);
        }
        tick_chests(g, now_ms);
        tick_physics(g, now_ms);
        tick_enemies(g, now_ms);
        update_gates(g, now_ms);
        update_compass(g);
        update_camera(g);
        return;
    }

    /* Exit walk-out (i.java:8163-8180): once the exit tile is reached the
     * explorer keeps walking off-screen for ~5 tiles before the clear screen. */
    if (g->exiting && g->move_off <= 0) {
        int d = g->exit_dir ? g->exit_dir : 2;
        g->px -= DIR_G[d];
        g->py -= DIR_G[d + 8];
        g->move_dir = d;
        g->facing_dir = d;
        g->move_off = 18;
        dr_anim_set(&g->player_anim, 3 + d);
        if (g->px < -5 || g->px > g->width + 5 ||
            g->py < -5 || g->py > g->height + 5) {
            play_sfx(g, MUS_CLEAR, now_ms);
            g->state = DR_STATE_LEVEL_CLEAR;
            g->state_timer = 0;
            return;
        }
        dr_anim_update(&g->player_anim);
        tick_chests(g, now_ms);
        tick_physics(g, now_ms);
        tick_enemies(g, now_ms);
        update_gates(g, now_ms);
        update_compass(g);
        update_camera(g);
        return;
    }

    {
        int want_dir = 0;

        /* 1:1 ba(): read directional input & Fire-on-checkpoint */
        if (g->intro_steps == 0) {
            if (g->keys & DR_KEY_UP) want_dir = 1;
            else if (g->keys & DR_KEY_DOWN) want_dir = 3;
            else if (g->keys & DR_KEY_LEFT) want_dir = 4;
            else if (g->keys & DR_KEY_RIGHT) want_dir = 2;
            else if (g->pressed & DR_KEY_FIRE) {
                if (g->has_checkpoint &&
                    g->px == g->cp_x && g->py == g->cp_y &&
                    (g->obj[g->py][g->px] & 0xFF) == 4) {
                    /* i.java:7222-7228: C(9) then cg() on checkpoint reset. */
                    play_sfx(g, SFX_CHECKPT, now_ms);
                    dr_game_restore_checkpoint(g);
                    return;
                }
                if (g->mallet_level >= 1 && g->move_dir == 0 && g->move_off <= 0) {
                    /* 1:1 ba() + be() (i.java:7310-7396, 8049-8054):
                     * Auto-face adjacent weak stone (30) or enemy, then swing mallet! */
                    static const int adj_dx[4] = { 0, 1, 0, -1 };
                    static const int adj_dy[4] = { -1, 0, 1, 0 };
                    int d = (g->facing_dir >= 1 && g->facing_dir <= 4) ? g->facing_dir : 2;
                    int fx = g->px - DIR_G[d], fy = g->py - DIR_G[d + 8];
                    int has_front = (fx >= 0 && fx < g->width && fy >= 0 && fy < g->height &&
                                     (g->tiles[fy][fx] == 30 || g->tiles[fy][fx] == 8 ||
                                      g->tiles[fy][fx] == 19 || g->tiles[fy][fx] == 43));
                    if (!has_front) {
                        int k;
                        for (k = 0; k < 4; ++k) {
                            int nx = g->px + adj_dx[k], ny = g->py + adj_dy[k];
                            if (nx >= 0 && nx < g->width && ny >= 0 && ny < g->height) {
                                int8_t nt = g->tiles[ny][nx];
                                if (nt == 30 || nt == 8 || nt == 19 || nt == 43) {
                                    d = k + 1;
                                    break;
                                }
                            }
                        }
                    }
                    g->facing_dir = d;
                    g->move_dir = 0;
                    g->move_off = 0;
                    g->turning = 0;
                    g->pushing = 0;
                    g->mallet_hit_done = 0;
                    if (13 + d - 1 < g->sp_player.n_anims)
                        dr_anim_set(&g->player_anim, 13 + d - 1);
                    tick_chests(g, now_ms);
                    tick_physics(g, now_ms);
                    tick_enemies(g, now_ms);
                    update_gates(g, now_ms);
                    update_compass(g);
                    update_camera(g);
                    return;
                }
            }

            /* 1:1 i.java:7465 + 6839 + 8999:
             * Turn-in-place ONLY when stopped (k == 0) AND turn_cooldown (int b) == 0.
             * Any directional input refreshes turn_cooldown = 10 ticks (0.5s). */
            if (want_dir != 0 && g->move_dir == 0 && g->turn_cooldown == 0 &&
                g->facing_dir != 0 && want_dir != g->facing_dir) {
                g->turning = 1;
            }
            if (want_dir != 0)
                g->turn_cooldown = 10;
        }
        if (g->turn_cooldown > 0 && want_dir == 0)
            g->turn_cooldown--;

        if (g->move_dir == 0 || g->move_off <= 0) {
            int moved = 0;
            g->move_dir = want_dir;
            if (g->intro_steps > 0) {
                g->move_dir = 2;
                g->intro_steps--;
                if (g->intro_steps == 0) {
                    /* Slam entrance gate shut (i.java:7992 -> j() -> C(14)) */
                    int gx = g->px - 1;
                    if (gx >= 0 && (g->obj[g->py][gx] & 0xFF) == 7) {
                        g->obj[g->py][gx] &= ~0xF000;
                        play_sfx(g, SFX_BOULDER, now_ms);
                    }
                }
            }

            if (g->move_dir >= 1 && g->move_dir <= 4) {
                if (g->turning) {
                    /* 1:1 i.java:8028-8035: rotate in place (4 ticks) */
                    g->facing_dir = g->move_dir;
                    g->move_off = 18;
                    g->pushing = 0;
                    g->push_timer = 6;
                    dr_anim_set(&g->player_anim, g->move_dir - 1);
                } else {
                    g->pushing = 0;
                    moved = try_move(g, g->move_dir, now_ms);
                    if (moved) {
                        if (g->pushing)
                            dr_anim_set(&g->player_anim, g->move_dir == 2 ? 8 : 9);
                        else
                            dr_anim_set(&g->player_anim, 3 + g->move_dir);
                    } else if (g->move_dir == 2 || g->move_dir == 4) {
                        /* Blocked horizontal push animation (i.java:10632-10637) */
                        g->facing_dir = g->move_dir;
                        g->pushing = 1;
                        dr_anim_set(&g->player_anim, g->move_dir == 2 ? 8 : 9);
                    } else {
                        g->facing_dir = g->move_dir;
                        dr_anim_set(&g->player_anim, g->move_dir - 1);
                    }
                }
            } else {
                /* Stopped (k == 0): switch to idle or overhead-danger anim */
                int d = g->facing_dir ? g->facing_dir : 2;
                g->pushing = 0;
                g->push_timer = 6;
                if (g->py > 0 && is_falling_kind(g->tiles[g->py - 1][g->px]) &&
                    g->tiles[g->py - 1][g->px] != 1) {
                    dr_anim_set(&g->player_anim, 11);
                } else {
                    dr_anim_set(&g->player_anim, d - 1);
                }
            }
        } else {
            g->move_off -= 6;
            if (g->move_off <= 0) {
                int was_turning = g->turning;
                g->move_off = 0;
                g->turning = 0;
                if (!was_turning) {
                    if (!g->exiting) {
                        collect_at_player(g, now_ms);
                        if (g->pending_cp) {
                            save_checkpoint(g);
                            g->pending_cp = 0;
                        }
                    }
                    /* g->exiting stays set: the walk-out starts next tick. */
                }
            }
        }
    }

    /* Standing next to a key lock starts the insert animation (cc()). */
    if (try_start_key_unlock(g)) {
        tick_chests(g, now_ms);
        tick_physics(g, now_ms);
        tick_enemies(g, now_ms);
        update_gates(g, now_ms);
        update_compass(g);
        update_camera(g);
        return;
    }

    /* Standing on a world-1 fire source (tile 18) toggles the ce/cf cycle
     * (1:1 i.c() at i.java:7692). */
    if (!g->exiting && g->cur_world == 1 &&
        g->px >= 0 && g->px < g->width && g->py >= 0 && g->py < g->height &&
        g->tiles[g->py][g->px] == 18) {
        w1_fire_trigger(g, now_ms);
    }

    /* Room triggers at player tile: obj 26 (bP() gate slam) & obj 0 (dialogue) */
    if (!g->exiting && g->move_off <= 6 &&
        g->px >= 0 && g->px < g->width && g->py >= 0 && g->py < g->height) {
        int32_t po = g->obj[g->py][g->px];
        int pok = po & 0xFF;
        if (pok == 26) {
            /* 1:1 bP() (i.java:12688-12703): slam entrance gate behind player with C(14),
             * and arm obj 17 puzzle clear-zone `cm` if `fl != 255` (playing C(1)). */
            int d = (g->facing_dir >= 1 && g->facing_dir <= 4) ? g->facing_dir : 2;
            int gx = g->px + DIR_G[d];
            int gy = g->py;
            int cm = (po >> 8) & 0xFF;
            slam_gate(g, gx, gy, now_ms);
            if (cm != 255 && cm < 32) {
                int zx, zy;
                g->puzzle_zone = cm;
                play_sfx(g, SFX_GATE, now_ms);
                if (g->puzzle_rem[cm] <= 0) {
                    /* Zone already cleared before stepping on trigger -> open exit gate */
                    for (zy = 1; zy < g->height; ++zy) {
                        for (zx = 0; zx < g->width; ++zx) {
                            int32_t zo = g->obj[zy][zx];
                            if ((zo & 0xFF) == 17 && ((zo >> 8) & 0xFF) == cm) {
                                int32_t uo = g->obj[zy - 1][zx];
                                int uk = uo & 0xFF;
                                if (uk == 7 && ((uo >> 12) & 0x0F) == 0)
                                    g->obj[zy - 1][zx] = (uo & ~0xF000) | 0x1000;
                                else if (uk == 14 || uk == 33)
                                    g->obj[zy - 1][zx] = uk;
                            }
                        }
                    }
                    g->puzzle_zone = -1;
                } else {
                    /* 1:1 v(cm) + bE() (i.java:11661-11695, 12697-12700):
                     * Find the open exit gate or locked reward chest above obj 17,
                     * smoothly pan camera to it, slam it shut on camera, pan back,
                     * and display the riddle objective banner! */
                    int fx = -1, fy = -1;
                    for (zy = 1; zy < g->height; ++zy) {
                        for (zx = 0; zx < g->width; ++zx) {
                            int32_t zo = g->obj[zy][zx];
                            if ((zo & 0xFF) == 17 && ((zo >> 8) & 0xFF) == cm) {
                                int32_t uo = g->obj[zy - 1][zx];
                                int uk = uo & 0xFF;
                                if ((uk == 7 && ((uo >> 12) & 0x0F) != 0) ||
                                    uk == 14 || uk == 33) {
                                    fx = zx;
                                    fy = zy - 1;
                                }
                            }
                        }
                    }
                    if (fx >= 0) {
                        g->puzzle_focus_x = fx;
                        g->puzzle_focus_y = fy;
                        g->puzzle_pan_x = fx * DR_TILE_PX - 108;
                        g->puzzle_pan_y = fy * DR_TILE_PX - 108;
                        g->puzzle_cam_state = 1;
                        g->puzzle_cam_timer = 0;
                        g->move_dir = 0;
                        g->turning = 0;
                        g->pushing = 0;
                        dr_anim_set(&g->player_anim, d - 1);
                    }
                }
            }
            g->obj[g->py][g->px] = -1;
        } else if (pok == 0 && g->dialogue_id < 0 && g->move_off <= 0) {
            int sid = (po >> 8) & 0xFF;
            int cx, cy;
            g->obj[g->py][g->px] = -1;
            if (sid != 10) {
                /* Each script c[j] plays at most once per room load (i.java:7943) */
                for (cy = 0; cy < g->height; ++cy) {
                    for (cx = 0; cx < g->width; ++cx) {
                        if ((g->obj[cy][cx] & 0xFF) == 0 &&
                            ((g->obj[cy][cx] >> 8) & 0xFF) == sid)
                            g->obj[cy][cx] = -1;
                        if ((g->cp_obj[cy][cx] & 0xFF) == 0 &&
                            ((g->cp_obj[cy][cx] >> 8) & 0xFF) == sid)
                            g->cp_obj[cy][cx] = -1;
                    }
                }
            }
            if (g->cur_world == 0 && g->cur_room == 13 && (sid == 13 || sid == 16))
                g->tut_reset_mode = sid;
            if (!start_cutscene(g, sid) &&
                sid == 28 && g->cur_world == 0 && g->cur_room == 13) {
                play_sfx(g, MUS_CLEAR, now_ms);
                g->medallion_slot = -1;
                g->state = DR_STATE_MEDALLION;
                g->state_timer = 0;
                return;
            }
        }
    }

    /* Update chests, boulder physics, enemies, & gates */
    tick_chests(g, now_ms);
    tick_physics(g, now_ms);
    tick_enemies(g, now_ms);
    update_gates(g, now_ms);

    /* Advance player animation once per tick (matches i.be() + g.b()) */
    dr_anim_update(&g->player_anim);

    update_compass(g);
    update_camera(g);
}

static void start_world_music(struct dr_game *g, uint64_t now_ms)
{
    /* i.java:1666: when a room finishes loading, this.a.b(16 + this.ap)
     * plays the world intro jingle (priority 30, so the checkpoint chime
     * at the entrance cannot interrupt it). */
    if (g->has_audio) {
        dr_audio_stop(&g->audio);
        dr_audio_play(&g->audio, MUS_WORLD_BASE + g->cur_world, now_ms);
    }
}

void dr_game_tick(struct dr_game *g, uint64_t now_ms)
{
    g->pressed = g->keys & ~g->prev_keys;
    g->prev_keys = g->keys;

    if (g->state != DR_STATE_PAUSE)
        g->frame++;

    switch (g->state) {
    case DR_STATE_SPLASH:
        g->state_timer++;
        if (g->state_timer >= 60 || (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK))) {
            g->state = DR_STATE_SOUND_PROMPT;
            g->state_timer = 0;
        }
        break;

    case DR_STATE_SOUND_PROMPT:
        if (g->pressed & (DR_KEY_UP | DR_KEY_DOWN | DR_KEY_LEFT | DR_KEY_RIGHT))
            g->sound_choice = !g->sound_choice;
        if (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)) {
            if (g->has_audio)
                dr_audio_set_enabled(&g->audio, g->sound_choice == 0);
            play_sfx(g, MUS_TITLE, now_ms);
            g->state = DR_STATE_TITLE;
            g->state_timer = 0;
        } else if (g->pressed & DR_KEY_RSK) {
            if (g->has_audio)
                dr_audio_set_enabled(&g->audio, 0);
            g->state = DR_STATE_TITLE;
            g->state_timer = 0;
        }
        break;

    case DR_STATE_TITLE:
        g->state_timer++;
        if (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)) {
            g->state = DR_STATE_MENU;
            g->menu_row = 0;
        }
        break;

    case DR_STATE_MENU:
        if (g->pressed & DR_KEY_UP)
            g->menu_row = (g->menu_row + 4) % 5;
        if (g->pressed & DR_KEY_DOWN)
            g->menu_row = (g->menu_row + 1) % 5;
        if (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)) {
            if (g->menu_row == 0) {
                /* New Game -> Angkor Opening Room 13 */
                g->lives = 5;
                if (dr_game_load_room(g, 0, 13)) {
                    g->state = DR_STATE_PLAYING;
                    start_world_music(g, now_ms);
                }
            } else if (g->menu_row == 1) {
                /* World / Room Select */
                g->select_world = g->cur_world;
                g->select_room = g->cur_room;
                g->state = DR_STATE_WORLD_SELECT;
            } else if (g->menu_row == 2) {
                /* Toggle Sound */
                if (g->has_audio) {
                    int on = !g->audio.enabled;
                    dr_audio_set_enabled(&g->audio, on);
                    if (on) play_sfx(g, MUS_TITLE, now_ms);
                }
            } else if (g->menu_row == 3) {
                /* Back to Title */
                g->state = DR_STATE_TITLE;
            } else if (g->menu_row == 4) {
                g->state = DR_STATE_QUIT;
            }
        } else if (g->pressed & DR_KEY_RSK) {
            g->state = DR_STATE_TITLE;
        }
        break;

    case DR_STATE_WORLD_SELECT:
        /* 1:1 2D layout from f.a / f.c:
         * 0 = Angkor (top-left), 1 = Bavaria (top-right), 2 = Tibet (bottom) */
        if (g->pressed & DR_KEY_LEFT) {
            if (g->select_world == 1 || g->select_world == 2)
                g->select_world = 0;
        } else if (g->pressed & DR_KEY_RIGHT) {
            if (g->select_world == 0 || g->select_world == 2)
                g->select_world = 1;
        } else if (g->pressed & DR_KEY_DOWN) {
            if (g->select_world == 0 || g->select_world == 1)
                g->select_world = 2;
        } else if (g->pressed & DR_KEY_UP) {
            if (g->select_world == 2)
                g->select_world = 0;
        }
        if (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)) {
            g->select_stage = 0;
            g->state = DR_STATE_STAGE_MAP;
        } else if (g->pressed & DR_KEY_RSK) {
            g->state = DR_STATE_MENU;
        }
        break;

    case DR_STATE_MEDALLION: {
        /* 1:1 i.c(int) (i.java:3488-3550): fly world gem from (10,10) at (+3,+2) px/tick
         * into exact slot center (120 + f.c[2*s], 136 + f.c[2*s+1]), flash 20 ticks,
         * then play sp_fx anim 5 sparkle before continuing to map! */
        static const int pin_xy[6] = { -24, -23, 24, -23, 0, 23 };
        int slot = (g->medallion_slot >= 0 && g->medallion_slot < 3) ? g->medallion_slot : 0;
        int tx = 120 + pin_xy[slot * 2];
        int ty = 136 + pin_xy[slot * 2 + 1];
        int fx_len = (g->sp_fx.n_anims > 5) ? dr_sprite_anim_frames(&g->sp_fx, 5) : 6;
        if (g->state_timer == 0) {
            g->med_x = 10;
            g->med_y = 10;
            g->med_flash = 0;
            g->med_fx = 0;
        }
        g->state_timer++;
        if (g->med_x < tx) { g->med_x += 3; if (g->med_x > tx) g->med_x = tx; }
        else if (g->med_x > tx) { g->med_x -= 3; if (g->med_x < tx) g->med_x = tx; }
        if (g->med_y < ty) { g->med_y += 2; if (g->med_y > ty) g->med_y = ty; }
        else if (g->med_y > ty) { g->med_y -= 2; if (g->med_y < ty) g->med_y = ty; }

        if (g->med_x == tx && g->med_y == ty) {
            if (g->med_flash < 20)
                g->med_flash++;
            else if (g->med_fx < fx_len)
                g->med_fx++;
        }
        if ((g->med_flash >= 20 && g->med_fx >= fx_len && g->state_timer >= 95) ||
            (g->state_timer >= 15 && (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)))) {
            if (g->medallion_slot >= 0 && g->medallion_slot < 2) {
                /* Boss crystal unlocked next world -> go to World Select */
                g->select_world = g->medallion_slot + 1;
                g->select_stage = 0;
                g->state = DR_STATE_WORLD_SELECT;
            } else {
                g->select_world = (slot >= 0 && slot < 3) ? slot : 0;
                g->select_stage = 0;
                g->state = DR_STATE_STAGE_MAP;
            }
        }
        break;
    }

    case DR_STATE_STAGE_MAP: {
        /* 1:1 port of i.cD() (i.java:16691-16840): directional graph navigation
         * without wraparound when a direction has no connected stage path. */
        const struct dr_world_map *wm = &g->stage_maps[g->select_world];
        int n = wm->count;
        int dkey = 0; /* 1=RIGHT, 2=UP, 3=DOWN, 4=LEFT (matches i.cD() var1_1) */
        if (n <= 0) n = (int)g->world_rooms[g->select_world];
        if (g->pressed & DR_KEY_UP)         dkey = 2;
        else if (g->pressed & DR_KEY_DOWN)  dkey = 3;
        else if (g->pressed & DR_KEY_LEFT)  dkey = 4;
        else if (g->pressed & DR_KEY_RIGHT) dkey = 1;
        if (dkey != 0 && wm->count > 0) {
            const struct dr_map_node *cur = &wm->stages[g->select_stage];
            int cand0 = -1, cand1 = -1, k;
            for (k = 0; k < cur->n_nbs; ++k) {
                int nx = cur->nbs[k][0], ny = cur->nbs[k][1];
                int ok = 0;
                if (dkey == 1 && nx > cur->gx) ok = 1;
                else if (dkey == 4 && nx < cur->gx) ok = 1;
                else if (dkey == 2 && ny < cur->gy) ok = 1;
                else if (dkey == 3 && ny > cur->gy) ok = 1;
                if (ok) {
                    if (cand0 < 0) cand0 = k;
                    else cand1 = k;
                }
            }
            if (cand0 >= 0) {
                int pick = cand0, m;
                if (cand1 >= 0) {
                    int x0 = cur->nbs[cand0][0], y0 = cur->nbs[cand0][1];
                    int x1 = cur->nbs[cand1][0], y1 = cur->nbs[cand1][1];
                    if (dkey == 1 || dkey == 4) {
                        int dx0 = cur->gx - x0; if (dx0 < 0) dx0 = -dx0;
                        int dx1 = cur->gx - x1; if (dx1 < 0) dx1 = -dx1;
                        if (y0 == cur->gy) pick = cand0;
                        else if (y1 == cur->gy) pick = cand1;
                        else pick = (dx0 > dx1) ? cand0 : cand1;
                    } else {
                        if (x0 == cur->gx) pick = cand0;
                        else if (x1 != cur->gx && x0 > x1) pick = cand0;
                        else pick = cand1;
                    }
                }
                for (m = 0; m < wm->count; ++m) {
                    if (wm->stages[m].gx == cur->nbs[pick][0] &&
                        wm->stages[m].gy == cur->nbs[pick][1]) {
                        g->select_stage = m;
                        break;
                    }
                }
            }
        } else if (dkey != 0 && n > 0) {
            if (dkey == 4 || dkey == 2)
                g->select_stage = (g->select_stage + n - 1) % n;
            else
                g->select_stage = (g->select_stage + 1) % n;
        }
        if (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)) {
            int room_id = (wm->count > 0)
                ? wm->stages[g->select_stage].room_id
                : g->select_stage;
            g->lives = 5;
            if (dr_game_load_room(g, g->select_world, room_id)) {
                g->state = DR_STATE_PLAYING;
                start_world_music(g, now_ms);
            }
        } else if (g->pressed & DR_KEY_RSK) {
            g->state = DR_STATE_WORLD_SELECT;
        }
        break;
    }

    case DR_STATE_PLAYING:
        tick_gameplay(g, now_ms);
        break;

    case DR_STATE_PAUSE:
        if (g->pressed & DR_KEY_UP)
            g->pause_row = (g->pause_row + 4) % 5;
        if (g->pressed & DR_KEY_DOWN)
            g->pause_row = (g->pause_row + 1) % 5;
        if (g->pressed & DR_KEY_RSK) {
            g->state = DR_STATE_PLAYING;
        } else if (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)) {
            if (g->pause_row == 0) {
                g->state = DR_STATE_PLAYING;
            } else if (g->pause_row == 1) {
                play_sfx(g, SFX_CHECKPT, now_ms);
                dr_game_restore_checkpoint(g);
                g->state = DR_STATE_PLAYING;
            } else if (g->pause_row == 2) {
                dr_game_load_room(g, g->cur_world, g->cur_room);
                g->state = DR_STATE_PLAYING;
            } else if (g->pause_row == 3) {
                if (g->has_audio) {
                    int on = !g->audio.enabled;
                    dr_audio_set_enabled(&g->audio, on);
                    if (on) start_world_music(g, now_ms);
                }
            } else if (g->pause_row == 4) {
                g->state = DR_STATE_MENU;
                play_sfx(g, MUS_TITLE, now_ms);
            }
        }
        break;

    case DR_STATE_LEVEL_CLEAR:
        g->state_timer++;
        if (g->state_timer >= 10 && (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK))) {
            /* Advance stage cursor to next connected main stage (i.N() 3121-3152) */
            const struct dr_world_map *wm = &g->stage_maps[g->cur_world];
            int cur_idx = -1, next_idx = -1, m, k;
            g->select_world = g->cur_world;
            for (m = 0; m < wm->count; ++m) {
                if (wm->stages[m].room_id == g->cur_room) {
                    cur_idx = m;
                    break;
                }
            }
            if (cur_idx >= 0) {
                const struct dr_map_node *nd = &wm->stages[cur_idx];
                next_idx = cur_idx;
                for (k = 0; k < nd->n_nbs; ++k) {
                    for (m = 0; m < wm->count; ++m) {
                        if (wm->stages[m].gx == nd->nbs[k][0] &&
                            wm->stages[m].gy == nd->nbs[k][1] &&
                            wm->stages[m].kind == 0 &&
                            wm->stages[m].room_id > nd->room_id) {
                            next_idx = m;
                        }
                    }
                }
                g->select_stage = next_idx;
            }
            g->state = DR_STATE_STAGE_MAP;
        }
        break;

    case DR_STATE_GAME_OVER:
        g->state_timer++;
        if (g->pressed & (DR_KEY_FIRE | DR_KEY_LSK)) {
            g->lives = 5;
            dr_game_load_room(g, g->cur_world, g->cur_room);
            g->state = DR_STATE_PLAYING;
            start_world_music(g, now_ms);
        } else if (g->pressed & DR_KEY_RSK) {
            g->state = DR_STATE_MENU;
            play_sfx(g, MUS_TITLE, now_ms);
        }
        break;

    case DR_STATE_QUIT:
        break;
    }
}

/* Right-aligned HUD number drawing (i.java:6507-6519) */
static void draw_hud_number(const struct dr_sprite *hud, struct dr_fb *fb,
                            int x, int y, int val)
{
    if (val < 0) val = 0;
    if (val == 0) {
        int w = hud->mod_wh ? hud->mod_wh[0] : 8;
        dr_sprite_draw_module(hud, fb, 0, x - w, y, 0);
        return;
    }
    while (val > 0) {
        int d = val % 10;
        int w = (d < hud->n_modules) ? hud->mod_wh[d * 2] : 8;
        x -= w;
        dr_sprite_draw_module(hud, fb, d, x, y, 0);
        val /= 10;
    }
}

/* 1:1 port of i.ah() HUD rendering (i.java:4887-4977) */
static void render_hud(struct dr_game *g)
{
    struct dr_sprite *hud = &g->sp_hud;
    struct dr_fb *fb = &g->fb;
    int low = g->hp <= 1 ? 1 : 0;
    int cap_w = (11 + low < hud->n_modules) ? hud->mod_wh[(11 + low) * 2] : 6;
    int seg_w = (15 < hud->n_modules) ? hud->mod_wh[15 * 2] : 8;
    int bx = 120 - 33 - (g->max_hp - 4) * cap_w / 2;
    int cur = 0, i;

    dr_fb_reset_clip(fb);

    /* Bottom bar at (120, 320) */
    dr_sprite_draw_frame(hud, fb, 0, 120, 320, 0);
    dr_sprite_draw_frame(hud, fb, 19, 120, 320, 0);
    dr_sprite_draw_frame(hud, fb, 1, 120, 320, 0);
    if (g->has_compass) {
        dr_sprite_draw_frame(hud, fb, 2, 122, 320, 0);
        dr_sprite_draw_frame(hud, fb, 3 + (g->compass_dir & 15), 122, 320, 0);
    }

    /* Stamina/HP bar at y = 320 - 29 = 291 */
    dr_sprite_draw_module(hud, fb, 11 + low, bx, 291, 0);
    cur += cap_w;
    for (i = 0; i < g->max_hp; ++i) {
        int filled = (g->hp <= 1 && i == 0 && ((g->frame >> 2) & 1) == 0) ||
                     (i < g->hp && g->hp > 1);
        int mod = (filled ? 15 : 13) + low;
        dr_sprite_draw_module(hud, fb, mod, bx + cur, 291, 0);
        cur += seg_w;
    }
    dr_sprite_draw_module(hud, fb, 17 + low, bx + cur, 291, 0);

    /* Gems & Red Gems */
    draw_hud_number(hud, fb, 120 + 70, 320 - 12, g->gems);
    draw_hud_number(hud, fb, 120 + 107, 320 - 12, g->red_gems);

    /* Top bar at (120, 0) */
    dr_sprite_draw_frame(hud, fb, 20, 120, 0, 0);
    draw_hud_number(hud, fb, 120 - 29, 18, g->lives);
    draw_hud_number(hud, fb, 120 + 47, 18, g->rkeys);
    draw_hud_number(hud, fb, 120 + 87, 18, g->bkeys);
}

/* 1:1 port of i.X() + i.c(Graphics) + i.az() world rendering */
static void render_world(struct dr_game *g)
{
    struct dr_fb *fb = &g->fb;
    int shake_y = 0;
    int cam_x = g->cam_x;
    int cam_y = g->cam_y;
    int x0, y0, x1, y1, x, y, i;

    if (g->shake > 0 && g->dialogue_id < 0) {
        shake_y = (int)((g->shake * g->frame) % ((g->shake >> 1) + 1)) % 12;
        if (shake_y > cam_y)
            shake_y = cam_y;
    }
    cam_y -= shake_y;

    dr_fb_set_clip(fb, 0, DR_VIEW_Y, DR_FB_W, DR_VIEW_H);
    dr_fb_fill_rect(fb, 0, DR_VIEW_Y, DR_FB_W, DR_VIEW_H, 0x101B18u);

    x0 = cam_x / DR_TILE_PX - 1;
    y0 = cam_y / DR_TILE_PX - 1;
    x1 = x0 + 12;
    y1 = y0 + 12;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= g->width) x1 = g->width - 1;
    if (y1 >= g->height) y1 = g->height - 1;

    /* Pass 1: Background floor & solid walls across entire viewport */
    for (y = y0; y <= y1; ++y) {
        for (x = x0; x <= x1; ++x) {
            int sx = x * DR_TILE_PX - cam_x;
            int sy = y * DR_TILE_PX - cam_y + DR_VIEW_Y;
            int8_t t = g->tiles[y][x];
            if (t < 80) {
                dr_sprite_draw_module(&g->sp_bg, fb, 0, sx, sy, 0);
                /* Tutorial Room 13 Giant Floor Seal (i.java:5372-5374: mmv.f[0] frames 4..28) */
                if (g->cur_world == 0 && g->cur_room == 13 &&
                    x >= 60 && x < 65 && y >= 2 && y < 7) {
                    int sf = 4 + (y - 2) * 5 + (x - 60);
                    if (sf < g->sp_world_map.n_frames)
                        dr_sprite_draw_frame(&g->sp_world_map, fb, sf, sx, sy, 0);
                }
            } else {
                dr_sprite_draw_frame(&g->sp_terrain, fb, t - 80, sx, sy, 0);
            }
        }
    }

    /* Tutorial Room 13 glowing Seal socket when stepped near (i.java:5359-5361) */
    if (g->cur_world == 0 && g->cur_room == 13 &&
        ((g->px == 60 && g->py == 3) || (g->px == 61 && g->py == 3)) &&
        g->sp_world_map.n_frames > 1) {
        dr_sprite_draw_frame(&g->sp_world_map, fb, 1,
                             1440 - cam_x, 48 - cam_y + DR_VIEW_Y, 0);
    }

    /* Pass 1b: Layer 2 objects & Layer 0 dynamic tiles (never clipped by next-row floor!) */
    for (y = y0; y <= y1; ++y) {
        for (x = x0; x <= x1; ++x) {
            int sx = x * DR_TILE_PX - cam_x;
            int sy = y * DR_TILE_PX - cam_y + DR_VIEW_Y;
            int8_t t = g->tiles[y][x];
            int32_t o = g->obj[y][x];
            int okind = o & 0xFF;

            /* Layer 2 objects */
            if (okind == 4) {
                int active = ((o >> 8) >= g->cp_threshold);
                int f = active ? (int)((g->frame >> 1) % 7) : 7;
                if (f < g->sp_checkpoint.n_frames)
                    dr_sprite_draw_frame(&g->sp_checkpoint, fb, f, sx, sy, 0);
            } else if (okind == 5 || okind == 28) {
                dr_sprite_draw_module(&g->sp_exit, fb, 0, sx, sy, 0);
            } else if (okind == 7) {
                int st = ((o >> 12) & 0x0F) - 1;
                int up_lock = (y > 0 && ((g->obj[y - 1][x] & 0xFF) == 8 ||
                                         (g->obj[y - 1][x] & 0xFF) == 9));
                if (st < 0) st = 0;
                if (!up_lock && st < g->sp_gate.n_frames)
                    dr_sprite_draw_frame(&g->sp_gate, fb, st, sx, sy, 0);
                if (st + 3 < g->sp_gate.n_frames)
                    dr_sprite_draw_frame(&g->sp_gate, fb, st + 3, sx, sy, 0);
            } else if (okind == 6) {
                /* 1:1 aC() (i.java:4008-4013, 5903-5941): gen2.f[9] (24x13) stone floor button,
                 * sinking up to +12px into the floor tile below as player/boulder steps on it. */
                if (g->sp_button.n_modules > 0) {
                    int bh = g->sp_button.mod_wh[1];
                    int dep = 0;
                    int pdir = g->turning ? 0 : g->move_dir;
                    if ((is_falling_kind(t) || t == 48) && g->offset[y][x] <= 12) {
                        dep = 12 - g->offset[y][x];
                    } else if (g->px == x && g->py == y) {
                        if (g->turning)
                            dep = 12;
                        else if (g->move_off <= 12)
                            dep = 12 - g->move_off;
                    } else if ((g->px == x - 1 && g->py == y && pdir == 4 && g->move_off > 12) ||
                               (g->px == x + 1 && g->py == y && pdir == 2 && g->move_off > 12)) {
                        dep = g->move_off - 12;
                    }
                    dr_fb_set_clip(fb, sx, sy, DR_TILE_PX, DR_TILE_PX);
                    dr_sprite_draw_module(&g->sp_button, fb, 0, sx,
                                          sy + DR_TILE_PX - bh + dep, 0);
                    dr_fb_set_clip(fb, 0, DR_VIEW_Y, DR_FB_W, DR_VIEW_H);
                }
            } else if (okind == 8 || okind == 9) {
                /* 1:1 aG() (i.java:6078-6097): wall keyhole (palette 0=red, 1=blue),
                 * spinning frames 1..6 while gate opens (0x20000), resting at 1 once open! */
                if (g->sp_switches.n_frames > 0) {
                    int kf = (o & 0x20000) ? (1 + (int)((g->frame >> 2) % 6u)) :
                             ((o & 0x10000) ? 1 : 0);
                    if (kf >= g->sp_switches.n_frames) kf = 0;
                    g->sp_switches.cur_palette =
                        (okind == 8 && g->sp_switches.n_palettes > 1) ? 1 : 0;
                    dr_sprite_draw_frame(&g->sp_switches, fb, kf, sx, sy, 0);
                    g->sp_switches.cur_palette = 0;
                }
            } else if (okind == 14 || okind == 33) {
                /* 1:1 i.l(int) (i.java:4875-4885): silver (14) or gold (33) chest */
                const struct dr_sprite *csp =
                    (okind == 14) ? &g->sp_chest_silver : &g->sp_chest;
                if (csp->n_anims > 0) {
                    int cf = (o >> 8) & 0xFF;
                    int nf = dr_sprite_anim_frames(csp, 0);
                    if (cf == 255) cf = 0;
                    if (cf >= nf) cf = nf - 1;
                    dr_sprite_draw_aframe(csp, fb, 0, cf, sx, sy, 0);
                }
            }

            /* Layer 0 interactive tiles (hidden if inside a closed chest) */
            if (t >= 0 && t < 80 &&
                !((okind == 14 || okind == 33) && (((o >> 8) & 0xFF) == 0 || ((o >> 8) & 0xFF) == 255))) {
                int32_t fl = g->flags[y][x];
                int dir = fl & 7;
                int off = g->offset[y][x];
                int ox = sx + ((fl & 512) ? -off * DIR_G[dir] : off * DIR_G[dir]);
                int oy = sy + ((fl & 512) ? (off * off / 24) : off * DIR_G[dir + 8]);

                switch (t) {
                case 0:
                case 8:
                case 9:
                case 47: {
                    int rot = (fl >> 3) & 7;
                    if (rot < g->sp_boulder.n_modules)
                        dr_sprite_draw_module(&g->sp_boulder, fb, rot, ox, oy, 0);
                    break;
                }
                case 1:
                    g->sp_diamond.cur_palette = 0;
                    dr_sprite_draw_module(&g->sp_diamond, fb, 0, ox, oy, 0);
                    break;
                case 2:
                case 41:
                    g->sp_diamond.cur_palette = (g->sp_diamond.n_palettes > 1) ? 1 : 0;
                    dr_sprite_draw_module(&g->sp_diamond, fb, 0, ox, oy, 0);
                    g->sp_diamond.cur_palette = 0;
                    break;
                case 4:
                case 5:
                    if (g->sp_keys.n_modules > 0) {
                        g->sp_keys.cur_palette =
                            (t == 5 && g->sp_keys.n_palettes > 1) ? 1 : 0;
                        dr_sprite_draw_module(&g->sp_keys, fb, 0, sx, sy, 0);
                        g->sp_keys.cur_palette = 0;
                    }
                    break;
                case 6:
                case 7:
                    dr_sprite_draw_module(&g->sp_heart, fb,
                                          (t == 7 && g->sp_heart.n_modules > 1) ? 1 : 0,
                                          sx, sy, 0);
                    break;
                case 10:
                    dr_sprite_draw_module(&g->sp_leaves, fb, 0, sx, sy, 0);
                    break;
                case 11: {
                    /* 1:1 aE() (i.java:5975-6051): wall-crawling fireball (gen1.f[4] a[6]) */
                    int fade = (fl >> 8) & 0x0F;
                    if (fade < 4 && g->sp_fireball.n_modules > 0) {
                        int m = (fade == 0) ? (int)((g->frame >> 1) % 3u) : (2 + fade);
                        int fx = sx + off * DIR_G[dir] + 2;
                        int fy = sy + off * DIR_G[dir + 8] + 2;
                        int cw = (fl & 16) != 0;
                        if (m >= g->sp_fireball.n_modules)
                            m = g->sp_fireball.n_modules - 1;
                        if (!cw) {
                            if (dir == 1) fx += 4;
                            else if (dir == 2) fy += 4;
                            else if (dir == 3) fx -= 4;
                            else if (dir == 4) fy -= 4;
                        } else {
                            if (dir == 1) fx -= 4;
                            else if (dir == 2) fy -= 4;
                            else if (dir == 3) fx += 4;
                            else if (dir == 4) fy += 4;
                        }
                        dr_sprite_draw_module(&g->sp_fireball, fb, m, fx, fy, 0);
                    }
                    break;
                }
                case 12:
                case 14:
                {
                    /* Padlock doors (i.java:4770-4790: cm.f[5] modules 1 & 0 + lock_gems) */
                    int key_door = (t != 12);
                    if (g->sp_lock.n_modules >= 2) {
                        dr_sprite_draw_module(&g->sp_lock, fb, 1, sx + 6, sy + (key_door ? -5 : 0), 0);
                        dr_sprite_draw_module(&g->sp_lock, fb, 0, sx + 3, sy + 7, 0);
                    }
                    if (!key_door) {
                        int d0_w = (g->sp_hud.n_modules > 0 && g->sp_hud.mod_wh)
                                 ? g->sp_hud.mod_wh[0] : 8;
                        int n4 = (g->lock_gems < 10) ? ((d0_w >> 1) + 1) : 0;
                        draw_hud_number(&g->sp_hud, fb, sx + 19 - n4, sy + 13, g->lock_gems);
                    }
                    break;
                }
                case 19:
                case 43: {
                    /* 1:1 i.c(byte) (i.java:5848-5901):
                     * World 0/2 = gen1.f[5] snakes, World 1 = gen1.f[7] spiders.
                     * Palette 0 for tile 19, palette 1 for tile 43 (red). */
                    struct dr_sprite *esp =
                        (g->cur_world == 1) ? &g->sp_snake : &g->sp_spider;
                    /* i.c(byte) sets bN/bO = offset*g[dir] with no bounce/bit-9
                     * transform. Bit 9 is part of the red-snake chase counter
                     * (bits 8..11), so the generic `fl & 512` bounce above must
                     * not be applied here or the sprite jitters during a chase. */
                    int snx = sx + off * DIR_G[dir];
                    int sny = sy + off * DIR_G[dir + 8];
                    if (esp->n_anims > 0) {
                        int stun = (fl >> 3) & 0x1F;
                        int anim_id, af, nf;
                        int saved_pal = esp->cur_palette;
                        if (t == 43 && esp->n_palettes > 1)
                            esp->cur_palette = 1;
                        else if (g->cur_world == 2 && esp->n_palettes > 2)
                            esp->cur_palette = 2;
                        else
                            esp->cur_palette = 0;
                        if (g->cur_world == 1) {
                            anim_id = (stun > 0 && esp->n_anims > 2) ? 2 : 0;
                            nf = dr_sprite_anim_frames(esp, anim_id);
                            af = nf > 0 ? (int)(g->frame % (uint32_t)nf) : 0;
                        } else {
                            int disp_dir = (dir >= 1 && dir <= 4) ? dir : ((fl >> 12) & 7);
                            anim_id = (stun > 0 && esp->n_anims > 4) ? 4 :
                                      (disp_dir >= 1 && disp_dir <= 4 ? disp_dir - 1 : 0);
                            if (anim_id >= esp->n_anims) anim_id = 0;
                            nf = dr_sprite_anim_frames(esp, anim_id);
                            af = nf > 0 ? (int)((g->frame >> 1) % (uint32_t)nf) : 0;
                        }
                        dr_sprite_draw_aframe(esp, fb, anim_id, af, snx, sny, 0);
                        esp->cur_palette = saved_pal;
                    }
                    break;
                }
                case 22:
                case 23:
                    /* 1:1 i.b(byte) (i.java:5003-5015): wall flame/dart trap */
                    if (g->sp_spikes.n_frames > 1)
                        dr_sprite_draw_frame(&g->sp_spikes, fb,
                                             (t == 23) ? 0 : 1, sx, sy, 0);
                    if (g->sp_trap_jet.n_anims > 0) {
                        g->trap_anim.x = (t == 23) ? sx : (sx + DR_TILE_PX);
                        g->trap_anim.y = sy;
                        g->trap_anim.flags = (t == 23) ? 1 : 0;
                        dr_anim_draw(&g->trap_anim, fb);
                    }
                    break;
                case 24:
                case 26:
                case 27: {
                    int hm = (t == 27) ? 1 : (t == 26 ? 2 : 0);
                    if (hm < g->sp_mallet_item.n_modules)
                        dr_sprite_draw_module(&g->sp_mallet_item, fb, hm, sx, sy, 0);
                    break;
                }
                case 28:
                    /* Spear trap (i.java:6419-6459) */
                    if (g->sp_spear.n_frames > 0) {
                        int sdir = ((fl & 7) == 3) ? 1 : -1;
                        int base_f = (sdir == 1) ? 0 : 3;
                        int ext = 0, segs = 1, j;
                        spear_timing(g->frame, (fl & 8) != 0, &ext, &segs);
                        for (j = 0; j < segs; ++j) {
                            int sf = base_f + j * sdir;
                            if (sf >= 0 && sf < g->sp_spear.n_frames)
                                dr_sprite_draw_frame(&g->sp_spear, fb, sf,
                                                     sx + 3, sy + sdir * (ext - j * DR_TILE_PX), 0);
                        }
                    }
                    break;
                case 30:
                    /* Weak stone / barrel (gen0.f[7] a[20], i.java:4161-4165) */
                    if (g->sp_explosion.n_anims > 0) {
                        int nf = dr_sprite_anim_frames(&g->sp_explosion, 0);
                        int ef = (off > 0) ? ((off - 1) * 7 / 16) : 0;
                        if (ef >= nf) ef = nf - 1;
                        dr_sprite_draw_aframe(&g->sp_explosion, fb, 0, ef, sx, sy, 0);
                    }
                    break;
                case 15:
                case 16:
                case 34:
                case 35: {
                    /* 1:1 fire/ice tiles (i.java:3884-3897, 3975-3991, 4167-4190).
                     * a[14]/a[15] are both slot 57 (gen2.f[4]) with palette 1/0. */
                    int ph = g->fire_phase;
                    int show = 0, pal = 0, fr = 0;
                    if (t == 34 && ph >= 5) {
                        show = 1;
                        pal = 1;
                        fr = (ph * 5) / 10;
                    } else if (t == 35 && ph <= 5) {
                        show = 1;
                        pal = 0;
                        fr = 4 - (ph * 5) / 10;
                    } else if (t == 15 && ph == 0) {
                        show = 1;
                        pal = 1;
                        fr = 0;
                    } else if (t == 16 && ph == 9) {
                        show = 1;
                        pal = 0;
                        fr = 0;
                    }
                    if (show && g->sp_fire_flame.n_frames > 0) {
                        if (fr < 0) fr = 0;
                        if (fr >= g->sp_fire_flame.n_frames)
                            fr = g->sp_fire_flame.n_frames - 1;
                        g->sp_fire_flame.cur_palette =
                            (pal && g->sp_fire_flame.n_palettes > 1) ? 1 : 0;
                        dr_sprite_draw_frame(&g->sp_fire_flame, fb, fr, sx, sy, 0);
                        g->sp_fire_flame.cur_palette = 0;
                    }
                    break;
                }
                case 37: {
                    /* 1:1 i.bU() render (i.java:4167-4170): frame = (timer-1)*3/8 */
                    int fr = (off - 1) * 3 / 8;
                    if (fr < 0) fr = 0;
                    if (g->sp_ice_shard.n_modules > 0 &&
                        fr >= g->sp_ice_shard.n_modules)
                        fr = g->sp_ice_shard.n_modules - 1;
                    if (g->sp_ice_shard.n_modules > 0)
                        dr_sprite_draw_module(&g->sp_ice_shard, fb, fr, sx, sy, 0);
                    break;
                }
                case 44: {
                    /* 1:1 i.ae() (i.java:4747-4765): W2 ember, gen3.f[4] (a[27]) */
                    int st = (fl & 0x38) >> 3;
                    int fr = off, oy44 = 0;
                    if (st == 3) {
                        fr = 0;
                        oy44 = -off;
                    } else if (st == 1) {
                        int nf = dr_sprite_anim_frames(&g->sp_w2_ember, 1);
                        fr = nf > 0 ? ((off >> 1) % nf) : 0;
                    }
                    if (fr < 0) fr = 0;
                    if (g->sp_w2_ember.n_frames > 0 &&
                        fr >= g->sp_w2_ember.n_frames)
                        fr = g->sp_w2_ember.n_frames - 1;
                    if (g->sp_w2_ember.n_frames > 0)
                        dr_sprite_draw_frame(&g->sp_w2_ember, fb, fr,
                                             sx, sy + oy44, 0);
                    break;
                }
                case 45: {
                    /* 1:1 i.aK() (i.java:6168-6190): W2 flame, gen3.f[5] (a[28]) */
                    int aid = off & 0xF;
                    if (aid >= g->sp_w2_flame.n_anims)
                        aid = 0;
                    if (g->sp_w2_flame.n_anims > 0) {
                        int fr = anim_frame_at(&g->sp_w2_flame, aid, off);
                        dr_sprite_draw_aframe(&g->sp_w2_flame, fb, aid, fr,
                                              sx, sy, 0);
                    }
                    break;
                }
                case 46: {
                    /* 1:1 i.ad() (i.java:4724-4745): W2 fire demon, gen3.f[7] (a[29]) */
                    int aid = fl & 0x1F;
                    if (aid >= g->sp_w2_demon.n_anims)
                        aid = 0;
                    if (g->sp_w2_demon.n_anims > 0) {
                        int fr = anim_frame_at(&g->sp_w2_demon, aid, off);
                        dr_sprite_draw_aframe(&g->sp_w2_demon, fb, aid, fr,
                                              sx, sy, 0);
                    }
                    break;
                }
                case 48: {
                    /* 1:1 i.Z() (i.java:4626-4644): W2 blue tile, gen3.f[2] (a[32]) */
                    int n = off;
                    int n3 = n & 7;
                    int bl = (n & 0x10) == 0;
                    int fr = ((bl && n3 == 2) || (!bl && n3 == 4)) ? 2 : (bl ? 1 : 0);
                    int bx = sx + n * DIR_G[n3];
                    int by = sy + n * DIR_G[n3 + 8];
                    if (fr >= g->sp_w2_blue.n_frames) fr = 0;
                    if (g->sp_w2_blue.n_frames > 0)
                        dr_sprite_draw_frame(&g->sp_w2_blue, fb, fr, bx, by, 0);
                    break;
                }
                case 36:
                    /* Gunpowder bomb (gen0.f[8] a[5], i.java:4997-5001) */
                    if (g->sp_bomb.n_anims > 0) {
                        int ba = (off == 1 && g->sp_bomb.n_anims > 1) ? 1 : 0;
                        int nf = dr_sprite_anim_frames(&g->sp_bomb, ba);
                        int bf = nf > 0 ? (int)((g->frame >> 1) % (uint32_t)nf) : 0;
                        dr_sprite_draw_aframe(&g->sp_bomb, fb, ba, bf, sx, sy, 0);
                    }
                    break;
                case 54:
                    /* Crumbling rock explosion (gen0.f[3] a[7], i.java:4442-4443) */
                    if (g->sp_crumble.n_anims > 0) {
                        int nf = dr_sprite_anim_frames(&g->sp_crumble, 0);
                        int rem = off, af = 0, k;
                        for (k = 0; k < nf; ++k) {
                            int ft = dr_sprite_aframe_time(&g->sp_crumble, 0, k);
                            af = k;
                            if (rem < ft) break;
                            rem -= ft;
                        }
                        dr_sprite_draw_aframe(&g->sp_crumble, fb, 0, af, sx, sy, 0);
                    }
                    break;
                default:
                    break;
                }
            }
        }
    }

    /* Pass 1c: Angkor boss body, breath, pit rims (i.java au() 5453-5535) */
    if (g->boss_mode == 4 && g->sp_boss.n_anims > 0) {
        int gx = boss_gx(g), n;
        if (g->boss_state != 0 && g->boss_state != 6 && g->boss_state != 8) {
            struct dr_anim *ba = &g->boss_anim;
            ba->x = gx * DR_TILE_PX - cam_x;
            ba->y = boss_wy(g) - cam_y + DR_VIEW_Y;
            dr_anim_draw(ba, fb);
        }
        if (g->boss_breath_on && g->sp_trap_jet.n_anims > 2) {
            g->boss_breath_anim.x = (gx + 1) * DR_TILE_PX - cam_x;
            g->boss_breath_anim.y = 96 - cam_y + DR_VIEW_Y;
            dr_anim_draw(&g->boss_breath_anim, fb);
        }
        if (g->sp_boss_extra.n_frames > 1) {
            for (n = 0; n < 3; ++n) {
                int rx = (n * (2 + (n > 0 ? 1 : 0)) + 10) * DR_TILE_PX - cam_x;
                if (rx >= DR_FB_W || rx <= -48)
                    continue;
                dr_sprite_draw_frame(&g->sp_boss_extra, fb, 1, rx,
                                     216 - cam_y + DR_VIEW_Y, 0);
            }
        }
        if (g->boss_state == 7 && g->sp_crumble.n_anims > 1) {
            int nf = dr_sprite_anim_frames(&g->sp_crumble, 1);
            int ex = gx * DR_TILE_PX - cam_x + (int)((g->frame * (uint32_t)g->boss_timer) % 48u);
            if (nf > 0)
                dr_sprite_draw_aframe(&g->sp_crumble, fb, 1,
                                      (int)(g->frame % (uint32_t)nf), ex,
                                      216 - cam_y + DR_VIEW_Y, 0);
        }
    }

    /* Pass 2: Player (i.az()) + overhead chest celebration item */
    if (!g->seal_vanish && (g->invuln_ticks == 0 || ((g->frame >> 1) & 1) == 0)) {
        int dir = g->turning ? 0 : g->move_dir;
        struct dr_anim *pa =
            (g->burning && g->sp_player_burn.n_anims > 0) ? &g->player_burn_anim
                                                          : &g->player_anim;
        pa->x = g->px * DR_TILE_PX + DIR_G[dir] * g->move_off - cam_x;
        pa->y = g->py * DR_TILE_PX + DIR_G[dir + 8] * g->move_off - cam_y + DR_VIEW_Y;
        dr_anim_apply_delta(pa);
        dr_anim_draw(pa, fb);
        g->player_anim.x = pa->x;
        g->player_anim.y = pa->y;
    }
    /* Tutorial Room 13 overhead arrow prompt (ax() i.java:5590-5594) */
    if (g->tut_star_arrow && g->dialogue_id < 0 && g->sp_arrow.n_anims > 0) {
        int dir = g->turning ? 0 : g->move_dir;
        int ax = g->px * DR_TILE_PX + DIR_G[dir] * g->move_off - cam_x;
        int ay = g->py * DR_TILE_PX + DIR_G[dir + 8] * g->move_off - cam_y + DR_VIEW_Y;
        dr_sprite_draw_aframe(&g->sp_arrow, fb, 0,
                              (int)((g->frame >> 1) & 3u), ax, ay - DR_TILE_PX, 0);
    }
    if (!g->seal_vanish && !g->burning &&
        (g->invuln_ticks == 0 || ((g->frame >> 1) & 1) == 0)) {

        if (g->pickup_tile >= 0 &&
            (((g->player_anim.anim == 40 || g->player_anim.anim == 48) &&
              g->player_anim.frame > (g->player_anim.anim == 40 ? 13 : 6)) ||
             ((g->player_anim.anim == 17 || g->player_anim.anim == 18) &&
              g->player_anim.frame == 0))) {
            int ix = g->player_anim.x;
            int iy = g->player_anim.y -
                     ((g->player_anim.anim == 17 || g->player_anim.anim == 18) ? 12 : DR_TILE_PX);
            switch (g->pickup_tile) {
            case 2:
                g->sp_diamond.cur_palette = (g->sp_diamond.n_palettes > 1) ? 1 : 0;
                dr_sprite_draw_module(&g->sp_diamond, fb, 0, ix, iy, 0);
                g->sp_diamond.cur_palette = 0;
                break;
            case 41:
                g->sp_diamond.cur_palette = 0;
                dr_sprite_draw_module(&g->sp_diamond, fb, 0, ix, iy, 0);
                break;
            case 4:
            case 5:
                if (g->sp_keys.n_modules > 0) {
                    g->sp_keys.cur_palette =
                        (g->pickup_tile == 5 && g->sp_keys.n_palettes > 1) ? 1 : 0;
                    dr_sprite_draw_module(&g->sp_keys, fb, 0, ix, iy, 0);
                    g->sp_keys.cur_palette = 0;
                }
                break;
            case 6:
            case 7:
                dr_sprite_draw_module(&g->sp_heart, fb,
                                      (g->pickup_tile == 7 && g->sp_heart.n_modules > 1) ? 1 : 0,
                                      ix, iy, 0);
                break;
            case 24:
            case 26:
            case 27: {
                /* Overhead Mystic Mallet / Hammer icon (gen1.f[9] a[7][0..2], i.java:13205-13222) */
                int hm = (g->pickup_tile == 27) ? 1 : (g->pickup_tile == 26 ? 2 : 0);
                if (hm < g->sp_mallet_item.n_modules)
                    dr_sprite_draw_module(&g->sp_mallet_item, fb, hm, ix, iy, 0);
                break;
            }
            case 42:
                /* Overhead Compass icon (i.java:12863 -> a[29][0] = gen3.f[1]) */
                if (g->sp_compass_item.n_modules > 0)
                    dr_sprite_draw_module(&g->sp_compass_item, fb, 0, ix, iy, 0);
                break;
            case 51:
            case 52:
            case 53: {
                const struct dr_sprite *cs =
                    &g->sp_world_gem[2 - ((g->pickup_tile == 53) ? 0 : (g->pickup_tile == 51 ? 1 : 2))];
                dr_sprite_draw_frame(cs, fb, 0, ix - 2, iy, 0);
                break;
            }
            default:
                break;
            }
            if (g->pickup_count > 0)
                draw_hud_number(&g->sp_hud, fb, ix + 24, iy + 14, g->pickup_count);
        }
    }

    /* Pass 2b: Angkor Room 5 rising fire wall, collapsing pillars, falling embers,
     * and flashing warning border (i.java av()/aw()/ay() 5537-5602) */
    if (g->room_mode == 1) {
        int unshaken_y = cam_y + shake_y;
        int n3 = g->height * DR_TILE_PX - g->fire_y - cam_y;
        int n4 = 168 - cam_x;
        int n = n4;
        int n5 = n + DR_FB_W;
        while (n <= -DR_TILE_PX)
            n += DR_TILE_PX;

        if (unshaken_y < 1008 && unshaken_y > 592 && g->sp_fire_statue.n_anims > 0) {
            g->fire_statue_anim.flags = 0;
            g->fire_statue_anim.x = 240 - cam_x;
            g->fire_statue_anim.y = 1008 - cam_y + DR_VIEW_Y;
            dr_anim_apply_delta(&g->fire_statue_anim);
            dr_anim_draw(&g->fire_statue_anim, fb);

            g->fire_statue_anim.flags = 1;
            g->fire_statue_anim.x = 336 - cam_x;
            g->fire_statue_anim.y = 1008 - cam_y + DR_VIEW_Y;
            dr_anim_apply_delta(&g->fire_statue_anim);
            dr_anim_draw(&g->fire_statue_anim, fb);
        }

        if (g->shake > 10 && g->sp_fire_spark.n_modules >= 2) {
            int j;
            for (j = 3; j < 13; j += 2) {
                uint32_t step = (uint32_t)(10 * (2 * j / 5 + 1));
                int sx = (int)(((step + g->frame / step) * (uint32_t)j) % 240u);
                int sy = (int)(((320u / step) * g->frame) % 320u) + DR_VIEW_Y;
                dr_sprite_draw_module(&g->sp_fire_spark, fb, j & 1, sx, sy, 0);
            }
        }

        if (g->fire_y > 816 && g->sp_fire_wall.n_anims > 1) {
            int j, k;
            for (j = n3 + 20; j < 320; j += DR_TILE_PX) {
                for (k = n; k < n5; k += DR_TILE_PX) {
                    int af = ((int)(g->frame >> 1) + k + j) & 1;
                    dr_sprite_draw_aframe(&g->sp_fire_wall, fb, 1, af,
                                          k, j + DR_VIEW_Y, 0);
                }
            }
        }

        if (g->fire_statue_anim.anim == 2 && g->sp_fire_wall.n_anims > 0) {
            int pulse = (int)((g->frame << 3) % 160u);
            int green = (((g->frame / 160u) & 1u) == 0) ? (160 - pulse) : pulse;
            uint32_t bcol = (255u << 16) | ((uint32_t)green << 8);

            g->fire_wall_anim.flags = 0;
            g->fire_wall_anim.x = n4 + 120;
            g->fire_wall_anim.y = n3 + DR_VIEW_Y;
            dr_anim_apply_delta(&g->fire_wall_anim);
            dr_anim_draw(&g->fire_wall_anim, fb);

            g->fire_wall_anim.flags = 1;
            dr_anim_draw(&g->fire_wall_anim, fb);

            dr_fb_draw_rect(fb, 0, DR_VIEW_Y, 239, 319, bcol);
        }
    }

    /* Pass 3: Foreground props (Buddha statues obj 20..23, arrows obj 31,
     * secret-hiding hanging vines & archways obj >= 80, bR() smoke) & FX */
    for (y = y0; y <= y1; ++y) {
        for (x = x0; x <= x1; ++x) {
            int32_t o = g->obj[y][x];
            int okind = o & 0xFF;
            uint32_t smoke = ((uint32_t)o >> 28) & 0xFu;
            int sx = x * DR_TILE_PX - cam_x;
            int sy = y * DR_TILE_PX - cam_y + DR_VIEW_Y;
            if (okind >= 20 && okind <= 23 && g->sp_statue.n_frames > 7) {
                int f = (okind - 20) * 2 + (int)((g->frame >> 2) & 1);
                dr_sprite_draw_frame(&g->sp_statue, fb, f, sx, sy, 0);
            } else if (okind == 31 && g->sp_arrow.n_anims > 0) {
                int anim = (o >> 8) & 0xFF;
                if (anim < g->sp_arrow.n_anims) {
                    int nf = dr_sprite_anim_frames(&g->sp_arrow, anim);
                    if (nf > 0)
                        dr_sprite_draw_aframe(&g->sp_arrow, fb, anim,
                                              (int)((g->frame >> 1) % (uint32_t)nf), sx, sy, 0);
                }
            } else if (okind >= 80 && okind < 255 &&
                       okind - 80 < g->sp_terrain.n_frames) {
                /* 1:1 i.java:4428-4430: foreground hanging vines & secret wall covers */
                dr_sprite_draw_frame(&g->sp_terrain, fb, okind - 80, sx, sy, 0);
            }
            if (smoke > 0 && smoke < 15u && g->sp_dust.n_anims > 0) {
                int nf = dr_sprite_anim_frames(&g->sp_dust, 0);
                int sf = (int)smoke - 1;
                if (sf < nf)
                    dr_sprite_draw_aframe(&g->sp_dust, fb, 0, sf, sx, sy, 0);
            }
        }
    }
    /* i.java:4350-4368: particles drawn from cm.f[7] anim c[T], frame b[T] */
    for (i = 0; i < DR_MAX_FX; ++i) {
        const struct dr_fx *f = &g->fx[i];
        if (!f->active || f->anim >= g->sp_fx.n_anims ||
            f->frame >= dr_sprite_anim_frames(&g->sp_fx, f->anim))
            continue;
        dr_sprite_draw_aframe(&g->sp_fx, fb, f->anim, f->frame,
                              f->x - cam_x, f->y - cam_y + DR_VIEW_Y, 0);
    }

    /* Pass 4: Checkpoint banner (i.java:4488-4493, 15818-15822) */
    if (g->cp_banner_until > g->frame) {
        const char *txt = lang_str(g, 36, "CHECKPOINT");
        int tw = 0, th = 0, bx, by;
        g->sp_font.cur_palette = 0;
        dr_sprite_measure_str(&g->sp_font, txt, 0, -1, &tw, &th);
        bx = 120 - (tw >> 1);
        by = DR_VIEW_Y + 230 - th;
        dr_fb_fill_rect(fb, bx - 5, by - 5, tw + 10, th + 10, 0x0C2F39u);
        dr_fb_draw_rect(fb, bx - 5, by - 5, tw + 10, th + 10, 0xCE9B00u);
        dr_sprite_draw_str(&g->sp_font, fb, txt, 120, DR_VIEW_Y + 230, 33);
    }

    /* Pass 5: Top & bottom HUD */
    render_hud(g);

    /* Boss HP bar (i.java at()/a(Graphics,3) 5435-5451) */
    if (g->boss_mode == 4 && g->boss_state != 0 && g->boss_state != 8 &&
        g->boss_hp > 0) {
        int bw = 3 * 14 + 2, bx = (240 - bw) >> 1, j;
        dr_fb_reset_clip(fb);
        dr_fb_fill_rect(fb, bx, DR_VIEW_Y + 5, bw, 12, 0x000000u);
        for (j = 0; j < g->boss_hp; ++j)
            dr_fb_fill_rect(fb, bx + 2 + j * 14, DR_VIEW_Y + 7, 12, 8, 0x3BB78Fu);
    }

    /* Pass 5b: Puzzle objective banner (i.java:4522-4525: "DEFEAT EVERYONE!", etc.) */
    if (g->dialogue_id < 0 && g->puzzle_msg_id >= 0 && g->puzzle_msg_ticks > 0) {
        const char *txt = lang_str(g, g->puzzle_msg_id, "DEFEAT EVERYONE!");
        int ls[16], le[16], nlines, ln, max_w = 0, bh, bx, by;
        dr_fb_reset_clip(fb);
        g->sp_font.cur_palette = 0;
        nlines = wrap_cs_text(&g->sp_font, txt, (int)strlen(txt), 216, ls, le);
        if (nlines < 1) nlines = 1;
        for (ln = 0; ln < nlines; ++ln) {
            int lw = 0;
            dr_sprite_measure_str(&g->sp_font, txt, ls[ln], le[ln], &lw, NULL);
            if (lw > max_w) max_w = lw;
        }
        bh = nlines * 14 + 8;
        bx = 120 - ((max_w + 12) >> 1);
        by = 263 - bh;
        dr_fb_fill_rect(fb, bx, by, max_w + 12, bh, 0x0C2F39u);
        dr_fb_draw_rect(fb, bx, by, max_w + 11, bh - 1, 0xCE9B00u);
        for (ln = 0; ln < nlines; ++ln) {
            char lbuf[128];
            int ll = le[ln] - ls[ln];
            if (ll > 120) ll = 120;
            memcpy(lbuf, txt + ls[ln], (size_t)ll);
            lbuf[ll] = '\0';
            dr_sprite_draw_str(&g->sp_font, fb, lbuf, 120, by + 4 + ln * 14, 17);
        }
    }

    /* Pass 6: 1:1 c.java Letterboxed Cutscene & Dialogue Overlay (c.java:840-875) */
    if (g->dialogue_id >= 0) {
        size_t pos = g->cs_pos;
        int sub_cnt = 1, k;
        dr_fb_reset_clip(fb);

        if (g->cs_flash_cnt > 0)
            dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, g->cs_flash_col);

        /* Top & bottom cinema bars + SKIP softkey */
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, 42, 0x000000u);
        dr_fb_fill_rect(fb, 0, 278, DR_FB_W, 42, 0x000000u);
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 53, "SKIP"), 5, 315, 36);

        /* Explorer portrait panel (c.java:867-874: 109x45 box + speed-lines + face + emotion) */
        if (g->cs_show_face) {
            dr_fb_fill_rect(fb, g->cs_cx - 3, g->cs_cy - 3, 109, 45, 0x000000u);
            dr_fb_draw_rect(fb, g->cs_cx - 3, g->cs_cy - 3, 108, 44, 0xCE9B00u);
            if (g->cs_bg >= 0 && g->cs_bg < 3 && g->sp_demo[g->cs_bg].n_anims > 0) {
                int nf = dr_sprite_anim_frames(&g->sp_demo[g->cs_bg], 0);
                if (nf > 0)
                    dr_sprite_draw_aframe(&g->sp_demo[g->cs_bg], fb, 0,
                                          (int)(g->frame % (uint32_t)nf),
                                          g->cs_cx, g->cs_cy, 0);
            }
            if (g->cs_face >= 0 && g->cs_face < g->sp_demo[0].n_frames)
                dr_sprite_draw_frame(&g->sp_demo[0], fb, g->cs_face,
                                     g->cs_cx, g->cs_cy, 0);
            if (g->cs_emo >= 0 && g->cs_emo < g->sp_demo[1].n_frames)
                dr_sprite_draw_frame(&g->sp_demo[1], fb, g->cs_emo,
                                     g->cs_cx + 90, g->cs_cy - 6, 0);
        }

        if (pos < g->cs_script_len && g->cs_script[pos] == 0 && pos + 2 <= g->cs_script_len) {
            sub_cnt = g->cs_script[pos + 1];
            pos += 2;
        }
        for (k = 0; k < sub_cnt && pos < g->cs_script_len; ++k) {
            const uint8_t *p = g->cs_script + pos;
            size_t len = cs_op_len(p, g->cs_script_len - pos);
            if (len == 0) break;
            if (!(g->cs_done_mask & (1u << k))) {
                if (p[0] == 12 && g->cs_tick < 5) {
                    /* White zoom-in frame from player to portrait box (c.java:149-191) */
                    int t = g->cs_tick;
                    int px = g->px * DR_TILE_PX - cam_x;
                    int py = g->py * DR_TILE_PX - cam_y + DR_VIEW_Y;
                    int rx = (px * (5 - t) + g->cs_cx * t) / 5;
                    int ry = (py * (5 - t) + g->cs_cy * t) / 5;
                    dr_fb_fill_rect(fb, rx, ry, 102 * t / 5, 38 * t / 5, 0xFFFFFFu);
                } else if (p[0] == 2) {
                    /* Dialogue box (c.java:650-771) */
                    int nlines = p[1] ? p[1] : 2;
                    int slen = (uint16_t)cs_i16(p + 4);
                    const char *s = (const char *)(p + 6);
                    int ls[16], le[16], total, ln;
                    int bh = nlines * 14 + 6;
                    int bx = g->cs_box_x;
                    int by = g->cs_box_y + DR_VIEW_Y;
                    if (by + bh > 274) by = 274 - bh;
                    dr_fb_fill_rect(fb, bx, by, 226, bh, 0x0C2F39u);
                    dr_fb_draw_rect(fb, bx, by, 225, bh - 1, 0xCE9B00u);
                    total = wrap_cs_text(&g->sp_font, s, slen, 218, ls, le);
                    for (ln = 0; ln < nlines && g->cs_line + ln < total; ++ln) {
                        char lbuf[128];
                        int ll = le[g->cs_line + ln] - ls[g->cs_line + ln];
                        if (ll > 120) ll = 120;
                        memcpy(lbuf, s + ls[g->cs_line + ln], (size_t)ll);
                        lbuf[ll] = '\0';
                        dr_sprite_draw_str(&g->sp_font, fb, lbuf,
                                           bx + 4, by + 3 + ln * 14, 20);
                    }
                    if (bx >= 7 && ((g->frame >> 1) & 3u) < 2u && g->sp_ui.n_frames > 2)
                        dr_sprite_draw_frame(&g->sp_ui, fb, 2, bx + 216, by + bh - 6, 0);
                } else if (p[0] == 27) {
                    /* Tutorial tip box (c.java:925-1097) */
                    int slen = (uint16_t)cs_i16(p + 1);
                    const char *s = (const char *)(p + 3);
                    int ls[16], le[16], total, ln;
                    int bx = 16, by = 192, bh = 36;
                    dr_fb_fill_rect(fb, bx, by, 208, bh, 0x0C2F39u);
                    dr_fb_draw_rect(fb, bx, by, 207, bh - 1, 0xCE9B00u);
                    total = wrap_cs_text(&g->sp_font, s, slen, 192, ls, le);
                    for (ln = 0; ln < 2 && g->cs_line + ln < total; ++ln) {
                        char lbuf[128];
                        int ll = le[g->cs_line + ln] - ls[g->cs_line + ln];
                        if (ll > 120) ll = 120;
                        memcpy(lbuf, s + ls[g->cs_line + ln], (size_t)ll);
                        lbuf[ll] = '\0';
                        dr_sprite_draw_str(&g->sp_font, fb, lbuf,
                                           bx + 6, by + 4 + ln * 14, 20);
                    }
                    if (((g->frame >> 1) & 3u) < 2u && g->sp_ui.n_frames > 2)
                        dr_sprite_draw_frame(&g->sp_ui, fb, 2, bx + 198, by + bh - 6, 0);
                }
            }
            pos += len;
        }
    }
}

static void draw_orig_menu_list(struct dr_game *g, const char **items,
                                int count, int selected, int top_y)
{
    int i, x, y;
    dr_fb_reset_clip(&g->fb);
    for (i = 0; i < count; ++i) {
        int ry = top_y + i * 15;
        if (i == selected) {
            int tw = 0, th = 0;
            dr_fb_fill_rect(&g->fb, 0, ry, DR_FB_W, 16, 0xCE9B00u);
            dr_sprite_measure_str(&g->sp_font, items[i], 0, -1, &tw, &th);
            if (g->sp_ui.n_frames > 2) {
                dr_sprite_draw_frame(&g->sp_ui, &g->fb, 2, 120 - (tw >> 1) - 10, ry + 8, 0);
                dr_sprite_draw_frame(&g->sp_ui, &g->fb, 2, 120 + (tw >> 1) + 10, ry + 8, 0);
            }
        } else {
            /* 50% dark checkerboard stipple over sunburst (matches java_menu.png) */
            for (y = ry; y < ry + 15 && y < DR_FB_H; ++y)
                for (x = (y & 1); x < DR_FB_W; x += 2)
                    g->fb.pixels[y * DR_FB_W + x] = 0xFF000000u;
        }
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, &g->fb, items[i], 120, ry + 2, 1);
    }
    g->sp_font.cur_palette = 0;
}

static void draw_menu_list(struct dr_game *g, const char *title,
                           const char **items, int count, int selected, int top_y)
{
    int i;
    dr_fb_reset_clip(&g->fb);
    if (title) {
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, &g->fb, title, 120, top_y - 24, 1);
    }
    for (i = 0; i < count; ++i) {
        int y = top_y + i * 16;
        if (i == selected) {
            dr_fb_fill_rect(&g->fb, 20, y - 1, 200, 16, 0xCE9B00u);
            if (g->sp_ui.n_frames > 2)
                dr_sprite_draw_frame(&g->sp_ui, &g->fb, 2, 12, y + 7, 0);
        }
        g->sp_font.cur_palette = (i == selected && g->sp_font.n_palettes > 1) ? 1 : 0;
        dr_sprite_draw_str(&g->sp_font, &g->fb, items[i], 120, y + 1, 1);
    }
    g->sp_font.cur_palette = 0;
}

void dr_game_render(struct dr_game *g)
{
    struct dr_fb *fb = &g->fb;
    dr_fb_reset_clip(fb);

    switch (g->state) {
    case DR_STATE_SPLASH:
        /* Custom C99 boot screen (per user request) */
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, 0x0B151Cu);
        dr_fb_draw_rect(fb, 14, 14, DR_FB_W - 29, DR_FB_H - 29, 0xCE9B00u);
        if (g->sp_diamond.n_modules > 0) {
            g->sp_diamond.cur_palette = 0;
            dr_sprite_draw_module(&g->sp_diamond, fb, 0, 108, 92, 0);
        }
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, fb, "C99", 120, 134, 1);
        dr_sprite_draw_str(&g->sp_font, fb, "DIAMOND RUSH", 120, 160, 1);
        dr_sprite_draw_str(&g->sp_font, fb, "NATIVE ENGINE", 120, 182, 1);
        break;

    case DR_STATE_SOUND_PROMPT: {
        const char *opts[2];
        opts[0] = lang_str(g, 32, "YES");
        opts[1] = lang_str(g, 33, "NO");
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, 0x000000u);
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 31, "ENABLE SOUND?"),
                           120, 128, 1);
        draw_orig_menu_list(g, opts, 2, g->sound_choice, 152);
        break;
    }

    case DR_STATE_TITLE:
        /* 1:1 original title screen (i.b(g, true): b=spl.f[1] sky, a=spl.f[0] art+logo) */
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, 0x000000u);
        dr_img_draw(&g->img_title_logo, fb, 0, 0, 20);
        dr_img_draw(&g->img_title_bg, fb, 0, 0, 20);
        dr_img_draw(&g->img_title_copy, fb, 120, 319, 33);
        if ((g->frame % 20u) >= 10u) {
            g->sp_font.cur_palette = 0;
            dr_sprite_draw_str(&g->sp_font, fb,
                               lang_str(g, 82, "PRESS 5"), 120, 250, 17);
        }
        break;

    case DR_STATE_MENU: {
        /* 1:1 original main menu (i.b(g, false) + i.an() bottom menu) */
        const char *items[5];
        int top_y = 320 - (5 * 15 + 3);
        items[0] = lang_str(g, 0, "NEW GAME");
        items[1] = "WORLD SELECT";
        items[2] = (g->has_audio && g->audio.enabled) ? "SOUND: ON" : "SOUND: OFF";
        items[3] = "TITLE";
        items[4] = lang_str(g, 6, "EXIT");
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, 0x000000u);
        dr_img_draw(&g->img_title_logo, fb, 0, 0, 20);
        dr_img_draw(&g->img_title_bg, fb, 0, 0, 20);
        draw_orig_menu_list(g, items, 5, g->menu_row, top_y);
        break;
    }

    case DR_STATE_WORLD_SELECT: {
        /* 1:1 original World Map (i.Q() + mmv.f[0..4] + f.c pin coords) */
        static const int pin_xy[6] = { -24, -23, 24, -23, 0, 23 };
        static const char *world_names[3] = { "ANGKOR WAT", "BAVARIA", "TIBET" };
        int map_x = 0, map_y = 0, w;
        if (g->sp_world_map.n_frames > 0) {
            int mw = g->sp_world_map.frame_rect[2] - g->sp_world_map.frame_rect[0];
            int mh = g->sp_world_map.frame_rect[3] - g->sp_world_map.frame_rect[1];
            map_x = (DR_FB_W - mw) >> 1;
            map_y = (DR_FB_H - mh - 48) >> 1;
        }
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, 0x16241Cu);
        if (g->sp_world_map.n_frames > 0) {
            dr_sprite_draw_frame(&g->sp_world_map, fb, 0, map_x, map_y, 0);
            if (g->select_world + 1 < g->sp_world_map.n_frames)
                dr_sprite_draw_frame(&g->sp_world_map, fb,
                                     g->select_world + 1, map_x, map_y, 0);
        }
        for (w = 0; w < 3; ++w) {
            const struct dr_sprite *gs = &g->sp_world_gem[2 - w];
            int px = 120 + pin_xy[w * 2];
            int py = 136 + pin_xy[w * 2 + 1];
            if (gs->n_frames > 0 && gs->mod_wh) {
                int vw = gs->mod_wh[0] >> 1; /* i.v = 28 >> 1 = 14 */
                int vh = gs->mod_wh[1] >> 1; /* i.w = 27 >> 1 = 13 */
                dr_sprite_draw_frame(gs, fb, 0, px - vw, py - vh, 0);
            }
        }
        if (g->sp_map_cursor.n_anims > 0) {
            int cf = (int)((g->frame >> 1) % (uint32_t)dr_sprite_anim_frames(&g->sp_map_cursor, 0));
            int cx = 120 + pin_xy[g->select_world * 2];
            int cy = 136 + pin_xy[g->select_world * 2 + 1];
            dr_sprite_draw_aframe(&g->sp_map_cursor, fb, 0, cf, cx - 10, cy - 22, 0);
        }
        dr_fb_fill_rect(fb, 0, 272, DR_FB_W, 48, 0x0C2F39u);
        dr_fb_draw_rect(fb, 0, 272, DR_FB_W - 1, 47, 0xCE9B00u);
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, fb, world_names[g->select_world], 120, 280, 1);
        dr_sprite_draw_str(&g->sp_font, fb, "ENTER: MAP   ESC: BACK", 120, 298, 1);
        break;
    }

    case DR_STATE_MEDALLION: {
        /* 1:1 Medallion Gem Insert Scene (i.Q() + i.c(int) 3447-3550):
         * Centers 28x27 gem at (tx - v, ty - w) = (tx - 14, ty - 13) over the
         * 21x21 slot port on the 3-slot medallion, with flash + sparkle FX! */
        static const int pin_xy[6] = { -24, -23, 24, -23, 0, 23 };
        static const char *world_names[3] = { "ANGKOR WAT", "BAVARIA", "TIBET" };
        int slot = (g->medallion_slot >= 0 && g->medallion_slot < 3) ? g->medallion_slot : 0;
        const struct dr_sprite *gs = &g->sp_world_gem[2 - slot];
        int map_x = 0, map_y = 0, x, y, w;
        if (g->sp_world_map.n_frames > 0) {
            int mw = g->sp_world_map.frame_rect[2] - g->sp_world_map.frame_rect[0];
            int mh = g->sp_world_map.frame_rect[3] - g->sp_world_map.frame_rect[1];
            map_x = (DR_FB_W - mw) >> 1;
            map_y = (DR_FB_H - mh - 48) >> 1;
        }
        for (y = 0; y < DR_FB_H; y += 24)
            for (x = 0; x < DR_FB_W; x += 24)
                dr_sprite_draw_module(&g->sp_bg, fb, 0, x, y, 0);
        if (g->sp_world_map.n_frames > 1) {
            dr_sprite_draw_frame(&g->sp_world_map, fb, 0, map_x, map_y, 0);
            if (g->med_flash >= 20 && slot + 1 < g->sp_world_map.n_frames)
                dr_sprite_draw_frame(&g->sp_world_map, fb, slot + 1, map_x, map_y, 0);
        }
        /* Draw any previously collected boss gems */
        for (w = 0; w < 3; ++w) {
            const struct dr_sprite *ps = &g->sp_world_gem[2 - w];
            if (w == slot || !(g->boss_gems & (1u << w)))
                continue;
            if (ps->n_frames > 0 && ps->mod_wh)
                dr_sprite_draw_frame(ps, fb, 0,
                                     120 + pin_xy[w * 2] - (ps->mod_wh[0] >> 1),
                                     136 + pin_xy[w * 2 + 1] - (ps->mod_wh[1] >> 1), 0);
        }
        /* Draw active flying/slotted gem centered by (v=14, w=13) (i.java:3527) */
        if (gs->n_frames > 0 && gs->mod_wh) {
            int vw = gs->mod_wh[0] >> 1;
            int vh = gs->mod_wh[1] >> 1;
            int gx = (g->state_timer == 0) ? 10 : g->med_x;
            int gy = (g->state_timer == 0) ? 10 : g->med_y;
            dr_sprite_draw_frame(gs, fb, 0, gx - vw, gy - vh, 0);
        }
        if (g->med_flash > 0 && g->med_flash < 20 && (g->med_flash & 1)) {
            uint32_t col = (uint32_t)(838860 * g->med_flash);
            dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, col);
        } else if (g->med_flash >= 20 && g->sp_fx.n_anims > 5 &&
                   g->med_fx < dr_sprite_anim_frames(&g->sp_fx, 5)) {
            dr_sprite_draw_aframe(&g->sp_fx, fb, 5, g->med_fx,
                                  120 + pin_xy[slot * 2] - 12,
                                  124 + pin_xy[slot * 2 + 1], 0);
        }
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, 36, 0x000000u);
        dr_fb_fill_rect(fb, 0, 284, DR_FB_W, 36, 0x000000u);
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, fb, world_names[slot], 120, 11, 1);
        if (g->med_flash >= 20)
            dr_sprite_draw_str(&g->sp_font, fb,
                               lang_str(g, 98, "CONTINUE"), 5, 315, 36);
        break;
    }

    case DR_STATE_STAGE_MAP: {
        /* 1:1 Stage Selection Map (i.java:16004-16680: ms.f[0..4] + map_*.out) */
        static const uint32_t bg_col[3]     = { 939282u, 869201u, 5210510u };
        static const uint32_t bar_fill[3]   = { 3111750u, 4022666u, 3711421u };
        static const uint32_t bar_border[3] = { 8635434u, 5873874u, 7469567u };
        static const int title_idx[3]       = { 28, 29, 30 };
        static const int boss_room[3]       = { 8, 9, 10 };
        const struct dr_world_map *wm = &g->stage_maps[g->select_world];
        const struct dr_sprite *bg = &g->sp_stage_bg[g->select_world];
        uint32_t drawn_mask = 0;
        char num_buf[32];
        int i, n_main = 0;

        for (i = 0; i < wm->count; ++i)
            if (wm->stages[i].kind == 0) n_main++;

        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, bg_col[g->select_world]);
        if (bg->n_frames > 0)
            dr_sprite_draw_frame(bg, fb, 0, 120, 0, 0);
        g->sp_font.cur_palette = 0;
        dr_sprite_draw_str(&g->sp_font, fb,
                           lang_str(g, title_idx[g->select_world], "STAGE SELECT"),
                           8, 6, 20);

        /* Top stage title bar at (2, 34, 236, 22) (cC() + cw()) */
        dr_fb_fill_rect(fb, 2, 34, 236, 22, bar_fill[g->select_world]);
        dr_fb_draw_rect(fb, 2, 34, 236, 22, bar_border[g->select_world]);
        if (wm->count > 0 && g->select_stage < wm->count) {
            const struct dr_map_node *sel = &wm->stages[g->select_stage];
            if (sel->room_id < n_main)
                snprintf(num_buf, sizeof num_buf, "STAGE %d", sel->room_id + 1);
            else
                snprintf(num_buf, sizeof num_buf, "SECRET %d", sel->room_id - n_main + 1);
        } else {
            snprintf(num_buf, sizeof num_buf, "STAGE %d", g->select_stage + 1);
        }
        dr_sprite_draw_str(&g->sp_font, fb, num_buf, 8, 45, 6);

        /* Parchment map panel centered at (27+93, 56+113) = (120, 169) */
        if (g->sp_stage_scroll.n_frames > 0)
            dr_sprite_draw_frame(&g->sp_stage_scroll, fb, 0, 120, 169, 0);

        /* Pass 1: Dotted paths between connected nodes (i.java:16338-16464) */
        for (i = 0; i < wm->count && g->sp_stage_pins.n_frames > 8; ++i) {
            const struct dr_map_node *nd = &wm->stages[i];
            int k;
            drawn_mask |= (1u << (nd->room_id & 31));
            for (k = 0; k < nd->n_nbs; ++k) {
                int nx = nd->nbs[k][0], ny = nd->nbs[k][1], m;
                const struct dr_map_node *nb = NULL;
                int x0, y0, x1, y1, adx, ady, sx, sy, err, thr, inc, step, dot_f;
                for (m = 0; m < wm->count; ++m) {
                    if (wm->stages[m].gx == nx && wm->stages[m].gy == ny) {
                        nb = &wm->stages[m];
                        break;
                    }
                }
                if (!nb || (drawn_mask & (1u << (nb->room_id & 31)))) continue;
                x0 = 37 + nd->gx * 13 + 6;
                y0 = 73 + nd->gy * 13 + 6;
                x1 = 37 + nb->gx * 13 + 6;
                y1 = 73 + nb->gy * 13 + 6;
                adx = x1 - x0; sx = (adx < 0) ? -1 : 1; if (adx < 0) adx = -adx;
                ady = y1 - y0; sy = (ady < 0) ? -1 : 1; if (ady < 0) ady = -ady;
                dot_f = (nd->kind == 1 || nb->kind == 1) ? 8 : 2;
                err = 0; step = 1;
                if (ady <= adx) {
                    thr = adx << 1; inc = ady << 1;
                    for (;;) {
                        if (step % 8 == 0)
                            dr_sprite_draw_frame(&g->sp_stage_pins, fb, dot_f, x0, y0, 0);
                        if (x0 == x1) break;
                        x0 += sx; err += inc;
                        if (err > adx) { y0 += sy; err -= thr; }
                        step++;
                    }
                } else {
                    thr = ady << 1; inc = adx << 1;
                    for (;;) {
                        if (step % 8 == 0)
                            dr_sprite_draw_frame(&g->sp_stage_pins, fb, dot_f, x0, y0, 0);
                        if (y0 == y1) break;
                        y0 += sy; err += inc;
                        if (err > ady) { x0 += sx; err -= thr; }
                        step++;
                    }
                }
            }
        }

        /* Pass 2: Stage node X markers & world gem (cA() i.java:16516-16568) */
        for (i = 0; i < wm->count; ++i) {
            const struct dr_map_node *nd = &wm->stages[i];
            int px = 37 + nd->gx * 13;
            int py = 73 + nd->gy * 13;
            int off = (nd->kind == 1) ? 2 : 0;
            int pin_f = (nd->kind == 1) ? 9 : ((nd->n_nbs > 2) ? 13 : 0);
            if (g->sp_stage_pins.n_frames > pin_f)
                dr_sprite_draw_frame(&g->sp_stage_pins, fb, pin_f, px + off, py + off, 0);
            if (nd->room_id == boss_room[g->select_world] &&
                g->sp_world_gem[2 - g->select_world].n_frames > 0) {
                dr_sprite_draw_frame(&g->sp_world_gem[2 - g->select_world], fb, 0,
                                     px - 8, py - 8, 0);
            }
        }

        /* Pass 3: Mini explorer & floating gem badge on selected node (cz() + cx()) */
        if (wm->count > 0 && g->select_stage < wm->count) {
            const struct dr_map_node *sel = &wm->stages[g->select_stage];
            int cx = 37 + sel->gx * 13 + 6;
            int cy = 73 + sel->gy * 13 + 6;
            int tw, bw, bx, by;
            if (g->sp_stage_pins.n_frames > 6)
                dr_sprite_draw_frame(&g->sp_stage_pins, fb, 6, cx, cy, 0);
            snprintf(num_buf, sizeof num_buf, "0/3");
            dr_sprite_measure_str(&g->sp_font, num_buf, 0, (int)strlen(num_buf), &tw, NULL);
            bw = tw + 20;
            bx = cx - (bw >> 1);
            by = cy - 48;
            if (by <= 63) {
                by = 63;
                bx = cx + 20;
                if (bx + bw >= 200) bx = cx - bw - 20;
            }
            if (bx <= 35) bx = 35;
            if (bx + bw >= 200) bx = 150;
            dr_fb_fill_rect(fb, bx, by, bw, 17, 37042u);
            dr_fb_draw_rect(fb, bx, by, bw, 17, 0xA0A0A0u);
            dr_sprite_draw_str(&g->sp_font, fb, num_buf, bx + 2, by + 1, 20);
            if (g->sp_stage_pins.n_frames > 10)
                dr_sprite_draw_frame(&g->sp_stage_pins, fb, 10, bx + bw - 16, by + 1, 0);
        }

        /* Bottom stats bar at (2, 282, 236, 22) (i.java:16620-16647) */
        dr_fb_fill_rect(fb, 2, 282, 236, 22, bar_fill[g->select_world]);
        dr_fb_draw_rect(fb, 2, 282, 236, 22, bar_border[g->select_world]);
        if (g->sp_stage_pins.n_frames > 12) {
            dr_sprite_draw_frame(&g->sp_stage_pins, fb, 12, 11, 284, 0);
            dr_sprite_draw_frame(&g->sp_stage_pins, fb, 11, 80, 285, 0);
            dr_sprite_draw_frame(&g->sp_stage_pins, fb, 10, 155, 285, 0);
        }
        snprintf(num_buf, sizeof num_buf, "%d", g->lives);
        dr_sprite_draw_str(&g->sp_font, fb, num_buf, 39, 285, 20);
        snprintf(num_buf, sizeof num_buf, "%d", g->gems);
        dr_sprite_draw_str(&g->sp_font, fb, num_buf, 100, 285, 20);
        snprintf(num_buf, sizeof num_buf, "0/99");
        dr_sprite_draw_str(&g->sp_font, fb, num_buf, 175, 285, 20);
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 27, "BACK"), 222, 311, 10);
        break;
    }

    case DR_STATE_PLAYING:
        render_world(g);
        break;

    case DR_STATE_PAUSE: {
        const char *items[5];
        items[0] = lang_str(g, 25, "RESUME");
        items[1] = "CHECKPOINT";
        items[2] = "RESTART ROOM";
        items[3] = (g->has_audio && g->audio.enabled) ? "SOUND: ON" : "SOUND: OFF";
        items[4] = lang_str(g, 27, "MAIN MENU");
        render_world(g);
        dr_fb_reset_clip(fb);
        dr_fb_fill_rect(fb, 18, 76, 204, 152, 0x0E1F28u);
        dr_fb_draw_rect(fb, 18, 76, 203, 151, 0xCE9E00u);
        draw_menu_list(g, "PAUSED", items, 5, g->pause_row, 118);
        break;
    }

    case DR_STATE_LEVEL_CLEAR: {
        /* 1:1 Stage Complete screen (i.java:8291-8400 bg()) */
        char buf[32];
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, 2496263u);
        g->sp_font.cur_palette = 0;
        snprintf(buf, sizeof buf, "STAGE %d", g->cur_room + 1);
        dr_sprite_draw_str(&g->sp_font, fb, buf, 120, 10, 17);
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 41, "COMPLETE!"), 120, 25, 17);

        /* Row 1: Purple Diamonds (y=69) */
        if (g->sp_diamond.n_modules > 0) {
            g->sp_diamond.cur_palette = 0;
            dr_sprite_draw_module(&g->sp_diamond, fb, 0, 7, 69, 0);
        }
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 109, "DIAMONDS"), 120, 69, 17);
        snprintf(buf, sizeof buf, "%d/%d", g->gems, g->total_gems);
        dr_sprite_draw_str(&g->sp_font, fb, buf, 120, 81, 17);
        if (g->gems >= g->total_gems && g->sp_perfect.n_modules > 0)
            dr_sprite_draw_module(&g->sp_perfect, fb, 0, 180, 80, 0);

        /* Row 2: Red Diamonds (y=127) */
        if (g->sp_diamond.n_modules > 0) {
            g->sp_diamond.cur_palette = (g->sp_diamond.n_palettes > 1) ? 1 : 0;
            dr_sprite_draw_module(&g->sp_diamond, fb, 0, 7, 127, 0);
            g->sp_diamond.cur_palette = 0;
        }
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 114, "RED DIAMONDS"), 120, 127, 17);
        snprintf(buf, sizeof buf, "%d/%d", g->red_gems, g->total_red_gems);
        dr_sprite_draw_str(&g->sp_font, fb, buf, 120, 139, 17);
        if (g->total_red_gems > 0 && g->red_gems >= g->total_red_gems && g->sp_perfect.n_modules > 0)
            dr_sprite_draw_module(&g->sp_perfect, fb, 0, 180, 138, 0);

        /* Row 3: Hits (y=185) */
        if (g->sp_player.n_anims > 10)
            dr_sprite_draw_aframe(&g->sp_player, fb, 10, 0, 19, 201, 0);
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 43, "HITS"), 120, 185, 17);
        snprintf(buf, sizeof buf, "%d", g->stage_hits);
        dr_sprite_draw_str(&g->sp_font, fb, buf, 120, 197, 17);
        if (g->stage_hits == 0 && g->sp_perfect.n_modules > 0)
            dr_sprite_draw_module(&g->sp_perfect, fb, 0, 180, 196, 0);

        /* Row 4: Retries (y=243) */
        if (g->sp_player.n_anims > 12)
            dr_sprite_draw_aframe(&g->sp_player, fb, 12, 0, 19, 255, 0);
        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 44, "RETRIES"), 120, 243, 17);
        snprintf(buf, sizeof buf, "%d", g->stage_retries);
        dr_sprite_draw_str(&g->sp_font, fb, buf, 120, 255, 17);
        if (g->stage_retries == 0 && g->sp_perfect.n_modules > 0)
            dr_sprite_draw_module(&g->sp_perfect, fb, 0, 180, 254, 0);

        dr_sprite_draw_str(&g->sp_font, fb, lang_str(g, 98, "CONTINUE"), 5, 318, 36);
        break;
    }

    case DR_STATE_GAME_OVER:
        dr_fb_fill_rect(fb, 0, 0, DR_FB_W, DR_FB_H, 0x1A0B0Bu);
        dr_sprite_draw_str(&g->sp_font, fb, "GAME OVER", 120, 130, 1);
        dr_sprite_draw_str(&g->sp_font, fb, "ENTER: RETRY", 120, 175, 1);
        dr_sprite_draw_str(&g->sp_font, fb, "ESC: MENU", 120, 195, 1);
        break;

    case DR_STATE_QUIT:
        break;
    }
}
