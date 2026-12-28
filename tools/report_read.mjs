#!/usr/bin/env node
// Anonim hata raporlarını okur ve özetler (tools/error_report.js; wrangler oturumu gerekir).
//   node bfme2-web/tools/report_read.mjs [--days 7] [--raw 1] [--local 1] [--out ozet.md]
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';

const A = {};
for (let i = 2; i < process.argv.length; i += 2) A[process.argv[i].replace(/^--/, '')] = process.argv[i + 1];
const days = Number(A.days || 7);
// Metinler herkesin gönderebildiği, güvenilmeyen veri: Markdown, HTML ve uçbirim işaretleri çıkarılır, satır kısaltılır.
const plain = (t) => t.replace(/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u2028-\u202e\u2060-\u2069\ufeff]+/g, ' ').replace(/[<>]/g, (c) => (c === '<' ? '‹' : '›')).replace(/[`|\[\]*#!]/g, (c) => ({ '`': "'", '|': '/', '[': '(', ']': ')' })[c] || '').slice(0, 400);
const safe = (r) => Object.fromEntries(Object.entries(r).map(([k, v]) => [k, typeof v === 'string' ? plain(v) : Array.isArray(v) ? v.map((x) => plain(String(x))) : v]));
const cwd = fileURLToPath(new URL('../deploy/cloudflare/', import.meta.url));
const sql = `SELECT id, at, body FROM reports WHERE at > ${Date.now() - days * 86_400_000} ORDER BY id`;
const raw = execFileSync('npx', ['wrangler', 'd1', 'execute', 'bfme2-reports', A.local ? '--local' : '--remote', '--json', '--command', sql], { cwd, encoding: 'utf8', maxBuffer: 1 << 28 });
const rows = JSON.parse(raw.slice(raw.indexOf('[')))[0].results.map((r) => ({ id: r.id, at: new Date(r.at).toISOString().slice(0, 16).replace('T', ' '), ...safe(JSON.parse(r.body)) }));

const NAMES = { match: 'maç özeti', error: 'hata', freeze: 'donma', context: 'ekran kartı koptu', desync: 'eşleşme bozuldu', died: 'sekme maçta öldü' };
const out = [`# Hata raporu özeti: son ${days} gün, ${rows.length} kayıt`, ''];
const group = (list, key) => { const m = new Map(); for (const r of list) { const k = key(r); m.set(k, [...(m.get(k) || []), r]); } return [...m].sort((a, b) => b[1].length - a[1].length); };
for (const [k, list] of group(rows, (r) => r.k)) out.push(`- ${NAMES[k] || k}: ${list.length}`);
const matches = rows.filter((r) => r.k === 'match');
if (matches.length > 0) {
  out.push('', '## Maçlar (ekran kartına göre)', '', '| Ekran kartı | Tarayıcı | Ayar | Maç | Ortanca fps | En düşük fps | En uzun donma (ms) |', '|---|---|---|---|---|---|---|');
  for (const [k, list] of group(matches, (r) => [r.g || '?', r.b || '?', r.q || '?'].join(' | '))) {
    const fps = list.map((r) => r.fps || 0).sort((a, b) => a - b);
    out.push(`| ${k} | ${list.length} | ${fps[fps.length >> 1]} | ${fps[0]} | ${Math.max(...list.map((r) => r.worst || 0))} |`);
  }
}
const faults = rows.filter((r) => r.k !== 'match');
if (faults.length > 0) out.push('', '## Sorunlar (sık olan önce)', '');
for (const [k, list] of group(faults, (r) => `${NAMES[r.k]}: ${r.k === 'freeze' ? '' : r.what || ''}`)) {
  const last = list[list.length - 1];
  out.push(`- **${list.length}x** ${k}`, `  - son: ${last.at}, sürüm ${last.v || '?'}, ${last.b || '?'}, ${last.g || '?'}${last.map ? `, ${last.map} ${last.p} oyuncu, ${last.s}. sn, ${last.fps} fps` : ''}${last.k === 'freeze' ? `, ${last.what}` : ''}`);
  for (const l of (last.lines || []).slice(-3)) out.push(`  - \`${l}\``);
}
if (A.raw) out.push('', '## Ham kayıtlar', '', ...rows.map((r) => JSON.stringify(r)));
const text = out.join('\n') + '\n';
if (A.out) fs.writeFileSync(A.out, text);
console.log(text);
