#!/usr/bin/env python3
"""BFME2 v1.06 WebAssembly + Cloudflare (Pages / Workers Static Assets) release paketleyici.

1. Godot 4.7.2 Web release export (`--export-release "Web"`) uretir.
2. COOP/COEP/CORP ve cache kurallarini iceren `_headers` dosyasini yazar.
3. Opsiyonel `--signaling-url` verilmişse ayri Pages + Worker kurulumu icin `bfme2-deploy.json` yazar.
4. Cloudflare 25 MiB tek dosya sinirini ve telifli oyun dosyasi (.big/.map/.ini) sizintisini denetler.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

CLOUDFLARE_MAX_FILE_BYTES = 25 * 1024 * 1024  # 25 MiB (26,214,400 bytes)
DEFAULT_CHUNK_BYTES = 20 * 1024 * 1024        # 20 MiB (Cloudflare 25 MiB sinirinin altinda)

FORBIDDEN_EXTS = {
    ".big", ".map", ".ini", ".w3d", ".dds", ".tga", ".wav", ".mp3", ".bik", ".vp6", ".csf", ".str", ".cah",
}

REQUIRED_FILES = [
    "index.html",
    "index.js",
    "index.wasm",
    "index.pck",
    "openbfme.web.template_release.wasm32.wasm",
    "manifest.webmanifest",
    "icon-180.png",
    "icon-192.png",
    "icon-512.png",
    "_headers",
]

MIME_BY_EXT = {
    ".wasm": "application/wasm",
    ".pck": "application/octet-stream",
    ".js": "application/javascript",
}

HEADERS_CONTENT = """# BFME2-Web (Cloudflare Pages / Workers Static Assets)
# SharedArrayBuffer + Emscripten pthreads icin zorunlu cross-origin izolasyon basliklari.
/*
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  Cross-Origin-Resource-Policy: same-origin
  X-Content-Type-Options: nosniff
  Referrer-Policy: no-referrer

/index.html
  Cache-Control: public, max-age=0, must-revalidate

/manifest.webmanifest
  Content-Type: application/manifest+json; charset=utf-8
  Cache-Control: public, max-age=0, must-revalidate

/bfme2-deploy.json
  Cache-Control: public, max-age=0, must-revalidate

/*.wasm
  Cache-Control: public, max-age=31536000, immutable

/*.part0
  Cache-Control: public, max-age=31536000, immutable

/*.part1
  Cache-Control: public, max-age=31536000, immutable

/*.part2
  Cache-Control: public, max-age=31536000, immutable

/*.part3
  Cache-Control: public, max-age=31536000, immutable

/bfme2-chunks.json
  Cache-Control: public, max-age=0, must-revalidate

/*.pck
  Cache-Control: public, max-age=31536000, immutable

/*.js
  Cache-Control: public, max-age=31536000, immutable
"""


def fmt_mib(size_bytes: int) -> str:
    return f"{size_bytes / (1024 * 1024):.2f} MiB"


def split_oversized_files(out_dir: Path, chunk_bytes: int) -> dict:
    """Cloudflare 25 MiB sinirini asan dosyalari <= chunk_bytes parcalara boler."""
    manifest: dict[str, dict] = {}
    for p in sorted(out_dir.iterdir()):
        if not p.is_file():
            continue
        if p.name in ("_headers", "bfme2-chunks.json", "bfme2-deploy.json"):
            continue
        sz = p.stat().st_size
        if sz <= CLOUDFLARE_MAX_FILE_BYTES:
            continue
        parts: list[str] = []
        with p.open("rb") as src:
            idx = 0
            while True:
                buf = src.read(chunk_bytes)
                if not buf:
                    break
                part_name = f"{p.name}.part{idx}"
                (out_dir / part_name).write_bytes(buf)
                parts.append(part_name)
                idx += 1
        manifest[p.name] = {
            "contentType": MIME_BY_EXT.get(p.suffix.lower(), "application/octet-stream"),
            "totalSize": sz,
            "parts": parts,
        }
        p.unlink()
        print(f"Parcalandi: {p.name} ({fmt_mib(sz)}) -> {len(parts)} parca ({', '.join(parts)})", flush=True)
    return manifest


def audit_output(out_dir: Path) -> bool:
    ok = True
    total_bytes = 0
    files = sorted(p for p in out_dir.rglob("*") if p.is_file())
    print(f"\n=== Cloudflare Web Release Denetimi ({out_dir}) ===")
    for p in files:
        rel = p.relative_to(out_dir).as_posix()
        sz = p.stat().st_size
        total_bytes += sz
        ext = p.suffix.lower()
        flags = []
        if sz > CLOUDFLARE_MAX_FILE_BYTES:
            flags.append(f"FAIL >25MiB ({sz} > {CLOUDFLARE_MAX_FILE_BYTES})")
            ok = False
        if ext in FORBIDDEN_EXTS:
            flags.append(f"FAIL telifli uzanti ({ext})")
            ok = False
        mark = "OK" if not flags else " | ".join(flags)
        print(f"  {rel:48s}  {fmt_mib(sz):>10s}  [{mark}]")

    print(f"Toplam: {len(files)} dosya, {fmt_mib(total_bytes)}")

    for req in REQUIRED_FILES:
        if not (out_dir / req).is_file():
            print(f"  MISSING zorunlu dosya: {req}")
            ok = False

    # index.side.wasm dogrudan veya bfme2-chunks.json icinde parcali olmali
    chunks_path = out_dir / "bfme2-chunks.json"
    has_side = (out_dir / "index.side.wasm").is_file()
    if chunks_path.is_file():
        manifest = json.loads(chunks_path.read_text(encoding="utf-8"))
        for logical, entry in manifest.items():
            if logical == "index.side.wasm":
                has_side = True
            part_sum = 0
            for part in entry.get("parts", []):
                pp = out_dir / part
                if not pp.is_file():
                    print(f"  MISSING parca dosya: {part}")
                    ok = False
                else:
                    part_sum += pp.stat().st_size
            if part_sum != entry.get("totalSize"):
                print(f"  FAIL parca boyut uyusmazligi ({logical}): {part_sum} != {entry.get('totalSize')}")
                ok = False
    if not has_side:
        print("  MISSING index.side.wasm (ne tam ne parcali bulundu)")
        ok = False

    if (out_dir / "openbfme.web.template_debug.wasm32.wasm").exists():
        print("  WARN: debug WASM dosyasi release paketinde kalmis!")
        ok = False

    print(f"Sonuc: {'GECERLI (Cloudflare Pages & Workers Static Assets uyumlu)' if ok else 'BASARISIZ'}")
    return ok


def main() -> int:
    repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description="BFME2 v1.06 Web release paketleyici ve Cloudflare denetleyicisi")
    parser.add_argument(
        "--godot",
        default=str(repo_root / ".tools/godot/Godot.app/Contents/MacOS/Godot"),
        help="Godot 4.7.2 calistirilabilir yolu",
    )
    parser.add_argument(
        "--project",
        default=str(repo_root / "bfme2-web/godot"),
        help="Godot proje klasoru",
    )
    parser.add_argument(
        "--out",
        default=str(repo_root / "bfme2-web/dist-web-release"),
        help="Release cikti klasoru",
    )
    parser.add_argument(
        "--signaling-url",
        default="",
        help="Opsiyonel ayri Signaling Worker URL'i (or. https://bfme2-signaling.xxx.workers.dev/__bfme2_sig__)",
    )
    parser.add_argument(
        "--skip-export",
        action="store_true",
        help="Godot export adimini atla, sadece _headers yaz ve denetle",
    )
    args = parser.parse_args()

    out_dir = Path(args.out).resolve()
    project_dir = Path(args.project).resolve()

    if not args.skip_export:
        # yerel denemelerin ekran goruntuleri (--screens goreli yolla verilince) export'a kaynak diye girer: oyun resmi canliya cikmaz
        if (project_dir / "shots").exists():
            print(f"{project_dir / 'shots'} var: deneme ekran goruntuleri pakete girerdi; once baska yere tasi", file=sys.stderr)
            return 1
        if out_dir.exists():
            shutil.rmtree(out_dir)
        out_dir.mkdir(parents=True, exist_ok=True)
        cmd = [
            args.godot,
            "--headless",
            "--path",
            str(project_dir),
            "--export-release",
            "Web",
            str(out_dir / "index.html"),
        ]
        print("Export calistiriliyor:", " ".join(cmd), flush=True)
        res = subprocess.run(cmd)
        if res.returncode != 0:
            print(f"Godot release export basarisiz oldu (exit={res.returncode})", file=sys.stderr)
            return res.returncode

    (out_dir / "_headers").write_text(HEADERS_CONTENT, encoding="utf-8")

    # Copy PWA manifest + icons + optional language packs (skip Godot *.import sidecars)
    pwa_dir = project_dir / "web" / "pwa"
    if pwa_dir.is_dir():
        for src in sorted(pwa_dir.iterdir()):
            if src.is_file() and src.suffix.lower() != ".import":
                shutil.copy2(src, out_dir / src.name)

    chunks_path = out_dir / "bfme2-chunks.json"
    manifest = split_oversized_files(out_dir, DEFAULT_CHUNK_BYTES)
    if manifest:
        chunks_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    elif not args.skip_export and chunks_path.exists():
        chunks_path.unlink()

    # Stamp content-hash ?v=<sha256[:12]> versions into index.html so returning browsers
    # never load stale disk-cached WASM/PCK/JS bundles after a new deploy.
    asset_versions: dict[str, str] = {}
    for p in sorted(out_dir.iterdir()):
        if not p.is_file():
            continue
        if p.name in ("index.html", "_headers", "bfme2-deploy.json"):
            continue
        if p.suffix.lower() in (".js", ".wasm", ".pck", ".json") or ".part" in p.name:
            asset_versions[p.name] = hashlib.sha256(p.read_bytes()).hexdigest()[:12]
    index_path = out_dir / "index.html"
    if index_path.is_file() and asset_versions:
        html = index_path.read_text(encoding="utf-8")
        asset_versions["build"] = hashlib.sha256((html + json.dumps(asset_versions, sort_keys=True)).encode()).hexdigest()[:12]  # hata raporundaki surum
        marker = "/*__BFME2_ASSET_VERSIONS__*/{}"
        if marker in html:
            html = html.replace(marker, f"/*__BFME2_ASSET_VERSIONS__*/{json.dumps(asset_versions, sort_keys=True)}", 1)
        if "index.js" in asset_versions:
            html = html.replace('<script src="index.js"></script>', f'<script src="index.js?v={asset_versions["index.js"]}"></script>', 1)
        index_path.write_text(html, encoding="utf-8")
        print(f"Asset surum damgasi eklendi ({len(asset_versions)} dosya): openbfme.wasm={asset_versions.get('openbfme.web.template_release.wasm32.wasm', '-')}", flush=True)

    deploy_cfg_path = out_dir / "bfme2-deploy.json"
    if args.signaling_url.strip():
        cfg = {"signalingBase": args.signaling_url.strip().rstrip("/")}
        deploy_cfg_path.write_text(json.dumps(cfg, indent=2) + "\n", encoding="utf-8")
    elif deploy_cfg_path.exists():
        deploy_cfg_path.unlink()

    return 0 if audit_output(out_dir) else 1


if __name__ == "__main__":
    sys.exit(main())
