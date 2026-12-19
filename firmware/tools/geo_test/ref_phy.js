// Essais des onglets Piston, Électricité, Forces, Probabilités de l'appli « geo » : exécute le script de
// Cercle_et_triangles.html et écrit les résultats attendus, comparés par phy_test.c à geo_phy.c.
// node ref_phy.js "Cercle et triangles.html" > phy_cases.txt
'use strict';
const fs = require('fs'), vm = require('vm');
const html = fs.readFileSync(process.argv[2], 'utf8');
let js = html.slice(html.indexOf('<script>{') + 8, html.lastIndexOf('}</script>') + 1);
const hook = 'tab(S.t);size();';
if (!js.includes(hook)) throw Error('point d\'accroche introuvable');
js = js.replace(hook, 'globalThis.__T={F,elec,panE,getS:()=>S,PKW,typ};' + hook);
const mk = () => { const store = {}; const f = function () { return mk(); };
  return new Proxy(f, { get: (t, p) => p in store ? store[p] : p === Symbol.toPrimitive ? () => '' : p === Symbol.iterator ? function* () {} : p === 'children' ? [] : p === 'length' ? 0 : mk(),
    set: (t, p, v) => { store[p] = v; return true; }, apply: () => mk() }); };
let cap = [];
const els = { e_s: { replaceChildren: (...a) => { cap = a.map(x => x.textContent); } } };
const ctx = { Math, Intl, JSON, Object, Array, Number, String, Error, Symbol, Map, Set, isNaN, parseFloat, BigInt,
  document: { getElementById: id => els[id] ??= mk(), querySelector: () => mk(), activeElement: mk(), createElement: () => mk() },
  localStorage: { getItem: () => null, setItem: () => {} }, ResizeObserver: function () { return mk(); },
  requestAnimationFrame: () => 0, cancelAnimationFrame: () => {}, addEventListener: () => {}, scrollTo: () => {},
  setTimeout: () => 0, clearTimeout: () => {}, Event: function () {}, getComputedStyle: () => mk(), console };
ctx.globalThis = ctx;
try { vm.runInNewContext(js, ctx); } catch (e) { if (!ctx.__T) throw e; }
const X = ctx.__T, S = () => X.getS();
// même transcription que geo_tr() du firmware
const SUPM = { '⁰': '0', '¹': '1', '²': '2', '³': '3', '⁴': '4', '⁵': '5', '⁶': '6', '⁷': '7', '⁸': '8', '⁹': '9', '⁺': '+', '⁻': '-', 'ⁿ': 'n', 'ᵘ': 'u', 'ᵛ': 'v' };
const TRM = { '\u00a0': ' ', '\u202f': ' ', '\u2009': ' ', '−': '-', '–': '-', '—': '-', '·': '.', 'µ': 'u', '½': '1/2', '±': '+/-', '«': '"', '»': '"',
  'α': 'alpha', 'θ': 'theta', 'φ': 'phi', 'η': 'eta', 'ρ': 'rho', 'λ': 'lambda', 'Δ': 'Delta', 'Σ': 'Somme', '√': 'rac', '∛': 'rac3', '⊥': '_|_', 'ₐ': 'a',
  'ᵢ': 'i', '₊': '+', '₋': '-', 'ᵉ': 'e', '≈': '~', '≥': '>=', '≤': '<=', '≠': '!=', '→': '->', '⇒': '=>', '↗': '/', '↘': '\\', '′': "'", '∞': 'inf',
  'ℝ': 'R', '∅': 'vide', '‖': '||', '…': '...', '∫': 'int', 'Œ': 'OE', 'œ': 'oe', '×': '*', '÷': '/' };
for (let i = 0; i < 10; i++) TRM[String.fromCharCode(0x2080 + i)] = String(i);
const tr = s => { const A = [...String(s)]; let o = '';
  for (let i = 0; i < A.length; i++) { const c = A[i];
    if (c.charCodeAt(0) < 128 || c == '°') { o += c; continue; }
    if (SUPM[c]) { let run = '', j = i, n = 0; while (j < A.length && SUPM[A[j]]) { run += SUPM[A[j]]; j++; n++; }
      o += n == 1 && c == '²' && o.endsWith('cm') ? '2' : run.length == 1 || /^\d+$/.test(run) ? '^' + run : '^(' + run + ')'; i = j - 1; continue; }
    if (c == 'π') { o += 'pi' + (/[a-z]/.test(A[i + 1] || '') ? '*' : ''); continue; }
    if (TRM[c] !== undefined) { o += TRM[c]; continue; }
    const d = c.normalize('NFD')[0]; o += d.charCodeAt(0) < 128 ? d : '?'; }
  return o; };
const out = [], L = (...a) => out.push(a.map(tr).join('\t'));
const num = v => String(v);
const rows = L => L.forEach(r => out.push(['R', r.id, r.nom, r.f, r.calc, r.v].map(tr).join('\t')));
let seed = 4242; const rnd = () => (seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648;
const pk = a => a[Math.floor(rnd() * a.length)];
const input = (id, v) => { const t = mk(); t.value = String(v); els.err = mk(); els[id].oninput({ target: t }); return t['aria-invalid'] !== undefined || t.setAttribute === undefined ? null : null; };
const errOf = () => { const m = els.err && els.err.textContent; return typeof m === 'string' ? m : ''; };

// ---- Piston
const PV = [[100, 50, 28, 300, 90, 10], [6, 50, 20, 100, 100, 60], [160, 63, 36, 400, 90, 20], [200, 80, 45, 250, 85, 8], [60, 80, 0, 80, 95, 100], [0.1, 5, 0, 1, 10, 0.01], [1500, 1000, 999, 10000, 100, 10000], [12.34, 32, 12, 150, 92.5, 3.3]];
for (let i = 0; i < 40; i++) PV.push([+(rnd() * 300 + .1).toFixed(rnd() < .5 ? 0 : 2), Math.round(rnd() * 200 + 5), 0, Math.round(rnd() * 2000 + 1), Math.round(rnd() * 90 + 10), +(rnd() * 100 + .01).toFixed(2)]);
for (const v of PV) { if (v[2] === 0 && rnd() < .7) v[2] = Math.round(rnd() * (v[1] - 1)); for (const dir of [1, -1]) {
  Object.assign(S().Y, { P: v[0], D: v[1], d: v[2], c: v[3], r: v[4], q: v[5], dir, s: .45 }); out.push(['#P', ...v, dir].join(' ')); rows(X.F.p()); } }
// saisie de la force
for (const [m, dir, P, D, d, r, kg] of [['P', 1, 100, 50, 28, 90, 1500], ['P', -1, 100, 50, 28, 90, 1500], ['P', 1, 100, 50, 28, 90, 1e7], ['P', 1, 100, 50, 28, 90, 0], ['D', 1, 100, 50, 28, 90, 2000],
  ['D', -1, 100, 50, 28, 90, 2000], ['D', 1, 100, 50, 28, 90, 10], ['D', 1, 1, 50, 28, 90, 1e7], ['D', -1, 200, 63, 36, 90, 20000], ['P', 1, 6, 50, 20, 100, 1.5], ['P', -1, 6, 50, 49, 100, 50]]) {
  Object.assign(S().Y, { m, dir, P, D, d, r }); out.push(['#F', m == 'P' ? 0 : 1, dir, P, D, d, r, kg].join(' '));
  const t = mk(); t.value = String(kg).replace('.', ','); els.err = mk(); X.F.p; const el = ctx.document.getElementById('p_F'); try { el.oninput({ target: t }); } catch (e) {}
  const m2 = els.err.textContent; out.push(typeof m2 === 'string' && m2 ? 'E\t' + tr(m2) : `= ${S().Y.P} ${S().Y.D}`); }

// ---- Électricité
const TY = ['as', 'sy', 're'], ST = ['dir', 'yd', 'var'], MAT = ['Cu', 'Al'], ISO = ['PVC', 'XLPE'], PO = ['B2', 'C'], GR = [1, 2, 3, 4, 6, 9];
const EK = ['ty', 'ph', 'U', 'P', 'au', 'eta', 'cos', 'L', 'mat', 'iso', 'po', 'T', 'gr', 'dv', 'st', 'pp', 'g', 'cv', 'f', 'iea', 'ie', 'la'];
const ecase = o => { const y = S().E; Object.assign(y, o); out.push('#E ' + EK.map(k => y[k]).join(' ')); };
const EC = [{}, { ph: 1, U: 230 }, { st: 'yd' }, { st: 'var' }, { st: 'var', ph: 1, U: 230 }, { ty: 're', P: 3 }, { ty: 'sy', P: 22 }, { ty: 'as', ph: 1, U: 230, P: 0.75 }, { P: 315, L: 200 }, { P: 0.12, L: 2000 }];
const base = { ...S().E };
const ecs = EC.map(o => ({ ...base, ...o }));
for (let i = 0; i < 300; i++) { const ph = rnd() < .35 ? 1 : 3;
  ecs.push({ ...base, ty: pk(TY), ph, U: rnd() < .8 ? (ph == 3 ? 400 : 230) : pk([12, 24, 110, 690, 1000, 380, 415]), P: rnd() < .7 ? pk(X.PKW) : +(rnd() * 400 + .01).toFixed(3), au: rnd() < .7 ? 1 : 0,
    eta: +(rnd() * 90 + 10).toFixed(1), cos: +(rnd() * .9 + .1).toFixed(2), L: Math.round(rnd() < .5 ? rnd() * 100 + 1 : rnd() * 2000 + 1), mat: pk(MAT), iso: pk(ISO), po: pk(PO), T: Math.round(rnd() * 50 + 10), gr: pk(GR),
    dv: +(rnd() * 14.5 + .5).toFixed(1), st: pk(ST), pp: pk([1, 2, 3, 4]), g: +(rnd() * 20).toFixed(1), cv: +(rnd() * .2 + .8).toFixed(2), iea: rnd() < .6 ? 1 : 0, ie: +(rnd() * 100 + .1).toFixed(2), la: Math.round(rnd() * 499 + 1) }); }
for (const o of ecs) { ecase(o); const y = S().E; const L = X.F.e(); rows(L); cap = []; X.panE(); out.push('S\t' + cap.map(tr).join('|')); out.push(`V ${y.eta} ${y.cos} ${y.ie}`); }
// saisie du courant
for (const [o, I] of [[{}, 15], [{ ph: 1, U: 230 }, 10], [{ au: 0, eta: 85, cos: .8 }, 100], [{ st: 'var' }, 20], [{ ty: 're' }, 13], [{}, 2500], [{}, 0.001], [{ ty: 'as', ph: 1, U: 230 }, 4.2]]) {
  ecase({ ...base, ...o }); out.push('#I ' + I); const t = mk(); t.value = String(I); els.err = mk(); const P0 = S().E.P; try { ctx.document.getElementById("e_I").oninput({ target: t }); } catch (e) {}
  const m2 = els.err.textContent; out.push(typeof m2 === 'string' && m2 ? 'E' : `= ${S().E.P}`); S().E.P = P0; }
process.stdout.write(out.join('\n') + '\n');
