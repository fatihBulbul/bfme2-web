// BFME2-Web (Platform/Port katmanı). GPL-3.0.
//
// Anonim hata raporu: POST /__bfme2_sig__/report (gönderen: godot/web/shell.html, BFME2Report).
// Kullanıcı onayı 2026-12-29 (.ai-memory/DECISIONS.md). Okumak için: tools/report_read.mjs.
//
// Yalnızca aşağıdaki alanlar saklanır; bilinmeyen alan düşer, metinler burada ikinci kez ayıklanır. IP adresi
// kaydedilmez: yalnızca Cloudflare'in dakikalık sınırlayıcısına anahtar olarak verilir (REPORT_LIMIT, kalıcı değil).
// Boyut: günde en çok DAY_CAP kayıt x en çok ~3,5 KB x 30 gün = ~105 MB (ücretsiz D1 veritabanı sınırı 500 MB).

export const DAY_CAP = 1000;
export const MAX_BODY = 8192;
export const KEEP_DAYS = 30;
const DAY_MS = 86_400_000;

const KINDS = ['error', 'context', 'freeze', 'desync', 'died', 'match'];
const TEXTS = { v: 40, b: 40, g: 120, q: 10, map: 60, game: 16, end: 16, what: 400 };
const NUMBERS = { p: 8, s: 86_400, fps: 1000, worst: 3_600_000, long: 100_000, frame: 1e9 };

// Tırnak içi metin, satırın ilk hâli bir kayıt/kahraman/sohbetten söz ediyorsa silinir (aşağıdaki kurallar o sözcüğü de silebilir).
const NAMED = /save|replay|hero|cah|chat|nick|lobby|room|player|<file>|<name>/i;

export function scrub(text, max) {
  const line = String(text).slice(0, 4000);
  const named = NAMED.test(line);
  return line
    .replace(/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u2028-\u202e\u2060-\u2069\ufeff]+/g, ' ')
    .replace(/\b(?!res:)[a-z][a-z0-9+.-]*:\/\/[^\s"')]+/gi, '<url>')
    .replace(/(^|[^A-Za-z])[A-Za-z]:[\\/][^"'\n]*/g, '$1<path>')
    .replace(/\\\\[^"'\n]*/g, '<path>')
    .replace(/(^|[\s"'(=:,])\/[^\s"'():,/]+\/[^"'():,\n]*/g, '$1<path>')
    .replace(/[^\s"'<>]+@[^\s"'<>]+/g, '<mail>')
    .replace(/\b\d{1,3}(?:\.\d{1,3}){3}\b/g, '<ip>')
    .replace(/(^|[^0-9a-f:])(?:[0-9a-f]{0,4}:){3,7}[0-9a-f]{0,4}(?![0-9a-f:])/gi, '$1<ip>')
    .replace(/[^:\n]*\.(?:obfmesave|replay|cah)(?![a-z0-9])/gi, ' <file>')
    .replace(/["'‘’“”{](?:.*["'‘’“”}]|.*$)/, (quoted) => (named ? '<text>' : quoted))
    .trim()
    .slice(0, max);
}

export function cleanReport(input) {
  if (!input || typeof input !== 'object' || Array.isArray(input) || !KINDS.includes(input.k)) return null;
  const out = { k: input.k };
  for (const [name, max] of Object.entries(TEXTS)) {
    if (typeof input[name] === 'string' && input[name]) out[name] = scrub(input[name], max);
  }
  for (const [name, max] of Object.entries(NUMBERS)) {
    const n = input[name];
    if (typeof n === 'number' && Number.isFinite(n) && n >= 0) out[name] = Math.min(max, Math.round(n * 10) / 10);
  }
  if (Array.isArray(input.lines)) {
    out.lines = input.lines.slice(-10).filter((x) => typeof x === 'string' && x).map((x) => scrub(x, 200));
  }
  return out;
}

export async function handleReport(request, env, now = Date.now()) {
  if (!env || !env.REPORTS) return [404, 'reports are off'];
  if (request.headers.get('Origin') !== new URL(request.url).origin) return [403, 'origin'];
  const size = Number(request.headers.get('Content-Length') || NaN);
  if (!(size <= MAX_BODY)) return [413, 'size'];
  if (env.REPORT_LIMIT) {
    const { success } = await env.REPORT_LIMIT.limit({ key: request.headers.get('CF-Connecting-IP') || 'none' });
    if (!success) return [429, 'slow down'];
  }
  let report = null;
  try {
    report = cleanReport(JSON.parse(await request.text()));
  } catch (_) {}
  if (!report) return [400, 'report'];
  const day = new Date(now).toISOString().slice(0, 10);
  try {
    const room = await env.REPORTS.prepare(
      'INSERT INTO report_days (day, n) VALUES (?1, 1) ON CONFLICT (day) DO UPDATE SET n = n + 1 WHERE n < ?2 RETURNING n'
    ).bind(day, DAY_CAP).first();
    if (!room) return [429, 'enough for today'];
    await env.REPORTS.prepare('INSERT INTO reports (at, kind, body) VALUES (?1, ?2, ?3)')
      .bind(now, report.k, JSON.stringify(report)).run();
  } catch (_) {
    return [503, 'storage']; // ücretsiz günlük kota ya da veritabanı: oyunu ilgilendirmez
  }
  return [200, ''];
}

// Günlük temizlik (wrangler.jsonc triggers). Bir gün erken silinir: iki çalışma arasında da 30 gün aşılmaz.
export async function deleteOldReports(env, now = Date.now()) {
  if (!env || !env.REPORTS) return;
  const limit = now - (KEEP_DAYS - 1) * DAY_MS;
  await env.REPORTS.batch([
    env.REPORTS.prepare('DELETE FROM reports WHERE at < ?1').bind(limit),
    env.REPORTS.prepare('DELETE FROM report_days WHERE day < ?1').bind(new Date(limit).toISOString().slice(0, 10)),
  ]);
}
