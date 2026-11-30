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

- Reference JAR: `reference/DiamondRush_s40v3a-N6280.jar` (Gameloft v1.2.0, Nokia 6280, SHA-256 `49699e4d931681e180991a72eaa8cc78bd68b583ab78fe97b827b5c82e4eab77`). The decompiled source used as behavioural ground truth lives at `/home/bogdan/Projects/Diamond-rush decomp/source code/i.java`.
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

### Latest pass: Cutscene shake, stuck movement, Stage 4 (Angkor Room 3), & gate/mallet SFX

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
