// OpenBFME / BFME2-Web (Faz 4 & 6 — Platform/Port Katmanı). GPL-3.0.
//
// Ücretsiz / minimal maliyetli Cloudflare Workers + SQLite Durable Object (+ opsiyonel Static Assets)
// WebRTC signaling ve dinamik ICE/STUN/(opsiyonel 1 TB/ay ücretsiz Cloudflare Calls TURN) sunucusu.
//
// Oyun verisi (lockstep UDP datagramları) buradan ASLA geçmez; yalnızca oda eşleştirme sırasında
// birkaç küçük SDP/ICE JSON mesajı iletilir (Cloudflare Workers Free: 100.000 istek/gün;
// Static Assets istekleri bu kotadan DÜŞMEZ ve sınırsızdır).
//
// Protokol, yerel geliştirme sunucusundaki (bfme2-web/tools/web_serve.py) /__bfme2_sig__/* ile birebir aynıdır:
//   GET  /__bfme2_sig__/health -> { ok, service, version, turnEnabled, ts }
//   GET  /__bfme2_sig__/ice    -> { ok, turnEnabled, iceServers: [...] }
//   POST /__bfme2_sig__/join   { room } -> { ok, room, peerId, peerNum, peers: [{ peerId, peerNum }] }
//   POST /__bfme2_sig__/signal { room, peerId, to, type, payload } -> { ok }
//   GET  /__bfme2_sig__/poll?room=CODE&peerId=ID -> { ok, messages: [...] }
//   POST /__bfme2_sig__/leave  { room, peerId } -> { ok }
//   POST /__bfme2_sig__/report anonim hata raporu -> { ok } (yalnızca Cloudflare'de: error_report.js)

import { deleteOldReports, handleReport } from './error_report.js';

const CORS_HEADERS = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET, POST, OPTIONS',
  'Access-Control-Allow-Headers': 'Content-Type',
  'Cross-Origin-Resource-Policy': 'cross-origin',
  'Cache-Control': 'no-store',
};

const DEFAULT_STUN_SERVERS = [
  {
    urls: [
      'stun:stun.cloudflare.com:3478',
      'stun:stun.l.google.com:19302',
      'stun:stun1.l.google.com:19302',
    ],
  },
];

const ROOM_RE = /^[A-Z0-9_-]{2,24}$/;
const MAX_PEERS_PER_ROOM = 16;
const MAX_INBOX_PER_PEER = 256;
const PEER_TTL_MS = 300_000;

function jsonResp(data, status = 200) {
  return new Response(JSON.stringify(data), {
    status,
    headers: { 'Content-Type': 'application/json', ...CORS_HEADERS },
  });
}

async function readJsonSafe(request) {
  try {
    const body = await request.json();
    return body && typeof body === 'object' ? body : null;
  } catch (_) {
    return null;
  }
}

function detectTurnProvider(env) {
  if (!env) return 'none';
  if (env.METERED_TURN_DOMAIN && env.METERED_TURN_API_KEY) return 'metered';
  if (env.CUSTOM_TURN_URLS && env.CUSTOM_TURN_USERNAME && env.CUSTOM_TURN_CREDENTIAL) return 'custom';
  if (env.CUSTOM_ICE_SERVERS_JSON) return 'custom';
  if (env.CF_TURN_TOKEN_ID && env.CF_TURN_API_TOKEN) return 'cloudflare';
  return 'none';
}

async function buildIceConfig(env) {
  const iceServers = DEFAULT_STUN_SERVERS.map((s) => ({ urls: [...s.urls] }));
  let turnEnabled = false;
  let turnFallback = false;
  let turnProvider = 'none';

  // Önerilen ($0 garantili, kredi kartsız, 20 GB/ay sert limitli ücretsiz TURN): Metered.ca
  // `wrangler secret put METERED_TURN_DOMAIN` (ör. mygame.metered.live)
  // `wrangler secret put METERED_TURN_API_KEY`
  if (env && env.METERED_TURN_DOMAIN && env.METERED_TURN_API_KEY) {
    try {
      const domain = String(env.METERED_TURN_DOMAIN).trim().replace(/^https?:\/\//i, '').replace(/\/+$/, '');
      const resp = await fetch(
        `https://${domain}/api/v1/turn/credentials?apiKey=${encodeURIComponent(env.METERED_TURN_API_KEY)}`,
        { method: 'GET' }
      );
      if (resp.ok) {
        const list = await resp.json();
        if (Array.isArray(list) && list.length > 0) {
          iceServers.unshift(...list);
          turnEnabled = true;
          turnProvider = 'metered';
        }
      } else {
        turnFallback = true;
      }
    } catch (_) {
      turnFallback = true;
    }
  }

  // Opsiyonel: Kendi coturn / statik TURN sunucunuz (kredi kartsız / sabit maliyetli)
  // `wrangler secret put CUSTOM_TURN_URLS` (virgülle ayrılmış: turn:host:3478,turns:host:5349)
  // `wrangler secret put CUSTOM_TURN_USERNAME` ve `CUSTOM_TURN_CREDENTIAL`
  if (env && env.CUSTOM_TURN_URLS && env.CUSTOM_TURN_USERNAME && env.CUSTOM_TURN_CREDENTIAL) {
    const urls = String(env.CUSTOM_TURN_URLS)
      .split(',')
      .map((s) => s.trim())
      .filter(Boolean);
    if (urls.length > 0) {
      iceServers.push({
        urls,
        username: String(env.CUSTOM_TURN_USERNAME),
        credential: String(env.CUSTOM_TURN_CREDENTIAL),
      });
      turnEnabled = true;
      if (turnProvider === 'none') turnProvider = 'custom';
    }
  }

  // Opsiyonel: Özel coturn / dış TURN JSON dizisi (`wrangler secret put CUSTOM_ICE_SERVERS_JSON`)
  if (env && env.CUSTOM_ICE_SERVERS_JSON) {
    try {
      const parsed = JSON.parse(env.CUSTOM_ICE_SERVERS_JSON);
      if (Array.isArray(parsed) && parsed.length > 0) {
        iceServers.push(...parsed);
        turnEnabled = true;
        if (turnProvider === 'none') turnProvider = 'custom';
      }
    } catch (_) {}
  }

  // Opsiyonel (DIKKAT: 1 TB/ay ücretsiz kotayı aşarsa Cloudflare otomatik $0.05/GB faturalandırır,
  // sert limit yoktur — yalnızca bunu bilinçli olarak etkinleştiren operatörler için):
  if (!turnEnabled && env && env.CF_TURN_TOKEN_ID && env.CF_TURN_API_TOKEN) {
    try {
      const ttl = Math.min(86400, Math.max(300, Number(env.CF_TURN_TTL || 14400)));
      const resp = await fetch(
        `https://rtc.live.cloudflare.com/v1/turn/keys/${encodeURIComponent(env.CF_TURN_TOKEN_ID)}/credentials/generate-ice-servers`,
        {
          method: 'POST',
          headers: {
            Authorization: `Bearer ${env.CF_TURN_API_TOKEN}`,
            'Content-Type': 'application/json',
          },
          body: JSON.stringify({ ttl }),
        }
      );
      if (resp.ok) {
        const data = await resp.json();
        const cfServers = Array.isArray(data.iceServers)
          ? data.iceServers
          : data.iceServers
            ? [data.iceServers]
            : [];
        if (cfServers.length > 0) {
          iceServers.unshift(...cfServers);
          turnEnabled = true;
          turnProvider = 'cloudflare';
        }
      } else {
        turnFallback = true;
      }
    } catch (_) {
      turnFallback = true;
    }
  }

  return { ok: true, turnEnabled, turnProvider, turnFallback, iceServers };
}

export class SignalingRoom {
  constructor(state) {
    this.state = state;
    this.sql = state.storage && state.storage.sql ? state.storage.sql : null;
    this.schemaReady = false;
    // Fallback in-memory map if a non-SQLite test harness is ever used
    this.nextNum = 1;
    this.peers = new Map();
  }

  ensureSchema() {
    if (!this.sql || this.schemaReady) return;
    this.sql.exec(`
      CREATE TABLE IF NOT EXISTS meta (
        key TEXT PRIMARY KEY,
        val INTEGER NOT NULL
      );
      CREATE TABLE IF NOT EXISTS peers (
        peer_id TEXT PRIMARY KEY,
        num INTEGER NOT NULL,
        last_seen INTEGER NOT NULL,
        client_id TEXT NOT NULL DEFAULT ''
      );
      CREATE TABLE IF NOT EXISTS inbox (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        peer_id TEXT NOT NULL,
        msg_json TEXT NOT NULL
      );
      CREATE INDEX IF NOT EXISTS idx_inbox_peer ON inbox(peer_id, id);
    `);
    this.schemaReady = true;
    // Upgrade existing SQLite Durable Objects that predate client_id column
    try {
      this.sql.exec("ALTER TABLE peers ADD COLUMN client_id TEXT NOT NULL DEFAULT ''");
    } catch (_) {}
  }

  sqlPushInbox(peerId, msg) {
    this.sql.exec(
      'INSERT INTO inbox (peer_id, msg_json) VALUES (?, ?)',
      peerId,
      JSON.stringify(msg)
    );
    // Keep inbox bounded to MAX_INBOX_PER_PEER
    this.sql.exec(
      `DELETE FROM inbox WHERE peer_id = ? AND id NOT IN (
        SELECT id FROM inbox WHERE peer_id = ? ORDER BY id DESC LIMIT ?
      )`,
      peerId,
      peerId,
      MAX_INBOX_PER_PEER
    );
  }

  sqlPrune(now) {
    const cutoff = now - PEER_TTL_MS;
    const expired = this.sql.exec(
      'SELECT peer_id, num FROM peers WHERE last_seen < ?',
      cutoff
    ).toArray();
    if (expired.length === 0) return;
    for (const row of expired) {
      this.sql.exec('DELETE FROM peers WHERE peer_id = ?', row.peer_id);
      this.sql.exec('DELETE FROM inbox WHERE peer_id = ?', row.peer_id);
    }
    const alive = this.sql.exec('SELECT peer_id FROM peers').toArray();
    for (const row of expired) {
      const msg = { type: 'peer-left', peerId: row.peer_id, peerNum: row.num };
      for (const other of alive) {
        this.sqlPushInbox(other.peer_id, msg);
      }
    }
  }

  async fetch(request) {
    const url = new URL(request.url);
    const now = Date.now();
    this.ensureSchema();
    this.sqlPrune(now);

    if (request.method === 'POST' && url.pathname.endsWith('/join')) {
      const body = await readJsonSafe(request);
      if (!body) return jsonResp({ ok: false, error: 'invalid json' }, 400);
      const room = String(body.room || '').trim().toUpperCase();
      if (!ROOM_RE.test(room)) {
        return jsonResp({ ok: false, error: 'invalid room code' }, 400);
      }
      const preferredNum = Number(body.preferredNum || 0) | 0;
      const clientId = String(body.clientId || '').slice(0, 64);
      let existingRows = this.sql.exec('SELECT peer_id, num, client_id FROM peers ORDER BY num ASC').toArray();
      // If the same browser tab refreshed (same clientId or reclaiming its own preferredNum), evict stale row first
      const staleIds = [];
      for (const r of existingRows) {
        if ((clientId && r.client_id && r.client_id === clientId) || (preferredNum >= 1 && preferredNum <= 250 && r.num === preferredNum && (!r.client_id || r.client_id === clientId))) {
          staleIds.push(r);
        }
      }
      for (const st of staleIds) {
        this.sql.exec('DELETE FROM peers WHERE peer_id = ?', st.peer_id);
        this.sql.exec('DELETE FROM inbox WHERE peer_id = ?', st.peer_id);
      }
      if (staleIds.length > 0) {
        existingRows = this.sql.exec('SELECT peer_id, num, client_id FROM peers ORDER BY num ASC').toArray();
        for (const st of staleIds) {
          for (const other of existingRows) {
            this.sqlPushInbox(other.peer_id, { type: 'peer-left', peerId: st.peer_id, peerNum: st.num });
          }
        }
      }
      const used = new Set(existingRows.map((r) => r.num));
      if (used.size >= MAX_PEERS_PER_ROOM) {
        return jsonResp({ ok: false, error: 'room full' }, 409);
      }
      const metaRows = this.sql.exec("SELECT val FROM meta WHERE key = 'next_num'").toArray();
      let num = (preferredNum >= 1 && preferredNum <= 250 && !used.has(preferredNum))
        ? preferredNum
        : (metaRows.length > 0 ? Number(metaRows[0].val) : 1);
      while (used.has(num) || num > 250 || num < 1) {
        num = num >= 250 ? 1 : num + 1;
      }
      const nextNum = num >= 250 ? 1 : num + 1;
      this.sql.exec(
        "INSERT INTO meta (key, val) VALUES ('next_num', ?) ON CONFLICT(key) DO UPDATE SET val = excluded.val",
        nextNum
      );
      const peerId = crypto.randomUUID().replace(/-/g, '').slice(0, 16);
      const existing = existingRows.map((r) => ({ peerId: r.peer_id, peerNum: r.num }));
      for (const other of existingRows) {
        this.sqlPushInbox(other.peer_id, { type: 'peer-joined', peerId, peerNum: num });
      }
      this.sql.exec(
        'INSERT INTO peers (peer_id, num, last_seen, client_id) VALUES (?, ?, ?, ?)',
        peerId,
        num,
        now,
        clientId
      );
      return jsonResp({ ok: true, room, peerId, peerNum: num, peers: existing });
    }

    if (request.method === 'POST' && url.pathname.endsWith('/signal')) {
      const body = await readJsonSafe(request);
      if (!body) return jsonResp({ ok: false, error: 'invalid json' }, 400);
      const senderRows = this.sql.exec('SELECT num FROM peers WHERE peer_id = ?', String(body.peerId || '')).toArray();
      if (senderRows.length === 0) return jsonResp({ ok: false, error: 'not in room' }, 404);
      this.sql.exec('UPDATE peers SET last_seen = ? WHERE peer_id = ?', now, String(body.peerId));
      const targetId = String(body.to || '');
      const targetRows = this.sql.exec('SELECT peer_id FROM peers WHERE peer_id = ?', targetId).toArray();
      if (targetRows.length === 0) return jsonResp({ ok: false, error: 'target not found' }, 404);
      this.sqlPushInbox(targetId, {
        type: body.type,
        from: body.peerId,
        fromNum: senderRows[0].num,
        payload: body.payload,
      });
      return jsonResp({ ok: true });
    }

    if (request.method === 'GET' && url.pathname.endsWith('/poll')) {
      const peerId = url.searchParams.get('peerId') || '';
      const peerRows = this.sql.exec('SELECT peer_id FROM peers WHERE peer_id = ?', peerId).toArray();
      if (peerRows.length === 0) return jsonResp({ ok: false, error: 'not in room', messages: [] }, 404);
      this.sql.exec('UPDATE peers SET last_seen = ? WHERE peer_id = ?', now, peerId);
      const inboxRows = this.sql.exec('SELECT id, msg_json FROM inbox WHERE peer_id = ? ORDER BY id ASC', peerId).toArray();
      if (inboxRows.length > 0) {
        const maxId = inboxRows[inboxRows.length - 1].id;
        this.sql.exec('DELETE FROM inbox WHERE peer_id = ? AND id <= ?', peerId, maxId);
      }
      const messages = [];
      for (const row of inboxRows) {
        try { messages.push(JSON.parse(row.msg_json)); } catch (_) {}
      }
      return jsonResp({ ok: true, messages });
    }

    if (request.method === 'POST' && url.pathname.endsWith('/leave')) {
      const body = await readJsonSafe(request);
      const peerId = body ? String(body.peerId || '') : '';
      const peerRows = this.sql.exec('SELECT num FROM peers WHERE peer_id = ?', peerId).toArray();
      if (peerRows.length > 0) {
        const peerNum = peerRows[0].num;
        this.sql.exec('DELETE FROM peers WHERE peer_id = ?', peerId);
        this.sql.exec('DELETE FROM inbox WHERE peer_id = ?', peerId);
        const others = this.sql.exec('SELECT peer_id FROM peers').toArray();
        for (const other of others) {
          this.sqlPushInbox(other.peer_id, { type: 'peer-left', peerId, peerNum });
        }
      }
      return jsonResp({ ok: true });
    }

    return jsonResp({ ok: false, error: 'not found' }, 404);
  }
}

export default {
  async scheduled(_controller, env) {
    await deleteOldReports(env);
  },

  async fetch(request, env) {
    const url = new URL(request.url);

    // Tek-origin Workers + Static Assets dağıtımında statik dosyalar ASSETS binding'inden sunulur.
    if (!url.pathname.startsWith('/__bfme2_sig__')) {
      if (env && env.ASSETS) {
        const assetResp = await env.ASSETS.fetch(request);
        if (assetResp.status !== 404) {
          return assetResp;
        }
        // Ek güvence: bir Emscripten pthread worker doğrudan /index.side.wasm isterse parçalardan birleştir.
        const base = url.pathname.split('/').pop();
        if (base && base.endsWith('.wasm')) {
          try {
            const manifestResp = await env.ASSETS.fetch(new URL('/bfme2-chunks.json', url.origin));
            if (manifestResp.ok) {
              const manifest = await manifestResp.json();
              const entry = manifest && manifest[base];
              if (entry && Array.isArray(entry.parts) && entry.parts.length > 0) {
                const baseDir = url.pathname.slice(0, url.pathname.length - base.length);
                const { readable, writable } = new TransformStream();
                const pump = (async () => {
                  const writer = writable.getWriter();
                  try {
                    for (const part of entry.parts) {
                      const pr = await env.ASSETS.fetch(new URL(baseDir + part, url.origin));
                      if (!pr.ok || !pr.body) throw new Error(`chunk ${part} HTTP ${pr.status}`);
                      const reader = pr.body.getReader();
                      while (true) {
                        const { done, value } = await reader.read();
                        if (done) break;
                        await writer.write(value);
                      }
                    }
                    await writer.close();
                  } catch (err) {
                    await writer.abort(err);
                  }
                })();
                void pump;
                return new Response(readable, {
                  status: 200,
                  headers: {
                    'Content-Type': entry.contentType || 'application/wasm',
                    ...(entry.totalSize ? { 'Content-Length': String(entry.totalSize) } : {}),
                    'Cross-Origin-Opener-Policy': 'same-origin',
                    'Cross-Origin-Embedder-Policy': 'require-corp',
                    'Cross-Origin-Resource-Policy': 'same-origin',
                    'Cache-Control': url.searchParams.has('v')
                      ? 'public, max-age=31536000, immutable'
                      : 'public, max-age=0, must-revalidate',
                  },
                });
              }
            }
          } catch (_) {}
        }
        return assetResp;
      }
      if (url.pathname === '/' || url.pathname === '/health') {
        const provider = detectTurnProvider(env);
        return jsonResp({
          ok: true,
          service: 'bfme2-signaling',
          version: 3,
          turnEnabled: provider !== 'none',
          turnProvider: provider,
          ts: Date.now(),
        });
      }
      return jsonResp({ ok: false, error: 'not found' }, 404);
    }

    if (request.method === 'OPTIONS') {
      return new Response(null, { status: 204, headers: CORS_HEADERS });
    }

    if (request.method === 'GET' && url.pathname === '/__bfme2_sig__/health') {
      const provider = detectTurnProvider(env);
      return jsonResp({
        ok: true,
        service: 'bfme2-signaling',
        version: 3,
        turnEnabled: provider !== 'none',
        turnProvider: provider,
        ts: Date.now(),
      });
    }

    if (request.method === 'GET' && url.pathname === '/__bfme2_sig__/ice') {
      return jsonResp(await buildIceConfig(env));
    }

    if (request.method === 'POST' && url.pathname === '/__bfme2_sig__/report') {
      const [status, error] = await handleReport(request, env);
      return jsonResp(error ? { ok: false, error } : { ok: true }, status);
    }

    let room = url.searchParams.get('room') || '';
    if (!room && request.method === 'POST') {
      const cloned = request.clone();
      const body = await readJsonSafe(cloned);
      if (body && body.room) {
        room = String(body.room);
      }
    }
    room = room.trim().toUpperCase();
    if (!ROOM_RE.test(room)) {
      return jsonResp({ ok: false, error: 'missing or invalid room' }, 400);
    }
    const id = env.SIGNALING_ROOMS.idFromName(room);
    return env.SIGNALING_ROOMS.get(id).fetch(request);
  },
};
