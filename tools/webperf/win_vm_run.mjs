// Gercek Windows (Parallels VM) olcumu: paketi yalnizca VM agina sunar, VM'de Edge'i temiz profil + --mute-audio ile acar,
// sayfa gunlugunu/karelerini/uzun gorevlerini buraya yollar. node tools/webperf/win_vm_run.mjs --name w1 [--secs 60] [--query shaders=0] [--extra ...] [--boot 300] [--window 800,600] [--inject betik.js] [--keep 8791: sabit port + kalici profil, veri ikinci kosuda inmez] [--guest betik.ps1: VM icinde yan betik, ciktisi sonda yazilir] [--out dir] [--shaders 1: program kaynaklarini kaydet, build_shader_set.py icin]
import http from 'http'; import fs from 'fs'; import path from 'path'; import os from 'os'; import { execFileSync, spawn } from 'child_process';
const A = {}; for (let i = 2; i < process.argv.length; i += 2) A[process.argv[i].slice(2)] = process.argv[i + 1];
const VM = A.vm || 'Windows 11 (1)', HOST = A.host || process.env.BFME2_VM_HOST, name = A.name || 'win', out = A.out || os.tmpdir(), secs = Number(A.secs || 60);
const dir = path.resolve(A.dir || 'dist-web-release'), data = A.data || process.env.BFME2_DATA_URL;
if (!HOST) throw new Error('--host veya BFME2_VM_HOST gerekli: bu makinenin VM agindaki adresi');
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json', '.png': 'image/png', '.webmanifest': 'application/manifest+json' };
const inject = '<head><script>(' + (() => {
	const q = [], t0 = performance.now(), T = () => +((performance.now() - t0) / 1000).toFixed(1);
	for (const n of ['log', 'warn', 'error', 'info']) { const o = console[n].bind(console); console[n] = (...a) => { q.push(['L', T(), a.map(String).join(' ').slice(0, 400)]); o(...a); }; }
	new PerformanceObserver((l) => { for (const e of l.getEntries()) q.push(['T', +((e.startTime - t0) / 1000).toFixed(1), Math.round(e.duration)]); }).observe({ entryTypes: ['longtask'] });
	let n = 0, p = 0, mx = 0; const f = (t) => { if (p) { n++; mx = Math.max(mx, t - p); } p = t; raf(f); }, raf = requestAnimationFrame.bind(window); raf(f);
	setInterval(() => { q.push(['F', T(), n, Math.round(mx)]); n = 0; mx = 0; const b = q.splice(0); fetch('/__log', { method: 'POST', body: JSON.stringify(b) }).then((r) => r.text()).then((x) => x === 'sh' && fetch('/__sh', { method: 'POST', body: JSON.stringify(window.__sh) })).catch(() => q.unshift(...b)); }, 1000);
}).toString() + ')()</script>';
const shInject = '<script>(' + (() => {
				const G = WebGL2RenderingContext.prototype, T = window.__sh = [], src = new WeakMap(), at = new WeakMap(), bi = new WeakMap(); let cur = 0;
				const w = (n, f) => { const o = G[n]; G[n] = function (...a) { const t = performance.now(); const r = o.apply(this, a); f.call(this, a, performance.now() - t, r); return r; }; };
				w('shaderSource', (a) => src.set(a[0], a[1])); w('compileShader', (a, d) => { cur += d; }); w('getShaderParameter', (a, d) => { cur += d; });
				w('attachShader', (a) => { if (!at.has(a[0])) at.set(a[0], []); at.get(a[0]).push(src.get(a[1])); });
				w('bindAttribLocation', (a) => { bi.set(a[0], (bi.get(a[0]) || '') + a[1] + '=' + a[2] + ';'); });
				w('transformFeedbackVaryings', (a) => { bi.set(a[0], (bi.get(a[0]) || '') + 'tf:' + a[1].join(',') + ':' + a[2]); });
				w('linkProgram', (a, d) => { cur += d; });
				w('getProgramParameter', (a, d) => { if (a[1] === 0x8B82) { T.push([Math.round(performance.now()), +(cur + d).toFixed(1), at.get(a[0]), bi.get(a[0]) || '']); cur = 0; } });
			}).toString() + ')()</script>';
let sh = null;
const rows = []; let asked = false, inGame = 0, fatal = 0, last = Date.now();
const srv = http.createServer((req, res) => {
	const u = new URL(req.url, 'http://x');
	asked = true;
	if (u.pathname === '/__sh') { const b = []; req.on('data', (c) => b.push(c)).on('end', () => { sh = JSON.parse(Buffer.concat(b).toString()); res.end(); }); return; }
	if (u.pathname === '/__log') { let b = ''; req.on('data', (c) => b += c).on('end', () => { last = Date.now(); for (const r of JSON.parse(b)) { rows.push(r); if (r[0] === 'L') { if (!inGame && r[2].startsWith('GAME playing: frame')) inGame = r[1]; if (r[2].includes('GAME FAIL')) fatal = r[2]; } } res.end(A.shaders && !sh && inGame && rows.at(-1)[1] > inGame + secs - 8 ? 'sh' : ''); }); return; }
	const f = path.join(dir, u.pathname === '/' ? 'index.html' : path.normalize(decodeURIComponent(u.pathname)));
	if (!f.startsWith(dir + path.sep) || !fs.existsSync(f)) { res.writeHead(404); return res.end(); }
	let body = fs.readFileSync(f); if (f.endsWith('index.html')) body = body.toString().replace('<head>', () => inject + (A.inject ? '<script>' + fs.readFileSync(A.inject, 'utf8') + '</script>' : '') + (A.shaders ? shInject : ''));
	res.writeHead(200, { 'Content-Type': MIME[path.extname(f)] || 'application/octet-stream', 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp', 'Cross-Origin-Resource-Policy': 'same-origin', 'Cache-Control': 'no-store' }); res.end(body);
});
await new Promise((r) => srv.listen(Number(A.keep || 0), HOST, r)); const origin = `http://${HOST}:${srv.address().port}`;
const args = ['--auto', `--seed=${A.seed || 3826}`, `--opponents=${A.opp || 2}`, '--ai=4', '--perf', `--advance=${secs + 600}`, ...(A.extra ? A.extra.split(',') : [])];
const url = `${origin}/?data=${encodeURIComponent(data)}${A.query ? '&' + A.query : ''}&args=${encodeURIComponent(args.join(','))}`;
const prof = `C:\\Users\\Public\\bfme2perf-${A.keep ? 'keep-' + A.keep : name + '-' + Date.now()}`, edge = A.edge || 'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe';
const psOnce = (c) => { try { return execFileSync('prlctl', ['exec', VM, '--current-user', 'powershell', '-NoProfile', '-EncodedCommand', Buffer.from("$ProgressPreference='SilentlyContinue';" + c, 'utf16le').toString('base64')], { encoding: 'utf8', timeout: 60000 }); } catch (e) { return 'HATA ' + e.message.slice(0, 300); } };
// prlctl ara sira hicbir sey calistirmadan "Invalid argument" ya da "Unable to open new session" doner; yalniz o durumlarda yeniden denenir
const ps = (c) => { let r = ''; for (let i = 0; i < 4; i++) { r = psOnce(c); if (!/Invalid argument|Unable to open new session/.test(r)) break; Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 4000); } return r; };
const busy = ps(`$n=@(Get-CimInstance Win32_Process -Filter "Name='msedge.exe'" | Where-Object { $_.CommandLine -like '*bfme2perf-*' }).Count; "ACIK=$n"`);
if (!/ACIK=0\b/.test(busy)) { console.log(`HATA: VM'de onceki olcumun tarayicisi acik ya da VM cevap vermiyor: ${busy.trim().slice(0, 200)}`); process.exit(1); }
const launch = () => ps(`Start-Process -FilePath '${edge}' -ArgumentList '--user-data-dir=${prof}','--no-first-run','--no-default-browser-check','--mute-audio',${A.window ? `'--window-size=${A.window}'` : "'--start-maximized'"},'--disable-features=CalculateNativeWinOcclusion','--unsafely-treat-insecure-origin-as-secure=${origin}','"${url}"'`).trim();
console.log(launch());
// prlctl bazen "Invalid argument" ile Edge'i hic acmadan doner: 25 sn'de sayfa istegi gelmediyse bir kez daha acilir, yine olmazsa olcum biter
for (let i = 0; i < 2 && !asked; i++) { for (let k = 0; k < 50 && !asked; k++) await new Promise((r) => setTimeout(r, 500)); if (!asked && i === 0) console.log('Edge acilmadi, yeniden deneniyor', launch()); }
if (!asked) { console.log("HATA: Edge VM'de acilmadi"); process.exit(1); }
const gfile = `C:\\Users\\Public\\bfme2guest-${name}`;
if (A.guest) ps(`[IO.File]::WriteAllText('${gfile}.ps1',[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('${fs.readFileSync(A.guest).toString('base64')}'))); Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile','-ExecutionPolicy','Bypass','-File','${gfile}.ps1' -RedirectStandardOutput '${gfile}.txt'`);
const t = Date.now(); while (!fatal && Date.now() - t < (inGame ? 1e9 : Number(A.boot || 300) * 1000) && !(inGame && rows.at(-1)[1] > inGame + secs)) { await new Promise((r) => setTimeout(r, 500)); if (inGame && Date.now() - last > 60000) { console.log('sayfa sustu'); break; } }
try { execFileSync('prlctl', ['capture', VM, '--file', path.join(out, name + '.png')]); } catch {}
// Kapandigi dogrulanir: acik kalan bir test sekmesi (~1 GB) sonraki olcumu bozar.
const base = path.win32.basename(prof), left = `@(Get-CimInstance Win32_Process -Filter "Name='msedge.exe'" | Where-Object { $_.CommandLine -like '*${base}*' })`;
let closed = false;
for (let i = 0; i < 4 && !closed; i++) closed = /KALAN=0\b/.test(ps(`${left} | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }; Start-Sleep 2; ${A.keep ? '' : `Remove-Item -Recurse -Force -ErrorAction SilentlyContinue '${prof}';`} "KALAN=$(${left}.Count)"`));
if (!closed) { console.log(`HATA: ${base} tarayicisi kapanmadi; sonraki olcum gecersiz olur`); process.exitCode = 1; }
if (A.guest) fs.writeFileSync(path.join(out, name + '.guest.txt'), ps(`Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.CommandLine -like '*${path.win32.basename(gfile)}.ps1*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }; Start-Sleep 1; Get-Content '${gfile}.txt'; Remove-Item -Force '${gfile}.ps1','${gfile}.txt'`));
fs.writeFileSync(path.join(out, name + '.json'), JSON.stringify({ name, inGame, fatal, rows, sh }));
const L = rows.filter((r) => r[0] === 'T'), F = rows.filter((r) => r[0] === 'F' && inGame && r[1] > inGame);
console.log(`== ${name}: oyunda ${inGame}s ${fatal || ''}\nyukleme bloklari (sn, ms): ${JSON.stringify(L.filter((r) => r[1] < (inGame || 1e9)).sort((a, b) => b[2] - a[2]).slice(0, 7).map((r) => r.slice(1)))}`);
if (F.length) console.log(`mac: ort fps ${(F.reduce((a, r) => a + r[2], 0) / (F.at(-1)[1] - inGame)).toFixed(1)}, en uzun kareler ms ${F.map((r) => r[3]).sort((a, b) => b - a).slice(0, 5)}`);
for (const r of rows) if (r[0] === 'L' && /BFME2Shaders|GAME shaders|GAME load:|OPFS sync complete|WebGL|OpenGL|SCRIPT ERROR|FAIL/.test(r[2])) console.log(r[1], r[2].slice(0, 200));
process.exit(0);
