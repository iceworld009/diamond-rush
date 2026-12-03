#ifndef DR_GAME_H
#define DR_GAME_H

#include "audio.h"
#include "sprite.h"
#include "world.h"
#include <stddef.h>
#include <stdint.h>

enum {
    DR_TICK_MS = 50,         /* 20 FPS (i.run() 50ms frame period) */
    DR_TILE_PX = 24,
    DR_VIEW_Y = 40,
    DR_VIEW_H = 240,
    DR_MAX_W = 128,
    DR_MAX_H = 128,
    DR_LANG_COUNT = 115,
    DR_MAX_GATES = 32,
    DR_MAX_FX = 8
};

/* J2ME / Diamond Rush key bitmasks (i.g(int)) */
enum {
    DR_KEY_UP    = 1u << 0,
    DR_KEY_DOWN  = 1u << 1,
    DR_KEY_LEFT  = 1u << 2,
    DR_KEY_RIGHT = 1u << 3,
    DR_KEY_FIRE  = 1u << 4,
    DR_KEY_LSK   = 1u << 5,
    DR_KEY_RSK   = 1u << 6,
    DR_KEY_STAR  = 1u << 8
};

/* Master state machine (i.l) */
enum dr_state {
    DR_STATE_SPLASH = 6,
    DR_STATE_SOUND_PROMPT = 7,
    DR_STATE_TITLE = 30,
    DR_STATE_MENU = 4,
    DR_STATE_WORLD_SELECT = 27,
    DR_STATE_MEDALLION = 29,
    DR_STATE_STAGE_MAP = 15,
    DR_STATE_PLAYING = 1,
    DR_STATE_PAUSE = 2,
    DR_STATE_LEVEL_CLEAR = 20,
    DR_STATE_GAME_OVER = 12,
    DR_STATE_QUIT = 3
};

struct dr_map_node {
    int gx, gy;
    int kind;
    int room_id;
    int n_nbs;
    int nbs[6][2];
};

struct dr_world_map {
    struct dr_map_node stages[24];
    int count;
};

struct dr_fx {
    int active;
    int x, y;
    int frame;
    int anim;    /* i.c[T]: cm.f[7] animation index */
};

struct dr_game {
    /* Video & audio subsystems */
    struct dr_fb fb;
    struct dr_audio audio;
    int has_audio;

    /* State machine & input */
    enum dr_state state;
    uint32_t frame;          /* i.aN */
    uint32_t keys;           /* i.W (held) */
    uint32_t prev_keys;      /* edge detection */
    uint32_t pressed;        /* newly pressed this tick */
    int menu_row;
    int pause_row;
    int sound_choice;
    int select_world;
    int select_room;
    int state_timer;

    /* Localized strings (lang.f) */
    uint8_t *lang_buf;
    const char *lang[DR_LANG_COUNT];
    int lang_count;

    /* World binary data (w0.bin, w1.bin, w2.bin) */
    uint8_t *world_data[3];
    size_t world_size[3];
    size_t world_rooms[3];
    int cur_world;           /* i.ap (0=Angkor, 1=Scotland, 2=Tibet) */
    int cur_room;            /* i.aq */
    int loaded_world_gfx;    /* -1 if none loaded */

    /* Core & common sprites */
    struct dr_sprite sp_logo;        /* ui.f[0] */
    struct dr_sprite sp_font;        /* ui.f[1] (a[41]) */
    struct dr_sprite sp_hud;         /* ui.f[2] (a[0]) */
    struct dr_sprite sp_ui;          /* ui.f[3] (a[18]) */
    struct dr_sprite sp_player;      /* o.f[0] (a[0]) */
    struct dr_sprite sp_player_burn; /* o.f[1] (a[3], burned/flaming explorer) */
    struct dr_sprite sp_exit;        /* cm.f[0] */
    struct dr_sprite sp_gate;        /* cm.f[1] (a[56]) */
    struct dr_sprite sp_diamond;     /* cm.f[2] (a[59]) */
    struct dr_sprite sp_dust;        /* cm.f[3] (a[13]) */
    struct dr_sprite sp_heart;       /* cm.f[4] */
    struct dr_sprite sp_lock;        /* cm.f[5] (a[18] padlock) */
    struct dr_sprite sp_checkpoint;  /* cm.f[6] (a[43]) */
    struct dr_sprite sp_fx;          /* cm.f[7] (a[9]) */

    /* World-specific sprites ({0,1,2}.f) */
    struct dr_sprite sp_boulder;     /* {w}.f[0] (a[60]) */
    struct dr_sprite sp_leaves;      /* {w}.f[1] (a[16]) */
    struct dr_sprite sp_terrain;     /* {w}.f[2] (a[42]) */
    struct dr_sprite sp_bg;          /* {w}.f[3] (a[8][0]) */

    /* Original title & menu artwork (spl.f[0..2] PNGs) */
    struct dr_img img_title_bg;      /* spl.f[0] (240x320) */
    struct dr_img img_title_logo;    /* spl.f[1] (240x320) */
    struct dr_img img_title_copy;    /* spl.f[2] (85x10) */
    struct dr_sprite sp_perfect;     /* ui.f[4] (a[28][0]) */

    /* Original World Map & Stage Select sprites (mmv.f, ms.f, map_*.out) */
    struct dr_sprite sp_world_map;   /* mmv.f[0] (a[10]) */
    struct dr_sprite sp_world_gem[3];/* mmv.f[1..3] (a[54..52]) */
    struct dr_sprite sp_map_cursor;  /* mmv.f[4] (a[55]) */
    struct dr_sprite sp_stage_pins;  /* ms.f[0] (a[17]) */
    struct dr_sprite sp_stage_scroll;/* ms.f[1] (a[23]) */
    struct dr_sprite sp_stage_bg[3]; /* ms.f[2..4] (a[24..26]) */
    struct dr_world_map stage_maps[3];
    int select_stage;

    /* Generic sprites (gen0..gen4.f) */
    struct dr_sprite sp_keys;        /* gen0.f[2] */
    struct dr_sprite sp_crumble;     /* gen0.f[3] (a[7], tile 54 crumbling dust) */
    struct dr_sprite sp_statue;      /* gen0.f[4] / gen2.f[1] (a[3]) */
    struct dr_sprite sp_mallet_item; /* gen1.f[9] (a[7], 3x 24x23 Mystic/Stone/Strong Hammer icons) */
    struct dr_sprite sp_explosion;   /* gen0.f[7] (a[20], tile 30 weak stone / barrel) */
    struct dr_sprite sp_bomb;        /* gen0.f[8] (a[5], tile 36 gunpowder bomb) */
    struct dr_sprite sp_arrow;       /* gen3.f[0] (a[15], obj 31 tutorial arrow) */
    struct dr_sprite sp_demo[3];     /* demoSpr.bin[0..2] (cutscene portraits) */
    uint8_t *demo_data;              /* demo.f cutscene script table */
    size_t demo_size;
    struct dr_sprite sp_spikes;      /* gen0.f[9] (a[12]) */
    struct dr_sprite sp_trap_jet;    /* gen1.f[0] (g[] a[4]) */
    struct dr_sprite sp_spear;       /* gen1.f[1] (a[11]) */
    struct dr_sprite sp_fireball;    /* gen1.f[4] (a[6], tile 11 wall-crawling fireball) */
    struct dr_sprite sp_spider;      /* gen1.f[5] (Angkor/Tibet snakes) */
    struct dr_sprite sp_snake;       /* gen1.f[7] (Bavaria spiders) */
    struct dr_sprite sp_chest_silver;/* gen2.f[2] (a[8], obj 14) */
    struct dr_sprite sp_switches;    /* gen2.f[8] (a[45], obj 8/9 wall keyholes) */
    struct dr_sprite sp_button;      /* gen2.f[9] (a[26], obj 6 floor button) */
    struct dr_sprite sp_compass_item;/* gen3.f[1] (a[29][0] overhead compass) */
    struct dr_sprite sp_chest;       /* gen3.f[3] (a[22], obj 33) */
    struct dr_sprite sp_yeti;        /* gen4.f[1] (a[38], Tibet tile 49) */
    struct dr_sprite sp_boss;        /* b0.f[0] (a[5], Angkor Great Anaconda boss) */
    struct dr_sprite sp_boss_extra;  /* b0.f[1] (a[40], Angkor boss pit/hole overlay) */
    struct dr_sprite sp_fire_wall;   /* mm0.f[0] (a[1], Angkor Room 5 rising fire wall) */
    struct dr_sprite sp_fire_statue; /* mm0.f[1] (a[2], Angkor Room 5 collapsing pillars) */
    struct dr_sprite sp_fire_spark;  /* mm0.f[2] (a[27], Angkor Room 5 falling embers) */
    struct dr_sprite sp_fire_flame;  /* gen2.f[4] (a[14]/a[15], tiles 15/16/34/35, 2 palettes) */
    struct dr_sprite sp_ice_shard;   /* gen2.f[5] (a[17], tile 37) */
    struct dr_sprite sp_w2_ember;    /* gen3.f[4] (a[27], W2 tile 44 falling embers) */
    struct dr_sprite sp_w2_flame;    /* gen3.f[5] (a[28], W2 tile 45) */
    struct dr_sprite sp_w2_demon;    /* gen3.f[7] (a[29], W2 tile 46 fire demon) */
    struct dr_sprite sp_w2_blue;     /* gen3.f[2] (a[32], W2 tile 48) */

    /* Active room grid (1:1 with i.java) */
    int width, height;               /* av, aw */
    int8_t tiles[DR_MAX_H][DR_MAX_W];   /* byte[][] a */
    int8_t offset[DR_MAX_H][DR_MAX_W];  /* byte[][] b */
    int8_t wake[DR_MAX_H][DR_MAX_W];    /* byte[][] c */
    int32_t obj[DR_MAX_H][DR_MAX_W];    /* int[][] a */
    int32_t flags[DR_MAX_H][DR_MAX_W];  /* int[][] b */

    /* Checkpoint snapshot */
    int has_checkpoint;
    int8_t cp_tiles[DR_MAX_H][DR_MAX_W];
    int32_t cp_obj[DR_MAX_H][DR_MAX_W];
    int32_t cp_flags[DR_MAX_H][DR_MAX_W];
    int cp_x, cp_y;
    int cp_gems, cp_red_gems, cp_rkeys, cp_bkeys;
    int cp_lock_gems;
    int cp_mallet_level;
    int cp_puzzle_zone;
    int8_t cp_puzzle_rem[32];
    int cp_fire_y, cp_fire_step;     /* cb, ca: Angkor Room 5 fire checkpoint state */

    /* Player state */
    struct dr_anim player_anim;      /* g[] a[0] */
    struct dr_anim player_burn_anim; /* g[] a[3] (o.f[1] fire-burn animation) */
    struct dr_anim trap_anim;        /* g[] a[4] (wall flame/dart jet) */
    int burning;                     /* aS & 0x4000: playing fire-burn anim */
    int px, py;                      /* aP, aQ */
    int move_off;                    /* aR (18..0, -6/tick) */
    int move_dir;                    /* bQ (1=U, 2=R, 3=D, 4=L) */
    int facing_dir;                  /* aS & 7 (last non-zero dir) */
    int turning;                     /* aS & 0x1000 (rotate in place before move) */
    int turn_cooldown;               /* int i.b (10 ticks: no turn-in-place while > 0) */
    int pushing;                     /* aS & 8 */
    int push_timer;                  /* aX (6 -> -1 = 7 ticks) */
    int intro_steps;                 /* an (scripted opening walk) */
    int hp;                          /* n (0..4) */
    int max_hp;                      /* i[8] (4) */
    int lives;                       /* ao (starts 5) */
    int invuln_ticks;                /* b */
    int dead_ticks;                  /* death sequence timer */
    int exiting;                     /* v */
    int exit_dir;                    /* p */
    int cam_freeze;                  /* ak: hold camera after a cutscene until movement */
    int key_unlock_anim;             /* 0=none, else 17/18 key-in-lock animation */
    int key_unlock_x, key_unlock_y;  /* adjacent lock tile being unlocked */
    int key_unlock_consumed;         /* key has been spent this animation */
    int pending_cp;                  /* u */
    int cp_threshold;                /* ax */
    uint32_t cp_banner_until;        /* Z */
    uint32_t room_banner_until;      /* bn */

    /* Collectibles & progress */
    int gems;                        /* aZ */
    int red_gems;                    /* bb */
    int total_gems;                  /* aY */
    int total_red_gems;              /* ba */
    int stage_hits;                  /* bc */
    int stage_retries;               /* bd */
    int rkeys;                       /* aU */
    int bkeys;                       /* aV */
    int mallet_level;                /* i[9]: 0=none, 1=Mystic Mallet, 2=Stone, 8=Strong */
    int mallet_hit_done;             /* aS & 0x2000: hit applied this swing */
    int puzzle_zone;                 /* cm: active obj 26 puzzle zone (-1=none) */
    int8_t puzzle_rem[32];           /* m[]: remaining enemies in obj 17 zone */
    uint8_t puzzle_str[32];          /* l[]: lang.f string id per obj 17 zone */
    int puzzle_cam_state;            /* cl: 0=idle, 1..4=bE() puzzle focus pan */
    int puzzle_cam_timer;            /* dn: countdown in bE() states 2 & 4 */
    int puzzle_cam_speed;            /* ck: pan speed (8 px/tick out, 5 px/tick back) */
    int puzzle_focus_x, puzzle_focus_y; /* dl, dm: target gate/chest tile */
    int puzzle_pan_x, puzzle_pan_y;  /* ci, cj: target camera pixel coords */
    int puzzle_msg_id;               /* active objective banner lang idx (-1=none) */
    int puzzle_msg_ticks;            /* dk: objective banner remaining ticks (80..0) */
    int medallion_slot;              /* s: slot 0..2 flying into medallion (-1=intro) */
    int med_x, med_y, med_flash, med_fx; /* t, u, x, z in i.c(int) medallion anim */
    uint8_t boss_gems;               /* i[2]: bitmask of boss crystals collected */

    /* Angkor Wat Boss ("The Great Anaconda", w0.bin Room 8, i==4) */
    int boss_mode;                   /* i: 4 = Angkor Anaconda boss active */
    int boss_state;                  /* ad: 0..11 state machine */
    int boss_prev_state;             /* H: state when hit */
    int boss_timer;                  /* ae: state tick / vertical rise counter */
    int boss_sub;                    /* A: sub-timer in states 10 & 11 */
    int boss_hp;                     /* af: 3..0 HP */
    int boss_slot;                   /* ag: burrow index 0..2 -> x = 10, 13, 16 */
    int boss_breath_on;              /* i (boolean): venom/flame breath active */
    int boss_hit_player;             /* h (boolean): breath already hit this lunge */
    int boss_skip_tick;              /* Y (boolean): half-speed toggle in state 5 */
    int boss_block_x, boss_block_y;  /* B, C: temporary tile 50 body hitbox */
    struct dr_anim boss_anim;        /* a[5]: b0.f[0] boss sprite instance */
    struct dr_anim boss_breath_anim; /* a[4]: gen1.f[0] breath sprite instance */

    /* Angkor Room 5 rising-fire escape (w0.bin Room 5, i==1, bz()/av()/aw()/ay()) */
    int fire_phase;                  /* ce: world 1 fire/ice animation phase (0..9) */
    int fire_phase_dir;              /* cf: -1/0/+1 phase direction */
    int room_mode;                   /* i: 1 = Angkor Room 5 rising-fire shaft */
    int fire_y;                      /* aa: fire height from bottom (816..1704 px) */
    int fire_step;                   /* ab: 0..3 rumble/trigger progression */
    struct dr_anim fire_wall_anim;   /* a[1]: mm0.f[0] rising flame crest */
    struct dr_anim fire_statue_anim; /* a[2]: mm0.f[1] twin collapsing pillars */
    int has_compass;                 /* i.n (enabled by tile 42 Compass chest) */
    int compass_dir;                 /* i.ac (0..15 needle direction) */
    int cp_coords[16][2];            /* i.k[id*2..+1] */
    int cp_count;                    /* number of checkpoints in room */
    int exit_x, exit_y;              /* room exit coords for compass */
    int pickup_tile;                 /* aD (tile shown overhead in anim 40/48, -1=none) */
    int pickup_count;                /* aC (number shown next to overhead item) */
    uint64_t last_chest_ms;          /* i.j (5s threshold for anim 40 vs 48) */
    int chest_sfx_played;            /* tracks SFX_CHEST_REWARD trigger */
    int chest_fx_anim;               /* pending bQ() particle anim (-1 none) */
    int lock_x, lock_y, lock_gems;   /* Q, R, P (tile 12 diamond lock door) */
    int seal_vanish;                 /* Room 13 seal vanish flag */
    int tut_reset_mode;              /* 13 or 16 in Room 13 forced-reset tutorial */
    int tut_star_arrow, tut_star_seen; /* i.r, i.q: Room 13 (46,7) overhead arrow */
    int cs_walk_started;             /* tracks op 10 move/push start */
    int dialogue_id;                 /* active dialogue/cutscene script (-1=none) */
    int cs_step, cs_nsteps, cs_tick; /* c.java step index, count, step tick b */
    int cs_show_face;                /* c.a portrait visible */
    int cs_cx, cs_cy;                /* c.c, c.d portrait coords */
    int cs_face, cs_bg, cs_emo;      /* c.e, c.f, c.g portrait frames */
    int cs_cam_sx, cs_cam_sy;        /* camera pan start coords */
    int cs_box_x, cs_box_y, cs_line; /* sliding dialogue box state */
    int cs_flash_cnt;                /* screen flash counter */
    uint32_t cs_flash_col;           /* screen flash RGB */
    uint8_t cs_script[512];          /* active cutscene script slice */
    size_t cs_script_len, cs_pos;
    uint32_t cs_done_mask;

    /* Camera & effects */
    int cam_x, cam_y;                /* ar, as */
    int cam_tx, cam_ty;              /* at, au */
    int shake;                       /* bj */
    struct dr_fx fx[DR_MAX_FX];
    int fx_head;

    /* Packs directory path for on-demand world loading */
    char packs_dir[512];
};

int dr_game_init(struct dr_game *g, const char *packs_dir);
void dr_game_free(struct dr_game *g);
int dr_game_load_room(struct dr_game *g, int world, int room);
void dr_game_restore_checkpoint(struct dr_game *g);
void dr_game_set_keys(struct dr_game *g, uint32_t keys);
void dr_game_tick(struct dr_game *g, uint64_t now_ms);
void dr_game_render(struct dr_game *g);

#endif
