// Essais des onglets Piston, Électricité, Forces, Probabilités de l'appli « geo » : exécute le script de
// Cercle_et_triangles.html et écrit les résultats attendus, comparés par phy_test.c à geo_phy.c.
// node ref_phy.js "Cercle et triangles.html" > phy_cases.txt
'use strict';
const fs = require('fs'), vm = require('vm');
const html = fs.readFileSync(process.argv[2], 'utf8');
let js = html.slice(html.indexOf('<script>{') + 8, html.lastIndexOf('}</script>') + 1);
const hook = 'tab(S.t);size();';
if (!js.includes(hook)) throw Error('point d\'accroche introuvable');
js = js.replace(hook, 'globalThis.__T={F,elec,panE,getS:()=>S,PKW,typ,stepN,stepB,fixB,codeN,ninv,nudN,moveB,nudB,SL,getW:()=>W,setBS:v=>{BS=v;BK=JSON.stringify(barr().map(k=>S.B[k]))+S.B.sc+S.B.ev+S.B.re+S.B.al+S.B.nr+S.B.bk}};' + hook);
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
const SUPM = { '⁰': '0', '¹': '1', '²': '2', '³': '3', '⁴': '4', '⁵': '5', '⁶': '6', '⁷': '7', '⁸': '8', '⁹': '9', '⁺': '+', '⁻': '-', 'ⁿ': 'n', 'ᵘ': 'u', 'ᵛ': 'v', 'ᵏ': 'k', 'ᵗ': 't', 'ᴸ': 'L' };
const TRM = { '\u00a0': ' ', '\u202f': ' ', '\u2009': ' ', '−': '-', '–': '-', '—': '-', '·': '.', 'µ': 'u', '½': '1/2', '±': '+/-', '«': '"', '»': '"',
  'α': 'alpha', 'θ': 'theta', 'φ': 'phi', 'η': 'eta', 'ρ': 'rho', 'λ': 'lambda', 'Δ': 'Delta', 'Σ': 'Somme', '√': 'rac', '∛': 'rac3', '⊥': '_|_', 'ₐ': 'a',
  'ᵢ': 'i', '₊': '+', '₋': '-', 'ᵉ': 'e', '≈': '~', '≥': '>=', '≤': '<=', '≠': '!=', '→': '->', '⇒': '=>', '↗': '/', '↘': '\\', '′': "'", '∞': 'inf',
  'ℝ': 'R', '∅': 'vide', '‖': '||', '…': '...', '∫': 'int', 'Œ': 'OE', 'œ': 'oe', '×': '*', '÷': '/', 'μ': 'mu', 'σ': 'sigma', 'Φ': 'Phi', 'Ω': 'Ohm', 'Ā': 'nonA', '∩': ' et ', '•': '*', '←': '<-' };
for (let i = 0; i < 10; i++) TRM[String.fromCharCode(0x2080 + i)] = String(i);
const tr = s => { const A = [...String(s)]; let o = '';
  for (let i = 0; i < A.length; i++) { const c = A[i];
    if (c.charCodeAt(0) < 128 || c == '°') { o += c; continue; }
    if (SUPM[c]) { let run = '', j = i, n = 0; while (j < A.length && SUPM[A[j]]) { run += SUPM[A[j]]; j++; n++; }
      o += n == 1 && c == '²' && o.endsWith('cm') ? '2' : run.length == 1 || /^\d+$/.test(run) ? '^' + run : '^(' + run + ')'; i = j - 1; continue; }
    if (c == '\u0304' && o) { o = o.slice(0, -1) + 'non' + o.slice(-1); continue; }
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

// ---- Forces
const NK = ['h', 'm', 'al', 'mu', 'L', 'th', 'v0', 'h0', 'd', 'm1', 'm2', 'v', 'r', 'mv', 'tf'], NSC = ['chu', 'pen', 'tir', 'gra', 'vir'];
const NPR = { h: [.5, 1000, 1], m: [.01, 1e5, 1], al: [1, 80, 0, 1], mu: [0, 1, 0, .01], L: [.5, 200, 1], th: [1, 89, 0, 1], v0: [1, 500, 1], h0: [0, 100, 0, 1], d: [.01, 1e13, 1], m1: [.01, 1e32, 1], m2: [.01, 1e32, 1],
  v: [5, 400, 0, 5], r: [3, 2000, 1], mv: [50, 1e5, 1], tf: [.1, 30, 0, .1] };
const rv = k => { const [a, b, l] = NPR[k], f = rnd(); if (l) { const v = a * (b / a) ** f; return rnd() < .5 ? +v.toPrecision(2) : +v.toPrecision(6); } const v = a + (b - a) * f; return rnd() < .5 ? Math.round(v) || a : +v.toFixed(3); };
const steps = A => A.forEach(([t, m]) => out.push(['T', t, m].map(tr).join('\t')));
const nbase = { ...S().N };
const ncs = [{}, { sc: 'pen' }, { sc: 'tir' }, { sc: 'gra' }, { sc: 'vir' }, { sc: 'pen', al: 20, mu: .5 }, { sc: 'tir', h0: 15, v0: 12, th: 20 }, { sc: 'gra', m1: 5.972e24, m2: 70, d: 6.371e6 }, { sc: 'gra', m1: 100, m2: 100, d: 1 },
  { sc: 'vir', v: 250, r: 120, mv: 800, tf: 2 }, { sc: 'vir', v: 40, r: 25 }, { sc: 'chu', g: 1.62, h: 1.6, m: 1.3 }, { sc: 'tir', th: 89, v0: 1 }, { sc: 'pen', al: 80, mu: 0 }, { sc: 'chu', m: 1e5, h: 1000 }];
for (let i = 0; i < 400; i++) { const o = { ...nbase, sc: pk(NSC), g: rnd() < .7 ? pk([9.81, 1.62, 3.71, 8.87, 24.79, 10.44]) : +(rnd() * 50 + .01).toFixed(2) }; for (const k of NK) o[k] = rv(k); if (rnd() < .4) o.h0 = 0; ncs.push(o); }
for (const o of ncs) { const y = S().N; Object.assign(y, nbase, o); out.push('#N ' + [NSC.indexOf(y.sc), y.g, ...NK.map(k => y[k])].join(' ')); rows(X.F.n()); steps(X.stepN()); }
// curseur et boutons − +
for (let i = 0; i < 200; i++) { const sc = pk(NSC), y = S().N; Object.assign(y, nbase, { sc }); const ks = { chu: ['h', 'm'], pen: ['al', 'mu', 'm', 'L'], tir: ['th', 'v0', 'h0', 'm'], gra: ['d', 'm1', 'm2'], vir: ['v', 'r', 'mv', 'tf'] }[sc], j = Math.floor(rnd() * ks.length), k = ks[j];
  y[k] = rv(k); const f = rnd() * 1.2 - .1, x = rnd() < .5 ? -1 : 1; X.SL.n = j; S().t = 'n'; out.push(`#M ${NK.indexOf(k)} ${y[k]} ${f} ${x}`); const v0 = y[k]; X.nudN(x); const a = y[k]; out.push(`= ${X.ninv(k, f)} ${a}`); y[k] = v0; }

// ---- Probabilités
const BK = ['nd', 's', 'n', 'p', 'k', 'r', 'b', 't', 'kr', 'pa', 'pb', 'pc', 'mu', 'sg', 'a', 'z', 'no', 'kc', 'lg', 'es', 'vs'], BSCN = ['des', 'pie', 'urn', 'arb', 'nor', 'den', 'cof'], EVS = ['=', '>=', '<='], ALS = ['num', 'let', 'alm', 'alt', 'sym'];
const bbase = { ...S().B };
const bhead = y => '#B ' + [BSCN.indexOf(y.sc), EVS.indexOf(y.ev), y.re, ALS.indexOf(y.al), y.nr, y.bk, ...BK.map(k => y[k])].join(' ');
const XBs = [{}, { sc: 'pie' }, { sc: 'urn' }, { sc: 'arb' }, { sc: 'nor' }, { sc: 'den' }, { sc: 'cof' }, { nd: 1, s: 6 }, { nd: 3, s: 15, ev: '>=' }, { nd: 6, s: 21, ev: '<=' }, { sc: 'pie', n: 10, p: .25, k: 5, ev: '>=' }, { sc: 'pie', n: 12, p: .05, k: 1, ev: '>=' },
  { sc: 'pie', n: 40, p: .5, k: 20, ev: '<=' }, { sc: 'pie', n: 5, p: 0, k: 0 }, { sc: 'pie', n: 5, p: 1, k: 5 }, { sc: 'urn', re: 1 }, { sc: 'urn', r: 2, b: 18, t: 5, kr: 1, ev: '>=' }, { sc: 'urn', r: 0, b: 5, t: 2, kr: 0 },
  { sc: 'arb', pa: .01, pb: .95, pc: .05 }, { sc: 'arb', pa: .4, pb: .3, pc: .3 }, { sc: 'arb', pa: 0, pb: 0, pc: 0 }, { sc: 'arb', pa: 1, pb: 1, pc: 1 }, { sc: 'nor', mu: 0, sg: 1, a: -1, z: 1 }, { sc: 'nor', mu: -50, sg: 3, a: -60, z: -45 },
  { sc: 'nor', mu: 100, sg: 2, a: 95, z: 105 }, { sc: 'den', no: 12, kc: 5 }, { sc: 'den', no: 3, kc: 0 }, { sc: 'den', no: 12, kc: 12 }, { sc: 'cof', al: 'num', lg: 6 }, { sc: 'cof', al: 'alm', lg: 6, es: 5, vs: 1 },
  { sc: 'cof', al: 'alt', lg: 8, es: 1e6, vs: 1e9, bk: 0 }, { sc: 'cof', nr: 1 }, { sc: 'cof', al: 'sym', lg: 12, es: 1e6, vs: 1e9 }, { sc: 'cof', al: 'num', lg: 10, nr: 1, es: 3 }, { sc: 'cof', al: 'num', lg: 1, es: 10 }];
const rb = () => { const o = { sc: pk(BSCN), ev: pk(EVS), re: rnd() < .5 ? 1 : 0, al: pk(ALS), nr: rnd() < .3 ? 1 : 0, bk: rnd() < .5 ? 1 : 0,
  nd: 1 + Math.floor(rnd() * 6), n: 1 + Math.floor(rnd() * 40), p: +(rnd()).toFixed(rnd() < .5 ? 2 : 4), r: Math.floor(rnd() * 21), b: Math.floor(rnd() * 21), pa: +rnd().toFixed(2), pb: +rnd().toFixed(3), pc: +rnd().toFixed(2),
  mu: Math.round(rnd() * 400 - 200), sg: +(rnd() * 50 + .5).toFixed(1), no: 1 + Math.floor(rnd() * 12), lg: 1 + Math.floor(rnd() * 12), vs: +(10 ** (rnd() * 10 - 1)).toPrecision(2) };
  o.s = Math.floor(rnd() * 37); o.k = Math.floor(rnd() * 41); o.t = 1 + Math.floor(rnd() * 10); o.kr = Math.floor(rnd() * 11); o.kc = Math.floor(rnd() * 13); o.es = Math.round(10 ** (rnd() * 6));
  o.a = +(o.mu + (rnd() * 8 - 4) * o.sg).toFixed(1); o.z = +(o.mu + (rnd() * 8 - 4) * o.sg).toFixed(1); return o; };
const bcs = XBs.map(o => ({ ...bbase, ...o }));
for (let i = 0; i < 700; i++) bcs.push({ ...bbase, ...rb() });
for (const o of bcs) { const y = S().B; Object.assign(y, o); X.fixB(); X.setBS(null); out.push(bhead(y)); rows(X.F.b()); steps(X.stepB()); }
// simulation (ligne « sim ») et codes du coffre
for (let i = 0; i < 60; i++) { const y = S().B; Object.assign(y, bbase, rb()); X.fixB(); const N = Math.floor(rnd() * 9000) + 1, h = Math.floor(rnd() * (N + 1)), c = Array.from({ length: 4 }, () => Math.floor(rnd() * N / 4));
  X.setBS({ N, h, c, p: [], l: null }); out.push(bhead(y)); out.push(`! ${N} ${h} ${c.join(' ')}`); rows(X.F.b()); }
for (let i = 0; i < 150; i++) { const y = S().B; Object.assign(y, bbase, rb(), { sc: 'cof' }); X.fixB(); const Nc = y.nr ? null : 0; let idx = Math.floor(rnd() * 1e6); if (rnd() < .3) idx = Math.floor(rnd() * Math.min(9e15, 2 ** 53)); if (rnd() < .1) idx = 0;
  out.push(`#C ${ALS.indexOf(y.al)} ${y.lg} ${y.nr} ${idx}`); out.push('K\t' + X.codeN(idx)); }
// curseur et boutons − +
for (let i = 0; i < 300; i++) { const y = S().B; Object.assign(y, bbase, rb()); X.fixB(); const ks = { des: ['nd', 's'], pie: ['n', 'p', 'k'], urn: ['r', 'b', 't', 'kr'], arb: ['pa', 'pb', 'pc'], nor: ['mu', 'sg', 'a', 'z'], den: ['no', 'kc'], cof: ['lg', 'es', 'vs'] }[y.sc], j = Math.floor(rnd() * ks.length);
  const f = rnd() * 1.2 - .1, x = rnd() < .5 ? -1 : 1, mv = rnd() < .5; X.SL.b = j; S().t = 'b'; out.push(bhead(y) + ` ${j} ${mv ? 1 : 0} ${mv ? f : x} ${X.getW()}`);
  if (mv) X.moveB([40 + f * (X.getW() - 80)]); else X.nudB(x); out.push('= ' + BK.map(k => y[k]).join(' ')); }
process.stdout.write(out.join('\n') + '\n');
