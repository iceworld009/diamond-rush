"""Decode the RGB555/4bpp sprite entries used by Angkor terrain."""

from struct import unpack_from
from zipfile import ZipFile


class Sprite:
    def __init__(self, data):
        self.data = data
        self.pos = 6
        self.dimensions = self.records(2)
        self.parts = self.records(4)
        self.frames = self.records(4)
        self.take(4 * len(self.frames))
        self.records(5)
        self.records(4)
        mode = self.word()
        groups, colors = self.take(2)
        if mode != 0x5515 or not groups or not 1 <= colors <= 256:
            raise ValueError("unsupported Angkor palette")
        self.palette = []
        for _ in range(colors):
            v = self.word()
            self.palette.append(bytes(((v >> 10 & 31) * 8, (v >> 5 & 31) * 8,
                                       (v & 31) * 8, 255 if v & 0x8000 else 0)))
        self.take((groups - 1) * colors * 2)
        self.encoding = self.word()
        if self.encoding not in (0x1600, 0x27f1):
            raise ValueError("unsupported Angkor pixel encoding")
        self.pixels = [self.take(self.word()) for _ in self.dimensions]
        if self.pos != len(data):
            raise ValueError("unexpected data after Angkor sprite")

    def take(self, size):
        start = self.pos
        self.pos += size
        if self.pos > len(self.data):
            raise ValueError("truncated Angkor sprite")
        return self.data[start:self.pos]

    def word(self):
        return int.from_bytes(self.take(2), "little")

    def records(self, size):
        return [self.take(size) for _ in range(self.word())]

    def decode_subframe(self, sub):
        width, height = self.dimensions[sub]
        packed = self.pixels[sub]
        if self.encoding == 0x1600:
            if len(packed) != (width * height + 1) // 2:
                raise ValueError("unexpected Angkor pixel count")
            return [(packed[i // 2] >> (0 if i % 2 else 4)) & 15
                    for i in range(width * height)]
        indices = []
        i = 0
        while i < len(packed):
            b = packed[i]
            i += 1
            if b > 127:
                indices.extend([packed[i]] * (b - 128))
                i += 1
            else:
                indices.append(b)
        if len(indices) != width * height:
            raise ValueError("unexpected Angkor RLE pixel count")
        return indices

    def draw_box(self, box_w, box_h, ox=0, oy=0, subframe=None, frame=None):
        output = bytearray(box_w * box_h * 4)
        if subframe is None:
            count, _, low, high = self.frames[frame]
            base = low + high * 256
            parts = self.parts[base:base + count]
            if len(parts) != count:
                raise ValueError("truncated Angkor draw records")
        else:
            parts = [(subframe, 0, 0, 0)]
        for sub, x, y, flip in parts:
            x = (x if x < 128 else x - 256) + ox
            y = (y if y < 128 else y - 256) + oy
            width, height = self.dimensions[sub]
            indices = self.decode_subframe(sub)
            for i, ci in enumerate(indices):
                col, row = i % width, i // width
                if flip & 1:
                    col = width - 1 - col
                if flip & 2:
                    row = height - 1 - row
                if not (0 <= x + col < box_w and 0 <= y + row < box_h):
                    continue
                color = self.palette[ci]
                if color[3]:
                    dest = ((y + row) * box_w + x + col) * 4
                    output[dest:dest + 4] = color
        return bytes(output)

    def draw(self, subframe=None, frame=None):
        return self.draw_box(24, 24, 0, 0, subframe=subframe, frame=frame)


def _entry(pack, index):
    base = 1 + 8 * pack[0]
    offset, length = unpack_from("<II", pack, 1 + 8 * index)
    return Sprite(pack[base + offset:base + offset + length])


def angkor_sprites(jar):
    with ZipFile(jar) as archive:
        region = archive.read("0.f")
        common = archive.read("cm.f")
        actor = archive.read("o.f")
        gen0 = archive.read("gen0.f")

    terrain = _entry(region, 2)
    tiles = {80 + i: terrain.draw(frame=i) for i in range(len(terrain.frames))}
    tiles[10] = _entry(region, 1).draw(subframe=0)
    tiles[255] = _entry(region, 3).draw(subframe=0)
    rocks = _entry(region, 0)
    tiles[0] = rocks.draw(subframe=0)
    for i in range(8):
        tiles[176 + i] = rocks.draw(subframe=i)
    tiles[1] = _entry(common, 2).draw(subframe=0)
    exit_sign = _entry(common, 4)
    tiles[6] = exit_sign.draw(subframe=0)
    tiles[7] = exit_sign.draw(subframe=1)
    # Checkpoint orb (object 4) and closed stone gate (opening room intro).
    tiles[184] = _entry(common, 6).draw(frame=0)
    gate = _entry(common, 1)
    tiles[185] = gate.draw(subframe=0)
    tiles[186] = gate.draw(subframe=2)
    # Angkor Buddha statue 2x2 tiles (objects 20..23).
    statue = _entry(gen0, 4)
    for i, frame in enumerate((0, 2, 4, 6)):
        tiles[188 + i] = statue.draw(frame=frame)
    explorer = _entry(actor, 0)
    for i, frame in enumerate((73, 72, 1, 2, 23, 24, 0)):
        tiles[168 + i] = explorer.draw(frame=frame)
    return tiles


def angkor_extras(jar):
    """Return unclipped multi-size RGBA sprites as (x, y, w, h, rgba) tuples."""
    with ZipFile(jar) as archive:
        actor = archive.read("o.f")
        ui = archive.read("ui.f")
    extras = []
    explorer = _entry(actor, 0)
    for i, frame in enumerate((73, 72, 1, 2, 23, 24, 0)):
        rgba = explorer.draw_box(32, 32, ox=4, oy=4, frame=frame)
        extras.append((i * 32, 288, 32, 32, rgba))
    # Bottom HUD purple/red gem jars (ui.f[2] frame 1, bbox (38,-43)..(111,-19) at (120,320)).
    hud_jars = _entry(ui, 2).draw_box(74, 25, ox=-38, oy=43, frame=1)
    extras.append((0, 336, 74, 25, hud_jars))
    return extras
