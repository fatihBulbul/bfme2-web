// OpenBFME / BFME2-Web (Platform/Port Katmanı). GPL-3.0.
//
// Kişisel Cloudflare R2 bucket'ını HTTP 206 Range + CORS + Cross-Origin-Resource-Policy: cross-origin
// başlıklarıyla tarayıcıya (COEP: require-corp uyumlu) sunan hafif Worker şablonu.
//
// Kullanım:
//   Wrangler yapılandırmanızda `r2_buckets: [{ binding: "BFME2_BUCKET", bucket_name: "<bucket>" }]`
//   tanımlayıp deploy edin; çıkan https://<worker>.<hesap>.workers.dev adresini oyundaki
//   "Uzak URL'den Bağlan" kutusuna yapıştırın (veya ?data=https://...).

const CORS_HEADERS = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET, HEAD, OPTIONS',
  'Access-Control-Allow-Headers': 'Range, Content-Type',
  'Access-Control-Expose-Headers': 'Content-Range, Content-Length, Accept-Ranges, ETag',
  'Access-Control-Max-Age': '86400',
  'Cross-Origin-Resource-Policy': 'cross-origin',
};

function parseRange(header, totalSize) {
  if (!header) return null;
  const m = /^bytes=(\d*)-(\d*)$/i.exec(header.trim());
  if (!m) return { invalid: true };
  const startStr = m[1];
  const endStr = m[2];
  if (startStr === '' && endStr === '') return { invalid: true };
  let start;
  let end;
  if (startStr === '') {
    const suffix = Number(endStr);
    if (!Number.isFinite(suffix) || suffix <= 0) return { invalid: true };
    start = Math.max(0, totalSize - suffix);
    end = totalSize - 1;
  } else {
    start = Number(startStr);
    end = endStr === '' ? totalSize - 1 : Number(endStr);
  }
  if (!Number.isFinite(start) || !Number.isFinite(end) || start < 0 || start >= totalSize || start > end) {
    return { invalid: true };
  }
  end = Math.min(end, totalSize - 1);
  return { start, end, length: end - start + 1 };
}

export default {
  async fetch(request, env, ctx) {
    if (request.method === 'OPTIONS') {
      return new Response(null, { status: 204, headers: CORS_HEADERS });
    }
    if (request.method !== 'GET' && request.method !== 'HEAD') {
      return new Response('Method Not Allowed', { status: 405, headers: CORS_HEADERS });
    }

    const url = new URL(request.url);
    const rawPath = url.pathname.replace(/^\/+/, '');
    if (!rawPath) {
      return new Response(JSON.stringify({ ok: true, service: 'bfme2-r2-proxy', chunkGet: true }), {
        status: 200,
        headers: { 'Content-Type': 'application/json', ...CORS_HEADERS },
      });
    }

    // Preflight-free GET slice endpoint: GET /__r/<offset>/<length>/<key>
    // Avoids CORS OPTIONS preflight (no Range header) and caches slices in Cloudflare Edge POP (caches.default).
    if (request.method === 'GET' && rawPath.startsWith('__r/')) {
      const m = /^__r\/(\d+)\/(\d+)\/(.+)$/.exec(rawPath);
      if (!m) return new Response('Bad Slice Path', { status: 400, headers: CORS_HEADERS });
      const offset = Number(m[1]);
      const length = Number(m[2]);
      if (!Number.isFinite(offset) || !Number.isFinite(length) || offset < 0 || length <= 0 || length > 8 * 1024 * 1024) {
        return new Response('Invalid Slice Bounds', { status: 400, headers: CORS_HEADERS });
      }
      let sliceKey;
      try {
        sliceKey = decodeURIComponent(m[3]);
      } catch (_) {
        return new Response('Bad Request', { status: 400, headers: CORS_HEADERS });
      }
      const cache = typeof caches !== 'undefined' ? caches.default : null;
      const cacheKey = cache ? new Request(url.toString(), { method: 'GET' }) : null;
      if (cache && cacheKey) {
        const cached = await cache.match(cacheKey);
        if (cached) {
          const h = new Headers(cached.headers);
          for (const [k, v] of Object.entries(CORS_HEADERS)) h.set(k, v);
          h.set('X-BFME2-Cache', 'HIT');
          return new Response(cached.body, { status: 200, headers: h });
        }
      }
      const obj = await env.BFME2_BUCKET.get(sliceKey, { range: { offset, length } });
      if (!obj || !obj.body) return new Response('Not Found', { status: 404, headers: CORS_HEADERS });
      const actualLen = Math.max(0, Math.min(length, obj.size - offset));
      const headers = new Headers(CORS_HEADERS);
      headers.set('Content-Type', 'application/octet-stream');
      headers.set('Content-Length', String(actualLen));
      headers.set('Cache-Control', 'public, max-age=31536000, immutable');
      headers.set('X-BFME2-Cache', 'MISS');
      if (obj.httpEtag) headers.set('ETag', obj.httpEtag);
      if (cache && cacheKey && actualLen <= 8 * 1024 * 1024) {
        const [toClient, toCache] = obj.body.tee();
        ctx.waitUntil(cache.put(cacheKey, new Response(toCache, { status: 200, headers })));
        return new Response(toClient, { status: 200, headers });
      }
      return new Response(obj.body, { status: 200, headers });
    }

    let key;
    try {
      key = decodeURIComponent(rawPath);
    } catch (_) {
      return new Response('Bad Request', { status: 400, headers: CORS_HEADERS });
    }

    const rangeHeader = request.headers.get('Range');
    const cache = typeof caches !== 'undefined' ? caches.default : null;

    if (request.method === 'HEAD') {
      const headObj = await env.BFME2_BUCKET.head(key);
      if (!headObj) return new Response('Not Found', { status: 404, headers: CORS_HEADERS });
      const headers = new Headers(CORS_HEADERS);
      headers.set('Accept-Ranges', 'bytes');
      headers.set('Content-Length', String(headObj.size));
      headers.set('Content-Type', key.endsWith('.json') ? 'application/json' : 'application/octet-stream');
      headers.set('Cache-Control', key === 'manifest.json' ? 'public, max-age=60' : 'public, max-age=31536000, immutable');
      if (headObj.httpEtag) headers.set('ETag', headObj.httpEtag);
      return new Response(null, { status: 200, headers });
    }

    if (rangeHeader) {
      // Edge-cache each Range slice at the nearest Cloudflare POP (stored as 200 in caches.default, returned as 206).
      let cacheKey = null;
      if (cache && key !== 'manifest.json') {
        cacheKey = new Request(`${url.origin}${url.pathname}?__r=${encodeURIComponent(rangeHeader.trim())}`, { method: 'GET' });
        const cached = await cache.match(cacheKey);
        if (cached) {
          const h = new Headers(cached.headers);
          for (const [k, v] of Object.entries(CORS_HEADERS)) h.set(k, v);
          return new Response(cached.body, { status: 206, headers: h });
        }
      }

      const obj = await env.BFME2_BUCKET.get(key, { range: request.headers });
      if (!obj) return new Response('Not Found', { status: 404, headers: CORS_HEADERS });
      const totalSize = obj.size;
      const parsed = parseRange(rangeHeader, totalSize);
      if (!parsed || parsed.invalid) {
        const headers = new Headers(CORS_HEADERS);
        headers.set('Content-Range', `bytes */${totalSize}`);
        return new Response('Range Not Satisfiable', { status: 416, headers });
      }
      const headers = new Headers(CORS_HEADERS);
      headers.set('Accept-Ranges', 'bytes');
      headers.set('Content-Type', key.endsWith('.json') ? 'application/json' : 'application/octet-stream');
      headers.set('Content-Range', `bytes ${parsed.start}-${parsed.end}/${totalSize}`);
      headers.set('Content-Length', String(parsed.length));
      headers.set('Cache-Control', key === 'manifest.json' ? 'public, max-age=60' : 'public, max-age=31536000, immutable');
      if (obj.httpEtag) headers.set('ETag', obj.httpEtag);

      if (cacheKey && parsed.length <= 8 * 1024 * 1024 && obj.body) {
        const [toClient, toCache] = obj.body.tee();
        const cacheResp = new Response(toCache, { status: 200, headers });
        ctx.waitUntil(cache.put(cacheKey, cacheResp));
        return new Response(toClient, { status: 206, headers });
      }
      return new Response(obj.body, { status: 206, headers });
    }

    const obj = await env.BFME2_BUCKET.get(key);
    if (!obj || !obj.body) {
      return new Response('Not Found', { status: 404, headers: CORS_HEADERS });
    }
    const headers = new Headers(CORS_HEADERS);
    headers.set('Accept-Ranges', 'bytes');
    headers.set('Content-Type', key.endsWith('.json') ? 'application/json' : 'application/octet-stream');
    headers.set('Content-Length', String(obj.size));
    headers.set('Cache-Control', key === 'manifest.json' ? 'public, max-age=60' : 'public, max-age=31536000, immutable');
    if (obj.httpEtag) headers.set('ETag', obj.httpEtag);
    return new Response(obj.body, { status: 200, headers });
  },
};
