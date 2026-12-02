# Diamond Rush — Native C99 Preservation Port (WIP)

> [!WARNING]
> **Work in Progress (WIP):** This is an active clean-room reverse-engineering and preservation port of **Diamond Rush** (Gameloft, 2006 — J2ME / MIDP 2.0, 240 × 320). Core Angkor Wat gameplay, cutscenes, world/stage selection maps, ASprite rendering, and MIDI audio are playable natively, while later Bavaria / Tibet hazards, bosses, and persistent save files are still under active development.

A portable, zero-Java **C99 + SDL3 + FluidSynth** engine that runs the original 2006 mobile classic natively at 20 FPS (`50 ms`/tick) on a pixel-accurate `240 × 320` software framebuffer, verified tick-for-tick and pixel-for-pixel against the original Nokia 6280 / Sony Ericsson K800i JAR (`v1.2.0`).

**No copyrighted game assets are included in this repository.** To run the game, supply your own legally obtained `Diamond Rush` (`240x320`) `.jar` archive locally.

---

## Screenshots (Native C99 + SDL3 Build)

<p align="center">
  <img src="docs/screenshots/title.png" width="220" alt="Title Screen" />
  <img src="docs/screenshots/tutorial_cutscene.png" width="220" alt="Cutscene & Portrait Engine" />
  <img src="docs/screenshots/stage4_mallet.png" width="220" alt="Angkor Gameplay & Mystic Mallet" />
</p>
<p align="center">
  <img src="docs/screenshots/world_map.png" width="220" alt="World Selection Medallion" />
  <img src="docs/screenshots/stage_map.png" width="220" alt="Angkor Stage Selection Map" />
  <img src="docs/screenshots/stage6_fire_escape.png" width="220" alt="Stage 6 Rising Fire Escape" />
</p>
<p align="center">
  <img src="docs/screenshots/stage7_fireball.png" width="220" alt="Stage 7 Wall-Crawling Fireball & Chest" />
  <img src="docs/screenshots/angkor_boss.png" width="220" alt="Angkor Wat Boss: The Great Anaconda" />
  <img src="docs/screenshots/stage_complete.png" width="220" alt="Stage Complete Summary" />
</p>

---

## What Works So Far

- **1:1 `ASprite` (`a.class` / `g.class`) Software Renderer (`src/sprite.c`)**:
  - Decodes all proprietary `.f` pack containers, multi-palette sprites, RLE/packed pixel formats, `mod_wh` / `fmodules` / `aframes` transforms, bitmap fonts (`mc` charmap + `lang.f`), and `spl.f` PNG artwork onto a `240 × 320` ARGB8888 framebuffer.
- **Full World & Room Loader (`src/world.c`, `src/game.c`)**:
  - Loads and validates all **41 room records** across **Angkor Wat (`w0.bin`)**, **Bavaria (`w1.bin`)**, and **Tibet (`w2.bin`)**, plus graph-based stage selection maps (`map_angkor.out`, `map_scotland.out`, `map_tibet.out`) with secret-stage paths.
- **Authentic 20 FPS Gameplay & Physics (`src/game.c`)**:
  - Sub-tile movement (`4 ticks/tile`), in-place rotation, continuous boulder pushing (`aX` windup), rounded-ledge boulder tipping & rolling, falling diamonds, leaf brush, checkpoints, padlock diamond doors, red/blue keyholes, stone floor buttons, enemy clear-zones, green patrol snakes (`tile 19`: stun & resume route) and red hunter snakes (`tile 43`: 2-hit armor + 12-step off-route chase + return home), wall-crawling fireballs (`tile 11`), gunpowder bombs (`tile 36`), spear traps, and flame/dart wall traps.
  - Special items & upgrades: **Compass** (16-direction live HUD needle toward next checkpoint/exit) and **Mystic Mallet / Stone / Strong Hammer** (auto-facing swings, enemy stun/crush, chain-reacting weak stone blocks & crumbling boulders).
- **Cutscene & Dialogue Script Interpreter (`demo.f` + `demoSpr.bin`)**:
  - Letterboxed cinema bars, animated explorer portraits & emotion overlays, camera pans, forced-reset tutorial puzzles, Floor Seal medallion unlock sequence, and stage-complete `PERFECT` stamp tallies.
- **Original 21-Track MIDI Sound Engine (`src/audio.c`)**:
  - Parses `snd.f` MIDI tracks with exact `h.class` priority preemption rules and synthesizes audio via **FluidSynth** (with an automatic built-in polyphonic fallback synth when no SoundFont is present).

### Roadmap / Still To Do

- [x] Complete Angkor Wat campaign (all main/secret stages, Stage 6 rising-fire escape shaft, and Boss: *The Great Anaconda*)
- [ ] Bavaria (`w1.bin`) & Tibet (`w2.bin`) world-specific mechanics (ice sliding, icicles, rolling snowballs, knights, monkeys, yetis, torches, minecarts/elevators)
- [ ] Bavaria & Tibet bosses
- [ ] Persistent save data (unlocked stages, per-stage red diamonds, secret stage unlocks)
- [ ] WebAssembly browser build sharing the portable C99 core

---

## Building & Running

### Dependencies

- C99 compiler (`gcc` or `clang`), `make`, `pkg-config`, `zlib`
- `SDL3` (`sdl3`)
- `FluidSynth` (`fluidsynth`, optional but recommended — pair with a GM `.sf2` SoundFont such as `/usr/share/soundfonts/FluidR3_GM.sf2` or set `DR_SOUNDFONT=/path/to/font.sf2`)

### 1. Extract Assets from Your Local JAR

Unpack your `240×320` `Diamond Rush` `.jar` into `build/packs/` (which is gitignored):

```sh
mkdir -p build/packs
unzip -j "/path/to/Diamond Rush (240x320).jar" -d build/packs
```

### 2. Compile & Play

```sh
make native
./build/diamond-rush-native build/packs
```

Jump straight into any world (`0..2`) and room index for testing:

```sh
./build/diamond-rush-native build/packs --room 0 3
```

### Controls

| Action | Keyboard | Gamepad |
| :--- | :--- | :--- |
| **Move / Navigate** | Arrow Keys or `W` `A` `S` `D` | D-Pad |
| **Action / Mallet / Checkpoint Reset / Confirm** | `Space`, `Enter`, `5`, or `Z` | South (`A` / `Cross`) |
| **Skip Cutscene / Left Softkey** | `Tab` | Back / Select |
| **Pause / Back / Right Softkey** | `Esc` or `Backspace` | Start / East (`B` / `Circle`) |
| **Retry (Self-KO)** | `R`, `8`, or `*` | — |

---

## Verification & Test Suite

```sh
make test                          # Unit tests (no proprietary assets needed)
./build/test-game build/packs      # Headless gameplay regression suite across all 41 rooms
./build/test-audio build/packs/snd.f
make sound-check                   # Interactive 21-track MIDI audition tool
```

See [HANDOFF.md](HANDOFF.md) for detailed architecture notes, `i.class` method mappings, and Java↔C trace parity harnesses.

---

## License & Legal Notice

The C99 engine source code and tools in this repository are released under the [MIT License](LICENSE).

*Diamond Rush* is a trademark and copyright of **Gameloft SA**. This project is an independent, non-commercial software preservation and interoperability effort containing only original C99 source code and test harnesses, and is not affiliated with or endorsed by Gameloft. No original ROMs, JARs, graphics packs, or audio tracks are distributed in this repository; screenshots in `docs/screenshots/` are low-resolution `240×320` captures included solely for Fair Use documentation of preservation progress.
