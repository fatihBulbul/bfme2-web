#!/usr/bin/env python3
"""Motorun derledigi shader programlarinin listesini (godot/web/pwa/bfme2-shaders.json) kayitlardan uretir.

Kayit (her irk x grafik profili icin bir; iki taraf da ayni irk):
  node tools/webperf/web_perf_run.mjs --shaders 1 --name high-Elves --warp 5000 --secs 45 --opp 1 \\
    --query "shaders=0&gfx=high" --extra "--faction=FactionElves,--ai-faction=FactionElves" --out <klasor>
Uretim: python3 tools/webperf/build_shader_set.py <klasor>/{high,balanced,fast}-*.json [high+digerleri.json ...] --write
Dosya adi "<profil>-<Irk>.json" ise irka, "<profil>+<ad>.json" ise yalniz profile yazilir.
Shader'lar (motor, malzemeler, export surumu) degisince yeniden kaydedilir: eski liste zararsizdir ama ise yaramaz.
Kaynaklar yalnizca Godot'nun ve bu portun shader metinleridir; oyun verisi icermez.
"""
import collections
import json
import re
import sys
import zlib
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "godot/web/pwa/bfme2-shaders.json"

PROFILES = ["high", "balanced", "fast"]
FACTIONS = ["Men", "Elves", "Dwarves", "Isengard", "Mordor", "Wild", ""]  # oyunun Side adlari; sonuncu: irk belli degil
START_MS = 5000  # macin ilk karesinden sonra bu ana kadar derlenenler "baslangic" sayilir

# Motor (tools/godot-patches/0002) malzemelerin varsayilan uyarlamasini artik cizilmedikce derlemez; eski kayitlardan atilir
DEFAULT = ["#define DISABLE_REFLECTION_PROBE", "#define USE_RADIANCE_MAP", "#define BASE_PASS", "#define APPLY_TONEMAPPING"]
def is_default(src):
    return [l for l in src.split("\n")[:80] if l.startswith("#define ")][:4] == DEFAULT

files = [a for a in sys.argv[1:] if not a.startswith("--")]
seen, start, copies, first = collections.Counter(), collections.Counter(), collections.Counter(), {}
for f in files:
    m = re.fullmatch(r"(\w+)(?:-(\w+)|\+.*)\.json", Path(f).name)
    bit = 1 << (PROFILES.index(m[1]) * len(FACTIONS) + FACTIONS.index(m[2] or ""))
    d = json.load(open(f))
    n = new = 0
    before = sum(bool(src) and any(map(is_default, filter(None, src))) for _, _, src, _ in d["sh"]) > 10
    here = collections.Counter()  # motor ayni kaynaktan birden cok program kurabilir (ayni cikan iki malzeme)
    for i, (t, _, src, bound) in enumerate(d["sh"]):
        if src and len(src) == 2 and all(src) and not bound:
            v, fr = sorted(src, key=lambda t: "gl_Position" not in t)  # kayit baglama sirasindadir (motor: once fragment)
            assert "gl_Position" in v and "gl_Position" not in fr
            if before and is_default(v):
                continue
            # makineye bagli tek satir (rasterizer_canvas_gles3.cpp:2777): sayfa kendi degerini koyar
            k = tuple(re.sub(r"^#define MAX_LIGHTS 256$", "#define MAX_LIGHTS 64", x, flags=re.M) for x in (v, fr))
            n += 1
            new += k not in seen
            seen[k] |= bit
            here[k] += 1
            copies[k] = max(copies[k], here[k])
            if t < d.get("gameT", 0) + START_MS:
                start[k] |= bit
            first[k] = min(first.get(k, 1 << 30), i)
    print(f"{Path(f).name}: {n} program, {new} yeni")
programs = sorted(seen, key=lambda k: first[k])

# Kaynaklar birbirine cok benzer: icerige gore kesilen metin parcalari (ortalama 32 satir) bir kez saklanir
pieces, table = {}, []
def pack(src):
    out, cur = [], []
    def flush():
        t = "\n".join(cur)
        if t not in pieces:
            pieces[t] = len(table)
            table.append(t)
        out.append(pieces[t])
        cur.clear()
    for l in src.split("\n"):
        if l.startswith("#define MAX_LIGHTS "):  # tek basina durur
            if cur:
                flush()
            cur.append(l)
            flush()
            continue
        cur.append(l)
        if zlib.crc32(l.encode()) % 32 == 0 or l.startswith("#endif"):
            flush()
    if cur:
        flush()
    return out

packed = [[pack(v), pack(f), seen[v, f], start[v, f], copies[v, f]] for v, f in programs]
assert all("\n".join(table[i] for i in q) == t for p, s in zip(packed, programs) for q, t in zip(p, s))
text = json.dumps({"profiles": PROFILES, "factions": FACTIONS, "pieces": table, "programs": packed}, separators=(",", ":"), ensure_ascii=False)
print(f"{len(programs)} program ({sum(copies.values())} kopya), {len(table)} parca, {len(text.encode()) // 1024} KiB (sikistirilmis {len(zlib.compress(text.encode(), 9)) // 1024})")
for p, name in enumerate(PROFILES):
    masks = [((1 << (p * len(FACTIONS) + f)), FACTIONS[f] or "?") for f in range(len(FACTIONS))]
    print(name, sum(any(v & m for m, _ in masks) for v in seen.values()), {n: [sum(bool(v & m) for v in seen.values()), sum(bool(v & m) for v in start.values())] for m, n in masks})
if "--write" in sys.argv:
    OUT.write_text(text, encoding="utf-8")
    print("yazildi:", OUT)
