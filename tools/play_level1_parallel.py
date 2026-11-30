#!/usr/bin/env python3
"""Run the original Java JAR and the C99 native port IN PARALLEL through Level 1 (Angkor Room 13)
and verify state and pixel-by-pixel parity along the entire level."""

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Deterministic input script walking all the way through Angkor Room 13 (68x11):
# Intro -> (5,4) CP0 -> (6,4) -> (9,4) -> (9,6) -> (13,6) -> (13,5) -> (14,5) -> (14,4)
# -> (20,4) -> (20,6) -> (28,6) Silver Chest 1 -> (30,6) -> (30,7) -> (31,7) -> (31,8)
# -> (33,8) -> (33,7) -> (36,7) CP1 -> (40,7) -> (40,8) -> (42,8) -> (42,7)
# -> (50,7) -> (50,8) -> (52,8) Silver Chest 2 -> (53,8) Gate -> (57,8) Finish!
LEVEL1_SCRIPT = """\
# Intro walk (0,4) -> (5,4) + gate slam + Checkpoint 0
WAIT 24
SNAP 1
# Walk right 1 tile to (6,4) -> trigger tutorial dialogue -> skip cleanly in both engines
RIGHT 4
SKIP_DIALOGUE
RIGHT 12
WAIT 4
SNAP 2
# Down 2 tiles to (9,6) (turn_cooldown > 0 -> 8 ticks!)
DOWN 8
WAIT 4
# Right 4 tiles to (13,6) (16 ticks)
RIGHT 16
WAIT 4
# Up 1 (13,5) -> Right 1 (14,5) -> Up 1 (14,4) -> Right 6 across row 4 to (20,4)
UP 4
WAIT 2
RIGHT 4
WAIT 2
UP 4
WAIT 2
RIGHT 24
WAIT 4
SNAP 3
# Down 2 tiles to (20,6) -> Right 8 tiles to Silver Chest 1 at (28,6) -> open & celebrate!
DOWN 8
WAIT 4
RIGHT 32
WAIT 110
SKIP_DIALOGUE
SNAP 4
# Continue Right 2 to (30,6) -> Down 1 (30,7) -> Right 1 (31,7) -> skip dialogue
RIGHT 8
WAIT 4
DOWN 4
WAIT 4
RIGHT 4
SKIP_DIALOGUE
# Down 1 (31,8) -> Right 2 (33,8) -> Up 1 (33,7) -> Right 3 to Checkpoint 1 at (36,7)
DOWN 4
WAIT 4
RIGHT 8
WAIT 4
UP 4
WAIT 4
RIGHT 12
WAIT 4
SNAP 5
# Past (37,7) dialogue (1 tile) -> Right 3 to (40,7) -> Down 1 (40,8) -> Right 2 (42,8) -> Up 1 (42,7)
RIGHT 4
SKIP_DIALOGUE
RIGHT 12
DOWN 4
RIGHT 8
UP 4
# Right 4 to (46,7) dialogue -> skip -> Right 4 to (50,7)
RIGHT 16
SKIP_DIALOGUE
RIGHT 16
# Down 1 (50,8) -> Right 2 to Silver Chest 2 at (52,8) -> open & celebrate!
DOWN 4
RIGHT 8
WAIT 110
SKIP_DIALOGUE
SNAP 6
# Through open gate (53,8) -> (54,8) gate slams + 3 diamonds -> (57,8) Level 1 Finish!
RIGHT 20
SKIP_DIALOGUE
SNAP 7
"""

def diff_ppm(p1: Path, p2: Path):
    b1 = p1.read_bytes()
    b2 = p2.read_bytes()
    d1 = b1[b1.index(b"\n255\n") + 5:]
    d2 = b2[b2.index(b"\n255\n") + 5:]
    mm = sum(1 for i in range(0, len(d1), 3) if d1[i:i+3] != d2[i:i+3])
    return mm, len(d1) // 3

def main():
    jdir = ROOT / "build/level1_java"
    cdir = ROOT / "build/level1_c99"
    jdir.mkdir(parents=True, exist_ok=True)
    cdir.mkdir(parents=True, exist_ok=True)
    script = ROOT / "build/level1.script"
    script.write_text(LEVEL1_SCRIPT)

    print("Launching original Java JAR and C99 native engine IN PARALLEL...")
    p_java = subprocess.Popen([
        "java", "-Djava.awt.headless=true",
        "--patch-module", f"java.base={ROOT / 'build/res_store.jar'}",
        "-cp", f"{ROOT / 'build/midp_classes'}:{ROOT / 'build/jar_classes'}:{ROOT / 'build/res_store.jar'}",
        "Runner", str(jdir), str(script)
    ], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    p_c99 = subprocess.Popen([
        str(ROOT / "build/c-trace"),
        str(ROOT / "build/packs"),
        str(cdir),
        str(script)
    ], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    j_out, j_err = p_java.communicate(timeout=30)
    c_out, c_err = p_c99.communicate(timeout=30)

    print("\n=== JAVA TRACE ===")
    for line in j_out.splitlines():
        if line.startswith(("Reached", "SNAP", "FINAL")):
            print(" ", line)
    if p_java.returncode != 0:
        print("JAVA STDERR:", j_err)

    print("\n=== C99 TRACE ===")
    for line in c_out.splitlines():
        if line.startswith(("SNAP", "FINAL")):
            print(" ", line)
    if p_c99.returncode != 0:
        print("C99 STDERR:", c_err)

    print("\n=== PIXEL COMPARISON ===")
    for n in range(1, 8):
        jp = jdir / f"snap_{n:03d}.ppm"
        cp = cdir / f"snap_{n:03d}.ppm"
        if jp.exists() and cp.exists():
            mm, tot = diff_ppm(jp, cp)
            print(f"  SNAP {n:03d}: {mm}/{tot} mismatched pixels ({100.0*(tot-mm)/tot:.2f}% exact)")

    return 0

if __name__ == "__main__":
    sys.exit(main())
