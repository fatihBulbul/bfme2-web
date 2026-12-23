<div align="center">

# ⚔️ BFME2 Web

### *The Lord of the Rings: The Battle for Middle-earth II* (v1.06) — Tarayıcı Portu

**WebAssembly SIMD · WebGL2 · Sunucusuz WebRTC P2P Çok Oyunculu · iPadOS & Masaüstü**

[![Canlı Demo](https://img.shields.io/badge/▶_Canlı_Oyna-bfme2online.com-d4af37?style=for-the-badge)](https://bfme2online.com)
[![Lisans: GPL-3.0](https://img.shields.io/badge/Lisans-GPL--3.0-2ea44f?style=for-the-badge)](LICENSE)
[![WebAssembly SIMD](https://img.shields.io/badge/WebAssembly-SIMD_128--bit-654ff0?style=for-the-badge&logo=webassembly&logoColor=white)](#performans-ölçümleri)

🇬🇧 **[English (README.md)](README.md)** · 🇹🇷 **Türkçe**

<br/>

<img src="docs/media/gameplay-demo.gif" alt="BFME2 Web Tarayıcıda Canlı WebGL2 Oynanış" width="90%" />

</div>

---

> [!IMPORTANT]
> **Kendi Yasal Kopyanla Oyna:** Bu depo hiçbir telifli oyun dosyası (`.big` arşivi, ses, doku, harita veya çalıştırılabilir ikili) **içermez**. Oynamak için kendi yasal **BFME2 v1.06** kurulum klasörünü tarayıcıdan seçmen yeterlidir; dosyalar hiçbir sunucuya yüklenmez, doğrudan kendi diskinden okunur.

---

## ✨ Öne Çıkan Özellikler

- **🎯 Orijinal BFME2 v1.06 Sadakati:** [OpenBFME](https://github.com/Open-BFME/openbfme-godot) (GPL-3.0 SAGE motoru) üzerinde **BFME2 v1.06** kuralları (`4.238` nesne şablonu, `120` harita, orijinal Skirmish & LAN kuralları, ikili dosyadan doğrulanmış BFME2 v1.06 AI kahraman/ekonomi kuralları, deterministik lockstep).
- **💾 Sıfır-Kopya `BFME2WebFS` & OPFS:** 4 GB'lık oyun klasörünü RAM'e kopyalamadan Dedicated I/O Worker + `8 MiB SharedArrayBuffer` üzerinden anlık okur; uzak OPFS önbellek modunda tek seferlik indirme sonrası **0 HTTP isteğiyle** SSD hızında açılır.
- **🌐 Sunucusuz WebRTC P2P Çok Oyunculu + Canlı Devam (Live Rejoin):** Orijinal `LanLobby.apt` lobisine girildiğinde oda kurma vurgulanır, **tek tıkla `🔗 Davet Kopyala`** ve canlı ping (`ms`) görünür; isteğe bağlı **kredi kartsız / $0 sert limitli TURN** (Metered.ca 20 GB/ay veya kendi coturn sunucun) desteklenir. Maç ortasında sayfa yenilense bile `bfme2-sync` ile kaldığı kareden geri bağlanır (0 desync).
- **📱 PWA Tam Ekran & iPadOS / Tablet Desteği:** Kurulabilir **PWA (`manifest.webmanifest`)** ile iPadOS, Android ve Masaüstünde adres çubuksuz tam ekran uygulama modu, tek tıkla tarayıcı tam ekran (`⛶`), 2 parmak harita kaydırma & yakınlaştırma, sağ kenarda gizlenebilir **Dokunmatik RTS Kontrol Paneli** ve **Sanal Klavye** köprüsü.
- **🧙 Kalıcı Create-a-Hero & Orijinal Yetenek Açıklamaları:** Kahraman oluşturma ekranında güç/Palantir yeteneklerinin üzerine gelince orijinal BFME2 v1.06 açıklamaları görünür; oluşturulan kahramanlar tarayıcının IndexedDB (`IDBFS`) alanında kalıcı saklanır.
- **🌍 İsteğe Bağlı Türkçe Oyun Dili & `.str`/`.csf` Yama Yükleyici:** Varsayılan olarak %100 orijinal İngilizce gelir; sağ üst menüden tek tıkla **Türkçe (`TR`) arayüz paketini** (Unicode `SystemFont` yedeğiyle pürüzsüz `ğ, ş, ı, İ, ö, ü, ç` desteği) açabilir veya kendi `.str` / `.csf` topluluk Türkçe yamanızı doğrudan yükleyebilirsiniz.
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
1. **[https://bfme2online.com](https://bfme2online.com)** adresini aç.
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

## 🙏 Kaynaklar ve Teşekkür (Credits)

Bu tarayıcı portu aşağıdaki değerli açık kaynak ve tersine mühendislik projelerinin üzerine inşa edilmiştir:

- **[OpenBFME](https://github.com/Open-BFME/openbfme-godot)** (`GPL-3.0`) — Bu WebAssembly/WebGL2 portunun temelini oluşturan çekirdek C++/Godot SAGE oyun motoru (APT arayüzü, W3D çizimi, deterministik Skirmish AI, lockstep ağ katmanı ve Create-a-Hero).
- **Electronic Arts** — *Command & Conquer: Generals Zero Hour* SAGE motorunun kaynak kodunu **GPL-3.0** lisansı altında topluluğa açtığı için.
- **BFME2-Rebuild / Open-BFME-2 Katkıcıları** — BFME2 v1.06 kurallarının (AI kahraman/ekonomi kuralları, Skirmish/LAN kuralları, Create-a-Hero yetenek açıklamaları) birebir doğrulanmasını sağlayan ikili inceleme ve referans çalışmaları için.
- **[Godot Engine](https://godotengine.org/) (4.7.2) & [Emscripten](https://emscripten.org/) (4.0.10)** — WebGL2, GDExtension `SIDE_MODULE`, pthreads ve 128-bit WebAssembly SIMD araç zinciri için.
- **[Cloudflare Workers](https://workers.cloudflare.com/) & SQLite Durable Objects** — Sıfır maliyetli sunucusuz WebRTC sinyalizasyonu ve statik WASM barındırma mimarisi için.

---

## ⚖️ Lisans ve Telif Beyanı

- **GNU General Public License v3.0** ([LICENSE](LICENSE), [NOTICE](NOTICE)).
- [OpenBFME](https://github.com/Open-BFME/openbfme-godot) ve EA'nin GPL-3.0 ile açık kaynak yaptığı *Command & Conquer: Generals Zero Hour* tabanı üzerine inşa edilmiştir.
- Hiçbir telifli BFME2 oyun dosyası barındırılmaz veya dağıtılmaz.
