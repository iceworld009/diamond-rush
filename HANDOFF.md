# Diamond Rush: 1:1 C99 Port Handoff

This repository is a clean-room C99 preservation port of **Diamond Rush** (Gameloft v1.2.0, Nokia 6280, 240 × 320). Original copyrighted game assets stay local in `reference/` and `build/` (both gitignored) and are never committed.

## Current status & verified checks

Run everything from the project root:

```sh
make test test-reference test-menu test-angkor
./build/diamond-rush --angkor build/packs/w0.bin build/angkor.bmp build/menu.bmp
```

What is verified and passing today:

1. **Pixel-exact Angkor opening frame (`make test-angkor`)** — `0 / 76,800` mismatched pixels against `reference/room/13.ppm` at 240 × 320 (`cmp` exits 0), down from `3,814` mismatched pixels, while preserving the playable SDL3 prototype and the 20% larger **288 × 384** window:
   - `tools/angkor_sprites.py`: Added `0x27f1` RLE decoding and 8-bit palettes (`1..256` colors), `draw_box()` for unclipped multi-size sprites, checkpoint orb (`cm.f[6]` frame 0), closed intro gate (`cm.f[1]` subframes 0 & 2), Angkor Buddha statues (`gen0.f[4]` frames 0, 2, 4, 6), unclipped 32 × 32 explorer poses (`ox=4, oy=4`), and `ui.f[2]` frame 1 gem-jar HUD overlay (`74 × 25` with alpha).
   - `tools/angkor_atlas.py`: Packs those into the 384 × 384 atlas while preserving the 11,466-pixel opaque verification check.
   - `src/play.c`: Renders object-layer Buddha statues (`20..23`), checkpoint orbs (`4`) behind the explorer, the opening room's closed gate at `(3,3)/(3,4)`, unclipped 32 × 32 explorer sprites, and the `ui.f[2]` gem-jar overhang after clearing the world clip rect.
2. **Pixel-exact main menu opening frame (`make test-menu`)** — `cmp build/menu-native.ppm reference/menu/05.ppm` passes byte-for-byte.
3. **1:1 C99 Sprite & Framebuffer engine (`src/sprite.h`, `src/sprite.c`, `tests/sprite.c`)** — Direct port of `a.class` (`ASprite`) and `g.class` (`ASpriteInstance`) rendering onto a 240 × 320 ARGB8888 software framebuffer (`struct dr_fb`) with MIDP `Graphics` clipping/primitives and bitmap font rendering (`mc` charmap):
   - Supports all 4 palette formats (`0x8888`, `0x4444`, `0x5515`, `0x6505`) and all 6 pixel encodings (`0x27f1`, `0x1600`, `0x0400`, `0x0200`, `0x5602`, `0x56f2`).
   - Verified by `make test-reference`: decodes **all 95 sprite entries across all 20 sprite `.f` packs** (`0.f`, `1.f`, `2.f`, `b0.f`, `b1.f`, `cm.f`, `demoui.f`, `gen0.f`–`gen4.f`, `iga.f`, `mm0.f`, `mm1.f`, `mmv.f`, `ms.f`, `o.f`, `tips.f`, `ui.f`).
4. **1:1 C99 Audio engine (`src/audio.h`, `src/audio.c`, `tests/audio.c`)** — Direct port of `h.class` (`SoundEngine`) + Type-0 MIDI parser & 16-voice polyphonic synth ready for SDL3 audio streaming:
   - Exact `h.a(I)I` priority table (`30` / `20` / `10` / `0`), `h.a(I)Z` music classification, and `h.b(I)V` 50 ms re-trigger/interrupt rules.
   - Verified by `make test-reference`: parses and verifies **all 21 Type-0 MIDI tracks** from `build/packs/snd.f`.
5. **Standalone JAR bytecode disassembler (`tools/disasm_jar.py`)** — Pure Python (no JDK/`javap` required):
   ```sh
   python3 tools/disasm_jar.py reference/DiamondRush_s40v3a-N6280.jar build/decompiled
   ```
   Produces complete disassembly for all 10 classes (`GloftDIRU`, `a`–`i`) in `build/decompiled/`.
6. **Existing C99 core tests (`make test test-reference`)** — `test-pack` (27 `.f` packs), `test-world` (41 rooms across `w0.bin`, `w1.bin`, `w2.bin`), `test-checkpoint`, `test-demo`, `test-sprite`, `test-audio` all compile cleanly under `-std=c99 -pedantic -Wall -Wextra -Werror`.

## Decompiled JAR map (for continuing the 1:1 port)

- Reference JAR: `reference/DiamondRush_s40v3a-N6280.jar` (Gameloft v1.2.0, Nokia 6280, SHA-256 `49699e4d931681e180991a72eaa8cc78bd68b583ab78fe97b827b5c82e4eab77`).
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
  - `i.class` (51,547 lines, 389 methods): Main `GameCanvas` running at **20 FPS (`50 ms`/tick in `i.run()`)**.

### Key `i.class` methods to port next

- **Master loop & state machine (`i.l`)**: `run()V`, `h()V`, `a(Graphics)V`, `keyPressed(I)V`, `keyReleased(I)V`.
  - States in `i.h()`: `0`/`6` Gameloft splash (`ui.f[0]`, 60 ticks), `7` sound prompt (`lang.f`, `ui.f[3]`), `8`/`9` asset & sound load + title music (`h.b(19)`), `30`/`4` title & main menu, `5`/`11` room loading (`o()V`), `17` world map (`bi()V`, `map_angkor.out` / `map_scotland.out` / `map_tibet.out`), `1` gameplay (`be()V`), `2` pause, `3` quit.
- **Core gameplay**:
  - `bD()V` (4,335 B): Room initialization & 3-layer tile/flag/object parsing.
  - `be()V` (2,765 B): Main gameplay tick.
  - `ba()V` (2,056 B): Player movement, scripted intro walk, and animation state machine.
  - `a(IIZ)Z` (2,122 B): Tile/object probe (checkpoints `obj==4`, pickups, boulder push, doors/gates, dialogue triggers such as `(6,4)` `flag=29`).
  - `by()V` (1,779 B): Boulder/falling rock physics & crushing.
  - `bF()V`, `bs()V`, `bm()V`, `bu()V`, `bg()V`: Entities, switches, gates, hazards, snakes/spiders.
  - `c(Graphics)V` & `X()V`: World viewport (`y=40..279`), camera scroll/clamp, live `ui.f[2]` HUD (lives, keys, stamina, purple/red gem jars & digits), checkpoint banner, dialogue box, pause menu.

## Recommended next steps

1. **Wire `src/sprite.c` and `src/audio.c` into the SDL3 frontend** (`src/play.c` or a new `src/main.c` keeping the 288 × 384 window): upload `struct dr_fb` (`240 × 320`) to an `SDL_Texture` with `SDL_SCALEMODE_NEAREST`, and feed `dr_audio_render()` into `SDL_OpenAudioDeviceStream`.
2. **Port `i.class` core gameplay slice 1:1** (`bD()`, `be()`, `ba()`, `a(IIZ)Z`, `by()`, `c(Graphics)`, `X()`), replacing the provisional `demo.c` gameplay in Angkor mode while keeping `demo.c` and existing unit tests green.
3. **Verify multi-frame traces pixel-for-pixel** against the local FreeJ2ME-Plus captures already in `reference/`:
   - `reference/intro-timeline/` (loading tutorial, intro walk, gate slam, `CHECKPOINT` banner, idle, left move to `(4,4)`).
   - `reference/room/10.ppm`–`13.ppm`.
   - `reference/short-taps/` (right move to `(6,4)` + `"THE GREAT TEMPLE OF ANGKOR WAT..."` dialogue + camera scroll).
   - `reference/after-intro/` (live pause menu overlay).
4. **Port live animated menus, sound prompt, world maps (`map_*.out`), and Scotland/Tibet (`w1.bin`, `w2.bin`)** using `mm0.f`, `mm1.f`, `mmv.f`, `ms.f`, `spl.f`, `ui.f`, `lang.f`, `1.f`, `2.f`, and `b0.f`/`b1.f`.
