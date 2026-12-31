// Anonim hata raporunun denetimi: node tools/test_error_report.mjs [adres]
// Adressiz: yalnızca ayıklama (sayfanın ve sunucunun kopyası). Adresle (ör. http://127.0.0.1:8787, `npm run dev`): uç noktanın kabul ve ret davranışı.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import { cleanReport, scrub } from './error_report.js';

const html = fs.readFileSync(new URL('../godot/web/shell.html', import.meta.url), 'utf8');
const body = html.slice(html.indexOf('const known = new Set();'), html.indexOf('function collect(kind, extra) {'));
const page = (names, room) => {
  const window = { location: { origin: 'https://bfme2online.com', search: '?room=' + room }, BFME2Net: { getRoom: () => room } };
  const ctx = { window, localStorage: { getItem: () => 'Elrond.61' }, URLSearchParams, RegExp, String };
  return vm.runInNewContext(body + '; learn', ctx)(names) || vm.runInNewContext('clean', ctx);
};
const clean = page(['Frodo', 'Çağrı Öz'], 'KRTL77');

const secret = [
  ['open C:\\Users\\Ali Veli\\Games\\Data1.big failed', 'Ali'], ['open D:/Oyunlar/bfme2/x.big', 'Oyunlar'], ['at /Users/ali/x y/file.big', 'ali'],
  ['\\\\sunucu\\paylasim\\a', 'sunucu'], ['fetch https://pub-abc.r2.dev/manifest.json?k=1 failed', 'pub-abc'], ['blob:https://x.y/123-abc', '123-abc'],
  ['mail ali@ornek.example yaz', 'ornek'], ['peer 192.168' + '.1.44:8088 gone', '192.168'], ['peer 2a02:4e0:2d1a:9c::12 gone', '4e0'], ['peer fe80::1c2d:3e4f:5a6b:7c8d', '1c2d'],
];
for (const [text, word] of secret) {
  assert.ok(!clean(text, 400).includes(word), 'sayfa: ' + clean(text, 400));
  assert.ok(!scrub(text, 400).includes(word), 'sunucu: ' + scrub(text, 400));
}
for (const [text, word] of [['Frodo left', 'Frodo'], ['player ÇAĞRI ÖZ: x', 'ÖZ'], ['room krtl77 closed', 'krtl77'], ['nick "elrond.61"', 'elrond']]) {
  assert.ok(!clean(text, 400).includes(word), clean(text, 400));
}
for (const text of ['res://scripts/game.gd:123 GAME FAIL: x', 'RuntimeError: memory access out of bounds | at wasm-function[8123]:0x1f2a', 'index.js:1:23456', 'slot 0: 9A3B11FF',
  'DESYNC: the state hash of logic frame 300 differs', 'data\\ini\\object.ini']) {
  assert.equal(clean(text, 400), text);
  assert.equal(scrub(text, 400), text);
}
// maç bitince de unutulmaz: önceki maçın satırı sonraki raporla gidebilir
const twoMatches = page(['Boromir'], 'KRTL77');
assert.ok(!twoMatches('Boromir left', 99).includes('Boromir') && !twoMatches('Boromir left', 99).includes('Boromir'));
// oyuncunun kendi yazdığı metin: kayıt, tekrar ve kahraman adı
for (const text of ['GAME FAIL: Save refused: Gizli Isim.obfmesave: bad header', 'open Gizli Isim.replay', 'cannot read "Gizli Isim.cah"', 'Create-a-Hero "Gizli Isim" was not saved',
  "GAME replay refused: 'Gizli Isim' is too old", 'GAME FAIL: the built hero was not saved: {"name":"Gizli Isim","x":{"y":1}}', 'GAME chat: "Gizli Isim"',
  "Save refused: Ali'nin (Gizli), Isim=2 [x].obfmesave: bad", "hero 'Ali'nin Gizli Isim' was not saved", 'GAME chat: "a "Gizli" b, Isim" gone', 'hero "Gizli Isim', 'cannot save "A.obfmesave" for "Gizli Isim"', 'https://x.y/save failed for "Gizli Isim"', "C:\\\\saves\\\\a 'Gizli Isim'", "replay ['Gizli', 'O'Isim'] refused"]) {
  assert.ok(!/Gizli|Isim/.test(clean(text, 400)), 'sayfa: ' + clean(text, 400));
  assert.ok(!/Gizli|Isim/.test(scrub(text, 400)), 'sunucu: ' + scrub(text, 400));
}
assert.ok(clean('GAME FAIL: Save refused: Gizli Isim.obfmesave: bad header', 400).endsWith('bad header'));
assert.ok(!/[\u0080-\u009f\u202e\u200b]/.test(scrub('a\u009b31m\u202eb\u200bc', 99)));
assert.equal(clean('https://bfme2online.com/index.js?v=0a1b2c:1:234', 400), 'index.js:1:234');
assert.equal(cleanReport({ k: 'chat' }), null);
assert.deepEqual(cleanReport({ k: 'match', name: 'Frodo', ip: '1.2.3.4', fps: 59.94, p: 99, s: 'x', map: 'm'.repeat(99), lines: [1, 'a'] }), { k: 'match', map: 'm'.repeat(60), p: 8, fps: 59.9, lines: ['a'] });
console.log('ayiklama: tamam');

const base = process.argv[2];
if (base) {
  const url = base + '/__bfme2_sig__/report';
  const post = async (text, headers = { Origin: base }) => (await fetch(url, { method: 'POST', body: text, headers })).status;
  const good = JSON.stringify({ k: 'error', v: 'deneme', what: 'test_error_report' });
  assert.equal(await post(good, {}), 403);
  assert.equal(await post(good, { Origin: 'https://example.com' }), 403);
  assert.equal(await post('x'.repeat(9000)), 413);
  assert.equal(await post('{'), 400);
  assert.equal(await post('{"k":"chat"}'), 400);
  assert.equal(await post(good), 200);
  assert.equal((await fetch(url)).status, 400);
  let slow = 0;
  for (let i = 0; i < 15; i++) if ((await post(good)) === 429) slow++;
  console.log(`uc nokta: tamam, arka arkaya 15 istekten ${slow} tanesi geri cevrildi`);
}
