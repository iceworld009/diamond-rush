# Diamond Rush preservation port

The goal is to reproduce the original game's behavior in a portable C99 core,
without requiring Java or a phone emulator to play the port. SDL3 is the first
desktop frontend; a browser frontend can use the same core via WebAssembly.
Original game content stays local and will not be bundled with the port.

## Play the prototype

```sh
make play
./build/diamond-rush
```

Arrow keys or a controller D-pad move, R or Start restarts, and Escape quits.
Collect all three gems and
reach the green exit; boulders can be pushed horizontally and fall on a
real-time update even when the player is idle. This original test room uses placeholder graphics and provisional
gameplay rules. It does not need the JAR or an emulator.

To explore the original Angkor opening layout with the native prototype:

```sh
make play test-reference
./build/diamond-rush --angkor build/packs/w0.bin
```

This preview uses the original room grid and a scrolling camera. It uses
placeholder art and approximate tile, pickup, and boulder rules; the
original scripted intro and a complete route through the room are not yet
verified.

Generate a local Angkor atlas from the Nokia JAR and reference capture, then
load it alongside the room:

```sh
make play angkor-atlas
./build/diamond-rush --angkor build/packs/w0.bin build/angkor.bmp
```

The atlas decodes terrain (including off-screen terrain), leaves, corridor
background, and object art from `0.f` and `cm.f`. Explorer poses come from
`o.f`, with idle, walking, and overhead-hold poses for both directions.
Falling rocks slide between real-time simulation cells using the original
rock sprites. The HUD comes from the reference capture. Animation timing
and exact HUD behavior are still provisional. Angkor renders on a
240 × 320 logical canvas in a 288 × 384 window.

To capture the native opening frame for comparison, add `--once` and set
`DR_CAPTURE_BMP=build/angkor-opening.bmp`.

## Nokia main-menu preview

```sh
make play angkor-atlas menu-atlas
./build/diamond-rush --angkor build/packs/w0.bin build/angkor.bmp build/menu.bmp
```

The menu atlas contains local Nokia reference frames for the six main
selection states and eight submenu states. Use Up/Down to select, Enter
to confirm, and Escape to return. New Game leads to the Angkor preview.
The menu currently uses still frames; timed logo/badge animation, the
More Games carousel, and sound option behavior are not matched yet.

Press **L** (controller Back) from the menu or gameplay to open the Angkor
room selector. It exposes the opening room and the other 13 room records
for exploration. The list uses preview numbering, and rooms without the
intro marker use a provisional spawn.

For an unscaled screenshot, also set `DR_CAPTURE_NATIVE=1` when using
`DR_CAPTURE_BMP` and `--once`.
The generated atlas is kept in `build/`; it is not bundled with the port.

## Reference build

- [Internet Archive copy](https://archive.org/details/dia123game):
  `DiamondRush_s40v3a-N6280.jar`, Nokia 6280, 240 × 320, 303,558 bytes.
- Manifest: Diamond Rush v1.2.0 by Gameloft SA, entry point `GloftDIRU`,
  CLDC 1.0 / MIDP 2.0. The archive page's version label differs from the manifest.
- SHA-256: `49699e4d931681e180991a72eaa8cc78bd68b583ab78fe97b827b5c82e4eab77`.
- Downloaded 2026-11-21. ZIP integrity and headless emulator boot verified.

## Artifact findings

All 27 `.f` files in this build use the same outer format: a one-byte entry
count, followed by that many pairs of little-endian unsigned 32-bit values
(offset, length). Offsets are relative to the byte immediately after the
table. The entries are contiguous and consume the entire payload in this build.
This describes the container only, not the encoding inside each entry.
The C99 reader exposes these entries without copying. Run `make test` for
synthetic parser tests or `make test-reference` to check all packs in the local
JAR.

The historical graphics handoff's 256-byte `0.f` dump matches this reference
byte for byte. Its proposed image dimensions are actually the outer offset
and length table. `0.f` has four entries starting at `0x21`, `0x9d7`, `0xec5`,
and `0x31e8`. The handoff's candidate image start around `0xec9` is therefore
inside the third entry's header, not evidence of padding between raw images.
Palette format, pixel packing and transparency still need separate checks
against the sprite loader.

`map_angkor.out`, `map_scotland.out`, and `map_tibet.out` are distinct from
`w0.bin`, `w1.bin`, and `w2.bin`. The latter start with a version byte (1) and
a room count, then repeat: little-endian 16-bit width and height, followed by
three row-major byte grids (primary tiles, flags, and objects), each with
width × height cells. The C99 reader validates all 41 room records across the
three worlds. Room records are not necessarily playable stages.

The original Java loader holds the decoded layers in `[x][y]` arrays, but
reads each raw layer at `x + y * width` (`i.class`, loader bytecode offsets
665–674, 760–770, and 828–837). In opening room 13, the object-layer
checkpoint markers are at `(5,4)` and `(36,7)`, with IDs 0 and 1 supplied
by the middle layer. The room initializer combines that middle-layer byte
with the object byte (`bD()`, offsets 1172–1207).

To inspect the original opening room's raw grids without Java:

```sh
make test-reference viewer
./build/room-viewer build/packs/w0.bin 13
```

The SDL3 viewer uses diagnostic colors, not the original graphics. Arrow keys
pan and Tab toggles the object overlay. Cyan marks object ID 4. The opening
sequence uses room index 13 (68 × 11), not room index 0.

## First fidelity milestone

The reference reaches the first Angkor room in FreeJ2ME-Plus 1.53. The
following command records sound selection, title, new game, tutorial,
opening corridor, and checkpoint activation:

```sh
timeout 25s python3 tools/capture_reference.py /path/to/java \
  /path/to/freej2me_plus-lr.jar reference/DiamondRush_s40v3a-N6280.jar \
  reference/room 1 9 7 9 7 9 7 9 3 3 0 2 1
```

Inputs are FreeJ2ME button indices (0 up, 1 down, 2 left, 3 right, 7 fire,
9 left softkey). Captures use wall-clock delays, not emulator ticks, so compare
visible gameplay outcomes rather than exact frame hashes.

A second trace shows that the opening checkpoint is activated **without any
directional input after starting the room**. The first corridor sequence isn't
evidence of a player-controlled trigger. To capture that sequence and then
probe movement, use these steps instead (keep the same JAR and emulator):

```text
-- 1 9 7 9 7 9 7 -:1000 -:1000 -:1000 -:1000 -:1000 -:1000 -:1000 -:1000 -:1000 2:80 2:80 3:80
```

`-:1000` waits one second without input; `2:80` holds left for 80 ms. In
this run the player started with five lives, the checkpoint banner appeared
during the waits, and a subsequent leftward move displaced the player by
24 pixels with no camera scroll.

The first native slice should replay grid movement and checkpoint activation
in a headless C99 core. Verify boulder timing, pickups, and hazards with
additional traces before implementing their detailed rules. The emulator is
a development reference only, not a runtime dependency.

The checkpoint probe branch has been ported and unit-tested in isolation:
it accepts object ID 4 on the normal movement probe when the object's high
byte is at least the current threshold, then saves that byte plus one and sets
the banner deadline to the current frame plus 13. The intro state that feeds
this branch is not hooked up yet.
