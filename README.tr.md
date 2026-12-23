<div align="center">

# ⚔️ BFME2 Web

### *The Lord of the Rings: The Battle for Middle-earth II* (v1.06) — Tarayıcı Portu

**WebAssembly SIMD · WebGL2 · Sunucusuz WebRTC P2P Çok Oyunculu · iPadOS & Masaüstü**

[![Canlı Demo](https://img.shields.io/badge/▶_Canlı_Demo_Aç-Cloudflare_Workers-d4af37?style=for-the-badge)](https://bfme2-web.f4tih-bulbul.workers.dev)
[![Lisans: GPL-3.0](https://img.shields.io/badge/Lisans-GPL--3.0-2ea44f?style=for-the-badge)](LICENSE)
[![WebAssembly SIMD](https://img.shields.io/badge/WebAssembly-SIMD_128--bit-654ff0?style=for-the-badge&logo=webassembly&logoColor=white)](#performans-ölçümleri)

🇬🇧 **[English (README.md)](README.md)** · 🇹🇷 **Türkçe**

<br/>

<img src="docs/media/hero-mainmenu.jpg" alt="BFME2 Web Ana Menü" width="90%" />

</div>

---

> [!IMPORTANT]
> **Kendi Yasal Kopyanla Oyna:** Bu depo hiçbir telifli oyun dosyası (`.big` arşivi, ses, doku, harita veya çalıştırılabilir ikili) **içermez**. Oynamak için kendi yasal **BFME2 v1.06** kurulum klasörünü tarayıcıdan seçmen yeterlidir; dosyalar hiçbir sunucuya yüklenmez, doğrudan kendi diskinden okunur.

---

## ✨ Öne Çıkan Özellikler

- **🎯 Orijinal BFME2 v1.06 Sadakati:** [OpenBFME](https://github.com/Open-BFME/openbfme-godot) (GPL-3.0 SAGE motoru) üzerinde **BFME2 v1.06** kuralları (`4.238` nesne şablonu, `120` harita, orijinal Skirmish & LAN kuralları, deterministik lockstep).
- **💾 Sıfır-Kopya `BFME2WebFS` & OPFS:** 4 GB'lık oyun klasörünü RAM'e kopyalamadan Dedicated I/O Worker + `8 MiB SharedArrayBuffer` üzerinden anlık okur; uzak OPFS önbellek modunda tek seferlik indirme sonrası **0 HTTP isteğiyle** SSD hızında açılır.
- **🌐 Sunucusuz WebRTC P2P Çok Oyunculu + Canlı Devam (Live Rejoin):** Orijinal `LanLobby.apt` üzerinden `10.77.0.N` sanal LAN ile doğrudan P2P maç! Maç ortasında tarayıcı yanlışlıkla yenilense bile `bfme2-sync` komut günlüğüyle kaldığı kareden oyuna geri bağlanır (0 desync).
- **📱 iPadOS / Tablet Desteği:** Apple WebKit (`Safari` & iPadOS `Chrome CriOS`) uyumu, 2 parmak harita kaydırma & yakınlaştırma, sağ kenarda gizlenebilir **Dokunmatik RTS Kontrol Paneli** (`Seç / Emir [Sağ Tık] / Kamera / Saldır / Dur / Kale / + − / ↺ / Menü`) ve takma ad/sohbet için **Sanal Klavye** köprüsü.
- **🧙 Kalıcı Create-a-Hero:** Oluşturduğun kahramanlar tarayıcının IndexedDB (`IDBFS`) alanında kalıcı saklanır ve Skirmish / Multiplayer maçlarında oyuna çağrılır.
- **⚡ WASM SIMD (`-msimd128`) + Canlı Grafik Seçici:** 128-bit WebAssembly SIMD, masaüstünde 3-thread W3D animasyon/cull paralelleştirme, WebGL2 `2048² / 1024² 2-split` gölge haritası ve sağ üstteki oda menüsünden maç ortasında anlık **`Akıcı / Dengeli / Yüksek`** geçişi.

---

## 📊 Performans Ölçümleri (4 Oyunculu Evendim, `2388×1668` Metal WebGL2)

| Ölçüm | Optimizasyon Öncesi | Optimizasyon Sonrası | Kazanç |
|---|---|---|---|
| **Sınırsız FPS (`vsync=off`)** | `90.2 – 128.6 FPS` (`Yüksek`) | **`145.4 – 167.2 FPS`** (`Akıcı`, `p50 5.77 ms`) | **+%30 – 85 FPS** |
| **1% Low FPS** | `4.9 – 35.5 FPS` | **`71.0 – 100.8 FPS`** | **2× – 3× akıcılık** |
| **İlk 5 sn `p95` Frame Süresi** | `602 ms` (iPad) / `408 ms` (PC) | **`44.5 ms`** (iPad) / **`35.9 ms`** (PC) | **11× – 13.5× düşüş** |
| **Masaüstü Harita Yükleme** | `14.41 sn` | **`7.53 sn`** | **%48 hızlı** |
| **Çok Oyunculu (300 kare)** | — | **300/300 özdeş hash · 0 desync · 1 ms P2P RTT** | **Birebir deterministik** |

---

## 🚀 Hızlı Başlangıç

### 1. Canlı Demo ile Hemen Oyna
1. **[https://bfme2-web.f4tih-bulbul.workers.dev](https://bfme2-web.f4tih-bulbul.workers.dev)** adresini aç.
2. **"BFME2 v1.06 Klasörünü Seç..."** düğmesine basıp bilgisayarındaki yasal BFME2 v1.06 kurulum klasörünü göster.
3. Arkadaşınla oynamak için sağ üstten **Oda → Oda Oluştur** deyip `?room=KOD` bağlantısını paylaş, oyunda **Çok Oyunculu → Ağ (LAN)** lobisine gir.

### 2. Kendi Cloudflare Hesabına $0 Maliyetle Yayınla (+ Özel Domain)
```bash
python3 tools/package_web_release.py
cd deploy/cloudflare
npm install
npx wrangler login
npx wrangler deploy
```
Cloudflare Dashboard → *Workers & Pages → `bfme2-web` → Settings → Domains & Routes* ekranından kendi özel domainini tek tıkla ekleyebilirsin (SSL/TLS ücretsiz otomatik kurulur). Ayrıntılar için [deploy/cloudflare/README.md](deploy/cloudflare/README.md) dosyasına bak.

---

## ⚖️ Lisans ve Telif Beyanı

- **GNU General Public License v3.0** ([LICENSE](LICENSE), [NOTICE](NOTICE)).
- [OpenBFME](https://github.com/Open-BFME/openbfme-godot) ve EA'nin GPL-3.0 ile açık kaynak yaptığı *Command & Conquer: Generals Zero Hour* tabanı üzerine inşa edilmiştir.
- Hiçbir telifli BFME2 oyun dosyası barındırılmaz veya dağıtılmaz.
