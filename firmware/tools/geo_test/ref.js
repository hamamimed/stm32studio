// Essais de l'appli « geo » : exécute le script de Cercle_et_triangles.html (sans navigateur)
// et écrit les résultats attendus, comparés ensuite par geo_test.c aux formules du firmware.
// node ref.js "Cercle et triangles.html" > cases.txt
'use strict';
const fs = require('fs'), vm = require('vm');
const html = fs.readFileSync(process.argv[2], 'utf8');
let js = html.slice(html.indexOf('<script>{') + 8, html.lastIndexOf('}</script>') + 1);
// expose les fonctions de calcul avant le démarrage de l'interface
const hook = 'tab(S.t);size();';
if (!js.includes(hook)) throw Error('point d\'accroche introuvable');
js = js.replace(hook, 'globalThis.__T={F,tri,setS:o=>{S={...S,...o}}};' + hook);

// faux DOM : tout objet accepte toutes les propriétés et tous les appels
const mk = () => { const store = {}; const f = function () { return mk(); };
  return new Proxy(f, { get: (t, p) => p in store ? store[p] : p === Symbol.toPrimitive ? () => '' : p === Symbol.iterator ? function* () {} : p === 'children' ? [] : p === 'length' ? 0 : mk(),
    set: (t, p, v) => { store[p] = v; return true; }, apply: () => mk() }); };
const els = {};
const ctx = { Math, Intl, JSON, Object, Array, Number, String, Error, Symbol, Map, Set, isNaN, parseFloat,
  document: { getElementById: id => els[id] ??= mk(), querySelector: () => mk(), activeElement: mk() },
  localStorage: { getItem: () => null, setItem: () => {} }, ResizeObserver: function () { return mk(); },
  requestAnimationFrame: () => 0, cancelAnimationFrame: () => {}, addEventListener: () => {}, scrollTo: () => {},
  setTimeout: () => 0, clearTimeout: () => {}, Event: function () {}, getComputedStyle: () => mk(), console };
ctx.globalThis = ctx;
try { vm.runInNewContext(js, ctx); } catch (e) { if (!ctx.__T) throw e; }
const { F, tri, setS } = ctx.__T;

// textes en ASCII, comme dans le firmware (polices Montserrat de LVGL : ASCII + °)
const tr = s => String(s).normalize('NFD').replace(/[\u0300-\u036f]/g, '').replace(/cm²/g, 'cm2').replace(/²/g, '^2')
  .replace(/×/g, '*').replace(/−/g, '-').replace(/π(?=[a-z])/g, 'pi*').replace(/π/g, 'pi').replace(/α/g, 'alpha')
  .replace(/θ/g, 'theta').replace(/√/g, 'rac').replace(/⊥/g, '_|_').replace(/½/g, '1/2').replace(/ₐ/g, 'a').replace(/[\u202f\u00a0]/g, ' ');
const out = [], rows = L => L.forEach(r => out.push(['R', r.id, r.nom, r.f, r.calc, r.v].map(tr).join('\t')));
const D = 180 / Math.PI, PI = Math.PI;

// cercle : rayons et angles variés
const RS = [5, 0.3, 1, 2.345, 12.5, 100, 0.05, 0.004, 1234.5678, 1e6, 7.1, 3.14159, 0.1, 0.095, 0.0995];
const AL = [1, 2, 45, 70, 90, 179, 180, 181, 270, 359];
for (const r of RS) for (const al of AL) { setS({ r, al }); out.push(`C ${r} ${al}`); rows(F.c()); }

// triangles : formes du HTML, points aimantés, points quelconques (graine fixe)
let seed = 12345; const rnd = () => (seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648;
const TS = [[[0, 0], [6, 0], [2, 4]], [[0, 0], [6, 0], [3, 3 * Math.sqrt(3)]], [[0, 0], [4, 0], [2, 5]], [[0, 0], [4, 0], [0, 3]], [[0, 0], [5, 0], [-2, 3]],
  [[0, 0], [1, 0], [0, 1]], [[-1.5, 0.5], [2.5, -3], [0.5, 4]], [[0, 0], [1000, 0], [3, 2000]], [[0.1, 0.2], [0.35, 0.2], [0.2, 0.31]]];
for (let i = 0; i < 60; i++) { const z = i < 30 ? 0.5 : 0; const q = () => { const v = (rnd() - .5) * 20; return z ? Math.round(v / z) * z : v; };
  const P = [[q(), q()], [q(), q()], [q(), q()]]; const T = tri(P); if (T.s >= Math.max(T.a, T.b, T.c) ** 2 * .01) TS.push(P); }
const kind = T => { const eq = (x, y) => Math.abs(x - y) < .005 * Math.max(x, y), e = [eq(T.a, T.b), eq(T.b, T.c), eq(T.a, T.c)], cn = e.filter(Boolean).length, R = Math.abs(Math.max(T.A, T.B, T.C) - 90) < .05;
  return cn > 1 ? 'équilatéral' : cn && R ? 'rectangle isocèle' : cn ? 'isocèle' : R ? 'rectangle' : 'quelconque'; };
for (const P of TS) { setS({ P }); out.push('T ' + P.flat().join(' ')); rows(F.t()); out.push('K|' + tr(kind(tri(P)))); }

// saisie « Résoudre un triangle » (copie de solve() du HTML, sans le DOM)
const solve = (m, V) => { for (const q of m) if (!(V[q] > 0 && V[q] <= 1e6)) return 'E';
  let { a, b, c, A, B } = V;
  if (m == 'abc') { if (a + b <= c * 1.00001 || a + c <= b * 1.00001 || b + c <= a * 1.00001) return 'E'; A = Math.acos((b * b + c * c - a * a) / (2 * b * c)) * D; }
  if (m == 'bcA' && A >= 180) return 'E';
  if (m == 'cAB') { if (A + B >= 180) return 'E'; b = c * Math.sin(B / D) / Math.sin((180 - A - B) / D); }
  return [[0, 0], [c, 0], [b * Math.cos(A / D), b * Math.sin(A / D)]]; };
const SV = [['abc', { a: 3, b: 4, c: 5 }], ['abc', { a: 1, b: 2, c: 5 }], ['abc', { a: 7.5, b: 6.2, c: 4.4 }], ['bcA', { b: 4, c: 6, A: 60 }], ['bcA', { b: 4, c: 6, A: 190 }],
  ['cAB', { c: 5, A: 30, B: 60 }], ['cAB', { c: 5, A: 100, B: 90 }], ['abc', { a: 0, b: 4, c: 5 }], ['bcA', { b: 2.5, c: 3.3, A: 123.4 }]];
for (const [m, V] of SV) { const r = solve(m, V), k = ['abc', 'bcA', 'cAB'].indexOf(m), v = ['a', 'b', 'c', 'A', 'B'].map(q => V[q] ?? 0);
  out.push(`S ${k} ${v.join(' ')}`); if (r == 'E') out.push('E'); else { setS({ P: r }); rows(F.t()); } }

// saisie du cercle (inv du HTML)
const inv = [v => v, v => v / 2, v => v / 2 / PI, v => Math.sqrt(v / PI)];
for (const f of [0, 1, 2, 3]) for (const v of [1, 10, 31.4159, 78.54, 0.5]) { setS({ r: inv[f](v), al: 70 }); out.push(`I ${f} ${v}`); rows(F.c()); }
// trigo : angles remarquables, quelconques, saisis au clavier
for (const th of [0, 1, 30, 40, 45, 60, 89, 90, 91, 120, 135, 150, 180, 210, 225, 240, 270, 300, 315, 330, 359, 360, 37.5, 12.34, 0.001, 299.99]) { setS({ th }); out.push(`G ${th}`); rows(F.g()); }
// théorèmes : positions par défaut puis positions tirées au hasard (acceptées par ok())
const OKF = (() => { const i = js.indexOf('function ok('); return null; })();
const q0 = { 1: [210, 330, 90], 2: [180, 60], 3: [210, 330, 160, 110, 70], 4: [200, 320, 50, 120], 5: [35], 6: [0, 1.9], 7: [270, 30, 150], 8: [215, 325] };
const NP = { 1: 3, 2: 2, 3: 5, 4: 4, 5: 1, 6: 2, 7: 3, 8: 2 };
const emit = (q, r) => { setS({ q, r }); out.push('H ' + r + ' ' + [1, 2, 3, 4, 5, 6, 7, 8].map(h => q[h].join(',')).join(' ')); rows(F.h()); };
emit(q0, 5);
for (let i = 0; i < 60; i++) { const q = {}; for (const h in q0) q[h] = h == 6 ? [Math.round(rnd() * 3600) / 10, 1.2 + rnd() * 4.8] : Array.from({ length: NP[h] }, () => i < 30 ? Math.round(rnd() * 359) : rnd() * 360);
  emit(q, [5, 1, 2.5, 7.25, 100, 0.3][i % 6]); }
// ok() du HTML sur des positions au hasard
const okS = js.slice(js.indexOf('function ok('), js.indexOf('const f4='));
const md = x => ((x % 360) + 360) % 360, sp = (a, b, c) => { const s = md(b - a); return md(c - a) < s ? [b, 360 - s] : [a, s] }, sho = q => { const s = md(q[1] - q[0]); return s > 180 ? s - 360 : s };
const ok = new Function('md', 'sp', 'sho', 'abs', okS + ';return ok')(md, sp, sho, Math.abs);
for (let i = 0; i < 400; i++) { const h = 1 + (i % 8), q = h == 6 ? [rnd() * 360, rnd() * 7] : Array.from({ length: NP[h] }, () => Math.round(rnd() * 359)); out.push(`O ${h} ${q.join(' ')} ${ok(h, q) ? 1 : 0}`); }
console.log(out.join('\n'));
