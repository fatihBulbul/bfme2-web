#!/usr/bin/env python3
"""Headless Chrome CDP verifier for bfme2-web (COOP/COEP + WebGL2 + WASM GDExtension + BFME2WebFS)."""

from __future__ import annotations

import argparse
import base64
import functools
import json
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from web_serve import ThreadingHTTPServer, make_handler_class


def find_free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class SimpleCDPClient:
    """Minimal pure-stdlib RFC6455 WebSocket client for Chrome DevTools Protocol."""

    def __init__(self, ws_url: str, timeout: float = 5.0) -> None:
        assert ws_url.startswith("ws://")
        rest = ws_url[5:]
        host_port, path = rest.split("/", 1)
        host, port_s = host_port.split(":")
        self.sock = socket.create_connection((host, int(port_s)), timeout=timeout)
        key = base64.b64encode(os.urandom(16)).decode("ascii")
        req = (
            f"GET /{path} HTTP/1.1\r\n"
            f"Host: {host_port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        )
        self.sock.sendall(req.encode("ascii"))
        resp = b""
        while b"\r\n\r\n" not in resp:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise RuntimeError("WebSocket handshake closed")
            resp += chunk
        header_end = resp.index(b"\r\n\r\n") + 4
        self.buf = bytearray(resp[header_end:])
        self.next_id = 1
        self.events: list[dict] = []

    def _recv_exact(self, n: int) -> bytes:
        while len(self.buf) < n:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise RuntimeError("WebSocket closed")
            self.buf.extend(chunk)
        out = bytes(self.buf[:n])
        del self.buf[:n]
        return out

    def _send_text(self, text: str) -> None:
        payload = text.encode("utf-8")
        mask = os.urandom(4)
        header = bytearray([0x81])
        n = len(payload)
        if n < 126:
            header.append(0x80 | n)
        elif n < 65536:
            header.append(0x80 | 126)
            header.extend(struct.pack("!H", n))
        else:
            header.append(0x80 | 127)
            header.extend(struct.pack("!Q", n))
        header.extend(mask)
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.sock.sendall(bytes(header) + masked)

    def _recv_frame(self) -> dict | None:
        b1, b2 = self._recv_exact(2)
        opcode = b1 & 0x0F
        masked = bool(b2 & 0x80)
        length = b2 & 0x7F
        if length == 126:
            length = struct.unpack("!H", self._recv_exact(2))[0]
        elif length == 127:
            length = struct.unpack("!Q", self._recv_exact(8))[0]
        mask = self._recv_exact(4) if masked else b""
        payload = self._recv_exact(length)
        if masked:
            payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        if opcode == 0x8:
            return None
        if opcode == 0x9:
            return self._recv_frame()
        if opcode == 0x1:
            return json.loads(payload.decode("utf-8"))
        return {}

    def call(self, method: str, params: dict | None = None, timeout: float = 30.0) -> dict:
        cid = self.next_id
        self.next_id += 1
        msg = {"id": cid, "method": method}
        if params:
            msg["params"] = params
        self._send_text(json.dumps(msg))
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.sock.settimeout(max(0.1, deadline - time.monotonic()))
            frame = self._recv_frame()
            if frame is None:
                raise RuntimeError("WebSocket closed during call")
            if frame.get("id") == cid:
                return frame
            if "method" in frame:
                self.events.append(frame)
        raise TimeoutError(f"CDP call {method} timed out")

    def drain_events(self, duration: float, on_event=None) -> None:
        deadline = time.monotonic() + duration
        while time.monotonic() < deadline:
            rem = deadline - time.monotonic()
            if rem <= 0:
                break
            self.sock.settimeout(min(0.25, rem))
            try:
                frame = self._recv_frame()
            except socket.timeout:
                continue
            if frame is None:
                break
            if "method" in frame:
                self.events.append(frame)
                if on_event:
                    stop = on_event(frame)
                    if stop:
                        return

    def click(self, x: float, y: float) -> None:
        self.call("Input.dispatchMouseEvent", {"type": "mouseMoved", "x": x, "y": y})
        time.sleep(0.08)
        self.call("Input.dispatchMouseEvent", {"type": "mousePressed", "x": x, "y": y, "button": "left", "clickCount": 1})
        time.sleep(0.08)
        self.call("Input.dispatchMouseEvent", {"type": "mouseReleased", "x": x, "y": y, "button": "left", "clickCount": 1})

    def screenshot(self, out_path: str) -> None:
        shot_res = self.call("Page.captureScreenshot", {"format": "png"})
        png_b64 = shot_res["result"]["data"]
        Path(out_path).parent.mkdir(parents=True, exist_ok=True)
        Path(out_path).write_bytes(base64.b64decode(png_b64))
        print(f"Screenshot saved to: {out_path}", flush=True)

    def close(self) -> None:
        try:
            self.sock.close()
        except Exception:
            pass


def format_event(ev: dict) -> str | None:
    m = ev.get("method", "")
    p = ev.get("params", {})
    if m == "Runtime.consoleAPICalled":
        kind = p.get("type", "log")
        parts = []
        for a in p.get("args", []):
            if "value" in a:
                parts.append(str(a["value"]))
            elif "description" in a:
                parts.append(str(a["description"]))
            else:
                parts.append(str(a.get("type", "")))
        return f"[console.{kind}] " + " ".join(parts)
    if m == "Runtime.exceptionThrown":
        det = p.get("exceptionDetails", {})
        txt = det.get("text", "")
        desc = det.get("exception", {}).get("description", "")
        return f"[exception] {txt} {desc}".strip()
    if m == "Log.entryAdded":
        e = p.get("entry", {})
        return f"[log.{e.get('level')}] {e.get('source')}: {e.get('text')}"
    return None


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", required=True)
    parser.add_argument("--bfme2-dir", default=None, help="Optional BFME2 v1.06 install dir served via HTTP Range")
    parser.add_argument("--query", default="", help="Optional URL query string (without leading ?)")
    parser.add_argument("--screenshot", required=True)
    parser.add_argument("--log", required=True)
    parser.add_argument("--wait", type=float, default=20.0)
    parser.add_argument("--wait-for", default="", help="Stop waiting early once this console substring appears")
    parser.add_argument("--post-wait", type=float, default=1.5, help="Seconds to wait after --wait-for triggers before screenshot")
    parser.add_argument(
        "--capture-on",
        action="append",
        default=[],
        help="Capture screenshot when console matches SUBSTR:OUT_PNG (optional :DELAY_SEC third field)",
    )
    parser.add_argument(
        "--port",
        type=int,
        default=0,
        help="Optional fixed local HTTP port (0 = random free port; fixed port preserves IndexedDB origin across runs)",
    )
    parser.add_argument(
        "--user-data-dir",
        default=None,
        help="Optional persistent Chrome profile directory (keeps IndexedDB MD5 cache across runs)",
    )
    parser.add_argument(
        "--chrome",
        default="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    )
    args = parser.parse_args()

    http_port = args.port if args.port > 0 else find_free_port()
    cdp_port = find_free_port()
    root = os.path.abspath(args.dir)
    handler_cls = make_handler_class(args.bfme2_dir, quiet=True)
    handler = functools.partial(handler_cls, directory=root)
    httpd = ThreadingHTTPServer(("127.0.0.1", http_port), handler)
    srv_thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    srv_thread.start()

    user_dir = args.user_data_dir or tempfile.mkdtemp(prefix="bfme2-chrome-")
    Path(user_dir).mkdir(parents=True, exist_ok=True)
    chrome_cmd = [
        args.chrome,
        "--headless=new",
        f"--remote-debugging-port={cdp_port}",
        f"--user-data-dir={user_dir}",
        "--window-size=1280,720",
        "--enable-webgl",
        "--ignore-gpu-blocklist",
        "--use-gl=angle",
        "--use-angle=metal",
        "--no-first-run",
        "--no-default-browser-check",
        "--disable-background-timer-throttling",
        "--autoplay-policy=no-user-gesture-required",
        "--mute-audio",
        "about:blank",
    ]
    proc = subprocess.Popen(chrome_cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    cdp: SimpleCDPClient | None = None
    try:
        ws_url = None
        for _ in range(50):
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{cdp_port}/json", timeout=1) as resp:
                    targets = json.loads(resp.read().decode("utf-8"))
                for t in targets:
                    if t.get("type") == "page" and "webSocketDebuggerUrl" in t:
                        ws_url = t["webSocketDebuggerUrl"]
                        break
                if ws_url:
                    break
            except Exception:
                time.sleep(0.2)
        if not ws_url:
            raise RuntimeError("Chrome CDP target did not appear")

        cdp = SimpleCDPClient(ws_url)
        cdp.call("Runtime.enable")
        cdp.call("Log.enable")
        cdp.call("Page.enable")
        cdp.call("Emulation.setDeviceMetricsOverride", {
            "width": 1280, "height": 720, "deviceScaleFactor": 1, "mobile": False
        })
        q = ("?" + args.query.lstrip("?")) if args.query else ""
        url = f"http://127.0.0.1:{http_port}/index.html{q}"
        print(f"Navigating to {url} ...", flush=True)
        cdp.call("Page.navigate", {"url": url})

        triggers: list[tuple[str, str, float, bool]] = []
        for spec in args.capture_on:
            parts = spec.split("::")
            if len(parts) == 2:
                triggers.append((parts[0], parts[1], 0.5, False))
            elif len(parts) == 3:
                triggers.append((parts[0], parts[1], float(parts[2]), False))

        matched_wait_for = False

        def handle_event(ev: dict) -> bool:
            nonlocal matched_wait_for
            line = format_event(ev)
            if not line:
                return False
            print(line, flush=True)
            for idx, (substr, out_png, delay_s, fired) in enumerate(triggers):
                if not fired and substr in line:
                    triggers[idx] = (substr, out_png, delay_s, True)
                    if delay_s > 0:
                        time.sleep(delay_s)
                    cdp.screenshot(out_png)
            if args.wait_for and args.wait_for in line:
                matched_wait_for = True
                return True
            return False

        cdp.drain_events(args.wait, on_event=handle_event)
        if matched_wait_for and args.post_wait > 0:
            cdp.drain_events(args.post_wait, on_event=lambda ev: (print(format_event(ev), flush=True) if format_event(ev) else None) or False)

        eval_res = cdp.call("Runtime.evaluate", {
            "expression": "JSON.stringify({crossOriginIsolated: window.crossOriginIsolated, sab: typeof SharedArrayBuffer !== 'undefined', title: document.title, canvasW: document.querySelector('canvas')?.width, canvasH: document.querySelector('canvas')?.height, webfs: window.BFME2WebFS ? JSON.parse(window.BFME2WebFS.getState()) : null})",
            "returnByValue": True,
        })
        env_info = eval_res.get("result", {}).get("result", {}).get("value", "{}")

        cdp.screenshot(args.screenshot)

        lines = [f"ENV: {env_info}"]
        for ev in cdp.events:
            line = format_event(ev)
            if line:
                lines.append(line)

        Path(args.log).parent.mkdir(parents=True, exist_ok=True)
        Path(args.log).write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(f"\nTotal log lines: {len(lines)}")
        print(f"Log saved to: {args.log}")
    finally:
        if cdp:
            cdp.close()
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except Exception:
            proc.kill()
        httpd.shutdown()


if __name__ == "__main__":
    main()
