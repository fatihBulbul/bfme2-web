#!/usr/bin/env python3
"""COOP/COEP + HTTP Range + minimal WebRTC signaling destekli yerel WebAssembly gelistirme sunucusu.

Opsiyonel --bfme2-dir verilirse salt-okunur BFME2 v1.06 klasoru
/__bfme2_fs__/manifest.json ve /__bfme2_fs__/files/<relpath> (HTTP 206 Range)
uzerinden sunulur; 3.5 GB arsiv RAM'e kopyalanmadan parca parca okunur.

Faz 4: /__bfme2_sig__/{join,signal,poll,leave} uzerinden bellek-ici minimal
WebRTC SDP/ICE signaling saglar (oyun verisi sunucudan gecmez, P2P DataChannel
uzerinden dogrudan tarayicilar arasinda akar).
"""

from __future__ import annotations

import argparse
import functools
import http.server
import json
import os
import re
import secrets
import socketserver
import threading
import time
import urllib.parse
from pathlib import Path


RANGE_RE = re.compile(r"^bytes=(\d*)-(\d*)$")
ROOM_CODE_RE = re.compile(r"^[A-Z0-9_-]{2,24}$")


class SignalingHub:
    """In-memory WebRTC room signaling hub (matches tools/signaling_worker.js protocol)."""

    def __init__(self, ttl_seconds: float = 300.0) -> None:
        self._lock = threading.Lock()
        self._ttl = ttl_seconds
        self._rooms: dict[str, dict] = {}

    def _prune_locked(self, now: float) -> None:
        dead_rooms = []
        for code, room in self._rooms.items():
            peers = room["peers"]
            expired = [pid for pid, p in peers.items() if now - p["last_seen"] > self._ttl]
            for pid in expired:
                p = peers.pop(pid)
                for other in peers.values():
                    other["inbox"].append({"type": "peer-left", "peerId": pid, "peerNum": p["num"]})
            if not peers:
                dead_rooms.append(code)
        for code in dead_rooms:
            self._rooms.pop(code, None)

    def join(self, raw_room: str, preferred_num: int = 0, client_id: str = "") -> dict:
        code = raw_room.strip().upper()
        if not ROOM_CODE_RE.match(code):
            return {"ok": False, "error": "invalid room code"}
        now = time.monotonic()
        cid = (client_id or "")[:64]
        pref = int(preferred_num) if isinstance(preferred_num, (int, float)) else 0
        with self._lock:
            self._prune_locked(now)
            room = self._rooms.setdefault(code, {"next_num": 1, "peers": {}})
            # Evict stale row for same client_id or reclaiming same preferred_num
            stale = []
            for pid, p in list(room["peers"].items()):
                if (cid and p.get("client_id") == cid) or (1 <= pref <= 250 and p["num"] == pref and (not p.get("client_id") or p.get("client_id") == cid)):
                    stale.append((pid, room["peers"].pop(pid)))
            for pid, p in stale:
                for other in room["peers"].values():
                    other["inbox"].append({"type": "peer-left", "peerId": pid, "peerNum": p["num"]})
            used_nums = {p["num"] for p in room["peers"].values()}
            if len(used_nums) >= 16:
                return {"ok": False, "error": "room full"}
            if 1 <= pref <= 250 and pref not in used_nums:
                num = pref
            else:
                num = 1
                while num in used_nums or num < room["next_num"]:
                    num += 1
                    if num > 250:
                        num = 1
                        while num in used_nums:
                            num += 1
                        break
            room["next_num"] = (num % 250) + 1
            peer_id = secrets.token_hex(8)
            existing = [
                {"peerId": pid, "peerNum": p["num"]}
                for pid, p in room["peers"].items()
            ]
            for p in room["peers"].values():
                p["inbox"].append({"type": "peer-joined", "peerId": peer_id, "peerNum": num})
            room["peers"][peer_id] = {"num": num, "last_seen": now, "inbox": [], "client_id": cid}
            return {"ok": True, "room": code, "peerId": peer_id, "peerNum": num, "peers": existing}

    def signal(self, raw_room: str, peer_id: str, target_id: str, msg_type: str, payload) -> dict:
        code = raw_room.strip().upper()
        now = time.monotonic()
        with self._lock:
            self._prune_locked(now)
            room = self._rooms.get(code)
            if not room or peer_id not in room["peers"]:
                return {"ok": False, "error": "not in room"}
            sender = room["peers"][peer_id]
            sender["last_seen"] = now
            target = room["peers"].get(target_id)
            if not target:
                return {"ok": False, "error": "target not found"}
            target["inbox"].append({
                "type": msg_type,
                "from": peer_id,
                "fromNum": sender["num"],
                "payload": payload,
            })
            return {"ok": True}

    def poll(self, raw_room: str, peer_id: str) -> dict:
        code = raw_room.strip().upper()
        now = time.monotonic()
        with self._lock:
            self._prune_locked(now)
            room = self._rooms.get(code)
            if not room or peer_id not in room["peers"]:
                return {"ok": False, "error": "not in room", "messages": []}
            peer = room["peers"][peer_id]
            peer["last_seen"] = now
            msgs = peer["inbox"]
            peer["inbox"] = []
            return {"ok": True, "messages": msgs}

    def leave(self, raw_room: str, peer_id: str) -> dict:
        code = raw_room.strip().upper()
        with self._lock:
            room = self._rooms.get(code)
            if not room:
                return {"ok": True}
            p = room["peers"].pop(peer_id, None)
            if p is not None:
                for other in room["peers"].values():
                    other["inbox"].append({"type": "peer-left", "peerId": peer_id, "peerNum": p["num"]})
            if not room["peers"]:
                self._rooms.pop(code, None)
            return {"ok": True}


def build_bfme2_manifest(bfme2_dir: str | None) -> tuple[Path | None, bytes | None, dict[str, Path]]:
    if not bfme2_dir:
        return None, None, {}
    root = Path(bfme2_dir).resolve()
    if not root.is_dir():
        raise FileNotFoundError(f"BFME2 directory does not exist: {root}")
    entries: list[dict] = []
    file_map: dict[str, Path] = {}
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
            entries.append({
                "path": rel,
                "size": st.st_size,
                "mtime": int(st.st_mtime * 1000),
            })
            file_map[rel] = full
    entries.sort(key=lambda e: e["path"].lower())
    payload = json.dumps({"files": entries}, separators=(",", ":")).encode("utf-8")
    return root, payload, file_map


class CrossOriginIsolatedHandler(http.server.SimpleHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".js": "application/javascript",
        ".mjs": "application/javascript",
        ".pck": "application/octet-stream",
    }

    bfme2_manifest_bytes: bytes | None = None
    bfme2_file_map: dict[str, Path] = {}
    signaling_hub: SignalingHub | None = None
    quiet_logs: bool = False
    cors_enabled: bool = False

    def end_headers(self) -> None:
        if self.cors_enabled:
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Access-Control-Allow-Methods", "GET, HEAD, OPTIONS")
            self.send_header("Access-Control-Allow-Headers", "Range, Content-Type")
            self.send_header("Access-Control-Expose-Headers", "Content-Range, Content-Length, Accept-Ranges")
            self.send_header("Access-Control-Max-Age", "86400")
            self.send_header("Cross-Origin-Resource-Policy", "cross-origin")
        else:
            self.send_header("Cross-Origin-Opener-Policy", "same-origin")
            self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
            self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def do_OPTIONS(self) -> None:
        self.send_response(204)
        self.end_headers()

    def log_message(self, format: str, *args) -> None:
        if not self.quiet_logs:
            super().log_message(format, *args)

    def _send_json(self, obj: dict, status: int = 200) -> None:
        raw = json.dumps(obj, separators=(",", ":")).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def _read_json_body(self) -> dict | None:
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            return None
        if length < 0 or length > 262144:
            return None
        raw = self.rfile.read(length) if length > 0 else b"{}"
        try:
            data = json.loads(raw.decode("utf-8"))
            return data if isinstance(data, dict) else None
        except Exception:
            return None

    def do_POST(self) -> None:
        parsed = urllib.parse.urlsplit(self.path)
        hub = self.signaling_hub
        if hub is not None and parsed.path.startswith("/__bfme2_sig__/"):
            action = parsed.path[len("/__bfme2_sig__/"):]
            body = self._read_json_body()
            if body is None:
                self._send_json({"ok": False, "error": "invalid json"}, 400)
                return
            if action == "join":
                res = hub.join(
                    str(body.get("room", "")),
                    int(body.get("preferredNum", 0) or 0),
                    str(body.get("clientId", "")),
                )
                self._send_json(res, 200 if res.get("ok") else 400)
                return
            if action == "signal":
                res = hub.signal(
                    str(body.get("room", "")),
                    str(body.get("peerId", "")),
                    str(body.get("to", "")),
                    str(body.get("type", "")),
                    body.get("payload"),
                )
                self._send_json(res, 200 if res.get("ok") else 404)
                return
            if action == "leave":
                res = hub.leave(str(body.get("room", "")), str(body.get("peerId", "")))
                self._send_json(res, 200)
                return
            self._send_json({"ok": False, "error": "unknown signaling action"}, 404)
            return
        self.send_error(405, "Method Not Allowed")

    def do_GET(self) -> None:
        parsed = urllib.parse.urlsplit(self.path)
        if self.signaling_hub is not None and parsed.path == "/__bfme2_sig__/health":
            self._send_json({
                "ok": True,
                "service": "bfme2-local-signaling",
                "version": 2,
                "turnEnabled": False,
                "ts": int(time.time() * 1000),
            })
            return

        if self.signaling_hub is not None and parsed.path == "/__bfme2_sig__/ice":
            self._send_json({
                "ok": True,
                "turnEnabled": False,
                "turnFallback": False,
                "iceServers": [
                    {
                        "urls": [
                            "stun:stun.cloudflare.com:3478",
                            "stun:stun.l.google.com:19302",
                            "stun:stun1.l.google.com:19302",
                        ]
                    }
                ],
            })
            return

        if self.signaling_hub is not None and parsed.path == "/__bfme2_sig__/poll":
            qs = urllib.parse.parse_qs(parsed.query)
            room = (qs.get("room") or [""])[0]
            peer_id = (qs.get("peerId") or [""])[0]
            res = self.signaling_hub.poll(room, peer_id)
            self._send_json(res, 200 if res.get("ok") else 404)
            return

        if parsed.path in ("/__bfme2_fs__/manifest.json", "/manifest.json") and self.bfme2_manifest_bytes is not None:
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(self.bfme2_manifest_bytes)))
            self.end_headers()
            self.wfile.write(self.bfme2_manifest_bytes)
            return

        if parsed.path == "/__bfme2_fs__/manifest.json":
            self.send_error(404, "No BFME2 directory configured")
            return

        prefix = "/__bfme2_fs__/files/"
        if parsed.path.startswith(prefix):
            if not self.bfme2_file_map:
                self.send_error(404, "No BFME2 directory configured")
                return
            rel = urllib.parse.unquote(parsed.path[len(prefix):])
            full = self.bfme2_file_map.get(rel)
            if full is None:
                self.send_error(404, "File not found in BFME2 manifest")
                return
            self._serve_range_file(full)
            return

        if self.cors_enabled and self.bfme2_file_map:
            rel = urllib.parse.unquote(parsed.path.lstrip("/"))
            full = self.bfme2_file_map.get(rel)
            if full is not None:
                self._serve_range_file(full)
                return

        super().do_GET()

    def _serve_range_file(self, full: Path) -> None:
        try:
            total = full.stat().st_size
        except OSError:
            self.send_error(404, "Cannot stat file")
            return

        range_header = self.headers.get("Range")
        if range_header:
            m = RANGE_RE.match(range_header.strip())
            if not m:
                self.send_error(416, "Invalid Range header")
                return
            start_s, end_s = m.group(1), m.group(2)
            if start_s == "" and end_s == "":
                self.send_error(416, "Empty Range header")
                return
            if start_s == "":
                suffix = int(end_s)
                start = max(0, total - suffix)
                end = total - 1
            else:
                start = int(start_s)
                end = int(end_s) if end_s != "" else total - 1
            if total == 0 or start >= total or start > end:
                self.send_response(416)
                self.send_header("Content-Range", f"bytes */{total}")
                self.end_headers()
                return
            end = min(end, total - 1)
            length = end - start + 1
            try:
                with open(full, "rb") as f:
                    f.seek(start)
                    data = f.read(length)
            except OSError:
                self.send_error(500, "Failed to read file slice")
                return
            self.send_response(206)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Accept-Ranges", "bytes")
            self.send_header("Content-Range", f"bytes {start}-{start + len(data) - 1}/{total}")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return

        # Full file fallback
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(total))
        self.end_headers()
        with open(full, "rb") as f:
            while True:
                chunk = f.read(262144)
                if not chunk:
                    break
                self.wfile.write(chunk)


class ThreadingHTTPServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def make_handler_class(bfme2_dir: str | None, quiet: bool = False, signaling: SignalingHub | None = None, cors_only: bool = False) -> type[CrossOriginIsolatedHandler]:
    _root, manifest_bytes, file_map = build_bfme2_manifest(bfme2_dir)
    hub = signaling if signaling is not None else SignalingHub()

    class BoundHandler(CrossOriginIsolatedHandler):
        bfme2_manifest_bytes = manifest_bytes
        bfme2_file_map = file_map
        signaling_hub = hub
        quiet_logs = quiet
        cors_enabled = cors_only

    return BoundHandler


def main() -> None:
    parser = argparse.ArgumentParser(description="COOP/COEP + HTTP Range local server for bfme2-web")
    parser.add_argument("--dir", default="bfme2-web/dist-web", help="Directory to serve")
    parser.add_argument("--bfme2-dir", default=None, help="Optional read-only BFME2 v1.06 install folder (HTTP Range bridge)")
    parser.add_argument("--host", default="127.0.0.1", help="Bind host")
    parser.add_argument("--port", type=int, default=8060, help="Bind port")
    parser.add_argument("--cors-storage", action="store_true", help="Serve --bfme2-dir as a simulated Cloudflare R2 CORS + HTTP 206 Range origin (/manifest.json + /<relpath>)")
    args = parser.parse_args()

    root = os.path.abspath(args.dir)
    handler_cls = make_handler_class(args.bfme2_dir, quiet=False, cors_only=args.cors_storage)
    handler = functools.partial(handler_cls, directory=root)
    with ThreadingHTTPServer((args.host, args.port), handler) as httpd:
        extra = f" + BFME2 Range FS ({os.path.abspath(args.bfme2_dir)})" if args.bfme2_dir else ""
        print(f"Serving {root} on http://{args.host}:{args.port}/ (COOP/COEP enabled{extra})", flush=True)
        httpd.serve_forever()


if __name__ == "__main__":
    main()
