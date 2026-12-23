<div align="center">

# ⚔️ BFME2 Web

### *The Lord of the Rings: The Battle for Middle-earth II* (v1.06) — Native Browser Port

**WebAssembly SIMD · WebGL2 · Serverless WebRTC P2P Multiplayer · iPadOS & Desktop**

[![Live Demo](https://img.shields.io/badge/▶_Play_Live_Demo-Cloudflare_Workers-d4af37?style=for-the-badge)](https://bfme2-web.f4tih-bulbul.workers.dev)
[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-2ea44f?style=for-the-badge)](LICENSE)
[![WebAssembly SIMD](https://img.shields.io/badge/WebAssembly-SIMD_128--bit-654ff0?style=for-the-badge&logo=webassembly&logoColor=white)](#performance-benchmarks)
[![WebRTC P2P](https://img.shields.io/badge/Multiplayer-WebRTC_P2P_Lockstep-0ea5e9?style=for-the-badge&logo=webrtc&logoColor=white)](#serverless-webrtc-multiplayer--live-rejoin)

[![Chrome](https://img.shields.io/badge/Chrome-WebGL2_✓-4285F4?logo=googlechrome&logoColor=white)](#browser--device-support)
[![Safari / iPadOS](https://img.shields.io/badge/Safari_%2F_iPadOS-WebKit_✓-000000?logo=safari&logoColor=white)](#ipados--tablet-support)
[![Cloudflare Free](https://img.shields.io/badge/Hosting-$0%2Fmo_Cloudflare_Workers-F38020?logo=cloudflare&logoColor=white)](#self-host-for-0-on-cloudflare-workers)

🇬🇧 **English** · 🇹🇷 **[Türkçe Rehber (README.tr.md)](README.tr.md)**

<br/>

<img src="docs/media/hero-mainmenu.jpg" alt="BFME2 Web Main Menu running in browser" width="92%" />

<br/>

*Faithful browser port of **BFME2 v1.06** covering **Skirmish**, **WebRTC P2P Multiplayer**, and **Create-a-Hero** — running directly from your own legal game installation with zero server-side game logic and zero asset copying into RAM.*

[Play Now](#-quick-start) · [Screenshots](#-screenshots) · [Architecture](#-architecture) · [Benchmarks](#-performance-benchmarks) · [Self-Host ($0)](#-self-host-for-0-on-cloudflare-workers) · [Build from Source](#-build-from-source)

</div>

---

> [!IMPORTANT]
> **Bring Your Own Legal Copy:** This repository contains **zero** copyrighted game assets (`.big` archives, audio, textures, maps, or retail binaries). To play, point the browser at your own legal **BFME2 v1.06** installation folder via the File System Access API (files stay on your disk and are read on demand — nothing is uploaded).

---

## ✨ Highlights

| Capability | What makes it work in a browser |
|---|---|
| **🎯 1:1 BFME2 v1.06 Fidelity** | Built on [OpenBFME](https://github.com/Open-BFME/openbfme-godot) (GPL-3.0 SAGE engine reimplementation derived from EA's GPL-3.0 Zero Hour source) tuned for **BFME2 v1.06** (`4,238` object templates, `120` maps, authentic v1.06 Skirmish & LAN rules, deterministic lockstep). |
| **💾 Zero-Copy `BFME2WebFS` & OPFS** | Mounts your local 4 GB BFME2 folder directly into Emscripten's POSIX `/bfme2` via a Dedicated I/O Worker + `8 MiB SharedArrayBuffer`, with optional one-time OPFS persistent caching (`0` HTTP requests on reload) and lock-free / pre-opened WebKit `FileSystemSyncAccessHandle` support. |
| **🌐 Serverless WebRTC P2P Multiplayer** | Replaces UDP LAN sockets with unordered, zero-retransmit `RTCDataChannel`s over a virtual `10.77.0.N` LAN. Share a `?room=CODE` link, play through the original `LanLobby.apt`, and **survive accidental browser refreshes** via automatic **Live Rejoin** (`bfme2-sync` command journal catch-up). |
| **📱 Native iPadOS / Tablet Experience** | Full Apple WebKit (`Safari` & iPadOS `Chrome CriOS`) support, 2-finger pan & pinch-to-zoom, collapsible right-edge **Touch RTS Control Dock** (`Select / Order [Right-Click] / Camera / Attack-Move / Stop / Fortress / Zoom / Rotate / Menu`), and a native virtual-keyboard input bridge for nicknames & chat. |
| **🧙 Persistent Create-a-Hero** | Create, customize, and summon custom heroes in Skirmish & Multiplayer — saved persistently in the browser's IndexedDB (`IDBFS` at `/userfs`). |
| **⚡ WASM SIMD + Live Quality Switcher** | Compiled with **128-bit WebAssembly SIMD (`-msimd128`)** under strict IEEE-754 determinism (`SimFp.cmake`), 3-thread desktop W3D pose/cull parallelization, WebGL2 `2048² / 1024² 2-split` shadows, and an instant live **`Fast / Balanced / High`** switcher inside the room menu. |

---

## 📸 Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/media/ingame-elves-webgl2.jpg" alt="BFME2 WebGL2 3D Gameplay" width="100%" /><br/>
      <sub><b>Desktop WebGL2 Gameplay</b> — Evendim with full W3D lighting, house colors & Palantir HUD</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/media/ipad-touch-controls.jpg" alt="iPad Touch RTS Controls" width="100%" /><br/>
      <sub><b>iPad / Tablet Touch RTS Dock</b> — Select / Right-Click Order / 1-Finger Pan + 2-Finger Pinch-Zoom</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/media/multiplayer-webrtc-rejoin.jpg" alt="WebRTC P2P Multiplayer Live Rejoin" width="100%" /><br/>
      <sub><b>WebRTC P2P Multiplayer & Live Rejoin</b> — 300/300 frames bit-for-bit identical hash, 0 desync</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/media/ipad-fast-graphics.jpg" alt="Live Graphics Profile Switcher" width="100%" /><br/>
      <sub><b>Live Graphics Switcher</b> — Switch Fast (65% 3D) / Balanced (80%) / High (100%) mid-match</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/media/create-a-hero-idbfs.jpg" alt="Create-a-Hero In-Game" width="100%" /><br/>
      <sub><b>Create-a-Hero (IDBFS)</b> — Custom heroes persist across browser sessions and deploy in-game</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/media/tablet-virtual-keyboard.jpg" alt="Tablet Virtual Keyboard Bridge" width="100%" /><br/>
      <sub><b>Tablet Virtual Keyboard & Auto Unique Nicknames</b> — Zero duplicate-name LAN collisions</sub>
    </td>
  </tr>
</table>

---

## 🏗️ Architecture

```mermaid
flowchart LR
    subgraph Browser["Browser Tab (COOP / COEP Cross-Origin Isolated)"]
        UI["HTML5 Shell<br/>Room Chip · Live Gfx Switcher<br/>Touch RTS Dock · Virtual Keyboard"]
        FS["BFME2WebFS<br/>File System Access API / OPFS"]
        IOW["Dedicated I/O Worker<br/>8 MiB SharedArrayBuffer<br/>Pre-opened WebKit SyncAccessHandle"]
        WASM["Godot 4.7.2 WebGL2 + OpenBFME GDExtension<br/>Emscripten 4.0.10 · WASM SIMD (-msimd128)<br/>Deterministic Lockstep + 3-Thread W3D Pose/Cull"]
        IDB[("IndexedDB (IDBFS)<br/>Create-a-Hero Saves & Options")]
        RTC["BFME2Net (WebRTC)<br/>bfme2-udp (unordered, 0-retransmit)<br/>bfme2-sync (ordered Live Rejoin journal)"]
    end

    subgraph CF["Cloudflare Workers Free Tier ($0/mo)"]
        ASSETS["Static Assets (<=20 MiB chunks)<br/>COOP / COEP / CORP Headers<br/>SHA-256 Asset Versioning"]
        DO["SignalingRoom<br/>SQLite Durable Object<br/>Room Peer IP & SDP/ICE Exchange"]
    end

    FS --> IOW <-->|"Synchronous POSIX /bfme2"| WASM
    UI <--> WASM
    WASM <--> IDB
    WASM <--> RTC
    RTC <-->|"SDP / ICE + Public STUN"| DO
    RTC <-.->|"Direct P2P UDP DataChannel"| Peer["Remote Player Browser"]
    ASSETS -->|"WASM / PCK / Shell"| Browser
```

### Key Port Engineering Solutions
- **25 MiB Cloudflare Static Asset Limit (`BFME2WasmChunks`):** Automatically splits Godot's `40.4 MiB index.side.wasm` into `<= 20 MiB` chunks and reassembles them transparently in the browser (using single-buffer sequential assembly on iPadOS to halve peak RAM).
- **WebKit / iPadOS Synchronous I/O Deadlock Fix:** Apple WebKit proxies Worker `FileReaderSync`, async `getFileHandle()`, and sync `XMLHttpRequest` through the main thread, causing deadlocks under Emscripten synchronous reads. On WebKit (`Safari` / `CriOS`), `BFME2WebFS` pre-opens OPFS `FileSystemSyncAccessHandle`s and preloads `<= 256 KiB` loose files before Godot starts, making in-game reads 100% direct POSIX `pread()` with zero main-thread IPC.
- **Serverless Live Rejoin (`LanRejoinJournal`):** When a player refreshes their tab mid-match, the signaling server restores their virtual LAN IP (`10.77.0.N`) via `preferredNum + clientId`, and the reliable `bfme2-sync` DataChannel streams the deterministic command journal from live peers to catch up at high speed and seamlessly re-enter lockstep.

---

## 📊 Performance Benchmarks

Measured on 4-player **Evendim** (`--seed=3826 --opponents=3`, Apple Silicon Metal ANGLE WebGL2, `2388×1668` Retina viewport):

| Metric | Before Optimizations | After Optimizations (`-msimd128` + WebGL2 Tuning) | Gain |
|---|---|---|---|
| **Uncapped FPS (`vsync=off`)** | `90.2 – 128.6 FPS` (`High`) | **`145.4 – 167.2 FPS`** (`Fast`, `p50 5.77 ms`, `max 13.37 ms`) | **+30% – 85% FPS** |
| **1% Low FPS** | `4.9 – 35.5 FPS` | **`71.0 – 100.8 FPS`** | **2× – 3× smoother** |
| **First-5s `p95` Frame Time** | `602 ms` (iPad) / `408 ms` (Desktop) | **`44.5 ms`** (iPad) / **`35.9 ms`** (Desktop) | **11× – 13.5× lower** |
| **`hud_update_ms`** | `2.80 ms` (iPad) / `1.59 ms` (Desktop) | **`0.15 – 0.21 ms`** | **8× – 13× faster** |
| **`dyn_pose_ms` / `dyn_upload_ms`** | `0.30 ms` / `2.19 ms` | **`0.07 – 0.11 ms`** / **`0.12 – 0.22 ms`** | **3× – 10× faster** |
| **Desktop Map Load (`GAME load`)** | `14.41 s` | **`7.53 s`** | **48% faster** |
| **Multiplayer Lockstep (300 frames)** | — | **300/300 identical hashes · 0 desync · 1 ms P2P RTT** | **Bit-for-bit exact** |
| **2-Player Live Rejoin Catch-Up** | — | **85 frames caught up in 4.3 s · 0 desync** | **Verified** |

---

## 🚀 Quick Start

### Option 1: Play via Live Demo (Zero Setup)
1. Open **[https://bfme2-web.f4tih-bulbul.workers.dev](https://bfme2-web.f4tih-bulbul.workers.dev)** in Chrome, Edge, Safari, or iPadOS Chrome.
2. Click **"BFME2 v1.06 Klasörünü Seç..."** and select your local legal BFME2 v1.06 installation folder (nothing is uploaded; files stay on your disk).
3. For Multiplayer, click **Oda → Oda Oluştur** (top-right), share the `?room=CODE` link with friends, then open **Multiplayer → Network** in-game.

### Option 2: Run Locally
```bash
python3 tools/web_serve.py \
  --dir dist-web-release \
  --bfme2-dir /path/to/your/BFME2-1.06 \
  --port 8060
```
Open `http://127.0.0.1:8060` (serves COOP/COEP headers, HTTP 206 Range filesystem bridge, and local `/__bfme2_sig__` WebRTC signaling).

### Option 3: Self-Host for $0 on Cloudflare Workers (+ Custom Domain)
See [deploy/cloudflare/README.md](deploy/cloudflare/README.md) for full instructions:
```bash
python3 tools/package_web_release.py
cd deploy/cloudflare
npm install
npx wrangler login
npx wrangler deploy
```
> **Custom Domain:** In the Cloudflare Dashboard → *Workers & Pages → `bfme2-web` → Settings → Domains & Routes*, attach your custom domain (Cloudflare handles SSL/TLS automatically at $0). For symmetric NAT / 4G-5G mobile networks, optional free Cloudflare Realtime TURN credentials (1 TB/month free) can be added via `wrangler secret put`.

---

## 🌍 Browser & Device Support

| Platform | Browser | Status | Notes |
|---|---|---|---|
| **macOS / Windows / Linux** | Chrome / Edge / Brave | ✅ Full | Best performance; File System Access API + 3-thread W3D + 96 MiB LRU |
| **macOS** | Safari 17+ | ✅ Full | Pre-opened WebKit OPFS `SyncAccessHandle` + safe WASM instantiation |
| **iPadOS / iOS** | Chrome (`CriOS`) / Safari | ✅ Full | Auto `Fast` (65% 3D) profile, 4-worker pool, Touch RTS Dock, Virtual Keyboard |
| **Android** | Chrome | ✅ Full | Touch RTS Dock + Virtual Keyboard + OPFS |

---

## 🛠️ Build from Source

Requires **Emscripten 4.0.10**, **CMake + Ninja**, and **Godot 4.7.2** built with `platform=web target=template_release dlink_enabled=yes threads=yes`.

```bash
# 1. Activate Emscripten 4.0.10
source /path/to/emsdk/emsdk_env.sh

# 2. Build OpenBFME GDExtension (WASM SIDE_MODULE + pthreads + 128-bit SIMD)
emcmake cmake -S engine -B build-wasm-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DGODOTCPP_TARGET=template_release
cmake --build build-wasm-release --target openbfme -j

# 3. Export & package for Cloudflare Workers (<=20 MiB chunking + COOP/COEP _headers + audit)
python3 tools/package_web_release.py
```

---

## 📜 Scope & Roadmap

- ✅ **In Scope:** Skirmish, Serverless WebRTC P2P Multiplayer (with Live Rejoin), Create-a-Hero (persistent IDBFS), Desktop & iPadOS/Mobile touch controls.
- 🚫 **Out of Scope:** Single-player Campaign, War of the Ring, Bink (`.bik`) cinematics, legacy EA GameSpy servers.

---

## ⚖️ License & Legal Disclaimer

- Licensed under the **GNU General Public License v3.0** — see [LICENSE](LICENSE) and [NOTICE](NOTICE).
- Built upon [OpenBFME](https://github.com/Open-BFME/openbfme-godot) and Electronic Arts' GPL-3.0 open-source release of *Command & Conquer: Generals Zero Hour*.
- *The Lord of the Rings*, *The Battle for Middle-earth II*, and related marks are trademarks of Middle-earth Enterprises / Warner Bros. / Electronic Arts. This is an unofficial, non-commercial fan engineering project with no affiliation and **distributes no copyrighted game content**.
