#!/usr/bin/env python3
"""Compare tick-by-tick state and 240x320 RGB frames between the original Java JAR and C99 port."""

import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _find_jar():
    if os.environ.get("DR_JAR"):
        return Path(os.environ["DR_JAR"])
    for cand in sorted((ROOT / "reference").glob("*.jar")):
        return cand
    for cand in sorted((ROOT.parent / "Diamond-rush decomp").glob("*.jar")):
        return cand
    return ROOT / "reference" / "DiamondRush.jar"


JAR = _find_jar()

LINE_RE = re.compile(
    r"T(\d+) pos=\((\d+),(\d+)\) aR=\s*(\d+) k=(\d+) (?:j=\d+ )?face=(\d+) turn=(\d+) anim=\s*(-?\d+)\(f=(-?\d+),t=(-?\d+)\) cam=\((\d+),(\d+)\)"
)

def parse_trace(text):
    rows = {}
    for line in text.splitlines():
        m = LINE_RE.match(line)
        if m:
            t = int(m.group(1))
            rows[t] = tuple(int(x) for x in m.groups()[1:])
    return rows

def diff_ppm(p1, p2):
    b1 = p1.read_bytes()
    b2 = p2.read_bytes()
    hdr1 = b1.index(b"\n255\n") + 5
    hdr2 = b2.index(b"\n255\n") + 5
    d1, d2 = b1[hdr1:], b2[hdr2:]
    mismatches = 0
    for i in range(0, len(d1), 3):
        if d1[i:i+3] != d2[i:i+3]:
            mismatches += 1
    return mismatches, len(d1) // 3

def main():
    (ROOT / "build/c_trace").mkdir(parents=True, exist_ok=True)
    java_out = subprocess.check_output([
        "java", "-Djava.awt.headless=true",
        "--patch-module", f"java.base={ROOT / 'build/res_store.jar'}",
        "-cp", f"{ROOT / 'build/midp_classes'}:{ROOT / 'build/jar_classes'}:{ROOT / 'build/res_store.jar'}",
        "Runner", str(ROOT / "build/java_trace")
    ], text=True)
    c_out = subprocess.check_output([
        str(ROOT / "build/c-trace"),
        str(ROOT / "build/packs"),
        str(ROOT / "build/c_trace")
    ], text=True)

    jr = parse_trace(java_out)
    cr = parse_trace(c_out)
    state_diffs = 0
    for t in range(63):
        if jr.get(t) != cr.get(t):
            state_diffs += 1
            if state_diffs <= 20:
                print(f"T{t:02d} DIFF:\n  JAVA: {jr.get(t)}\n  C99 : {cr.get(t)}")
    print(f"\nState parity: {63 - state_diffs}/63 ticks identical (diffs={state_diffs})")

    for t in (0, 24, 25, 32, 36, 48):
        jp = ROOT / f"build/java_trace/t{t:02d}.ppm"
        cp = ROOT / f"build/c_trace/t{t:02d}.ppm"
        if jp.exists() and cp.exists():
            mm, total = diff_ppm(jp, cp)
            print(f"Frame t{t:02d}: {mm}/{total} mismatched pixels ({100.0 * (total - mm) / total:.2f}% exact)")

    return 0 if state_diffs == 0 else 1

if __name__ == "__main__":
    sys.exit(main())
