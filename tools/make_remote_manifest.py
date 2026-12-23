#!/usr/bin/env python3
"""Kendi BFME2 v1.06 klasorunuzden Cloudflare R2 / HTTP 206 Range uyumlu manifest.json + r2-cors.json uretir.

Salt-okunur calisir: kaynak --bfme2-dir klasorune ASLA dosya yazmaz.
Opsiyonel --max-part-mib ve --parts-dir verilirse (or. wrangler r2'nin 300 MiB tek dosya siniri icin 200 MiB),
siniri asan buyuk .big dosyalari yalnizca --parts-dir altinda parcalanir ve manifest.json icine
partSize + parts alanlari yazilir; BFME2WebFS tarayicida bunlari seffaf olarak tek dosya gibi okur.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path

R2_CORS_POLICY = [
    {
        "AllowedOrigins": ["*"],
        "AllowedMethods": ["GET", "HEAD"],
        "AllowedHeaders": ["Range", "Content-Type"],
        "ExposeHeaders": ["Content-Range", "Content-Length", "Accept-Ranges"],
        "MaxAgeSeconds": 86400,
    }
]

WRANGLER_CORS_POLICY = {
    "rules": [
        {
            "allowed": {
                "origins": ["*"],
                "methods": ["GET", "HEAD"],
                "headers": ["Range", "Content-Type"],
            },
            "exposeHeaders": ["Content-Range", "Content-Length", "Accept-Ranges"],
            "maxAgeSeconds": 86400,
        }
    ]
}


def main() -> int:
    parser = argparse.ArgumentParser(description="BFME2 v1.06 Cloudflare R2 / HTTP Range manifest.json ureticisi")
    parser.add_argument("--bfme2-dir", required=True, help="Salt-okunur orijinal BFME2 v1.06 kurulum klasoru")
    parser.add_argument("--out-manifest", required=True, help="Yazilacak manifest.json yolu (kaynak klasor disinda)")
    parser.add_argument("--out-cors", default="", help="Opsiyonel Cloudflare Dashboard R2 CORS JSON cikti yolu")
    parser.add_argument("--out-wrangler-cors", default="", help="Opsiyonel wrangler r2 bucket cors set JSON cikti yolu")
    parser.add_argument("--max-part-mib", type=int, default=0, help="0=parcalama yok; >0 ise siniri asan dosyalari --parts-dir altinda parcala (or. 200)")
    parser.add_argument("--parts-dir", default="", help="Parcalanan buyuk dosyalarin yazilacagi gecici klasor (kaynak klasor disinda)")
    parser.add_argument("--no-md5", action="store_true", help=".big dosyalarinin MD5 ozetini manifest.json icine yazma")
    parser.add_argument("--simdata-cache", default="", help="Opsiyonel simdata-cache.tsv yolu (ilk macta 1 GB W3D.big taramasini onler)")
    args = parser.parse_args()

    root = Path(args.bfme2_dir).resolve()
    if not root.is_dir():
        print(f"Hata: klasor bulunamadi: {root}", file=sys.stderr)
        return 1

    out_manifest = Path(args.out_manifest).resolve()
    for check_p in (out_manifest, Path(args.parts_dir).resolve() if args.parts_dir else None):
        if check_p is None:
            continue
        try:
            check_p.relative_to(root)
            print(f"Hata: cikti yolu kaynak BFME2 klasorunun icine yazilamaz (salt-okunur kural): {check_p}", file=sys.stderr)
            return 1
        except ValueError:
            pass

    part_bytes = args.max_part_mib * 1024 * 1024 if args.max_part_mib > 0 else 0
    parts_dir = Path(args.parts_dir).resolve() if args.parts_dir else None
    if part_bytes > 0 and parts_dir is None:
        print("Hata: --max-part-mib kullanildiginda --parts-dir de verilmelidir.", file=sys.stderr)
        return 1

    entries = []
    total_bytes = 0
    big_count = 0
    split_count = 0
    for dirpath, _dirnames, filenames in os.walk(root):
        for fname in filenames:
            full = Path(dirpath) / fname
            try:
                st = full.stat()
            except OSError:
                continue
            if not full.is_file():
                continue
            rel = full.relative_to(root).as_posix()
            entry: dict = {
                "path": rel,
                "size": st.st_size,
                "mtime": int(st.st_mtime * 1000),
            }
            if not args.no_md5 and rel.lower().endswith(".big"):
                h = hashlib.md5()
                with full.open("rb") as mf:
                    while True:
                        blk = mf.read(4 * 1024 * 1024)
                        if not blk:
                            break
                        h.update(blk)
                entry["md5"] = h.hexdigest()
            if part_bytes > 0 and st.st_size > part_bytes and parts_dir is not None:
                parts: list[str] = []
                with full.open("rb") as src:
                    idx = 0
                    while True:
                        buf = src.read(part_bytes)
                        if not buf:
                            break
                        part_rel = f"{rel}.__part{idx}"
                        part_out = parts_dir / part_rel
                        part_out.parent.mkdir(parents=True, exist_ok=True)
                        part_out.write_bytes(buf)
                        parts.append(part_rel)
                        idx += 1
                entry["partSize"] = part_bytes
                entry["parts"] = parts
                split_count += 1
                print(f"Parcalandi: {rel} ({st.st_size / (1024*1024):.1f} MiB) -> {len(parts)} parca", flush=True)
            entries.append(entry)
            total_bytes += st.st_size
            if rel.lower().endswith(".big"):
                big_count += 1

    entries.sort(key=lambda e: e["path"].lower())
    manifest_obj: dict = {"files": entries}
    if args.simdata_cache:
        sp = Path(args.simdata_cache).expanduser().resolve()
        if sp.is_file():
            sim_lines = [ln.strip() for ln in sp.read_text(encoding="utf-8").splitlines() if "\t" in ln]
            if sim_lines:
                manifest_obj["simdataCache"] = sim_lines
    out_manifest.parent.mkdir(parents=True, exist_ok=True)
    out_manifest.write_text(json.dumps(manifest_obj, separators=(",", ":")), encoding="utf-8")
    print(f"Yazildi: {out_manifest} ({len(entries)} dosya, {big_count} .big, {split_count} parcali, {total_bytes / (1024*1024):.1f} MiB)")

    if args.out_cors:
        out_cors = Path(args.out_cors).resolve()
        out_cors.parent.mkdir(parents=True, exist_ok=True)
        out_cors.write_text(json.dumps(R2_CORS_POLICY, indent=2) + "\n", encoding="utf-8")
        print(f"Yazildi: {out_cors}")

    if args.out_wrangler_cors:
        out_wc = Path(args.out_wrangler_cors).resolve()
        out_wc.parent.mkdir(parents=True, exist_ok=True)
        out_wc.write_text(json.dumps(WRANGLER_CORS_POLICY, indent=2) + "\n", encoding="utf-8")
        print(f"Yazildi: {out_wc}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
