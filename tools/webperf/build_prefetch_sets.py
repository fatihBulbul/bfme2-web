#!/usr/bin/env python3
"""Writes shell.html's PREFETCH_SETS from sessions recorded with web_perf_run.mjs --record 1.

  python3 bfme2-web/tools/webperf/build_prefetch_sets.py <rec1.json> <rec2.json> ... [--write]

boot   = read before the match was prepared, in at least two sessions (menu pictures, models, sounds)
common = read during load or play on at least three maps, whatever the factions (water, sky, HUD, effects, voices); a map's own
         terrain and objects are collected by the engine (GameWorld::collect_match_prefetch_spec)
Only positions are stored: per archive [first 64 KiB block, count, ...] plus the archive's size, which the page checks.
"""
import json
import os
import sys
from collections import Counter

BLOCK = 65536
SHELL = os.path.join(os.path.dirname(__file__), "..", "..", "godot", "web", "shell.html")
DATA = os.path.join(os.path.dirname(__file__), "..", "..", "..", "data-source", "bfme2-106")
DATA_FILES = {os.path.relpath(os.path.join(d, n), DATA).lower(): os.path.join(d, n) for d, _, names in os.walk(DATA) for n in names}
BEGIN, END = "/*PREFETCH_SETS_BEGIN*/", "/*PREFETCH_SETS_END*/"


def main():
    runs = [a for a in sys.argv[1:] if not a.startswith("--")]
    boot, match, sizes = Counter(), {}, {}
    for path in runs:
        with open(path) as f:
            run = json.load(f)
        names = run["files"]
        with open(path[:-5] + ".log") as f:
            slot = next(line for line in f if "GAME   slot 0" in line)
        # the log counts from the browser's launch, the reads from the page's
        start = float(slot.split()[0]) * 1000 + run["gameT"] - run["inGameSec"] * 1000
        b, m = set(), set()
        for t, fid, off, length in run["acc"]:
            if length <= 0:
                continue
            for k in range(off // BLOCK, (off + length - 1) // BLOCK + 1):
                (b if t < start else m).add((names[fid].lower(), k))
        boot.update(b)
        for k in m:
            match.setdefault(k, set()).add(run["map"])
    sets = {}
    boot_keys = {k for k, n in boot.items() if n >= 2}
    common = {k for k, maps in match.items() if len(maps) >= 3}
    # music starts when its file is here, without stopping the game
    skip = ("music.big",)
    for name, keys in (("boot", boot_keys), ("common", common - boot_keys)):
        out = {}
        for rel, k in sorted(keys):
            if rel in skip:
                continue
            runs_ = out.setdefault(rel, [])
            if runs_ and runs_[-2] + runs_[-1] == k:
                runs_[-1] += 1
            else:
                runs_ += [k, 1]
            sizes[rel] = os.path.getsize(DATA_FILES[rel])
        sets[name] = out
        print(name, "%.1f MiB" % (sum(sum(v[1::2]) for v in out.values()) / 16), {r: "%.1f" % (sum(v[1::2]) / 16) for r, v in out.items()})
    text = json.dumps({"sizes": dict(sorted(sizes.items())), "sets": sets}, separators=(",", ":"))
    print("%d bytes" % len(text))
    if "--write" in sys.argv:
        with open(SHELL) as f:
            html = f.read()
        i, j = html.index(BEGIN) + len(BEGIN), html.index(END)
        with open(SHELL, "w") as f:
            f.write(html[:i] + text + html[j:])


main()
