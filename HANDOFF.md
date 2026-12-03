# Latest handoff (2026-12-03)

**State:** `origin/main` is current; the fire-tile work is `7432450` (handoff-only commits follow).
`make test`, `./build/test-game build/packs` (all 41 rooms), `make native` and
`python3 tools/check_parity.py` are green. The reverted Gemini attempt is preserved locally as
`wip/fire-tiles-gemini` (`5d599e4`), **not merged**. A full copy is mirrored on the USB at
`diamond-rush-everything/repo/`.

### Done in the 2026-12-03 pass

- Reviewed and rejected the three local "Antigravity/Gemini" commits
  (`48a053d`, `87a4ed1`, `5d599e4`): wrong sprite slots, no phase driver, and
  self-fulfilling tests. They are preserved on `wip/fire-tiles-gemini`; `main` was reset to
  `4801e8f` and re-implemented correctly on top.
- **W1 fire/ice rendering (tiles 15/16/34/35)** with `gen2.f[4]` (5 frames, 2 palettes;
  palette 0 = red = `a[15]`, palette 1 = blue = `a[14]`). Frame selection follows
  `i.java:3884-3897, 3975-3991, 4167-4190` and the global `ce` phase.
- **Tile 37 ice shards** with `gen2.f[5]` (`a[17]`) and the correct
  `frame = (i.b - 1) * 3 / 8` from the per-cell timer (`offset`), not `flags`.
- **W2 fire sprites**: tile 44 = `gen3.f[4]` (`a[27]`, 7 frames), tile 45 = `gen3.f[5]`
  (`a[28]`, 38 frames/11 anims), tile 46 = `gen3.f[7]` (`a[29]`, 39 frames/18 anims),
  tile 48 = `gen3.f[2]` (`a[32]`, 3 frames). Render logic follows `ae()`/`aK()`/`ad()`/`Z()`.
  Note: the earlier handoff's claim that `a[29]` is `gen3.f[1]` was wrong — `a[29]` is
  populated by resource 37 = `gen3.f[7]`; `gen3.f[1]` has a single module and cannot be
  `bJ()`'s animated demon.
- **W1 `ce`/`cf` driver**: `fire_phase`/`fire_phase_dir` in `game.h`; `w1_fire_tick()`
  advances every other tick, stops at 0/9, and performs the phase-5 `15<->34` / `16<->35`
  swap over the interior of the map (`i.java:7844-7904`). Standing on a tile-18 fire source
  calls `w1_fire_trigger()` (`i.c()`, `i.java:7692-7711`). Reset on room load.
- **Tile 16 is a fire/ice tile, not a padlock.** Removed it from the `12/14/16` padlock
  render group; key doors are objects 8/9 on their own tiles, so this does not affect them.
- New natural regression tests (no `ce`/tile injection):
  `tests/game.c` — world 1 room 4, player on tile 18: asserts the phase starts, the phase-5
  sweep converts 34/35 into 15/16 1:1, and the correct sprite identities/frame counts;
  world 1 room 5: tile 37 frame changes when `offset` advances.
- `make test` and the full 41-room sweep stay green.

### Remaining fire work

1. **W2 tile tick AI is still not ported** (`44 -> bK()`, `45 -> aL()`, `46 -> bJ()`,
   `48 -> d(byte)/bG()`, `i.java:11857-11865`). Rendering is now correct, but these tiles do
   not act yet. `bK()`'s ignite path only triggers in room mode 3 (`i.java:12459-12470`) and
   is inactive in normal W2 play; the real remaining gap is the `aL()`/`bJ()` demon AI and
   the `48` fall/trigger. Port these from the listed methods before touching W2 completion.
   **Progression risk:** W2 puzzle zones count tiles `45`/`46` as enemies
   (`puzzle_rem`, `i.java` obj-17 wiring), and tile 46 is currently unkillable (mallet/
   boulder/slam only handle 19/43/45), so W2 rooms that require clearing a 46 may be stuck.
2. **Tile 37 timer (`bU()`)** is render-only right now; `bU()` is also gated on a non-zero
   timer that the room loader sets to 0, so verify what starts it before adding a tick.
3. Do not "fix" tile 34/35/37/38 walkability: Java's `a(x,y,bl)` sets `var15_15 = var3_3`
   for 34/35 (`i.java:10484-10485`) and real steps pass `bl = false` (`i.java:8008`), so
   they block; only the direction probe (`i.java:8121`) passes `true`.

### Done in the 2026-12-02 pass (commit `82ecec6`)

1. **Stage 6 rising-fire escape** — `w0.bin` room 5 (`30×75`, `room_mode == 1`):
   - Loaded `mm0.f[0..2]` (`sp_fire_wall`, `sp_fire_statue`, `sp_fire_spark`), added `room_mode`,
     `fire_y` (`816..1704`), `fire_step` (`0..3`), and checkpoint `cp_fire_y` / `cp_fire_step`.
   - Ported `b(x,y,1)` connected `obj == 1` flood-clear (`y = 53` / `y = 36` strips), `bz()`
     (`tick_fire_escape()`; the rise is held until `dialogue_id < 0`), and
     `av()`/`aw()`/`ay()` in `render_world()` (twin brazier
     pillars collapsing at `(240,1008)`/`(336,1008)`, debris sparks when `shake > 10`, rising
     flame crest + tiling lava body, pulsing orange-red viewport border).
   - End-to-end test in `tests/game.c` + screenshot `docs/screenshots/stage6_fire_escape.png`.
2. **Player fire-burn** — `o.f[1]` (`sp_player_burn`) wired through `burn_player()`
   (`i.java:538-578`, `n2 == 64 -> n(1000)`) for every fire hazard: wall-crawling fireballs
   (`tile 11`), wall flame jets (`tiles 22/23`), gunpowder bombs (`tile 36`), crumbling
   explosions (`tile 54`), the Anaconda fire breath, and the Stage 6 wall. Also wired the
   Room 13 `(46,7)` overhead arrow (`ax()`).
3. **All four approved regression tests** in `tests/game.c`: fire-burn trigger/recovery,
   foreground vines (`obj >= 80`) over the player, chest `SFX 3 -> 4` + preemption + `end_tick`
   release, right/left key-unlock frame-0 pixel checks + consumption/gate opening, diagonal gem
   roll after a blocker shatters.
4. MIT `LICENSE`, README refresh, `docs/screenshots/stage6_fire_escape.png`.

### Independent re-check (2026-12-02)

- `make test` green under `-std=c99 -pedantic -Wall -Wextra -Werror`.
- `./build/test-game build/packs`: intro/checkpoint/pause + all 41 rooms across 3 worlds.
- `make native`: up to date.
- `tools/check_parity.py`: **54/63** ticks state-identical and **0/76,800** pixel mismatches at
  `t00,t24,t25,t32,t36,t48` — unchanged from the pre-fire baseline. The 9 diffs are the known
  FIRE-latch divergence; do not "fix" without a full re-trace.
- **New pixel-exact fire-escape check:** booted the original JAR with a reflection harness
  (`tools/midp_harness/FireShot.java`), forced the staged `mm0.f` loader (`i(0..2)`), loaded `w0.bin` room 5
  at `(11,45)`, set `aa=1200`, `ab=3`, `a[2].f=2`, `aN=200`, and rendered one frame. Compared
  with `dr_game_render()` at the same state: **0/76,800 mismatched pixels (100% exact)**,
  including the tiling lava, flame crest, collapsing pillars, sparks, pulsing border and HUD.
  (`tools/fire_render.c` is the C side of that check.) An earlier `(20,45)` frame differed only
  in the player sprite pose, because the harness does not tick the player animation.
- Two suspected fidelity gaps turned out to be non-issues, so nothing was changed:
  - `burn_player()` omitting Java's `anim == 47` early-return (`i.java:549`): the port never puts
    the player in anim 47, so the branch is unreachable.
  - `ay()` border drawn at `DR_VIEW_Y` instead of `y = 0`: Java calls `drawRect(0,0,239,319)`
    inside the `translate(0,40)` world pass (`i.java:4285,4371`), so the port's offset is exact.

### Remaining work (priority order)

1. **Red-snake movement re-check (optional).** The visual glitch is fixed. Chase/return-home
   matches Java `a(x,y,tx,ty,true)` (`12950-12999`) / `e(byte)` (`13005-13153`); when the only
   path cell is blocked the chase counter still drains (Java does the same).
2. Optional: manually smoke-test the native build (level-clear walk-out, key animation, chest
   counter, checkpoint sound) and expand the Java↔C trace beyond level 1.

### Verification harnesses (committed)

- `tools/midp_harness/FireShot.java` — boots the original JAR, calls the private staged loader
  `i(0)`, `i(1)`, `i(2)` to populate `a[1]/a[2]/a[27]` from `mm0.f`, forces a Room 5 fire state
  and writes one PPM:
  `javac -d build/midp_classes -cp "build/midp_classes:build/jar_classes:build/res_store.jar" tools/midp_harness/FireShot.java`
  `java -Djava.awt.headless=true --patch-module java.base=build/res_store.jar -cp "build/midp_classes:build/jar_classes:build/res_store.jar" FireShot 0 5 <px> <py> <fireY> <step> <out.ppm>`
- `tools/fire_render.c` — renders the same C state to PPM for the pixel diff:
  `cc -O2 -std=c99 -Isrc tools/fire_render.c src/pack.c src/world.c src/checkpoint.c src/sprite.c src/audio.c src/game.c -lm -lz -o /tmp/firerender`
- `RoomShot.class` (built from the old throwaway harness) is still in `build/midp_classes`; it
  boots the JAR to any `(w,r,px,py)` and dumps ticks of PPMs.
- `/tmp/DumpFields.java` — reflection dump of the JAR's static `int[][]/byte[][]` at a tile.
  It currently hangs on boot (needs the same `state == 1` wait loop as `FireShot`).

### Earlier context (still true)

- Done previously (`src/game.c`, `audio.c/h`): medallion gem centering/flight, 2D world-select +
  stage-map nav (no wraparound), upward gem pickup, foreground vines (obj>=80), MIDI end_tick
  audio release + chest SFX preemption, key unlock anim left/right, riddle camera pan + objective
  banner, diagonal wake on blocker removal.
- **Angkor boss:** `tick_angkor_boss()` ports `i.java bu()`; render in `render_world` Pass 1c +
  HP bar; tile 51-53 crystal -> `DR_STATE_MEDALLION`; boulder-push block in `try_move`. Covered by
  an end-to-end test in `tests/game.c`. Screenshot: `docs/screenshots/angkor_boss.png`.
- **Caveats:** state-5 rise timing follows the decompile literally (instant hover); boss tick is
  not paused during cutscenes beyond the existing early returns.

# Diamond Rush: 1:1 C99 Port Handoff

This repository is a clean-room C99 preservation port of **Diamond Rush** (Gameloft v1.2.0, Nokia 6280, 240 × 320). Original copyrighted game assets stay local in `reference/` and `build/` (both gitignored) and are never committed.

## Current status

The port is now a **playable native game**:

```sh
make native
./build/diamond-rush-native build/packs
```

- SDL3 + FluidSynth frontend (`src/main.c`) with a 240 × 320 software framebuffer rendered into a 288 × 384 nearest-neighbour window.
- Full state machine: splash → sound prompt → title → main menu → world/medallion/stage maps → gameplay → pause → level clear / game over.
- `src/game.c` / `src/game.h` hold the 1:1 gameplay port (room parsing, player movement, boulders, chests, switches, gates, hazards, enemies, cutscenes, HUD, rendering).

### Verified checks

```sh
make test                 # unit tests, no assets required
./build/test-game build/packs
make test-reference       # pack/world/sprite/audio against local assets
make native
python3 tools/check_parity.py
python3 tools/play_level1_parallel.py
```

- `make test` is clean under `-std=c99 -pedantic -Wall -Wextra -Werror`.
- `./build/test-game build/packs` passes the intro/checkpoint/pause flow and loads **all 41 rooms across `w0.bin`, `w1.bin`, `w2.bin`**, plus regression tests for:
  - object 8/9 key locks and their linked gates (Angkor room 2),
  - the red-diamond chest counter,
  - the level-clear exit walk-out.
- Java↔C trace parity (`tools/check_parity.py`): **54 / 63 ticks state-identical** and **0 / 76,800 mismatched pixels** at `t00, t24, t25, t32, t36, t48`.
  - The remaining 9 diffs start at `T54` and are the known Java behaviour where pressing FIRE clears `i.W` and stops a held direction; emulating that latch regressed parity to 35/63, so it was deliberately reverted. Do not "fix" it without a full re-trace.
- `tools/play_level1_parallel.py`: both engines reach the same end position `(40,6)` and stop at the same dialogue-skip point.

## Fixes for the four reported gameplay bugs

1. **Reset sound** — FIRE-at-checkpoint and the pause-menu checkpoint restore now play `SFX_CHECKPT`, matching Java `C(9)` (`i.java:7226`, `7920`).
2. **Level-finish exit animation** — reaching the exit no longer flips straight to the clear screen. `g->exiting` makes the explorer auto-walk past the room bounds (~±5 tiles, `i.java:8163-8180`) before `DR_STATE_LEVEL_CLEAR`; `MUS_CLEAR` plays on completion. Out-of-bounds collect/trigger reads are guarded.
3. **Red diamonds** — `total_red_gems` now counts every tile `2`, including diamonds hidden under closed chests; the old increment sat inside the unreachable `is_falling_kind()` branch.
4. **Level 3 key/lock** — keys no longer toggle lock objects on contact. Standing horizontally next to an object `8`/`9` with the matching key starts the key-insert animation (`17`/`18`, `i.java:13803 cc()` / completion `8947`), consumes the key (`9` → red key, `8` → blue key), sets the lock's `0x10000` bit, and lets `update_gates()` open the linked gate once all locks for that id are unlocked. Overhead key rendering is shown during the animation.

### Other fixes in the same pass

- **Walkability** (`i.java:10334+`): tiles `11, 14, 24, 26, 27, 33, 40, 45, 50..53` are walkable; `22, 23, 31, 49` are solid. Terrain `14`/`16` are *not* key doors — key doors are objects `8`/`9` on solid tile `31`.
- **Camera freeze** — after a cutscene the camera stays parked (`cam_freeze`, Java `ak`) until the player next moves.
- **`Runner.java` harness** — `i.cl` is an `int`, not a `byte`; the harness prints the Java `W=` input word for trace comparisons.

## Rebuilding the trace tools

`build/c-trace` has no Makefile target:

```sh
cc -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Isrc \
   src/pack.c src/world.c src/checkpoint.c src/sprite.c src/audio.c src/game.c \
   tests/trace.c -lm -lz -o build/c-trace
```

Java harness:

```sh
javac -d build/midp_classes -cp "build/midp_classes:build/jar_classes:build/res_store.jar" \
      tools/midp_harness/Runner.java
python3 tools/check_parity.py        # runs both sides
```

## Decompiled JAR map (for continuing the 1:1 port)

- Reference JAR: `reference/DiamondRush_s40v3a-N6280.jar` (Gameloft v1.2.0, Nokia 6280, SHA-256 `49699e4d931681e180991a72eaa8cc78bd68b583ab78fe97b827b5c82e4eab77`, gitignored locally).
- Classes:
  - `GloftDIRU.class` (89 lines): MIDlet entry point, creates `i`.
  - `a.class` (2,469 lines): `ASprite` — **ported to `src/sprite.c`**.
  - `g.class` (348 lines): `ASpriteInstance` — **ported to `src/sprite.c`**.
  - `h.class` (394 lines): `SoundEngine` (21 MIDI tracks in `snd.f`) — **ported to `src/audio.c`**.
  - `d.class` (31 lines): `Random` range helper `a(min, max)`.
  - `f.class` (202 lines): Static gameplay score/threshold tables (`150, 400, 1000, 3000`, etc.).
  - `b.class` (327 lines): Weather/snow/effect grid helper.
  - `e.class` (672 lines): Entity/effect helper.
  - `c.class` (3,504 lines): UI/IGA/menu helper.
  - `i.class` (51,547 lines, 389 methods): Main `GameCanvas` at **20 FPS (`50 ms`/tick)**.

### Key `i.class` methods (status)

- **Master loop & state machine (`i.l`)**: `run()V`, `h()V`, `a(Graphics)V`, `keyPressed(I)V`, `keyReleased(I)V` — **ported**.
- **Core gameplay**:
  - `bD()V` room initialization / 3-layer parsing — **ported**.
  - `be()V` gameplay tick — **ported**.
  - `ba()V` movement, scripted intro walk, animation state machine — **ported** (except the known FIRE latch divergence above).
  - `a(IIZ)Z` tile/object probe — **ported**.
  - `by()V` boulder / falling-rock physics — **ported**.
  - `bF()V`, `bs()V`, `bm()V`, `bu()V`, `bg()V` entities, switches, gates, hazards — **ported**.
  - `c(Graphics)V`, `X()V` viewport/camera/HUD/dialogue/pause rendering — **ported**.

## Recommended next steps

1. **Manual smoke test** of the native build: level-clear walk-out, key-insert animation in Angkor room 2, red-diamond chest counter, and checkpoint reset sound.
2. Optionally root-cause the `T54` FIRE/held-direction divergence, but only with a Java trace that prints `W=` across the whole tick; earlier attempts regressed other parity.
3. Expand the Java↔C trace scripts beyond Angkor room 13 / level 1 (key rooms, chests, level exits) so the new regression fixes also get tick-level coverage.

## Session addendum (latest)

### Latest pass: Wall-crawling fireballs (`tile 11`), gunpowder bombs (`tile 36`), green/red snake AI (`tile 19`/`43`), & Stage 7 (`w0.bin` Room 6) floating-boulder fix

1. **Wall-crawling fireballs (`tile 11`, `bV()` / `aE()`) & Stage 7 floating-boulder bug (`src/game.h`, `src/game.c`)**:
   - **Root cause of the Stage 7 (`w0.bin` Room 6, pre-Secret-1) floating boulder**: `(7, 31)` near the blue-gold chest `(4, 32)` contains `tile 11` (a wall-crawling fireball). Previously `tile 11` had neither update logic nor rendering, so `g->tiles[31][7]` remained `11` on screen as an invisible stationary blocker that held boulders and diamonds at `(7, 30)` / `(7, 29)` in mid-air.
   - Loaded `gen1.f[4]` (`sp_fireball`, `a[6]`) and `gen0.f[8]` (`sp_bomb`, `a[5]`), initialized `tile 11` CW/CCW state (`fl == 1 ? 16 : 0`), and ported `bV()` (`i.java:13274-13418`) + `aE()` (`5975-6051`) for 5px/tick CW/CCW wall-hugging & corner-wrapping movement, plus `bO()` (`tile 36` gunpowder bomb ignition when `tile 11` passes at `y - 1`).
2. **Green snake (`tile 19`) vs. Red snake (`tile 43`) AI (`e(byte)`, `a(x,y,tx,ty,true)`, `c(by,nx,ny)`)**:
   - **Green snake (`tile 19`)**: Saved patrol direction in bits `12..14`; mallet hit clears `dir` (`0..2`) and stuns (`0x78`), after which the snake resumes its original patrol route.
   - **Red snake (`tile 43`)**: Initialized with `0x10000` (2-hit mallet armor). Mallet hits 1 & 2 decrement `0x18000` by `0x8000`, record home `(hx, hy)` in bits `17..30`, stun (`0x78`), and on wake-up set `0xC00` (12 fast `18px` chase steps toward `(px, py)` via `snake_seek_dir`), then walk back to `(hx, hy)` and resume patrol; the 3rd mallet hit (`(fl & 0x18000) == 0`) kills it with `SFX_CRUSH` and smoke puff.
   - Updated `enemy_can_enter()` to match `i.g(x, y)` (`12234-12238`) and added `i.i(x, y)` (`13946-13951`) boulder/falling-diamond crush checks in `tick_enemies()`.
3. **1:1 boulder physics polish (`src/game.c`)**:
   - `cell_free_for_rock()` now matches `i.f(x, y)` (`12228-12232`), preventing boulders/diamonds from rolling into chests (`14`/`33`) or stage exits (`5`/`28`).
   - Mid-tip boulders (`fl & 512`) now cancel sideways tipping (`i.java:14372-14380`) if the support directly below `(x, y + 1)` clears (e.g. a fireball crawls out from underneath), dropping straight down.
   - Boulder roll rotation (`rot`) advances at `offset == 12` and `offset == 0` (`i.java:14319-14334`).
4. **Verification**:
   - Added regression tests 5, 6, and 7 in `tests/game.c` covering green snake stun + patrol resume, fireball wall-crawling, red snake off-route chase + 3-hit mallet kill, Stage 7 `(7, 31)` fireball + boulder drop, and Stage 7 `(11..18, 28..32)` red-snake puzzle gates.
   - `make -B native test sound-check`, `./build/test-game build/packs`, `./build/test-audio build/packs/snd.f`, and `python3 tools/play_level1_parallel.py` all pass cleanly.

### Previous pass: Cutscene shake, stuck movement, Stage 4 (Angkor Room 3), & gate/mallet SFX

1. **Cutscene screen-shake (`src/game.c`)**:
   - `g->shake` was only decremented after the `if (g->dialogue_id >= 0)` early-return in `tick_gameplay()`, while `tick_cutscene()` called `tick_physics()` (which sets `g->shake = 10` on boulder landings), leaving the camera shaking forever during cutscenes.
   - `g->shake` now decrements at the top of `tick_gameplay()`, is cleared on `start_cutscene()` / `finish_cutscene()`, and is suppressed while `dialogue_id >= 0`.
2. **Stuck directional movement (`src/main.c`, `src/game.c`)**:
   - Replaced event-only keyboard bit toggling in `src/main.c` with per-tick `SDL_GetKeyboardState()` + `SDL_GetKeyboardFocus()` polling and `SDL_EVENT_WINDOW_FOCUS_LOST` cleanup, so aliased keys (`WASD` + arrows) or focus changes can never leave movement latched. Also mapped `5` and `KP_5` to `DR_KEY_FIRE` (`Space` / `Enter` / `Z`).
   - `finish_cutscene()` now resets `move_off`, `turning`, `pushing`, `push_timer`, and restores the idle animation (`facing_dir - 1`).
3. **Stage 4 (`w0.bin` Room 3) mechanics (`src/game.h`, `src/game.c`)**:
   - **Floor buttons (`obj 6`, `aC()` / `bM()`)**: Loaded the actual stone floor button `gen2.f[9]` (`24×13`, `sp_button`) with progressive `+12px` sink clipping instead of `gen2.f[8]` (wall keyhole), and implemented symmetric gate opening (`r(id)`) and closing (`s(id) -> j(x,y)`) when stepped off unless held down by a boulder.
   - **Enemy clear-zones (`obj 17` / `obj 26`, `bD()` / `bP()` / `w(cm)`)**: Gates paired with `obj 17` start open (`0x30`), slam shut when stepping on `obj 26`, and reopen (or unlock `0xFF00` reward chests) once all enemies (`puzzle_rem[cm]`) in that zone are killed.
   - **Mystic Mallet / Stone / Strong Hammer (`tiles 24, 27, 26`, `f(x,y)`)**: Loaded `gen1.f[9]` (`sp_mallet_item`, `a[7][0..2]`) for world/overhead mallet icons, wired `collect_item_tile()` + `SID 22/23/25` cutscenes, and implemented pressing `FIRE` (`Space`/`Enter`/`5`/`Z`) to auto-face adjacent targets, swing `anim 13..16`, stun/kill enemies, recoil off boulders/walls (`anim 41..44`), and shatter weak stone blocks.
   - **Weak stone / barrels (`tile 30`, `bT()`) & crumbling rocks (`tile 8 -> 54`, `bN()`)**: Fixed `tile 30` to remain solid/intact while `offset == 0`, advance `1..16` only after being hit by the mallet or a falling boulder, and chain-react cardinal `tile 30` neighbors at `offset == 4`. Added `gen0.f[3]` (`sp_crumble`) 3×3 chain-explosion handling for `tile 54`. Fixed `sp_arrow` (`obj 31`) to load `gen3.f[0]`.
4. **Gate, button, and mallet sound effects (`src/game.c`)**:
   - Gate opening (`r(id)` / `w(cm)`) now plays `SFX_ROCK_PUSH` (`8`) instead of the 2.89s puzzle-lock fanfare (`SFX_GATE = 1`, now reserved for `bP()` `obj 26` zone lock-in).
   - Gate slamming shut (`j(x,y)`) plays `SFX_BOULDER` (`14`).
   - Shattering `tile 30` plays `SFX_FUSE` (`11`), solid wall/boulder mallet recoil plays `SFX_SMASH` (`6`), and stunning an enemy plays `SFX_CRUSH` (`10`).
5. **Verification**:
   - `make native test sound-check`, `./build/test-game build/packs` (including new Stage 4 button/zone/mallet/chain-reaction/cutscene-shake assertions + all 41 rooms), `./build/test-audio build/packs/snd.f`, and `python3 tools/play_level1_parallel.py` all pass.
   - Visually inspected rendered Stage 4 framebuffers (unpressed/pressed stone floor button + open gate, overhead wooden Mystic Mallet from silver chest, and explorer swinging mallet to shatter weak stone blocks).

### Earlier session notes

Verified after the previous pass: Angkor room 2 key lock consumes the red/blue key and sets `0x10000` (`cc()`); level exit auto-walks off-screen before `DR_STATE_LEVEL_CLEAR`; stage map renders all nodes + dotted paths; 1:1 Stage Complete screen with `PERFECT` stamps; per-item particle anims; world-intro jingle (`16 + world`) on room load; `demo.f` cutscene interpreter + Room 13 forced-reset & Floor Seal -> `DR_STATE_MEDALLION`.
