// Essais des blocs « Formules » : compare les blocs du studio (GEOB, dans stm32studio-pc_vN.html) aux fonctions
// de Cercle_et_triangles.html, puis écrit les cas pour blk_test.c (qui compare geo_blk.c du firmware).
// node ref_blk.js "Cercle et triangles.html" ../../../studio/stm32studio-pc_v29.html > blk_cases.txt
'use strict';
const fs = require('fs'), vm = require('vm');
const html = fs.readFileSync(process.argv[2], 'utf8'), studio = fs.readFileSync(process.argv[3], 'utf8');
let js = html.slice(html.indexOf('<script>{') + 8, html.lastIndexOf('}</script>') + 1);
const hook = 'tab(S.t);size();';
if (!js.includes(hook)) throw Error('point d\'accroche introuvable');
js = js.replace(hook, 'globalThis.__T={elec,phy,prb,getS:()=>S,kgf,FN_,Ap,CB,phi};' + hook);
const mk = () => { const store = {}; const f = function () { return mk(); };
  return new Proxy(f, { get: (t, p) => p in store ? store[p] : p === Symbol.toPrimitive ? () => '' : p === Symbol.iterator ? function* () {} : p === 'children' ? [] : p === 'length' ? 0 : mk(),
    set: (t, p, v) => { store[p] = v; return true; }, apply: () => mk() }); };
const ctx = { Math, Intl, JSON, Object, Array, Number, String, Error, Symbol, Map, Set, isNaN, parseFloat, BigInt,
  document: { getElementById: () => mk(), querySelector: () => mk(), activeElement: mk(), createElement: () => mk() },
  localStorage: { getItem: () => null, setItem: () => {} }, ResizeObserver: function () { return mk(); },
  requestAnimationFrame: () => 0, cancelAnimationFrame: () => {}, addEventListener: () => {}, scrollTo: () => {},
  setTimeout: () => 0, clearTimeout: () => {}, Event: function () {}, getComputedStyle: () => mk(), console };
ctx.globalThis = ctx;
try { vm.runInNewContext(js, ctx); } catch (e) { if (!ctx.__T) throw e; }
const X = ctx.__T, S = X.getS();
// blocs du studio
const a0 = studio.indexOf('const GEOB='), a1 = studio.indexOf('})();', a0) + 4;
const GEOB = vm.runInNewContext(studio.slice(a0, a1).replace('const GEOB=', '(') + ')', { Math });
const E0 = JSON.parse(JSON.stringify(S.E)), PI = Math.PI, rd = PI / 180;
const ac = (x, y, z) => Math.acos(Math.max(-1, Math.min(1, (y * y + z * z - x * x) / (2 * y * z)))) * 180 / PI;   // tri() du HTML
// référence HTML pour chaque formule
const REF = {
  0: (r) => [PI * r * r, 2 * PI * r],
  1: (r, a) => { const t = a * rd; return [r * t, 2 * r * Math.sin(t / 2)]; },
  2: (a, b) => [Math.sqrt(a * a + b * b), a * b / 2],
  3: (a, b, c) => { const p = (a + b + c) / 2; return [Math.sqrt(p * (p - a) * (p - b) * (p - c)), a + b + c]; },
  4: (a, b, c) => [ac(c, a, b), ac(a, b, c)],
  5: (a, A, B) => [a * Math.sin(B * rd) / Math.sin(A * rd), a * Math.sin((180 - A - B) * rd) / Math.sin(A * rd)],
  6: (t, h) => [h * Math.sin(t * rd), h * Math.cos(t * rd)],
  7: (P, D, r) => { Object.assign(S.Y, { P, D, r }); return [X.kgf(X.Ap()), X.FN_(X.Ap())]; },
  8: (P, U, ph) => { S.E = { ...E0, P, U, ph: ph >= 2 ? 3 : 1, au: 1, ty: 'as', st: 'dir' }; const e = X.elec(); return [e.I, e.In ?? 0]; },
  9: (P, L, ph) => { const p = ph >= 2 ? 3 : 1; S.E = { ...E0, P, L, U: p == 3 ? 400 : 230, ph: p, au: 1, ty: 'as', st: 'dir', mat: 'Cu', po: 'B2', iso: 'PVC', T: 30, gr: 1, dv: 5 };
    const e = X.elec(); return [e.s, e.s ? e.du : 0]; },
  10: (h, g) => { Object.assign(S.N, { sc: 'chu', h, g }); const R = X.phy(); return [R.T, R.v]; },
  11: (v0, th, h0) => { Object.assign(S.N, { sc: 'tir', v0, th, h0, g: 9.81 }); const R = X.phy(); return [R.x, R.T]; },
  12: (n, p, k) => { Object.assign(S.B, { sc: 'pie', n, p, k }); const R = X.prb(); let s = 0; for (let i = 0; i <= k && i <= n; i++) s += R.P[i]; return [R.P[k] ?? 0, s]; },
  13: (mu, sg, x) => { const z = (x - mu) / sg; return [X.phi(z), z]; },
};
let seed = 12345; const rnd = () => (seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648;
const pick = L => L[Math.floor(rnd() * L.length)], U = (a, b) => +(a + (b - a) * rnd()).toPrecision(4);
const GEN = {
  0: () => [U(0, 100)], 1: () => [U(0, 50), U(0, 360)], 2: () => [U(0, 50), U(0, 50)],
  3: () => [U(1, 20), U(1, 20), U(1, 20)], 4: () => [U(1, 20), U(1, 20), U(1, 20)], 5: () => [U(1, 20), U(5, 120), U(5, 55)],
  6: () => [U(-360, 360), U(0, 10)], 7: () => [U(.1, 700), U(5, 300), U(50, 100)],
  8: () => [pick([.12, .18, .25, .37, .55, .75, 1.1, 1.5, 2.2, 3, 4, 5.5, 7.5, 11, 15, 18.5, 22, 30, 37, 45, 55, 75, 90, 110, 132, 160, 200, 250, 315, U(.1, 400)]), pick([230, 400, 690, U(100, 700)]), pick([1, 3])],
  9: () => [pick([.37, .75, 1.5, 2.2, 4, 7.5, 11, 15, 22, 37, 55, 75, 110, 160, 250, U(.1, 300)]), pick([5, 10, 30, 50, 100, 200, U(1, 500)]), pick([1, 3])],
  10: () => [U(.1, 500), pick([9.81, 1.62, 3.71, 24.79, U(1, 30)])], 11: () => [U(1, 100), U(0, 90), U(0, 50)],
  12: () => { const n = Math.floor(rnd() * 60); return [n, pick([.5, .1, .25, U(0, 1)]), Math.floor(rnd() * (n + 1))]; },
  13: () => [U(-50, 200), U(.5, 30), U(-100, 300)],
};
const same = (x, y) => (Number.isNaN(x) && Number.isNaN(y)) || x === y || Math.abs(x - y) <= 1e-9 * Math.max(1, Math.abs(y));
let bad = 0, n = 0; const out = [];
for (let code = 0; code < 14; code++) for (let i = 0; i < 300; i++) {
  const v = GEN[code](), w = [v[0], v[1] ?? 0, v[2] ?? 0], r = REF[code](...v), g = GEOB(code, ...w); n++;
  if (!same(g[0], r[0]) || !same(g[1], r[1])) { if (bad++ < 20) console.error('studio != HTML', code, v, g, r); }
  out.push([code, ...w, ...g].map(x => Number.isNaN(x) ? 'nan' : String(x)).join(' '));
}
console.error(`${n} cas, studio contre HTML : ${bad} différences`);
console.log(out.join('\n'));
