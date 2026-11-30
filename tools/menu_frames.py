"""Pack locally captured Nokia menu states into an SDL bitmap."""

import argparse
from pathlib import Path
from struct import pack

from angkor_atlas import frame_rgb


def make_bitmap(frames):
    frame_width, frame_height = 240, 320
    width, height = frame_width * 2, frame_height * (len(frames) // 2)
    decoded = [frame_rgb(frame) for frame in frames]
    rows = []
    stride = width * 3
    for y in range(height - 1, -1, -1):
        pair, line = divmod(y, frame_height)
        start = line * frame_width * 3
        row = b"".join(frame[start:start + frame_width * 3]
                       for frame in decoded[2 * pair:2 * pair + 2])
        rows.append(bytes(value for i in range(0, stride, 3)
                          for value in row[i:i + 3][::-1]))
    pixels = b"".join(rows)
    header = pack("<2sIHHI", b"BM", 54 + len(pixels), 0, 0, 54)
    info = pack("<IiiHHIIiiII", 40, width, height, 1, 24, 0, len(pixels),
                0, 0, 0, 0)
    return header + info + pixels


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("frames", type=Path, nargs=14)
    args = parser.parse_args()
    frames = [path.read_bytes() for path in args.frames]
    if len(set(frames)) != len(frames):
        parser.error("expected distinct menu states")
    args.output.write_bytes(make_bitmap(frames))
