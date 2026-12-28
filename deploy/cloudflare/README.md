# BFME2 v1.06 Web — Ücretsiz Cloudflare Dağıtım Paketi

Bu klasör, **BFME2 v1.06 WebAssembly + WebRTC** tarayıcı sürümünü **$0 / ay (Cloudflare Workers Free Plan)** ile internete açmak için gereken dağıtım yapılandırmasını içerir.

## Mimari ve Maliyet ($0)
- **Statik oyun dosyaları (`dist-web-release/`):** Cloudflare Workers Static Assets (veya Cloudflare Pages) üzerinden **ücretsiz ve sınırsız trafikle** sunulur. Telifli `.big` oyun dosyaları **asla** sunucuya yüklenmez; her oyuncu kendi bilgisayarındaki orijinal BFME2 v1.06 klasörünü tarayıcıdan yerel olarak seçer (sıfır-kopya `BFME2WebFS`).
- **WebRTC Signaling (`/__bfme2_sig__/*`):** Yalnızca oda eşleştirme sırasındaki birkaç küçük SDP/ICE JSON mesajı **Cloudflare Workers + SQLite Durable Object** (`SignalingRoom`) üzerinden geçer. Statik dosyalar `run_worker_first: ["/__bfme2_sig__/*"]` sayesinde Worker kotasından **düşmez**.
- **Oyun trafiği (P2P):** Maçtaki tüm lockstep UDP datagramları doğrudan oyuncuların tarayıcıları arasında **WebRTC DataChannel** (`ordered: false, maxRetransmits: 0`) üzerinden akar.
- **NAT aşımı (STUN + opsiyonel ücretsiz TURN):** Varsayılan olarak ücretsiz Cloudflare ve Google STUN sunucuları kullanılır. Mobil veri / CGNAT (Symmetric NAT) oyuncuları için isteğe bağlı **Cloudflare Realtime TURN (1.000 GB/ay ücretsiz)** iki secret eklenerek açılabilir.

## 1. Release paketini üret ve denetle (25 MiB + telif kontrolü)
Depo kökünden:
```zsh
python3 bfme2-web/tools/package_web_release.py
```

## 2. Kurulum ve tek komutla internete dağıtım (önerilen: Tek-Origin Workers + Assets)
```zsh
cd bfme2-web/deploy/cloudflare
npm install
npm run login      # Cloudflare hesabına giriş (ilk seferde)
npm run deploy     # https://bfme2-web.<hesap>.workers.dev adresine yayınlar
```
Yayınlanan bağlantıyı arkadaşınızla paylaşın:
1. İki oyuncu da tarayıcıda siteyi açar ve kendi orijinal BFME2 v1.06 klasörünü seçer.
2. Host oyuncu sağ üstteki **Oda** çipinden **Oda Oluştur** → **Bağlantıyı Kopyala** der ve `?room=KOD` linkini arkadaşına gönderir.
3. Panelde *"Doğrudan P2P (STUN)"* bağlantısı açılınca iki oyuncu da oyunun orijinal **Çok Oyunculu → Ağ (LAN)** ekranından maç kurup katılır.

## 3. Yerel Cloudflare Workers + Durable Object testi
```zsh
cd bfme2-web/deploy/cloudflare
npm run dev        # http://127.0.0.1:8787
```

## 4. Opsiyonel: Katı NAT / Mobil CGNAT için Kredi Kartsız ($0 Garantili) Ücretsiz TURN
Varsayılan ücretsiz STUN sunucuları ev Wi-Fi / kablolu bağlantılarda doğrudan P2P kurar. İki oyuncu da katı CGNAT / mobil ağ arkasındaysa **fatura riski olmadan ($0 garantili)** aşağıdaki iki seçenekten birini ekleyebilirsiniz:

### Seçenek A (Önerilen): Metered.ca Ücretsiz TURN (20 GB/ay, kredi kartı yok, sert limitli)
Metered.ca ücretsiz hesabı kredi kartı istemez ve 20 GB dolunca otomatik durur (asla fatura çıkmaz):
```zsh
cd bfme2-web/deploy/cloudflare
npx wrangler secret put METERED_TURN_DOMAIN   # ör. mygame.metered.live
npx wrangler secret put METERED_TURN_API_KEY
```

### Seçenek B: Kendi coturn / Özel TURN Sunucunuz
```zsh
cd bfme2-web/deploy/cloudflare
npx wrangler secret put CUSTOM_TURN_URLS       # ör. turn:turn.example.com:3478,turns:turn.example.com:5349
npx wrangler secret put CUSTOM_TURN_USERNAME
npx wrangler secret put CUSTOM_TURN_CREDENTIAL
```

> **Not (Cloudflare Realtime TURN):** Worker `CF_TURN_TOKEN_ID` + `CF_TURN_API_TOKEN` anahtarlarını da destekler (1 TB/ay ücretsiz), ancak Cloudflare TURN'de sert kota limiti yoktur ve 1 TB aşımında `$0.05/GB` faturalandırılır. `$0` garanti için Seçenek A veya B önerilir.

## 5. Kendi Cloudflare R2 Bucket'ınızla Dışarıdan Oynama (Uzak URL — 10 GB Ücretsiz, $0 Egress)
Orijinal `.big` dosyalarınızı yanınızda taşımadan her bilgisayardan oynamak için kendi kişisel Cloudflare R2 bucket'ınızı kullanabilirsiniz:
1. Salt-okunur BFME2 v1.06 klasörünüzden `manifest.json` ve `r2-cors.json` üretin:
   ```zsh
   python3 bfme2-web/tools/make_remote_manifest.py \
     --bfme2-dir data-source/bfme2-106 \
     --out-manifest /tmp/bfme2-r2/manifest.json \
     --out-cors /tmp/bfme2-r2/r2-cors.json
   ```
2. Cloudflare Dashboard → **R2 Object Storage** içinde yeni bir bucket açın (ilk **10 GB ücretsiz**, çıkış trafiği **$0**):
   - Bucket **Settings → Public Development URL** (veya kendi özel domain'iniz) açın.
   - Bucket **Settings → CORS Policy** bölümüne `/tmp/bfme2-r2/r2-cors.json` içeriğini yapıştırın (`AllowedHeaders: ["Range"]`, `ExposeHeaders: ["Content-Range", "Content-Length", "Accept-Ranges"]`).
3. Orijinal BFME2 v1.06 klasörünüzün içeriğini (klasör yapısını koruyarak) ve `/tmp/bfme2-r2/manifest.json` dosyasını bucket köküne yükleyin (ör. `rclone copy` ile).
4. Oyunu açtığınızda **"Uzak URL'den Bağlan"** kutusuna `https://pub-xxxx.r2.dev` adresini yapıştırın (veya doğrudan `https://bfme2-web.<hesap>.workers.dev/?data=https://pub-xxxx.r2.dev` kısayolunu kullanın).
   - *Not:* İlk açılışta 3.5 GB arşiv doğrulaması yapılır ve MD5 önbelleği tarayıcının IndexedDB'sine kaydedilir; sonraki açılışlarda yeniden indirme yapmadan saniyeler içinde açılır.

## 6. Alternatif: Ayrı Cloudflare Pages + Ayrı Signaling Worker
İsterseniz statik dosyaları Cloudflare Pages'e, signaling'i ayrı Worker'a kurabilirsiniz:
```zsh
cd bfme2-web/deploy/cloudflare
npm run deploy:signaling
# Çıkan Worker URL'ini release paketine yazın:
python3 ../../tools/package_web_release.py --skip-export \
  --signaling-url "https://bfme2-signaling.<hesap>.workers.dev/__bfme2_sig__"
npm run deploy:pages
```

## Anonim hata raporu / Anonymous error reports
`wrangler.jsonc` içindeki `d1_databases` kaydı `bfme2online.com` hesabına aittir. Kendi hesabınızda ya bu kaydı, `ratelimits` ve `triggers` bölümlerini silin (rapor uç noktası 404 döner, oyun etkilenmez) ya da kendi tablonuzu kurun:
```bash
npx wrangler d1 create bfme2-reports                       # çıkan database_id değerini wrangler.jsonc'ye yazın
npx wrangler d1 migrations apply bfme2-reports --remote
```
Sayfa raporu yalnızca `bfme2online.com` adresinde gönderir (`godot/web/shell.html`, `BFME2Report`).

*Self-hosting: the `d1_databases` entry belongs to the `bfme2online.com` account. Remove it together with `ratelimits` and `triggers`, or create your own database with the two commands above. The page sends reports only on `bfme2online.com`.*
