#!/usr/bin/env python3
"""web_perf_run.mjs ciktisindaki senkron ag okumalarini BIG icindeki dosya adlarina cozer: trace_names.py <run.json> [data-dir] [--all]"""
import bisect, collections, json, os, struct, sys
d = json.load(open(sys.argv[1])); root = sys.argv[2] if len(sys.argv) > 2 else 'data-source/bfme2-106'
g = d.get('gameT') or 0; idx = {}
def big(rel):
    if rel in idx: return idx[rel]
    p = os.path.join(root, rel); out = []
    with open(p, 'rb') as f:
        if f.read(4) not in (b'BIGF', b'BIG4'): idx[rel] = None; return None
        f.read(4); n, hs = struct.unpack('>II', f.read(8)); b = f.read(hs); o = 0
    for _ in range(n):
        off, sz = struct.unpack('>II', b[o:o+8]); e = b.index(b'\0', o+8); out.append((off, sz, b[o+8:e].decode('latin1'))); o = e+1
    out.sort(); idx[rel] = out; return out
rows = []
for t, ms, fid, off, ln, sp in d['reads']:
    if not sp: continue
    rel = d['files'][fid]; b = big(rel)
    names = []
    if b:
        i = max(0, bisect.bisect_right(b, (off, 1 << 40, '')) - 1)
        while i < len(b) and b[i][0] < off + ln:
            if b[i][0] + b[i][1] > off: names.append(b[i][2])
            i += 1
    rows.append((round((t-g)/1000, 1), ms, rel, ln, names))
for lbl, sel in (('YUKLEME', [r for r in rows if r[0] < 0]), ('OYUN', [r for r in rows if r[0] >= 0])):
    print(f"--- {lbl}: {len(sel)} okuma, {sum(r[1] for r in sel):.0f} ms, {sum(r[3] for r in sel)//1024} KiB")
    for r in sel: print(f"{r[0]:7.1f}s {r[1]:7.0f}ms {r[3]//1024:5d}K {r[2]:28s} {len(r[4])}: {', '.join(r[4][:4])}")
