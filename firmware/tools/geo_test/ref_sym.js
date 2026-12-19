// Essais des onglets Courbes et Intégrale de l'appli « geo » : exécute le script de
// Cercle_et_triangles.html et écrit les résultats attendus, comparés par sym_test.c à geo_sym.c.
// node ref_sym.js "Cercle et triangles.html" > sym_cases.txt
'use strict';
const fs = require('fs'), vm = require('vm');
const html = fs.readFileSync(process.argv[2], 'utf8');
let js = html.slice(html.indexOf('<script>{') + 8, html.lastIndexOf('}</script>') + 1);
const hook = 'tab(S.t);size();';
if (!js.includes(hook)) throw Error('point d\'accroche introuvable');
js = js.replace(hook, 'globalThis.__T={F,SL,read,live,priF,solveF,derF,priS,allF,calc,curve,merge,prim,der,comp,show,dTxt,parse,setS:o=>{S={...S,...o}},getS:()=>S};' + hook);
const mk = () => { const store = {}; const f = function () { return mk(); };
  return new Proxy(f, { get: (t, p) => p in store ? store[p] : p === Symbol.toPrimitive ? () => '' : p === Symbol.iterator ? function* () {} : p === 'children' ? [] : p === 'length' ? 0 : mk(),
    set: (t, p, v) => { store[p] = v; return true; }, apply: () => mk() }); };
const els = {};
const ctx = { Math, Intl, JSON, Object, Array, Number, String, Error, Symbol, Map, Set, isNaN, parseFloat,
  document: { getElementById: id => els[id] ??= mk(), querySelector: () => mk(), activeElement: mk(), createElement: () => mk() },
  localStorage: { getItem: () => null, setItem: () => {} }, ResizeObserver: function () { return mk(); },
  requestAnimationFrame: () => 0, cancelAnimationFrame: () => {}, addEventListener: () => {}, scrollTo: () => {},
  setTimeout: () => 0, clearTimeout: () => {}, Event: function () {}, getComputedStyle: () => mk(), console };
ctx.globalThis = ctx;
try { vm.runInNewContext(js, ctx); } catch (e) { if (!ctx.__T) throw e; }
const X = ctx.__T;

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

// ---- expressions : lecture, dérivée, primitive, valeurs
const EX = ['x²', 'x² − 3', 'x/2 + 1', 'sin(x)', 'cos(x)', 'x³ − 3x', 'e^x', 'ln(x)', 'x', 'x² = x + 6', '2cos(x) = 1', 'x³ − 6x² + 11x = 6', '1/x', '√(9 − x²)',
  '−√(9 − x²)', '5e^(−x/4) cos(3x)', '5e^(−x/4)', '−5e^(−x/4)', 'x³ − 4x', '√(4 − x²)', 'e^(−x)', 'x cos(x)', 'e^(−x²)', 'x^4 - 5x^2 + 4', 'x^4+1', '2x+3',
  '(x+1)(x-2)', 'x*e^x', 'x^2*ln(x)', 'ln(2x+1)', 'tan(x)', '1/(x^2+4)', '1/(1+x^2)', 'sqrt(x)', 'x^(1/3)', 'x^1.5', '2^x', '|x|', 'abs(x-1)', 'arcsin(x)',
  'arctan(x)', 'arccos(x/2)', 'sin(x)^2', 'cos(2x+1)^2', '1/cos(x)^2', '(x^2+1)/x', '(x^3+2x)/(x-1)', 'x/(x+1)', '3/(2x-1)', '1/sqrt(x)', 'e^(2x)*x^2',
  'sin(3x)*x', 'x^2*sin(x)', 'log(x)', '10^x', 'x^x', 'sqrt(x^2+1)', '(x-1)^3', 'x^5-x', 'x^3+x+1', '2x^2-3x+1', 'x^2+1', 'x^2-2', '4x^2-4x+1', 'x^2 = 2',
  'sin(x) = 0.5', 'e^x = 5', 'ln(x) = 2', 'sqrt(x) = 3', '|x-2| = 1', 'x^3 = 8', 'x^4 = 16', '3x + 2 = 11', '1/x = 4', '2^x = 8', 'tan(x)=1', 'x^2+x+1=0',
  'exp(x)=-1', 'x^6-1', 'x/(x^2-1)', 'pi*x', 'e*x^2', '2,5x', 'x²+3x−4', 'f(x)=x^2', 'y = 2x', 'g(x) = x+1', 'x**2', 'x·2', '6÷x', 'x⁻¹', 'x¹²', 'πx', '3x²-12',
  'x^3-2x^2-x+2', 'x^2-5x+6=0', '2x^2+4x-6', 'x^2-3', 'x^4-2x^2', '(2x-1)/(x+3)', 'cos(x)=2', 'sin(2x)=0', 'x^3+1', 'x^2/(x^2+1)', '1/(x^2-4)', 'sqrt(x-1)',
  'ln(x^2+1)', 'x*ln(x)', 'e^x*sin(x)', 'x^2*e^(-x)', 'sin(x)*cos(x)', '1/x^2', 'x^-2', '5', '0', '-x', '(x)', '2sin(x)+3cos(x)', 'x^3/3-x', 'sin(x)/x',
  '3^(2x+1)', 'e^(x/2)', 'cos(x/3)', '(3x+2)^4', '1/(2x+1)^2', 'sqrt(2x+3)', '(x^2+3x+2)/(x+1)', 'arcsin(x)=0.5', 'arctan(x)=1', 'log(x)=2', '|x|=-1',
  '', 'x+', '(x', '|x', 'x@2', 'x==2', '=x', 'x)', 'sin', '.5x', 'x.5', 'x^', '2^-x', 'sin^2(x)', 'sin x', 'racine(x)', 'asin(x)', '√x', 'x√x', 'x^(-1/2)'];
const XS = [-3.7, -2, -1, -0.5, 0, 0.3, 1, 1.5, 2, 3.14, 5.2];
for (const e of EX) {
  out.push('#P\t' + e);
  let u; try { u = X.read(e); } catch (err) { L('E', err.message); continue; }
  L('Q', u.txt, ...(u.eq || []));
  L('D', X.dTxt(u.q));
  const p = X.priF({ ...u, s: e }); L('F', p.L ? p.t : '-');
  const m = X.merge(X.prim(u.q)); L('M', m ? X.show(m) : '-');
  const d = X.comp(X.der(u.q));
  for (const x of XS) out.push(['N', num(x), num(u.f(x)), num(d(x)), num(p.L ? p.F(x) : NaN)].join('\t'));
}
// ---- onglet Courbes : lignes et démarches
const QX = [[['x² − 3', 'x/2 + 1', ''], 5], [['sin(x)', 'cos(x)', ''], 6.5], [['x³ − 3x', '', ''], 3], [['e^x', 'ln(x)', 'x'], 4], [['x² = x + 6', '', ''], 5],
  [['2cos(x) = 1', '', ''], 7], [['x³ − 6x² + 11x = 6', '', ''], 4], [['1/x', '', ''], 5], [['√(9 − x²)', '−√(9 − x²)', ''], 5], [['5e^(−x/4) cos(3x)', '5e^(−x/4)', '−5e^(−x/4)'], 6]];
const CS = [];
for (const [fs, hx] of QX) for (let s = 0; s < 3; s++) if (fs[s]) CS.push([fs, s, 1, /^5e/.test(fs[0]) ? 6 : 0, hx]);
for (const e of EX) { try { X.read(e); } catch (err) { continue; } CS.push([[e, '', ''], 0, 1.3, 0, 5]); CS.push([[e, 'x/2 + 1', ''], 0, -0.7, 1, 4]); }
CS.push([['x² − 3', 'x/2 + 1', ''], 0, 2.5, 0, 5], [['x² − 3', 'x/2 + 1', ''], 1, -1.25, 2, 10], [['sin(x)', '', ''], 0, 0, 0, 50], [['sin(x)', '', ''], 0, 0, 0, 0.7]);
const MDS = ['sol', 'der', 'pri', 'all'];
for (const [fs, sel, x, ox, hx] of CS) {
  X.setS({ C: { ...X.getS().C, fs: [...fs], x, ox, hx } }); X.SL.f = sel;
  out.push(['#C', ...fs, sel, x, ox, hx].join('\t'));
  for (const r of X.F.f()) L('R', r.id, r.nom, r.f, r.calc, r.v);
  const u = X.live()[Math.min(X.live().length - 1, sel)];
  for (const md of MDS) {
    const R = md == 'sol' ? X.solveF(u) : md == 'der' ? X.derF(u) : md == 'pri' ? X.priS(u) : X.allF(u);
    for (const [t, m] of R.St) L('T', md, t, m);
    if (R.H) { const rows = [...R.H.matchAll(/<tr[^>]*>(.*?)<\/tr>/g)].map(m => [...m[1].matchAll(/<td>(.*?)<\/td>/g)].map(z => z[1])); for (const r of rows) L('H', ...r); }
  }
}
// ---- onglet Intégrale
const IS = [['x²', '0', '2'], ['x³ − 4x', '-2', '2'], ['sin(x)', '0', 'π'], ['√(4 − x²)', '-2', '2'], ['1/x', '1', 'e'], ['e^(−x)', '0', '3'], ['x cos(x)', '0', 'π'],
  ['e^(−x²)', '-2', '2'], ['1/x', '-1', '1'], ['x^2-1', '0', '3'], ['ln(x)', '0', '2'], ['ln(x)', '1', '5'], ['tan(x)', '0', '1.5'], ['1/(1+x^2)', '-3', '3'],
  ['x', '2', '2'], ['x', '3', '1'], ['sqrt(x)', '0', '4'], ['x^3-x', '-1', '1'], ['5', '0', '2'], ['e^x', '0', '1'], ['1/x^2', '0.5', '4'], ['x*e^x', '-1', '2'],
  ['sin(x)^2', '0', 'pi'], ['2^x', '0', '3'], ['abs(x)', '-2', '3'], ['1/(x-1)', '0', '2'], ['sqrt(1-x^2)', '-1', '1'], ['x^2*ln(x)', '1', '3'], ['cos(3x+1)', '0', '2']];
for (const [f, as, bs] of IS) for (const n of [1, 8, 37]) {
  const a = X.comp(X.parse(as))(0), b = X.comp(X.parse(bs))(0);
  X.setS({ I: { f, a, b, as, bs, n } });
  out.push(['#I', f, as, bs, n].join('\t'));
  for (const r of X.F.i()) L('R', r.id, r.nom, r.f, r.calc, r.v);
  const R = X.calc(); const S = [['Équation', 'f(x) = ' + R.txt]];
  const n4 = v => { const f4 = new Intl.NumberFormat('fr-FR', { maximumFractionDigits: 4 }); return Math.abs(v) < 5e-5 ? '0' : f4.format(v).replace('-', '−'); };
  const nm = (t, v) => /[^\d\s.,−-]/.test(t) ? t.replace(/pi/gi, 'π') : n4(v);
  const frac = v => { for (let q = 1; q <= 60; q++) if (Math.abs(v * q - Math.round(v * q)) < 1e-9 * Math.max(1, Math.abs(v))) return [Math.round(v * q), q]; return null; };
  const fv = v => { const r = frac(v); return r && r[1] > 1 && Math.abs(v) < 1e4 ? `${r[0] < 0 ? '−' : ''}${Math.abs(r[0])}/${r[1]} ≈ ${n4(v)}` : n4(v); };
  if (R.bad !== null) S.push(['Problème', `f n'est pas définie en x ≈ ${n4(R.bad)} : pas d'intégrale sur cet intervalle.`]);
  else if (R.F) S.push(['Primitive', 'F(x) = ' + X.show(R.P)], ['En b', `F(${nm(bs, b)}) = ${n4(R.F(b))}`], ['En a', `F(${nm(as, a)}) = ${n4(R.F(a))}`], ['Résultat', `F(b) − F(a) = ${fv(R.v)}`]);
  else S.push(['Primitive', "pas de primitive simple trouvée, l'app additionne 2 000 petites tranches (Simpson)"], ['Résultat', '≈ ' + n4(R.v)]);
  for (const [t, m] of S) L('U', t, m);
}
console.log(out.join('\n'));
