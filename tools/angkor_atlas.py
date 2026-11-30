"""Build a local Angkor atlas from the reference JAR and opening captures."""

import argparse
from collections import Counter, defaultdict
from pathlib import Path
from struct import pack, unpack_from
from angkor_sprites import angkor_extras, angkor_sprites

TILE = 24
SCREEN_WIDTH = 240


def frame_rgb(capture):
    header = b"P6\n240 320\n255\n"
    if not capture.startswith(header) or len(capture) != len(header) + 240 * 320 * 3:
        raise ValueError("expected a 240x320 RGB reference PPM")
    return capture[len(header):]


def crop(rgb, x, y):
    rows = []
    for row in range(y, y + TILE):
        start = (row * SCREEN_WIDTH + x) * 3
        rows.append(rgb[start:start + TILE * 3])
    return b"".join(rows)


def extract(world, capture, include_hud=False):
    rgb = frame_rgb(capture)
    pos = 2
    if world[:2] != b"\x01\x0e":
        raise ValueError("expected the Nokia Angkor world")
    for index in range(14):
        width, height = unpack_from("<HH", world, pos)
        pos += 4
        if index != 13:
            pos += 3 * width * height
    if (width, height, world[pos + 4 * width + 5]) != (68, 11, 79):
        raise ValueError("unexpected opening-room layout")

    candidates = defaultdict(Counter)
    for y in range(10):
        for x in range(10):
            tile = world[pos + y * width + x]
            if tile not in (10, 255) and not 80 <= tile < 255:
                continue
            if tile == 255 and (y != 4 or x not in (0, 2)):
                continue
            candidates[tile][crop(rgb, x * TILE, 40 + y * TILE)] += 1
    tiles = {tile: patterns.most_common(1)[0][0]
             for tile, patterns in candidates.items()}
    if include_hud:
        for row, y in enumerate((0, 24, 272, 296)):
            for x in range(10):
                tiles[128 + row * 10 + x] = crop(rgb, x * TILE, y)
    return tiles


def bitmap(tiles, extras=()):
    side = 16 * TILE
    pixels = bytearray(side * side * 4)
    for tile, rgb in tiles.items():
        stride = 4 if len(rgb) == TILE * TILE * 4 else 3
        for y in range(TILE):
            for x in range(TILE):
                src = (y * TILE + x) * stride
                dst = ((side - 1 - (tile // 16 * TILE + y)) * side +
                       tile % 16 * TILE + x) * 4
                red, green, blue = rgb[src:src + 3]
                alpha = rgb[src + 3] if stride == 4 else 255
                pixels[dst:dst + 4] = bytes((blue, green, red, alpha))
    for ox, oy, w, h, rgba in extras:
        for y in range(h):
            for x in range(w):
                src = (y * w + x) * 4
                dst = ((side - 1 - (oy + y)) * side + ox + x) * 4
                red, green, blue, alpha = rgba[src:src + 4]
                pixels[dst:dst + 4] = bytes((blue, green, red, alpha))
    # BITMAPV4HEADER, explicit BGRA masks so absent tiles stay transparent.
    offset = 14 + 108
    file_header = pack("<2sIHHI", b"BM", offset + len(pixels), 0, 0, offset)
    info = pack("<IiiHHIIiiII4I", 108, side, side, 1, 32, 3, len(pixels),
                0, 0, 0, 0, 0xff0000, 0xff00, 0xff, 0xff000000)
    return file_header + info + bytes(108 - len(info)) + pixels


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("world", "capture", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--hud", action="store_true")
    parser.add_argument("--jar", type=Path)
    args = parser.parse_args()
    tiles = extract(args.world.read_bytes(), args.capture.read_bytes(), args.hud)
    extras = ()
    if args.jar:
        originals = angkor_sprites(args.jar)
        extras = angkor_extras(args.jar)
        checked = 0
        for tile, captured in tiles.items():
            if tile not in originals:
                continue
            decoded = originals[tile]
            opaque = [i for i in range(0, len(decoded), 4) if decoded[i + 3]]
            if not opaque or any(decoded[i:i + 3] != captured[i // 4 * 3:i // 4 * 3 + 3]
                                 for i in opaque):
                raise ValueError(f"decoded tile {tile} does not match the capture")
            checked += len(opaque)
        tiles.update(originals)
        print(f"Decoded {len(originals)} terrain, object, and actor sprites from the JAR")
        print(f"Verified {checked} opaque sprite pixels against the opening capture")
    args.output.write_bytes(bitmap(tiles, extras))
    print(f"Angkor atlas: {len(tiles)} sprites, {len(extras)} extra sprites")
