#!/usr/bin/env python3
"""Two-tab Headless Chrome CDP verifier for Faz 4 (WebRTC DataChannel LAN Multiplayer).

Opens two separate Chrome tabs against the same local COOP/COEP + HTTP Range + Signaling
server, puts both in the same WebRTC room (?room=...), runs the original BFME2 v1.06
LanLobby.apt flow (--lan=host / --lan=join) with --net-script and --net-hash-every-frame,
captures lobby + live match screenshots, and verifies 100% frame-by-frame state hash
equality across both browser tabs (and compares against native LAN reference if present).
"""

from __future__ import annotations

import argparse
import functools
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from web_boot_check import SimpleCDPClient, find_free_port, format_event
from web_serve import SignalingHub, ThreadingHTTPServer, make_handler_class


HASH_RE = re.compile(r"GAME NET frame hashes (\d+): ([0-9A-Fa-f:,]+)")
STATUS_RE = re.compile(r"GAME NET status:\s*(\{.*\})")


def run_tab(
    name: str,
    ws_url: str,
    url: str,
    timeout: float,
    capture_rules: list[tuple[str, str, float]],
    final_shot: str,
    log_path: str,
    results: dict,
) -> None:
    cdp = SimpleCDPClient(ws_url, timeout=10.0)
    lines: list[str] = []
    fired = [False] * len(capture_rules)
    done = False
    status_json = None
    frame_hashes = None
    final_taken = False

    try:
        cdp.call("Runtime.enable")
        cdp.call("Log.enable")
        cdp.call("Page.enable")
        cdp.call("Emulation.setDeviceMetricsOverride", {
            "width": 1280, "height": 720, "deviceScaleFactor": 1, "mobile": False
        })
        print(f"[{name}] Navigating to {url}", flush=True)
        cdp.call("Page.navigate", {"url": url})

        def on_event(ev: dict) -> bool:
            nonlocal done, status_json, frame_hashes, final_taken
            line = format_event(ev)
            if not line:
                return False
            lines.append(line)
            if any(k in line for k in ("BFME2Net", "BFME2WebFS", "GAME LAN", "GAME NET", "GAME screen", "GAME load", "exception", "ERROR")):
                print(f"[{name}] {line}", flush=True)
            for idx, (substr, out_png, delay_s) in enumerate(capture_rules):
                if not fired[idx] and substr in line:
                    fired[idx] = True
                    if delay_s > 0:
                        time.sleep(delay_s)
                    try:
                        cdp.screenshot(out_png)
                    except Exception as e:
                        print(f"[{name}] screenshot {out_png} failed: {e}", flush=True)
            m_st = STATUS_RE.search(line)
            if m_st:
                try:
                    status_json = json.loads(m_st.group(1))
                except Exception:
                    pass
            m_h = HASH_RE.search(line)
            if m_h:
                frame_hashes = (int(m_h.group(1)), m_h.group(2))
                if not final_taken:
                    final_taken = True
                    try:
                        cdp.screenshot(final_shot)
                    except Exception as e:
                        print(f"[{name}] final screenshot failed: {e}", flush=True)
                done = True
                return True
            return False

        cdp.drain_events(timeout, on_event=on_event)

        if not final_taken:
            try:
                cdp.screenshot(final_shot)
            except Exception as e:
                print(f"[{name}] fallback screenshot failed: {e}", flush=True)

        env_info = "{}"
        try:
            eval_res = cdp.call("Runtime.evaluate", {
                "expression": "JSON.stringify({crossOriginIsolated: window.crossOriginIsolated, webfs: window.BFME2WebFS ? JSON.parse(window.BFME2WebFS.getState()) : null, net: window.BFME2Net ? JSON.parse(window.BFME2Net.getState()) : null})",
                "returnByValue": True,
            }, timeout=10.0)
            env_info = eval_res.get("result", {}).get("result", {}).get("value", "{}")
        except Exception as e:
            env_info = json.dumps({"eval_error": str(e)})

        Path(log_path).parent.mkdir(parents=True, exist_ok=True)
        Path(log_path).write_text(f"ENV: {env_info}\n" + "\n".join(lines) + "\n", encoding="utf-8")
        results[name] = {
            "done": done,
            "status": status_json,
            "frame_hashes": frame_hashes,
            "env": json.loads(env_info) if env_info.startswith("{") else {},
            "log": log_path,
        }
    except Exception as e:
        results[name] = {"done": False, "error": str(e), "log": log_path}
        Path(log_path).parent.mkdir(parents=True, exist_ok=True)
        Path(log_path).write_text("\n".join(lines) + f"\n[runner-error] {e}\n", encoding="utf-8")
    finally:
        cdp.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", default="bfme2-web/dist-web")
    parser.add_argument("--bfme2-dir", default="data-source/bfme2-106")
    parser.add_argument("--port", type=int, default=8065)
    parser.add_argument("--room", default="FAZ4LIVE")
    parser.add_argument("--sig-url", default="", help="Optional external signaling base URL (e.g. http://127.0.0.1:8787/__bfme2_sig__ or https://...workers.dev/__bfme2_sig__)")
    parser.add_argument("--ice", default="off", choices=["off", "auto", "relay"], help="ICE/STUN mode: off (host-only), auto (public STUN + optional TURN), relay")
    parser.add_argument("--prefix", default="faz4-web", help="Output screenshot/log filename prefix")
    parser.add_argument("--frames", type=int, default=300)
    parser.add_argument("--join-extra", default="", help="Extra game args for the joining peer, e.g. --load-hold=35000 (slow loader)")
    parser.add_argument("--seed", type=int, default=3826)
    parser.add_argument("--timeout", type=float, default=240.0)
    parser.add_argument("--evidence-dir", default="docs/evidence")
    parser.add_argument("--native-ref", default="docs/evidence/faz4-native-lan-host.log")
    parser.add_argument("--user-data-dir", default=None)
    parser.add_argument("--chrome", default="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
    args = parser.parse_args()

    http_port = args.port if args.port > 0 else find_free_port()
    cdp_port = find_free_port()
    root = os.path.abspath(args.dir)
    hub = SignalingHub()
    handler_cls = make_handler_class(args.bfme2_dir, quiet=True, signaling=hub)
    handler = functools.partial(handler_cls, directory=root)
    httpd = ThreadingHTTPServer(("127.0.0.1", http_port), handler)
    srv_thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    srv_thread.start()

    def launch_chrome(profile_dir: str) -> tuple[subprocess.Popen, str]:
        cdp_port = find_free_port()
        Path(profile_dir).mkdir(parents=True, exist_ok=True)
        chrome_cmd = [
            args.chrome,
            "--headless=new",
            f"--remote-debugging-port={cdp_port}",
            f"--user-data-dir={profile_dir}",
            "--window-size=1280,720",
            "--enable-webgl",
            "--ignore-gpu-blocklist",
            "--use-gl=angle",
            "--use-angle=metal",
            "--no-first-run",
            "--no-default-browser-check",
            "--disable-background-timer-throttling",
            "--disable-renderer-backgrounding",
            "--disable-backgrounding-occluded-windows",
            "--autoplay-policy=no-user-gesture-required",
            "--mute-audio",
            "about:blank",
        ]
        p = subprocess.Popen(chrome_cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        ws = None
        for _ in range(50):
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{cdp_port}/json", timeout=1) as resp:
                    targets = json.loads(resp.read().decode("utf-8"))
                for t in targets:
                    if t.get("type") == "page" and "webSocketDebuggerUrl" in t:
                        ws = t["webSocketDebuggerUrl"]
                        break
                if ws:
                    break
            except Exception:
                time.sleep(0.2)
        if not ws:
            p.terminate()
            raise RuntimeError(f"Chrome CDP target did not appear on port {cdp_port}")
        return p, ws

    base_dir = args.user_data_dir or tempfile.mkdtemp(prefix="bfme2-chrome-mp-")
    procs: list[subprocess.Popen] = []
    try:
        p1, tab1_ws = launch_chrome(os.path.join(base_dir, "host"))
        procs.append(p1)
        p2, tab2_ws = launch_chrome(os.path.join(base_dir, "join"))
        procs.append(p2)

        ev_dir = Path(args.evidence_dir)
        ev_dir.mkdir(parents=True, exist_ok=True)

        host_args = f"--lan=host,--lan-players=2,--net-name=Aragorn,--seed={args.seed},--net-script,--net-frames={args.frames},--net-hash-every-frame,--net-overlay"
        join_args = f"--lan=join,--net-name=Legolas,--net-script,--net-frames={args.frames},--net-hash-every-frame,--net-overlay"
        if args.join_extra:
            join_args += "," + args.join_extra

        extra_qs = f"&ice={urllib.parse.quote(args.ice)}"
        if args.sig_url:
            extra_qs += f"&sig={urllib.parse.quote(args.sig_url.rstrip('/'), safe='')}"

        host_url = f"http://127.0.0.1:{http_port}/index.html?room={urllib.parse.quote(args.room)}{extra_qs}&args={urllib.parse.quote(host_args, safe=',=-')}"
        join_url = f"http://127.0.0.1:{http_port}/index.html?room={urllib.parse.quote(args.room)}{extra_qs}&args={urllib.parse.quote(join_args, safe=',=-')}"

        results: dict = {}
        t_host = threading.Thread(
            target=run_tab,
            args=(
                "host",
                tab1_ws,
                host_url,
                args.timeout,
                [("GAME LAN script: Play Game", str(ev_dir / f"{args.prefix}-lan-lobby.png"), 0.0)],
                str(ev_dir / f"{args.prefix}-mp-host.png"),
                str(ev_dir / f"{args.prefix}-mp-host.log"),
                results,
            ),
        )
        t_join = threading.Thread(
            target=run_tab,
            args=(
                "join",
                tab2_ws,
                join_url,
                args.timeout,
                [],
                str(ev_dir / f"{args.prefix}-mp-join.png"),
                str(ev_dir / f"{args.prefix}-mp-join.log"),
                results,
            ),
        )
        t_host.start()
        time.sleep(1.0)
        t_join.start()
        t_host.join()
        t_join.join()

        print("\n=== FAZ 4 WEBRTC MULTIPLAYER SUMMARY ===", flush=True)
        ok = True
        for role in ("host", "join"):
            r = results.get(role, {})
            st = r.get("status") or {}
            net_st = (r.get("env") or {}).get("net") or {}
            fh = r.get("frame_hashes")
            desyncs = st.get("desyncs")
            desync_count = len(desyncs) if isinstance(desyncs, list) else (int(desyncs) if desyncs is not None else -1)
            crc_passed = st.get("crc_checks_passed", 0)
            print(
                f"{role}: done={r.get('done')} frame={st.get('frame')} crc_checks_passed={crc_passed} "
                f"desyncs={desync_count} commands_relayed={st.get('commands_relayed')} hashes={fh[0] if fh else 0} "
                f"webrtc_ip={net_st.get('myIpText')} sig={net_st.get('sigBase')} openPeers={net_st.get('openPeers')} "
                f"peers={net_st.get('peers')} stats={net_st.get('stats')}",
                flush=True,
            )
            if not r.get("done") or not fh or fh[0] < args.frames:
                ok = False
            if desync_count != 0 or crc_passed <= 0:
                ok = False
            if (net_st.get("stats") or {}).get("txPackets", 0) <= 0 or (net_st.get("stats") or {}).get("rxPackets", 0) <= 0:
                ok = False

        h_host = (results.get("host") or {}).get("frame_hashes")
        h_join = (results.get("join") or {}).get("frame_hashes")
        if h_host and h_join:
            if h_host[1] == h_join[1]:
                print(f"FRAME-BY-FRAME HASH MATCH (Host tab == Join tab): YES ({h_host[0]}/{h_host[0]} frames identical)", flush=True)
            else:
                print("FRAME-BY-FRAME HASH MATCH (Host tab == Join tab): MISMATCH!", flush=True)
                ok = False
                p1 = h_host[1].split(",")
                p2 = h_join[1].split(",")
                for a, b in zip(p1, p2):
                    if a != b:
                        print(f"  First diff: host={a} join={b}", flush=True)
                        break

        # Optional comparison against native macOS LAN reference
        ref_path = Path(args.native_ref)
        if h_host and ref_path.is_file():
            ref_text = ref_path.read_text(encoding="utf-8", errors="ignore")
            m_ref = HASH_RE.search(ref_text)
            if m_ref:
                if m_ref.group(2) == h_host[1]:
                    print(f"CROSS-PLATFORM MATCH (WebAssembly WebRTC == Native macOS LAN): YES ({m_ref.group(1)}/{m_ref.group(1)} frames identical!)", flush=True)
                else:
                    print("CROSS-PLATFORM MATCH (WebAssembly WebRTC == Native macOS LAN): differs (comparing first diff):", flush=True)
                    for a, b in zip(m_ref.group(2).split(","), h_host[1].split(",")):
                        if a != b:
                            print(f"  First diff: native={a} web={b}", flush=True)
                            break

        return 0 if ok else 1
    finally:
        for p in procs:
            p.terminate()
            try:
                p.wait(timeout=5)
            except Exception:
                p.kill()
        httpd.shutdown()


if __name__ == "__main__":
    sys.exit(main())
