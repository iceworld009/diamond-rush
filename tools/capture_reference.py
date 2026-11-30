"""Capture local PPM frames from FreeJ2ME-Plus 1.53 (libretro JAR)."""

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
import time
from urllib.parse import quote_from_bytes


def parse_step(value):
    """A key tap, a longer hold (KEY:MS), or a wait with no key (-:MS)."""
    key, sep, duration = value.partition(":")
    try:
        button = None if key == "-" else int(key)
        ms = int(duration) if sep else 120
        if (button is not None and not 0 <= button <= 19) or not 0 <= ms <= 30000:
            raise ValueError
    except ValueError:
        raise argparse.ArgumentTypeError("expected KEY[:MS] or -:MS") from None
    return button, ms / 1000


def capture(args, work):
    cmd = [str(args.java.resolve()), "-Djava.awt.headless=true",
           "-Dfile.encoding=ISO_8859_1", "-jar", str(args.emulator.resolve()),
           "240", "320"]
    with subprocess.Popen(cmd, cwd=work, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as proc:
        def send(op, value=0, payload=b""):
            proc.stdin.write(struct.pack(">BI", op, value) + payload)
            proc.stdin.flush()

        try:
            if proc.stdout.readline() != b"+READY\n":
                raise RuntimeError("Emulator did not report ready")
            # The backend URL-decodes this path before loading it.
            jar = quote_from_bytes(bytes(args.jar.resolve())).encode("ascii")
            send(10, len(jar), jar)
            send(13)
            time.sleep(4)
            for index, (key, delay) in enumerate([(None, 0), *args.steps]):
                if key is None:
                    time.sleep(delay)
                else:
                    send(3, key)
                    time.sleep(delay)
                    send(2, key)
                    time.sleep(1)
                send(15)
                header = proc.stdout.read(16)
                if header[:5] != b"\xfe\x00\xf0\x01\x40" or header[14]:
                    raise RuntimeError(f"Unexpected frame header: {header.hex()}")
                rgb = proc.stdout.read(240 * 320 * 3)
                if len(rgb) != 240 * 320 * 3:
                    raise RuntimeError("Truncated frame")
                (args.output / f"{index:02}.ppm").write_bytes(
                    b"P6\n240 320\n255\n" + rgb)
        finally:
            if proc.poll() is None:
                proc.terminate()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for path in ("java", "emulator", "jar", "output"):
        parser.add_argument(path, type=Path)
    parser.add_argument("steps", type=parse_step, nargs="*",
                        metavar="KEY[:MS]",
                        help="key tap (default 120 ms), hold, or wait (-:MS after --)")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="diamond-rush-") as work:
        capture(args, work)
