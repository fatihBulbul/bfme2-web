#!/usr/bin/env node
// Uzun-mac web performans olcumu: yerel dist-web-release + canli R2 verisi, soguk profil, ag/CPU kisitli Chrome (CDP).
// --site https://...: yerel paket yerine yayindaki sayfa (okuma sayaclari bos kalir)
//   node web_perf_run.mjs --name base --secs 240 --cpu 1 --mbps 50 --rtt 60 [--incognito 1] [--opp 1] [--dir <dist>] [--profile <dir>] [--warp N]
// Cikti: <out>/<name>.json (kareler, uzun gorevler, senkron okumalar) + <name>.log + <name>.png + stdout ozet.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import { spawn } from 'node:child_process';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const require = createRequire(path.join(here, '../../deploy/cloudflare/package.json'));
const WebSocket = require('ws');
const A = {};
for (let i = 2; i < process.argv.length; i += 2) A[process.argv[i].replace(/^--/, '')] = process.argv[i + 1];
const name = A.name || 'run';
const secs = Number(A.secs || 240);
const cpu = Number(A.cpu || 1);
const mbps = Number(A.mbps || 50);
const rtt = Number(A.rtt || 60);
const incognito = A.incognito !== '0';
const dir = path.resolve(A.dir || path.join(here, '../../dist-web-release'));
const out = path.resolve(A.out || os.tmpdir());
const data = A.data || process.env.BFME2_DATA_URL;
if (!data) throw new Error('--data ya da BFME2_DATA_URL: oyun verisinin adresi');
fs.mkdirSync(out, { recursive: true });

const MIME = { '.html': 'text/html', '.js': 'application/javascript', '.wasm': 'application/wasm', '.json': 'application/json', '.png': 'image/png', '.webmanifest': 'application/manifest+json' };
let pages = 0;
const srv = http.createServer((q, r) => {
	const p = decodeURIComponent(new URL(q.url, 'http://x').pathname);
	const f = path.join(dir, p === '/' ? 'index.html' : p);
	const h = { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp', 'Cross-Origin-Resource-Policy': 'cross-origin' };
	if (!f.startsWith(dir) || !fs.existsSync(f)) { r.writeHead(404, h); return r.end(); }
	let body = fs.readFileSync(f);
	if (f.endsWith('index.html')) {
		// Olcum kancasi: ana thread'in workerReadSync mesgul-beklemesi (urun kodu degismez)
		let s = body.toString();
		const n = s.split('function workerReadSync(fileId, offset, reqLen) {').length - 1;
		if (n !== 1) throw new Error('workerReadSync hook ' + n);
		s = s.replace('function workerReadSync(fileId, offset, reqLen) {', `function workerReadSync(fileId, offset, reqLen) {
		const __t = performance.now();
		try { return __workerReadSync(fileId, offset, reqLen); } finally {
			const __d = performance.now() - __t;
			window.__bfs = state; const R = window.__reads || (window.__reads = []);
			if (__d > 2) R.push([Math.round(__t), +__d.toFixed(1), fileId, offset, reqLen, state.sparseIds.has(fileId) ? 1 : 0]);
		}
	}
	function __workerReadSync(fileId, offset, reqLen) {`);
		s = s.replace('\tasync function probeLanes(base) {', '\twindow.__netStats = () => state.netStats || \'\';\n\tasync function probeLanes(base) {');
		if (A.shaders) {
			// her programin kaynagi ve ana thread'i ne kadar beklettigi
			s = s.replace('<head>', '<head><script>(' + (() => {
				const G = WebGL2RenderingContext.prototype, T = window.__sh = [], src = new WeakMap(), at = new WeakMap(), bi = new WeakMap(); let cur = 0;
				const w = (n, f) => { const o = G[n]; G[n] = function (...a) { const t = performance.now(); const r = o.apply(this, a); f.call(this, a, performance.now() - t, r); return r; }; };
				w('shaderSource', (a) => src.set(a[0], a[1])); w('compileShader', (a, d) => { cur += d; }); w('getShaderParameter', (a, d) => { cur += d; });
				w('attachShader', (a) => { if (!at.has(a[0])) at.set(a[0], []); at.get(a[0]).push(src.get(a[1])); });
				w('bindAttribLocation', (a) => { bi.set(a[0], (bi.get(a[0]) || '') + a[1] + '=' + a[2] + ';'); });
				w('transformFeedbackVaryings', (a) => { bi.set(a[0], (bi.get(a[0]) || '') + 'tf:' + a[1].join(',') + ':' + a[2]); });
				w('linkProgram', (a, d) => { cur += d; });
				w('getProgramParameter', (a, d) => { if (a[1] === 0x8B82) { T.push([Math.round(performance.now()), +(cur + d).toFixed(1), at.get(a[0]), bi.get(a[0]) || '']); cur = 0; } });
			}).toString() + ')()</script>');
		}
		if (A.inject) s = s.replace('<head>', () => '<head><script>' + fs.readFileSync(A.inject, 'utf8') + '</script>'); // olcum icin sayfaya eklenen betik; window.__inj ciktiya yazilir
		if (A.record) {
			// tam erisim kaydi: baslangicta seyrek olan arsivlerden yapilan her okuma + on-indirme kalemleri
			s = s.replace('function readBytesSync(fileId, fileSize, position, outView) {', `function readBytesSync(fileId, fileSize, position, outView) {
		if (!window.__sp0) window.__sp0 = new Set(state.sparseIds);
		if (window.__sp0.has(fileId)) (window.__acc || (window.__acc = [])).push([Math.round(performance.now()), fileId, position, outView.byteLength]);`);
s = s.replace(/postToWorker\(\{ type: '(prefetch-match|prefetch-bg)',/g, (m) => '(window.__pf || (window.__pf = [])).push(items); ' + m);
		}
		body = Buffer.from(s);
	}
	h['Content-Type'] = MIME[path.extname(f)] || 'application/octet-stream';
	// --page2 ms: yenilenen sayfa gec gelsin (yavas hat); eski sayfa o sirada calismaya devam eder
	const late = f.endsWith('index.html') && pages++ > 0 ? Number(A.page2 || 0) : 0;
	setTimeout(() => { r.writeHead(200, h); r.end(body); }, late);
});
await new Promise((r) => srv.listen(Number(A.port || 0), '127.0.0.1', r));
const port = srv.address().port;

const profile = A.profile || fs.mkdtempSync(path.join(os.tmpdir(), 'bfme2-perf-'));
const cdpPort = 20000 + Math.floor(Math.random() * 20000);
const chrome = spawn('/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', [
	'--headless=new', `--remote-debugging-port=${cdpPort}`, `--user-data-dir=${profile}`, '--window-size=1280,720', '--enable-webgl',
	'--ignore-gpu-blocklist', '--use-gl=angle', '--use-angle=metal', '--no-first-run', '--no-default-browser-check',
	'--disable-background-timer-throttling', '--autoplay-policy=no-user-gesture-required', '--mute-audio', ...(A.flags ? A.flags.split(' ') : []), 'about:blank'], { stdio: 'ignore' });
const cleanup = () => { try { chrome.kill('SIGKILL'); } catch {} srv.close(); srv.closeAllConnections?.(); if (!A.profile) setTimeout(() => { try { fs.rmSync(profile, { recursive: true, force: true }); } catch {} }, 500); };
process.on('SIGINT', () => { cleanup(); process.exit(1); });
let ver;
for (let i = 0; i < 80 && !ver; i++) { try { ver = await (await fetch(`http://127.0.0.1:${cdpPort}/json/version`)).json(); } catch { await new Promise((r) => setTimeout(r, 250)); } }
const ws = new WebSocket(ver.webSocketDebuggerUrl, { maxPayload: 1 << 30 });
await new Promise((r) => ws.on('open', r));
let id = 0; const pend = new Map(); const log = []; const profChunks = [];
const send = (method, params = {}, sessionId) => new Promise((res, rej) => { const i = ++id; pend.set(i, { res, rej, method }); ws.send(JSON.stringify({ id: i, method, params, sessionId })); });
const net = { offline: false, latency: rtt, downloadThroughput: mbps * 125000, uploadThroughput: 10 * 125000 };
let inGameAt = 0, fatal = '';
const sessions = [], NETBUF = { maxTotalBufferSize: 1, maxResourceBufferSize: 1 }; // DevTools indirilenleri tutup bellek olcumunu bozmasin
ws.on('message', (m) => {
	const d = JSON.parse(m);
	if (d.id) { const p = pend.get(d.id); pend.delete(d.id); if (d.error) p.rej(new Error(p.method + ': ' + d.error.message)); else p.res(d.result); return; }
	if (d.method === 'Target.attachedToTarget') {
		const s = d.params.sessionId;
		(async () => {
			try {
				sessions.push([s, d.params.targetInfo.title || d.params.targetInfo.url.slice(-40)]); await send('Network.enable', NETBUF, s);
				if (mbps > 0) await send('Network.emulateNetworkConditions', net, s);
				await send('Target.setAutoAttach', { autoAttach: true, waitForDebuggerOnStart: true, flatten: true }, s).catch(() => {});
			} catch (e) { log.push('[harness] ' + e.message); }
			send('Runtime.runIfWaitingForDebugger', {}, s).catch(() => {});
		})();
	} else if (d.method === 'Runtime.consoleAPICalled') {
		const t = d.params.args.map((a) => a.value ?? a.description ?? '').join(' ');
		log.push(((Date.now() - t00) / 1000).toFixed(1) + ' ' + t);
		if (!inGameAt && t.includes('GAME screen: Palantir.apt')) inGameAt = Date.now();
		const sm = A.shoton && t.match(A.shoton); if (sm) shot('-' + (sm[1] || log.length)); // --shoton <regex>: eslesen satirda ekran goruntusu (ad: 1. grup)
		if (/GAME FAIL/.test(t)) fatal = t;
	} else if (d.method === 'Runtime.exceptionThrown') log.push('[exception] ' + (d.params.exceptionDetails.exception?.description || d.params.exceptionDetails.text));
});
const t00 = Date.now();
const ctx = incognito ? (await send('Target.createBrowserContext')).browserContextId : undefined;
const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId: ctx });
const { sessionId: S } = await send('Target.attachToTarget', { targetId, flatten: true });
await send('Runtime.enable', {}, S); await send('Page.enable', {}, S); await send('Network.enable', NETBUF, S);
await send('Emulation.setDeviceMetricsOverride', { width: 1280, height: 720, deviceScaleFactor: 1, mobile: false }, S);
if (cpu > 1) await send('Emulation.setCPUThrottlingRate', { rate: cpu }, S);
await send('Target.setAutoAttach', { autoAttach: true, waitForDebuggerOnStart: true, flatten: true }, S);
await send('Page.addScriptToEvaluateOnNewDocument', { source: `
	window.__frames = []; window.__reads = []; window.__long = [];
	(function(){ let p = 0; const f = (t) => { const n = performance.now(); if (p) window.__frames.push([Math.round(n), +(n - p).toFixed(1)]); p = n; window.__raf0(f); };
	window.__raf0 = window.requestAnimationFrame.bind(window); window.__raf0(f);
	new PerformanceObserver((l) => { for (const e of l.getEntries()) window.__long.push([Math.round(e.startTime), Math.round(e.duration)]); }).observe({ entryTypes: ['longtask'] }); })();` }, S);
const args = ['--auto', `--seed=${A.seed || 3826}`, `--opponents=${A.opp || 1}`, `--ai=${A.ai || 4}`, '--perf', `--advance=${secs + 600}`];
if (A.warp) args.push(`--warp=${A.warp}`, '--warp-scale=8');
if (A.map) args.push(`--map=${A.map}`);
if (A.extra) args.push(...A.extra.split(','));
const url = `${A.site || `http://127.0.0.1:${port}`}/?data=${encodeURIComponent(data)}${A.query ? '&' + A.query : ''}&args=${encodeURIComponent(args.join(','))}`;
await send('Page.navigate', { url }, S);
const ev = async (e) => (await send('Runtime.evaluate', { expression: e, returnByValue: true, awaitPromise: true }, S)).result.value;
const shot = async (sfx) => { try { fs.writeFileSync(path.join(out, name + sfx + '.png'), Buffer.from((await send('Page.captureScreenshot', { format: 'png' }, S)).data, 'base64')); } catch {} };
const bootLimit = Number(A.boot || 130) * 1000;
// Acilis indirmesinin ilerlemesi (takilan indirme gunlukte gorunsun): degisen metin 3 sn'de bir yazilir
let lastBoot = '';
const bootTimer = setInterval(async () => {
	if (inGameAt) return clearInterval(bootTimer);
	const t = await ev("(document.body.innerText.match(/[\\d.]+ \\/ [\\d.]+ MiB[^\\n]*\\n?[^\\n]*/) || [''])[0] + (window.__netStats ? ' [' + window.__netStats() + ']' : '')").catch(() => '');
	if (t && t !== lastBoot) { lastBoot = t; log.push(((Date.now() - t00) / 1000).toFixed(1) + ' [indirme] ' + t.replace(/\n/g, ' | ')); }
}, 3000);
// --profload 1: mac kurulurken -> oyunun ilk karesinden 2 sn sonrasina kadar islemci profili (yukleme bloklari)
if (A.profload) (async () => {
	while (!log.some((l) => l.includes('GAME new game')) && Date.now() - t00 < bootLimit) await new Promise((r) => setTimeout(r, 100));
	await send('Profiler.enable', {}, S); await send('Profiler.setSamplingInterval', { interval: 1000 }, S); await send('Profiler.start', {}, S);
	while (!inGameAt && Date.now() - t00 < bootLimit) await new Promise((r) => setTimeout(r, 100));
	await new Promise((r) => setTimeout(r, 2000));
	const pr = await send('Profiler.stop', {}, S); fs.writeFileSync(path.join(out, name + '.cpuprofile'), JSON.stringify(pr.profile));
})().catch((e) => log.push('[harness] profload ' + e.message));
// --profboot 1: indirme bitince -> ana menu gelene kadar islemci profili (acilis blokaji)
if (A.profboot) (async () => {
	while (!log.some((l) => l.includes('OPFS sync complete')) && Date.now() - t00 < bootLimit) await new Promise((r) => setTimeout(r, 50));
	await send('Profiler.enable', {}, S); await send('Profiler.setSamplingInterval', { interval: 1000 }, S); await send('Profiler.start', {}, S);
	while (!log.some((l) => l.includes('GAME screen: MainMenu')) && Date.now() - t00 < bootLimit) await new Promise((r) => setTimeout(r, 100));
	const pr = await send('Profiler.stop', {}, S); fs.writeFileSync(path.join(out, name + '.cpuprofile'), JSON.stringify(pr.profile));
})().catch((e) => log.push('[harness] profboot ' + e.message));
while (!inGameAt && !fatal && Date.now() - t00 < bootLimit && !(A.bootonly && log.some((l) => l.includes('OPFS sync complete')))) await new Promise((r) => setTimeout(r, 250));
clearInterval(bootTimer);
const result = { name, cpu, mbps, rtt, incognito, inGameSec: inGameAt ? (inGameAt - t00) / 1000 : null, fatal };
if (inGameAt) {
	const pageAt = await ev('performance.now()'); const skew = Date.now() - inGameAt;
	result.gameT = pageAt - skew;
	if (A.prof) { await send('Profiler.enable', {}, S); await new Promise((r) => setTimeout(r, Number(A.profat || 60) * 1000)); await send('Profiler.setSamplingInterval', { interval: 500 }, S); await send('Profiler.start', {}, S); await new Promise((r) => setTimeout(r, Number(A.prof) * 1000)); const pr = await send('Profiler.stop', {}, S); fs.writeFileSync(path.join(out, name + '.cpuprofile'), JSON.stringify(pr.profile)); }
	while (Date.now() - inGameAt < secs * 1000) await new Promise((r) => setTimeout(r, 500));
} 
await shot('');
result.frames = await ev('window.__frames'); result.reads = await ev('window.__reads'); result.long = await ev('window.__long');
result.files = JSON.parse(await ev('JSON.stringify(window.__bfs ? window.__bfs.entries.map((e) => e.path) : [])') || '[]');
if (A.record) { result.map = A.map || 'maps/map mp evendim/map mp evendim.map'; result.acc = await ev('window.__acc || []'); result.pf = await ev('window.__pf || []'); result.slots = log.filter((l) => l.includes('GAME   slot')); }
if (A.inject) result.inj = await ev('window.__inj');
if (A.shaders) result.sh = await ev('window.__sh');
result.heapMiB = await ev('Math.round(((window.__bfme2Emscripten && window.__bfme2Emscripten.Module.HEAP8 || {}).length || 0) / 1048576)');
// iş parçacığı başına JS yığını ve tamponlar (MiB): [ad, JS, tampon]
result.heaps = [];
for (const [s, n] of [[S, 'sayfa'], ...sessions]) try { const h = await Promise.race([send('Runtime.getHeapUsage', {}, s), new Promise((_, j) => setTimeout(() => j(1), 1500))]); result.heaps.push([n, Math.round(h.usedSize / 1048576), Math.round((h.backingStorageSize || 0) / 1048576)]); } catch { result.heaps.push([n, -1, -1]); }
result.webfs = await ev('window.BFME2WebFS ? window.BFME2WebFS.getState() : ""');
fs.writeFileSync(path.join(out, name + '.json'), JSON.stringify(result)); fs.writeFileSync(path.join(out, name + '.log'), log.join('\n'));
const q = (a, p) => (a.length ? a[Math.min(a.length - 1, Math.floor(p * a.length))] : 0);
const g = result.gameT || 0;
console.log(`== ${name}: cpu=${cpu}x net=${mbps}Mbit/${rtt}ms incognito=${incognito} inGame=${result.inGameSec}s ${fatal}`);
const boot = result.long.filter((l) => l[0] < g).map((l) => l[1]).sort((a, b) => b - a);
console.log('yukleme: en uzun 5 blokaj ms:', boot.slice(0, 5).join(', '));
for (let w = 0; w * 60 < secs && inGameAt; w++) {
	const a = g + w * 60000, b = a + 60000;
	const f = result.frames.filter((x) => x[0] >= a && x[0] < b).map((x) => x[1]).sort((x, y) => x - y);
	const r = result.reads.filter((x) => x[0] >= a && x[0] < b);
	const sum = f.reduce((s, x) => s + x, 0);
	console.log(`dk${w + 1}: fps=${(1000 * f.length / sum).toFixed(1)} p50=${q(f, .5)} p95=${q(f, .95)} p99=${q(f, .99)} max=${f[f.length - 1]} >50ms=${f.filter((x) => x > 50).length} >100ms=${f.filter((x) => x > 100).length} >500ms=${f.filter((x) => x > 500).length} | senk.okuma>2ms=${r.length} toplam=${Math.round(r.reduce((s, x) => s + x[1], 0))}ms max=${Math.round(Math.max(0, ...r.map((x) => x[1])))}ms KiB=${Math.round(r.reduce((s, x) => s + x[4], 0) / 1024)}`);
}
cleanup(); setTimeout(() => process.exit(fatal || !inGameAt ? 1 : 0), 900);
