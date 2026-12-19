/* STM32 Studio — appli « geo » : calcul symbolique des onglets Courbes et Intégrale (voir geo_sym.h).
 * Chaque fonction reprend celle du HTML du même nom ; les commentaires « JS » rappellent l'original. */
#include "geo_sym.h"
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PI GEO_PI
#define NUL ((const char *)0)

/* ================================================================ mémoire, erreurs */
static unsigned char *AM; static size_t AN, AP, PK;
static jmp_buf *JB; static char ERRB[120];
static size_t PM;                                    /* arbres durables (courbes lues) : [AM, AM + PM) */
static void zc_clear(void);
static void zc_alloc(void);
void gs_arena(void *m, size_t n) { AM = (unsigned char *)m; AN = n; AP = 0; PM = 0; zc_clear(); }
void gs_keep(void) { zc_alloc(); PM = AP; }
size_t gs_mark(void) { return AP; }
void gs_release(size_t m) { AP = m; }
size_t gs_used(void) { return AP; }
size_t gs_peak(void) { return PK; }
const char *gs_error(void) { return ERRB; }
static void fail(const char *m) { strncpy(ERRB, m, sizeof ERRB - 1); ERRB[sizeof ERRB - 1] = 0; longjmp(*JB, 1); }
static void *al(size_t n)
{
  n = (n + 7u) & ~(size_t)7u;
  if (AP + n > AN) fail("Calcul trop long pour la carte.");
  void *p = AM + AP; AP += n; if (AP > PK) PK = AP; return p;
}
/* point de reprise des fonctions publiques : sur erreur, la mémoire prise est rendue */
#define TRY(ret) jmp_buf jb_, *jo_ = JB; size_t mk_ = AP; if (setjmp(jb_)) { JB = jo_; AP = mk_; return ret; } JB = &jb_
#define DONE JB = jo_

/* ================================================================ outils JS */
static double jround(double x) { double r = floor(x); if (x - r >= .5) r += 1; return r; }   /* Math.round */
static int isint(double v) { return isfinite(v) && v == floor(v); }                           /* Number.isInteger */
static int tr_(double v) { return v != 0 && !isnan(v); }                                       /* valeur « vraie » */
static double jmax(double a, double b) { return isnan(a) || isnan(b) ? NAN : a > b ? a : b; }
static double jmin(double a, double b) { return isnan(a) || isnan(b) ? NAN : a < b ? a : b; }
static double jpow(double a, double b) { if (isnan(b) || (isinf(b) && fabs(a) == 1)) return NAN; return pow(a, b); }
static double sgn(double v) { return v > 0 ? 1 : v < 0 ? -1 : v; }

static char *cat(const char *s, ...)
{
  va_list ap; size_t n = 0; const char *p;
  va_start(ap, s); for (p = s; p; p = va_arg(ap, const char *)) n += strlen(p); va_end(ap);
  char *o = (char *)al(n + 1), *q = o;
  va_start(ap, s); for (p = s; p; p = va_arg(ap, const char *)) { size_t k = strlen(p); memcpy(q, p, k); q += k; } va_end(ap);
  *q = 0; return o;
}
#define S(...) cat(__VA_ARGS__, NUL)

/* tableaux qui grandissent (dans la zone) */
typedef struct { int n, cap, sz; void *v; } vec;
static vec vnew(int sz) { vec V = {0, 0, sz, NULL}; return V; }
static void *vpush(vec *V)
{
  if (V->n == V->cap) {
    int nc = V->cap ? V->cap * 2 : 8; void *nv = al((size_t)nc * (size_t)V->sz);
    if (V->n) memcpy(nv, V->v, (size_t)V->n * (size_t)V->sz);
    V->v = nv; V->cap = nc;
  }
  return (char *)V->v + (size_t)(V->n++) * (size_t)V->sz;
}
#define VAT(V, T, i) (((T *)(V).v)[i])
/* tri stable (Array.prototype.sort) */
typedef int (*cmpf)(const void *, const void *);
static void msort(void *base, int n, int sz, cmpf c)
{
  if (n < 2) return;
  char *b = (char *)base, *t = (char *)al((size_t)n * (size_t)sz);
  for (int w = 1; w < n; w *= 2) {
    for (int lo = 0; lo < n; lo += 2 * w) {
      int mi = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, i = lo, j = mi, k = lo;
      while (i < mi && j < hi) { if (c(b + (size_t)j * sz, b + (size_t)i * sz) < 0) memcpy(t + (size_t)(k++) * sz, b + (size_t)(j++) * sz, (size_t)sz); else memcpy(t + (size_t)(k++) * sz, b + (size_t)(i++) * sz, (size_t)sz); }
      while (i < mi) memcpy(t + (size_t)(k++) * sz, b + (size_t)(i++) * sz, (size_t)sz);
      while (j < hi) memcpy(t + (size_t)(k++) * sz, b + (size_t)(j++) * sz, (size_t)sz);
    }
    memcpy(b, t, (size_t)n * (size_t)sz);
  }
}
static const char *join(const char **L, int n, const char *sep)
{
  size_t k = 0, ls = strlen(sep);
  for (int i = 0; i < n; i++) k += strlen(L[i]) + (i ? ls : 0);
  char *o = (char *)al(k + 1), *q = o;
  for (int i = 0; i < n; i++) { if (i) { memcpy(q, sep, ls); q += ls; } size_t m = strlen(L[i]); memcpy(q, L[i], m); q += m; }
  *q = 0; return o;
}
static const char *vjoin(vec V, const char *sep) { return join((const char **)V.v, V.n, sep); }
static void vs(vec *V, const char *s) { *(const char **)vpush(V) = s; }

/* ================================================================ nombres */
static const char *f4(double v) { char b[80]; geo_f4(b, v); return S(b); }
static const char *n4(double v)                       /* JS n4 : '0' sous 5e-5, signe − */
{
  if (fabs(v) < 5e-5) return "0";
  char b[80]; geo_f4(b, v);
  return b[0] == '-' ? S("\xE2\x88\x92", b + 1) : S(b);
}
void gs_n4(char *o, double v)
{
  if (fabs(v) < 5e-5) { strcpy(o, "0"); return; }
  char b[80]; geo_f4(b, v);
  if (b[0] == '-') { strcpy(o, "\xE2\x88\x92"); strcpy(o + 3, b + 1); } else strcpy(o, b);
}
static const char *istr(double v)                      /* String(v) */
{
  char b[64]; int k = 0;
  if (isnan(v)) return "NaN";
  if (isinf(v)) return v > 0 ? "Infinity" : "-Infinity";
  if (v == 0) return "0";
  if (v < 0) b[k++] = '-';
  double a = fabs(v); char d[24]; int P = geo_shortest(d, a), n = (int)strlen(d);
  if (a >= 1e21 || a < 1e-6) {                       /* 1.5e+21 */
    b[k++] = d[0]; if (n > 1) { b[k++] = '.'; for (int i = 1; i < n; i++) b[k++] = d[i]; }
    int e = P - 1; b[k++] = 'e'; b[k++] = e < 0 ? '-' : '+'; if (e < 0) e = -e;
    char t[8]; int m = 0; do { t[m++] = (char)('0' + e % 10); e /= 10; } while (e);
    while (m) b[k++] = t[--m];
  } else if (P <= 0) { b[k++] = '0'; b[k++] = '.'; for (int i = 0; i < -P; i++) b[k++] = '0'; for (int i = 0; i < n; i++) b[k++] = d[i]; }
  else { for (int i = 0; i < P; i++) b[k++] = i < n ? d[i] : '0'; if (n > P) { b[k++] = '.'; for (int i = P; i < n; i++) b[k++] = d[i]; } }
  b[k] = 0; return S(b);
}
static int frac(double v, double *p, double *q)        /* JS frac : p/q, q <= 60 */
{
  for (int k = 1; k <= 60; k++)
    if (fabs(v * k - jround(v * k)) < 1e-9 * jmax(1, fabs(v))) { if (p) *p = jround(v * k); if (q) *q = k; return 1; }
  return 0;
}
static double tofixed(double v, int f)                 /* +v.toFixed(f) : arrondi de la valeur binaire exacte */
{
  if (!isfinite(v) || fabs(v) >= 1e21) return v;
  double a = fabs(v), sc = 1; for (int i = 0; i < f; i++) sc *= 10;
  double m = floor(a * sc);
  for (int it = 0; it < 3; it++) {                     /* m <= a*sc < m+1, exactement */
    double p = a * sc, e = fma(a, sc, -p);
    if ((p - m) + e < 0) m -= 1; else if ((p - (m + 1)) + e >= 0) m += 1; else break;
  }
  double p = a * sc, e = fma(a, sc, -p), d = (p - (m + .5)) + e;
  if (d >= 0) m += 1;
  char t[40]; int k = 0, n = 0; char dg[24]; uint64_t u = (uint64_t)m;   /* relu comme le fait « + » */
  do { dg[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
  while (n) t[k++] = dg[--n];
  t[k++] = 'e'; t[k++] = '-'; t[k++] = (char)('0' + f); t[k] = 0;
  double r = strtod(t, NULL);
  return v < 0 ? -r : r;
}

/* ================================================================ textes ASCII pour l'écran */
static unsigned cp(const unsigned char *s, int *l)
{
  if (s[0] < 0x80) { *l = 1; return s[0]; }
  if (s[0] < 0xE0) { *l = 2; return (unsigned)(s[0] & 31) << 6 | (s[1] & 63); }
  if (s[0] < 0xF0) { *l = 3; return (unsigned)(s[0] & 15) << 12 | (unsigned)(s[1] & 63) << 6 | (s[2] & 63); }
  *l = 4; return (unsigned)(s[0] & 7) << 18 | (unsigned)(s[1] & 63) << 12 | (unsigned)(s[2] & 63) << 6 | (s[3] & 63);
}
static const char *supc(unsigned c)                    /* exposants */
{
  switch (c) {
    case 0x2070: return "0"; case 0xB9: return "1"; case 0xB2: return "2"; case 0xB3: return "3";
    case 0x2074: return "4"; case 0x2075: return "5"; case 0x2076: return "6"; case 0x2077: return "7";
    case 0x2078: return "8"; case 0x2079: return "9"; case 0x207A: return "+"; case 0x207B: return "-";
    case 0x207F: return "n"; case 0x1D58: return "u"; case 0x1D5B: return "v";
    case 0x1D4F: return "k"; case 0x1D57: return "t"; case 0x1D38: return "L";
  }
  return NULL;
}
static const char *trc(unsigned c)
{
  static const char *const L1[] = {   /* 0xC0..0xFF */
    "A","A","A","A","A","A","AE","C","E","E","E","E","I","I","I","I","D","N","O","O","O","O","O","*","O","U","U","U","U","Y","P","ss",
    "a","a","a","a","a","a","ae","c","e","e","e","e","i","i","i","i","d","n","o","o","o","o","o","/","o","u","u","u","u","y","p","y"};
  if (c >= 0xC0 && c <= 0xFF) return c == 0xD7 ? "*" : c == 0xF7 ? "/" : L1[c - 0xC0];
  switch (c) {
    case 0xA0: case 0x202F: case 0x2009: return " ";
    case 0x2212: case 0x2013: case 0x2014: return "-";
    case 0xB7: return "."; case 0xB5: return "u"; case 0xBD: return "1/2"; case 0xB1: return "+/-";
    case 0xAB: case 0xBB: return "\"";
    case 0x3B1: return "alpha"; case 0x3B8: return "theta"; case 0x3C6: return "phi"; case 0x3B7: return "eta";
    case 0x3C1: return "rho"; case 0x3BB: return "lambda"; case 0x394: return "Delta"; case 0x3A3: return "Somme";
    case 0x221A: return "rac"; case 0x221B: return "rac3"; case 0x22A5: return "_|_"; case 0x2090: return "a";
    case 0x1D62: return "i"; case 0x208A: return "+"; case 0x208B: return "-"; case 0x1D49: return "e";
    case 0x2248: return "~"; case 0x2265: return ">="; case 0x2264: return "<="; case 0x2260: return "!=";
    case 0x2192: return "->"; case 0x21D2: return "=>"; case 0x2197: return "/"; case 0x2198: return "\\";
    case 0x2032: return "'"; case 0x221E: return "inf"; case 0x211D: return "R"; case 0x2205: return "vide";
    case 0x2016: return "||"; case 0x2026: return "..."; case 0x222B: return "int"; case 0x152: return "OE"; case 0x153: return "oe";
    case 0x3BC: return "mu"; case 0x3C3: return "sigma"; case 0x3A6: return "Phi"; case 0x3A9: return "Ohm"; case 0x100: return "nonA";
    case 0x2229: return " et "; case 0x2022: return "*"; case 0x2190: return "<-";
  }
  if (c >= 0x2080 && c <= 0x2089) { static const char *const D[] = {"0","1","2","3","4","5","6","7","8","9"}; return D[c - 0x2080]; }
  return "?";
}
void geo_tr(char *o, size_t sz, const char *s)
{
  const unsigned char *p = (const unsigned char *)s; size_t k = 0;
#define PUT(t) do { const char *t_ = (t); size_t m_ = strlen(t_); if (k + m_ < sz) { memcpy(o + k, t_, m_); k += m_; } } while (0)
  while (*p) {
    int l; unsigned c = cp(p, &l);
    if (c < 0x80) { char t[2] = {(char)c, 0}; PUT(t); p += l; continue; }
    if (c == 0xB0) { PUT("\xC2\xB0"); p += l; continue; }
    if (supc(c)) {                                     /* suite d'exposants */
      char run[40]; int n = 0, dig = 1, cnt = 0; const unsigned char *q = p;
      for (;;) { int l2; unsigned c2 = cp(q, &l2); const char *z = supc(c2); if (!z || !*q) break; if (n < 38) run[n++] = z[0]; if (z[0] < '0' || z[0] > '9') dig = 0; cnt++; q += l2; }
      run[n] = 0;
      if (cnt == 1 && c == 0xB2 && k >= 2 && o[k - 2] == 'c' && o[k - 1] == 'm') PUT("2");
      else if (n == 1 || dig) { PUT("^"); PUT(run); }
      else { PUT("^("); PUT(run); PUT(")"); }
      p = q; continue;
    }
    if (c == 0x304 && k > 0 && k + 3 < sz) { char pr = o[k - 1]; memcpy(o + k - 1, "non", 3); k += 2; o[k++] = pr; p += l; continue; }   /* lettre + macron : contraire */
    if (c == 0x3C0) { PUT("pi"); if (p[l] >= 'a' && p[l] <= 'z') PUT("*"); p += l; continue; }
    PUT(trc(c)); p += l;
  }
  o[k < sz ? k : sz - 1] = 0;
#undef PUT
}

/* ================================================================ expressions */
struct gnd { char o, f; double v; const gnd *a, *b; };
/* o : 'n' nombre, 'c' constante (f 0 = π, 1 = e), 'x', 'f' fonction f(a), 'N' opposé, + - * / ^,
 *     et pour les primitives seulement : 'm' max(a, b), 'k' min(a, b), 'z' (a ? b : 0) */
enum { F_SIN, F_COS, F_TAN, F_EXP, F_LN, F_LOG, F_SQRT, F_ABS, F_ASIN, F_ACOS, F_ATAN };
static const char *const FNN[] = {"sin", "cos", "tan", "exp", "ln", "log", "\xE2\x88\x9A", "abs", "arcsin", "arccos", "arctan"};
static const gnd XX = {'x', 0, 0, NULL, NULL};
static const gnd PIc = {'c', 0, GEO_PI, NULL, NULL}, Ec = {'c', 1, 2.718281828459045, NULL, NULL};
static gnd *nd(char o, int f, double v, const gnd *a, const gnd *b)
{
  gnd *n = (gnd *)al(sizeof *n); n->o = o; n->f = (char)f; n->v = v; n->a = a; n->b = b; return n;
}
static const gnd *NN(double v) { return nd('n', 0, v, NULL, NULL); }
static const gnd *NEG(const gnd *a) { return nd('N', 0, 0, a, NULL); }
static const gnd *N0(double v) { return v < 0 ? NEG(NN(-v)) : NN(v); }
static const gnd *B2(char o, const gnd *a, const gnd *b) { return nd(o, 0, 0, a, b); }
static const gnd *FN1(int f, const gnd *a) { return nd('f', f, 0, a, NULL); }
static const gnd *XP(double k) { return B2('^', &XX, NN(k)); }             /* x => x**k */
static const gnd *LINn(double p, double m) { return B2('+', B2('*', NN(p), &XX), NN(m)); }   /* x => p*x+m */
#define IS(q, c) ((q)->o == (c))
#define ISF(q, F) ((q)->o == 'f' && (q)->f == (F))

double gs_eval(const gnd *q, double x)
{
  switch (q->o) {
    case 'n': case 'c': return q->v;
    case 'x': return x;
    case 'f': {
      double u = gs_eval(q->a, x);
      switch (q->f) {
        case F_SIN: return sin(u); case F_COS: return cos(u); case F_TAN: return tan(u); case F_EXP: return exp(u);
        case F_LN: return log(u); case F_LOG: return log10(u); case F_SQRT: return sqrt(u); case F_ABS: return fabs(u);
        case F_ASIN: return asin(u); case F_ACOS: return acos(u); default: return atan(u);
      }
    }
    case 'N': return -gs_eval(q->a, x);
    case '+': return gs_eval(q->a, x) + gs_eval(q->b, x);
    case '-': return gs_eval(q->a, x) - gs_eval(q->b, x);
    case '*': return gs_eval(q->a, x) * gs_eval(q->b, x);
    case '/': return gs_eval(q->a, x) / gs_eval(q->b, x);
    case '^': {
      double A = gs_eval(q->a, x), B = gs_eval(q->b, x);
      if (A < 0 && q->b->o == '/') { double r = cbrt(A); if (fabs(B - 1.0 / 3) < 1e-12) return r; }
      return jpow(A, B);
    }
    case 'm': return jmax(gs_eval(q->a, x), gs_eval(q->b, x));
    case 'k': return jmin(gs_eval(q->a, x), gs_eval(q->b, x));
    case 'z': { double u = gs_eval(q->a, x); return tr_(u) ? gs_eval(q->b, x) : 0; }
  }
  return NAN;
}
static int hasx(const gnd *q)
{
  switch (q->o) {
    case 'x': return 1;
    case 'n': case 'c': return 0;
    case 'f': case 'N': return hasx(q->a);
    default: return hasx(q->a) || (q->b && hasx(q->b));
  }
}
static double val(const gnd *q) { return gs_eval(q, 0); }
static int cntx(const gnd *q)
{
  if (q->o == 'x') return 1;
  if (q->o == 'n' || q->o == 'c') return 0;
  return cntx(q->a) + (q->b ? cntx(q->b) : 0);
}

/* ---------------------------------------------------------------- parse */
static const unsigned char *T_; static int I_;
static int ulen(unsigned char c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }
static const char *chr(int i) { char b[5]; int l = ulen(T_[i]); memcpy(b, T_ + i, (size_t)l); b[l] = 0; return S(b); }
static const char *const NMS[] = {"arcsin", "arccos", "arctan", "racine", "sqrt", "asin", "acos", "atan",
                                  "sin", "cos", "tan", "exp", "log", "abs", "ln", "\xE2\x88\x9A"};
static const int NMF[] = {F_ASIN, F_ACOS, F_ATAN, F_SQRT, F_SQRT, F_ASIN, F_ACOS, F_ATAN,
                          F_SIN, F_COS, F_TAN, F_EXP, F_LOG, F_ABS, F_LN, F_SQRT};
static int name_(void) { for (int k = 0; k < 16; k++) if (!strncmp((const char *)T_ + I_, NMS[k], strlen(NMS[k]))) return k; return -1; }
static int ispi(int i) { return T_[i] == 0xCF && T_[i + 1] == 0x80; }
static int isd(unsigned char c) { return c >= '0' && c <= '9'; }
static const gnd *p_sum(void), *p_prod(void), *p_un(void), *p_pow(void), *p_atom(void), *p_pow1(void);
static const gnd *p_sum(void)
{
  const gnd *a = p_prod();
  while (T_[I_] == '+' || T_[I_] == '-') { char o = (char)T_[I_++]; const gnd *b = p_prod(); a = B2(o, a, b); }
  return a;
}
static const gnd *p_prod(void)
{
  if (T_[I_] == '-') { I_++; return NEG(p_prod()); }
  const gnd *a = p_un();
  for (;;) {
    unsigned char c = T_[I_];
    if (c == '*' || c == '/') { I_++; const gnd *b = p_un(); a = B2((char)c, a, b); }
    else if (c && (isd(c) || c == 'x' || c == 'e' || ispi(I_) || c == '(' || name_() >= 0 || !strncmp((const char *)T_ + I_, "pi", 2))) { const gnd *b = p_pow(); a = B2('*', a, b); }
    else return a;
  }
}
static const gnd *p_un(void)
{
  if (T_[I_] == '-') { I_++; return NEG(p_un()); }
  if (T_[I_] == '+') { I_++; return p_un(); }
  return p_pow();
}
static const gnd *p_pow(void)
{
  const gnd *a = p_atom();
  if (T_[I_] == '^') { I_++; const gnd *b = T_[I_] == '-' ? p_un() : p_pow(); return B2('^', a, b); }
  return a;
}
static const gnd *p_atom(void)
{
  unsigned char c = T_[I_];
  if (!c) fail("L'\xC3\xA9quation n'est pas finie.");
  if (isd(c) || (c == '.' && isd(T_[I_ + 1]))) {
    int j = I_;
    if (isd(c)) { while (isd(T_[j])) j++; if (T_[j] == '.') j++; while (isd(T_[j])) j++; }
    else { j++; while (isd(T_[j])) j++; }
    char b[64]; int n = j - I_ < 63 ? j - I_ : 63; memcpy(b, T_ + I_, (size_t)n); b[n] = 0; I_ = j;
    return NN(strtod(b, NULL));
  }
  if (c == '(') { I_++; const gnd *a = p_sum(); if (T_[I_] != ')') fail("Il manque une parenth\xC3\xA8se )."); I_++; return a; }
  if (c == '|') { I_++; const gnd *a = p_sum(); if (T_[I_] != '|') fail("Il manque une barre |."); I_++; return FN1(F_ABS, a); }
  int k = name_();
  if (k >= 0) {
    I_ += (int)strlen(NMS[k]); const gnd *p = NULL;
    if (T_[I_] == '^') { I_++; p = T_[I_] == '-' ? p_un() : p_atom(); }
    const gnd *u = T_[I_] == '(' ? p_atom() : T_[I_] == '-' ? p_un() : p_pow1();
    const gnd *a = FN1(NMF[k], u);
    return p ? B2('^', a, p) : a;
  }
  if (!strncmp((const char *)T_ + I_, "pi", 2)) { I_ += 2; return &PIc; }
  if (ispi(I_)) { I_ += 2; return &PIc; }
  int i0 = I_; I_ += ulen(c);
  if (c == 'e') return &Ec;
  if (c == 'x') return &XX;
  fail(S("\xC2\xAB ", chr(i0), " \xC2\xBB n'est pas reconnu."));
  return NULL;
}
static const gnd *p_pow1(void)
{
  const gnd *a = p_pow();
  while (a->o == 'n' && T_[I_] == 'x') { const gnd *b = p_pow(); a = B2('*', a, b); }
  return a;
}
/* espaces au sens de \s */
static int wsl(const unsigned char *s)
{
  if (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == '\v' || *s == '\f') return 1;
  if (s[0] == 0xC2 && s[1] == 0xA0) return 2;
  if (s[0] == 0xE2 && s[1] == 0x80 && ((s[2] >= 0x80 && s[2] <= 0x8A) || s[2] == 0xA8 || s[2] == 0xA9 || s[2] == 0xAF)) return 3;
  if (s[0] == 0xE2 && s[1] == 0x81 && s[2] == 0x9F) return 3;
  if (s[0] == 0xE3 && s[1] == 0x80 && s[2] == 0x80) return 3;
  if (s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) return 3;
  return 0;
}
static int supd(const unsigned char *s, int *l)        /* [⁻⁰¹²³⁴-⁹] : chiffre, 10 pour ⁻, -1 sinon */
{
  if (s[0] == 0xC2 && (s[1] == 0xB9 || s[1] == 0xB2 || s[1] == 0xB3)) { *l = 2; return s[1] == 0xB9 ? 1 : s[1] == 0xB2 ? 2 : 3; }
  if (s[0] == 0xE2 && s[1] == 0x81 && (s[2] == 0xB0 || (s[2] >= 0xB4 && s[2] <= 0xB9))) { *l = 3; return s[2] == 0xB0 ? 0 : s[2] - 0xB0; }
  if (s[0] == 0xE2 && s[1] == 0x81 && s[2] == 0xBB) { *l = 3; return 10; }
  return -1;
}
static const gnd *parse(const char *t0)
{
  size_t n0 = strlen(t0);
  unsigned char *a = (unsigned char *)al(n0 * 2 + 8), *b = (unsigned char *)al(n0 * 2 + 8);
  size_t i, k;
  for (i = 0; i <= n0; i++) { unsigned char c = (unsigned char)t0[i]; a[i] = c >= 'A' && c <= 'Z' ? (unsigned char)(c + 32) : c; }
  { /* ^\s*(f\(x\)|y)\s*= */
    size_t p = 0; int l; while ((l = wsl(a + p))) p += (size_t)l;
    int m = 0; if (!strncmp((char *)a + p, "f(x)", 4)) { p += 4; m = 1; } else if (a[p] == 'y') { p++; m = 1; }
    if (m) { while ((l = wsl(a + p))) p += (size_t)l; if (a[p] == '=') memmove(a, a + p + 1, strlen((char *)a + p + 1) + 1); }
  }
  for (i = k = 0; a[i];) { int l = wsl(a + i); if (l) { i += (size_t)l; continue; } b[k++] = a[i++]; } b[k] = 0;
  for (i = k = 0; b[i];) {                             /* − – -> -, × · -> *, ÷ -> / */
    if (b[i] == 0xE2 && b[i + 1] == 0x88 && b[i + 2] == 0x92) { a[k++] = '-'; i += 3; }
    else if (b[i] == 0xE2 && b[i + 1] == 0x80 && b[i + 2] == 0x93) { a[k++] = '-'; i += 3; }
    else if (b[i] == 0xC3 && b[i + 1] == 0x97) { a[k++] = '*'; i += 2; }
    else if (b[i] == 0xC2 && b[i + 1] == 0xB7) { a[k++] = '*'; i += 2; }
    else if (b[i] == 0xC3 && b[i + 1] == 0xB7) { a[k++] = '/'; i += 2; }
    else a[k++] = b[i++];
  }
  a[k] = 0;
  for (i = k = 0; a[i];) { if (a[i] == '*' && a[i + 1] == '*') { b[k++] = '^'; i += 2; } else b[k++] = a[i++]; } b[k] = 0;
  for (i = k = 0; b[i];) { if (isd(b[i]) && b[i + 1] == ',' && isd(b[i + 2])) { a[k++] = b[i]; a[k++] = '.'; a[k++] = b[i + 2]; i += 3; } else a[k++] = b[i++]; } a[k] = 0;
  for (i = k = 0; a[i];) {                             /* exposants -> ^(…) */
    int l, d = supd(a + i, &l);
    if (d < 0) { b[k++] = a[i++]; continue; }
    b[k++] = '^'; b[k++] = '(';
    while ((d = supd(a + i, &l)) >= 0) { b[k++] = d == 10 ? '-' : (unsigned char)('0' + d); i += (size_t)l; }
    b[k++] = ')';
  }
  b[k] = 0;
  T_ = b; I_ = 0;
  if (!*b) fail("Entrez une \xC3\xA9quation, par exemple x\xC2\xB2.");
  const gnd *r = p_sum();
  if (T_[I_]) fail(S("\xC2\xAB ", chr(I_), " \xC2\xBB n'est pas attendu ici."));
  return r;
}

/* ---------------------------------------------------------------- pr : écriture */
static const char *const SUP[] = {"\xE2\x81\xB0", "\xC2\xB9", "\xC2\xB2", "\xC2\xB3", "\xE2\x81\xB4", "\xE2\x81\xB5", "\xE2\x81\xB6", "\xE2\x81\xB7", "\xE2\x81\xB8", "\xE2\x81\xB9"};
static const char *sup(double k)
{
  const char *d = istr(fabs(k)); char b[96]; size_t n = 0;
  if (k < 0) { memcpy(b, "\xE2\x81\xBB", 3); n = 3; }
  for (; *d && n < 90; d++) if (isd((unsigned char)*d)) { const char *s = SUP[*d - '0']; size_t m = strlen(s); memcpy(b + n, s, m); n += m; }
  b[n] = 0; return S(b);
}
static const char *pr(const gnd *q, int p);
static const char *W_(int l, int p, const char *s) { return l < p ? S("(", s, ")") : s; }
static const char *pr(const gnd *q, int p)
{
  const gnd *a = q->a, *b = q->b;
  switch (q->o) {
    case 'n': return f4(q->v);
    case 'c': return q->f ? "e" : "\xCF\x80";
    case 'x': return "x";
    case 'f': if (q->f == F_ABS) return S("|", pr(a, 0), "|");
              if (q->f == F_SQRT && a->o == 'x') return "\xE2\x88\x9Ax";
              return S(FNN[(int)q->f], "(", pr(a, 0), ")");
    case 'N': return W_(1, p, S("\xE2\x88\x92", pr(a, 2)));
    case '+': return W_(1, p, S(pr(a, 1), " + ", pr(b, 1)));
    case '-': return W_(1, p, S(pr(a, 1), " \xE2\x88\x92 ", pr(b, 2)));
    case '*': {
      if (((b->o == 'f' && b->f != F_ABS) || (b->o == '^' && b->a->o == 'c')) && a->o != '/') return W_(2, p, S(pr(a, 2), " ", pr(b, 2)));
      int im = (a->o == 'n' || a->o == 'c') && b->o != 'n' && !(b->o == '^' && b->a->o == 'n');
      return W_(2, p, S(pr(a, 2), im ? (b->o == 'x' || (b->o == '^' && b->a->o == 'x') ? "" : " ") : " \xC3\x97 ", pr(b, 2)));
    }
    case '/': return W_(2, p, S(pr(a, 2), "/", pr(b, 3)));
    case '^': {
      double e = b->o == 'n' ? b->v : b->o == 'N' && b->a->o == 'n' ? -b->a->v : NAN;
      return W_(3, p, S(pr(a, 4), isint(e) ? sup(e) : (b->o == 'x' || b->o == 'c') ? S("^", pr(b, 0)) : S("^(", pr(b, 0), ")")));
    }
  }
  return "?";
}

/* ---------------------------------------------------------------- polynômes */
typedef struct { int n; double *c; } poly;
static poly *pnew(int n) { poly *p = (poly *)al(sizeof *p); p->n = n; p->c = (double *)al(sizeof(double) * (size_t)(n ? n : 1)); for (int i = 0; i < n; i++) p->c[i] = 0; return p; }
static poly *pmul(const poly *p, const poly *r)
{
  poly *z = pnew(p->n + r->n - 1);
  for (int i = 0; i < p->n; i++) for (int j = 0; j < r->n; j++) z->c[i + j] += p->c[i] * r->c[j];
  return z;
}
static double or0(double v) { return tr_(v) ? v : 0; }   /* (v || 0) */
static poly *polc(const gnd *q)
{
  if (!hasx(q)) { double v = val(q); if (!isfinite(v)) return NULL; poly *p = pnew(1); p->c[0] = v; return p; }
  char o = q->o;
  if (o == 'x') { poly *p = pnew(2); p->c[1] = 1; return p; }
  if (o == 'f') return NULL;
  poly *u = polc(q->a); if (!u) return NULL;
  if (o == 'N') { poly *z = pnew(u->n); for (int i = 0; i < u->n; i++) z->c[i] = -u->c[i]; return z; }
  if (o == '^') {
    if (hasx(q->b)) return NULL;
    double e = val(q->b);
    if (!isint(e) || e < 0 || e * (u->n - 1) > 12) return NULL;
    poly *z = pnew(1); z->c[0] = 1;
    for (int i = 0; i < (int)e; i++) z = pmul(z, u);
    return z;
  }
  poly *v = polc(q->b); if (!v) return NULL;
  if (o == '*') return pmul(u, v);
  if (o == '/') { if (v->n == 1 && tr_(v->c[0])) { poly *z = pnew(u->n); for (int i = 0; i < u->n; i++) z->c[i] = u->c[i] / v->c[0]; return z; } return NULL; }
  int n = u->n > v->n ? u->n : v->n; poly *z = pnew(n);
  for (int i = 0; i < n; i++) z->c[i] = (i < u->n ? or0(u->c[i]) : 0) + (o == '+' ? 1 : -1) * (i < v->n ? or0(v->c[i]) : 0);
  return z;
}
static poly *trimP(const poly *P)                     /* trim() : copie sans les zéros de tête */
{
  poly *z = pnew(P->n); memcpy(z->c, P->c, sizeof(double) * (size_t)P->n);
  while (z->n > 1 && fabs(z->c[z->n - 1]) < 1e-12) z->n--;
  return z;
}
static poly *lin(const gnd *q)
{
  poly *p = polc(q); if (!p) return NULL;
  while (p->n > 1 && fabs(p->c[p->n - 1]) < 1e-14) p->n--;
  return p->n == 2 ? p : NULL;
}
/* c·x^e, ou 0 */
static int xp(const gnd *q, double *c, double *e)
{
  if (!hasx(q)) { *c = val(q); *e = 0; return 1; }
  double u0, u1, v0, v1;
  switch (q->o) {
    case 'x': *c = 1; *e = 1; return 1;
    case 'N': if (!xp(q->a, &u0, &u1)) return 0; *c = -u0; *e = u1; return 1;
    case 'f': if (q->f != F_SQRT || !xp(q->a, &u0, &u1) || !(u0 > 0)) return 0; *c = sqrt(u0); *e = u1 / 2; return 1;
    case '^': if (hasx(q->b) || !xp(q->a, &u0, &u1) || !(u0 > 0)) return 0; *c = jpow(u0, val(q->b)); *e = u1 * val(q->b); return 1;
    case '*': case '/':
      if (!xp(q->a, &u0, &u1) || !xp(q->b, &v0, &v1)) return 0;
      if (q->o == '*') { *c = u0 * v0; *e = u1 + v1; } else { *c = u0 / v0; *e = u1 - v1; }
      return 1;
  }
  return 0;
}

/* ---------------------------------------------------------------- termes, show */
static gtl *tl_new(void) { gtl *L = (gtl *)al(sizeof *L); L->n = L->cap = 0; L->t = NULL; return L; }
static void tpush(gtl *L, double c, const char *s, const gnd *g)
{
  if (L->n == L->cap) { int nc = L->cap ? L->cap * 2 : 4; gterm *t = (gterm *)al(sizeof(gterm) * (size_t)nc); if (L->n) memcpy(t, L->t, sizeof(gterm) * (size_t)L->n); L->t = t; L->cap = nc; }
  L->t[L->n].c = c; L->t[L->n].s = s; L->t[L->n].g = g; L->n++;
}
static gtl *T1(double c, const char *s, const gnd *g) { gtl *L = tl_new(); tpush(L, c, s, g); return L; }
static gtl *sc(const gtl *L, double k) { if (!L) return NULL; gtl *R = tl_new(); for (int i = 0; i < L->n; i++) tpush(R, L->t[i].c * k, L->t[i].s, L->t[i].g); return R; }
static gtl *tcat(const gtl *a, const gtl *b) { gtl *R = tl_new(); for (int i = 0; i < a->n; i++) tpush(R, a->t[i].c, a->t[i].s, a->t[i].g); for (int i = 0; i < b->n; i++) tpush(R, b->t[i].c, b->t[i].s, b->t[i].g); return R; }
static gtl *trev(gtl *L) { for (int i = 0, j = L->n - 1; i < j; i++, j--) { gterm t = L->t[i]; L->t[i] = L->t[j]; L->t[j] = t; } return L; }
static const char *xn(double k) { return k == 0 ? "" : k == 1 ? "x" : S("x", sup(k)); }
static const char *tm(double c, const char *s)
{
  double a = fabs(c), p, q;
  if (!frac(a, &p, &q)) return S(f4(a), *s ? S(strcmp(s, "x") ? " \xC3\x97 " : "", s) : "");
  const char *h;
  if (*s) h = S(p == 1 ? "" : S(istr(p), (s[0] == 'x' || s[0] == '(' || !strncmp(s, "\xE2\x88\x9A", 3)) ? "" : " "), s);
  else h = istr(p);
  return S(h, q > 1 ? S("/", istr(q)) : "");
}
static const char *show(const gtl *T)
{
  vec V = vnew(sizeof(const char *)); int k = 0;
  for (int i = 0; i < T->n; i++) {
    if (!(fabs(T->t[i].c) > 1e-13)) continue;
    vs(&V, S(T->t[i].c < 0 ? (k ? " \xE2\x88\x92 " : "\xE2\x88\x92") : k ? " + " : "", tm(T->t[i].c, T->t[i].s))); k++;
  }
  return V.n ? vjoin(V, "") : "0";
}
static double tsum(const gtl *L, double x) { double s = 0; for (int i = 0; i < L->n; i++) s += L->t[i].c * gs_eval(L->t[i].g, x); return s; }
static gtl *merge(const gtl *L)
{
  if (!L) return NULL;
  gtl *R = tl_new();
  for (int i = 0; i < L->n; i++) {
    int j; for (j = 0; j < R->n; j++) if (!strcmp(R->t[j].s, L->t[i].s)) break;
    if (j == R->n) tpush(R, L->t[i].c, L->t[i].s, L->t[i].g);
    else { R->t[j].c += L->t[i].c; R->t[j].g = L->t[i].g; }
  }
  return R;
}

/* ---------------------------------------------------------------- primitives */
static gtl *pw(const gnd *u, double r)
{
  poly *L = lin(u);
  if (u->o == 'f' && isint(r)) {
    poly *M = lin(u->a);
    if (M) {
      double p = M->c[1], m = M->c[0]; const char *s = pr(u->a, 0);
      if (r == 2 && (u->f == F_SIN || u->f == F_COS)) {
        gtl *R = T1(.5, "x", &XX), *A = tl_new(); tpush(A, 2 * p, "x", NULL); tpush(A, 2 * m, "", NULL);
        tpush(R, (u->f == F_SIN ? -1 : 1) / (4 * p), S("sin(", show(A), ")"), FN1(F_SIN, B2('*', NN(2), LINn(p, m))));
        return R;
      }
      if (r == -2 && u->f == F_COS) return T1(1 / p, S("tan(", s, ")"), FN1(F_TAN, LINn(p, m)));
    }
  }
  if (L) {
    double p = L->c[1], m = L->c[0]; int ux = u->o == 'x';
    const char *s = ux ? "x" : pr(u, 0), *ps = ux ? "x" : S("(", s, ")");
    if (fabs(r + 1) < 1e-12) return T1(1 / p, S("ln|", s, "|"), FN1(F_LN, FN1(F_ABS, LINn(p, m))));
    double e = r + 1, fp, fq; const char *nm;
    if (e == 1) nm = ps;
    else if (isint(e)) nm = S(ps, sup(e));
    else if (e == .5) nm = S("\xE2\x88\x9A(", s, ")");
    else if (e == 1.5) nm = S(ps, "\xE2\x88\x9A(", s, ")");
    else nm = S(ps, "^(", frac(e, &fp, &fq) ? S(istr(fp), "/", istr(fq)) : f4(e), ")");
    return T1(1 / (p * e), nm, r == 1.0 / 3 ? B2('^', FN1(F_ABS, LINn(p, m)), NN(e)) : B2('^', LINn(p, m), NN(e)));
  }
  poly *Q = polc(u);
  if (Q && Q->n == 3 && !tr_(Q->c[1])) {
    double c = Q->c[0], d = Q->c[2];
    if (r == -1 && c / d > 0) { double h = sqrt(c / d); return T1(1 / (d * h), fabs(h - 1) < 1e-12 ? "arctan(x)" : S("arctan(x/", f4(h), ")"), FN1(F_ATAN, B2('/', &XX, NN(h)))); }
    if (r == .5 && d == -1 && c > 0) {
      double R0 = sqrt(c); const char *s = pr(u, 0);
      gtl *R = T1(.5, S("x\xE2\x88\x9A(", s, ")"), B2('*', &XX, FN1(F_SQRT, B2('m', NN(0), B2('-', NN(c), B2('*', &XX, &XX))))));
      tpush(R, c / 2, fabs(R0 - 1) < 1e-12 ? "arcsin(x)" : S("arcsin(x/", f4(R0), ")"), FN1(F_ASIN, B2('m', NN(-1), B2('k', NN(1), B2('/', &XX, NN(R0))))));
      return R;
    }
  }
  return NULL;
}
typedef struct { int k; double l, B, p; const char *nm, *s; const gnd *g; } gwave;   /* k 1 exp/a, 2 sin, 3 cos */
static int wave(const gnd *z, gwave *W)
{
  int k = 0; const gnd *u = NULL;
  if (z->o == 'f' && (z->f == F_SIN || z->f == F_COS || z->f == F_EXP)) { k = z->f == F_SIN ? 2 : z->f == F_COS ? 3 : 4; u = z->a; }
  else if (z->o == '^' && !hasx(z->a) && val(z->a) > 0) { k = 5; u = z->b; }
  if (!k) return 0;
  poly *L = lin(u); if (!L) return 0;
  W->s = pr(u, 0); W->p = L->c[1]; W->g = LINn(L->c[1], L->c[0]);
  if (k >= 4) {
    W->B = k == 5 ? val(z->a) : 2.718281828459045; W->l = log(W->B) * W->p;
    if (!tr_(W->l)) return 0;
    W->nm = k == 4 ? S("exp(", W->s, ")") : pr(z, 0); W->k = 1; return 1;
  }
  W->k = k; return 1;
}
static gterm wterm(const gwave *W, int j)
{
  gterm t;
  if (W->k == 1) { t.c = jpow(W->l, -j); t.s = W->nm; t.g = B2('^', NN(W->B), W->g); return t; }
  int h = ((W->k == 2 ? 0 : 1) - j) % 4, v = (h + 4) % 4; double pj = jpow(W->p, -j);
  t.c = v < 2 ? pj : -pj;
  t.s = S(v % 2 ? "cos(" : "sin(", W->s, ")");
  t.g = FN1(v % 2 ? F_COS : F_SIN, W->g);
  return t;
}
static gtl *prim(const gnd *q, int dep)
{
  if (dep > 6) return NULL;
  poly *P = polc(q);
  if (P) { gtl *R = tl_new(); for (int i = P->n - 1; i >= 0; i--) { double c = P->c[i] / (i + 1); if (tr_(c)) tpush(R, c, xn(i + 1), XP(i + 1)); } return R; }
  char o = q->o; const gnd *a = q->a, *b = q->b;
  if (o == 'N') return sc(prim(a, dep + 1), -1);
  if (o == '+' || o == '-') { gtl *u = prim(a, dep + 1), *v = prim(b, dep + 1); if (!u || !v) return NULL; return tcat(u, sc(v, o == '+' ? 1 : -1)); }
  { double zc, ze; if (xp(q, &zc, &ze) && !isint(ze) && o != '^' && isfinite(zc)) return sc(pw(&XX, ze), zc); }
  gwave Wv;
  if (wave(q, &Wv)) { gterm t = wterm(&Wv, 1); return T1(t.c, t.s, t.g); }
  if (o == 'f') {
    poly *L = lin(a);
    if (q->f == F_SQRT) return pw(a, .5);
    if (L && q->f == F_TAN) return T1(-1 / L->c[1], S("ln|cos(", pr(a, 0), ")|"), FN1(F_LN, FN1(F_ABS, FN1(F_COS, LINn(L->c[1], L->c[0])))));
    if (L && q->f == F_LN) {
      const char *s = pr(a, 0); const gnd *g = LINn(L->c[1], L->c[0]); int z = a->o == 'x';
      gtl *R = T1(1 / L->c[1], S(z ? "x" : S("(", s, ")"), " ln(", s, ")"), B2('z', g, B2('*', g, FN1(F_LN, g))));
      tpush(R, -1, "x", &XX); return R;
    }
    return NULL;
  }
  if (o == '^' && !hasx(b)) { double r = val(b); if (ISF(a, F_SQRT)) return pw(a->a, r / 2); return pw(a, r); }
  if (o == '/') {
    if (!hasx(b)) return sc(prim(a, dep + 1), 1 / val(b));
    if (!hasx(a)) {
      double k = val(a);
      if (b->o == '^' && !hasx(b->b) && hasx(b->a)) return sc(pw(b->a, -val(b->b)), k);
      if (ISF(b, F_SQRT)) return sc(pw(b->a, -.5), k);
      if (b->o == '*' && !hasx(b->a)) return sc(prim(B2('/', NN(1), b->b), dep + 1), k / val(b->a));
      if (ISF(b, F_EXP)) return sc(prim(FN1(F_EXP, NEG(b->a)), dep + 1), k);
      if (b->o == '^' && !hasx(b->a)) return sc(prim(B2('^', b->a, NEG(b->b)), dep + 1), k);
      return sc(pw(b, -1), k);
    }
    if (a->o == '+' || a->o == '-') return prim(B2(a->o, B2('/', a->a, b), B2('/', a->b, b)), dep + 1);
    poly *A = polc(a), *B = polc(b);
    if (A && B && B->n > 1) {
      int ok = 1; for (int i = 0; i < B->n - 1; i++) if (tr_(B->c[i])) ok = 0;
      if (ok) {
        int m = B->n - 1; double k = B->c[m]; gtl *R = tl_new();
        for (int i = 0; i < A->n; i++) if (tr_(A->c[i])) {
          int e = i - m;
          if (e == -1) tpush(R, A->c[i] / k, "ln|x|", FN1(F_LN, FN1(F_ABS, &XX)));
          else tpush(R, A->c[i] / k / (e + 1), xn(e + 1), XP(e + 1));
        }
        return trev(R);
      }
    }
    poly *L = lin(b);
    if (A && L && A->n > 1) {
      double t = -L->c[0] / L->c[1], r = 0; double *Q = (double *)al(sizeof(double) * (size_t)A->n);
      for (int i = A->n - 1; i >= 0; i--) { r = r * t + A->c[i]; if (i) Q[i - 1] = r / L->c[1]; }
      gtl *R = tl_new();
      for (int i = A->n - 2; i >= 0; i--) tpush(R, Q[i] / (i + 1), xn(i + 1), XP(i + 1));
      return tcat(R, sc(pw(b, -1), r));
    }
    return NULL;
  }
  if (o == '*') {
    if (!hasx(a)) return sc(prim(b, dep + 1), val(a));
    if (!hasx(b)) return sc(prim(a, dep + 1), val(b));
    for (int pass = 0; pass < 2; pass++) {
      const gnd *u = pass ? b : a, *v = pass ? a : b;
      poly *A = polc(u);
      if (A && wave(v, &Wv)) {
        poly *d = pnew(A->n); memcpy(d->c, A->c, sizeof(double) * (size_t)A->n);
        gtl *R = tl_new(); double sg = 1; int j = 1;
        for (;;) {
          int any = 0; for (int i = 0; i < d->n; i++) if (tr_(d->c[i])) any = 1;
          if (!any) break;
          gterm G = wterm(&Wv, j);
          for (int i = d->n - 1; i >= 0; i--) if (tr_(d->c[i])) {
            const char *s = S(xn(i), " ", G.s); while (*s == ' ') s++;
            tpush(R, sg * d->c[i] * G.c, s, B2('*', XP(i), G.g));
          }
          poly *e = pnew(d->n > 0 ? d->n - 1 : 0); for (int i = 1; i < d->n; i++) e->c[i - 1] = d->c[i] * i;
          d = e; sg = -sg; j++;
        }
        return R;
      }
      if (A && ISF(v, F_LN) && v->a->o == 'x') {
        gtl *R = tl_new();
        for (int i = 0; i < A->n; i++) { double c = A->c[i]; if (!tr_(c)) continue;
          tpush(R, c / (i + 1), S(xn(i + 1), " ln(x)"), B2('z', &XX, B2('*', XP(i + 1), FN1(F_LN, &XX))));
          tpush(R, -c / ((double)(i + 1) * (i + 1)), xn(i + 1), XP(i + 1)); }
        return R;
      }
    }
    for (int pass = 0; pass < 2; pass++) {
      const gnd *u = pass ? b : a, *v = pass ? a : b;
      if (u->o == '+' || u->o == '-') return prim(B2(u->o, B2('*', u->a, v), B2('*', u->b, v)), dep + 1);
    }
  }
  return NULL;
}

/* ---------------------------------------------------------------- dérivée */
static int cst(const gnd *q, double *v)
{
  if (q->o == 'n') { *v = q->v; return 1; }
  if (q->o == 'N' && q->a->o == 'n') { *v = -q->a->v; return 1; }
  return 0;
}
static const gnd *mNeg(const gnd *a);
static const gnd *mAdd(const gnd *a, const gnd *b, int m)
{
  double x, y; int hx = cst(a, &x), hy = cst(b, &y);
  if (hx && hy) return N0(m ? x - y : x + y);
  if (hy && y == 0) return a;
  if (hx && x == 0) return m ? mNeg(b) : b;
  if (b->o == 'N') return B2(m ? '+' : '-', a, b->a);
  return B2(m ? '-' : '+', a, b);
}
static const gnd *mNeg(const gnd *a) { double v; if (a->o == 'N') return a->a; if (cst(a, &v)) return N0(-v); return NEG(a); }
static const gnd *mMul(const gnd *a, const gnd *b)
{
  double x, y, z; int hx = cst(a, &x), hy = cst(b, &y);
  if ((hx && x == 0) || (hy && y == 0)) return NN(0);
  if (hx && hy) return N0(x * y);
  if (hy) return mMul(b, a);
  if (hx && x == 1) return b;
  if (hx && x == -1) return mNeg(b);
  if (a->o == 'N') return mNeg(mMul(a->a, b));
  if (b->o == 'N') return mNeg(mMul(a, b->a));
  if (hx && b->o == '*' && cst(b->a, &z)) return mMul(N0(x * z), b->b);
  if (!hx && b->o == '*' && cst(b->a, &z)) return mMul(b->a, mMul(a, b->b));
  if (b->o == '/' && cst(b->a, &z) && z == 1) return B2('/', a, b->b);
  return B2('*', a, b);
}
static const gnd *mDiv(const gnd *a, const gnd *b)
{
  double v;
  if (cst(a, &v) && v == 0) return NN(0);
  if (a->o == 'N') return mNeg(mDiv(a->a, b));
  if (cst(b, &v) && v == 1) return a;
  return B2('/', a, b);
}
static const gnd *mPow(const gnd *a, double r) { return r == 1 ? a : r == 0 ? NN(1) : B2('^', a, N0(r)); }
static const gnd *der(const gnd *q)
{
  if (!hasx(q)) return NN(0);
  const gnd *a = q->a, *b = q->b;
  switch (q->o) {
    case 'x': return NN(1);
    case 'N': return mNeg(der(a));
    case '+': case '-': return mAdd(der(a), der(b), q->o == '-');
    case '*': return mAdd(mMul(der(a), b), mMul(a, der(b)), 0);
    case '/':
      if (hasx(b)) return hasx(a) ? mDiv(mAdd(mMul(der(a), b), mMul(a, der(b)), 1), mPow(b, 2)) : mNeg(mDiv(mMul(a, der(b)), mPow(b, 2)));
      return mDiv(der(a), b);
    case '^': {
      if (!hasx(b)) { double r; int h = cst(b, &r); return mMul(mMul(b, !h ? B2('^', a, mAdd(b, NN(1), 1)) : mPow(a, r - 1)), der(a)); }
      if (!hasx(a)) return mMul(a->o == 'c' && a->f == 1 ? NN(1) : FN1(F_LN, a), mMul(der(b), q));
      return mMul(q, mAdd(mMul(der(b), FN1(F_LN, a)), mDiv(mMul(b, der(a)), a), 0));
    }
    case 'f': {
      const gnd *u = a, *v = der(a), *un1 = NN(1);
      switch (q->f) {
        case F_SIN: return mMul(v, FN1(F_COS, u));
        case F_COS: return mNeg(mMul(v, FN1(F_SIN, u)));
        case F_TAN: return mDiv(v, mPow(FN1(F_COS, u), 2));
        case F_EXP: return mMul(v, q);
        case F_LN: return mDiv(v, u);
        case F_LOG: return mDiv(v, mMul(u, FN1(F_LN, NN(10))));
        case F_SQRT: return mDiv(v, mMul(NN(2), q));
        case F_ABS: return mMul(v, B2('/', u, q));
        case F_ATAN: return mDiv(v, mAdd(un1, mPow(u, 2), 0));
        default: { const gnd *z = mDiv(v, FN1(F_SQRT, mAdd(un1, mPow(u, 2), 1))); return q->f == F_ASIN ? z : mNeg(z); }
      }
    }
  }
  return NN(0);
}

/* ---------------------------------------------------------------- simplification */
static int rat(const gnd *q) { if (hasx(q)) return 0; double v = val(q); return isfinite(v) && frac(v, NULL, NULL); }
static const gnd *rn(double v)
{
  double p, q; if (!frac(v, &p, &q)) return N0(v);
  return q == 1 ? N0(p) : p < 0 ? NEG(B2('/', NN(-p), NN(q))) : B2('/', NN(p), NN(q));
}
typedef struct { const gnd *b; double e; const char *s; } fct;
typedef struct { double c; int n; fct *L; } fac_t;
static fac_t one(const gnd *b) { fac_t F; F.c = 1; F.n = 1; F.L = (fct *)al(sizeof(fct)); F.L[0].b = b; F.L[0].e = 1; F.L[0].s = pr(b, 0); return F; }
static fac_t fcmul(fac_t x, fac_t y, double z)
{
  fct *L = (fct *)al(sizeof(fct) * (size_t)(x.n + y.n + 1)); int n = x.n;
  memcpy(L, x.L, sizeof(fct) * (size_t)x.n);
  for (int i = 0; i < y.n; i++) {
    int j; for (j = 0; j < n; j++) if (!strcmp(L[j].s, y.L[i].s)) break;
    if (j < n) L[j].e += z * y.L[i].e; else { L[n] = y.L[i]; L[n].e = z * y.L[i].e; n++; }
  }
  fac_t R; R.c = x.c * jpow(y.c, z); R.L = L; R.n = 0;
  for (int i = 0; i < n; i++) if (fabs(L[i].e) > 1e-9) L[R.n++] = L[i];
  return R;
}
static const gnd *simp(const gnd *q);
static fac_t fac(const gnd *q)
{
  fac_t F;
  if (rat(q)) { F.c = val(q); F.n = 0; F.L = NULL; return F; }
  const gnd *a = q->a, *b = q->b;
  switch (q->o) {
    case 'N': F = fac(a); F.c = -F.c; return F;
    case '*': { fac_t A = fac(a), B = fac(b); return fcmul(A, B, 1); }
    case '/': { fac_t A = fac(a), B = fac(b); return fcmul(A, B, -1); }
    case '^':
      if (rat(b)) {
        double r = val(b);
        if (isint(r)) {
          fac_t u = fac(a); F.c = jpow(u.c, r); F.n = u.n; F.L = (fct *)al(sizeof(fct) * (size_t)(u.n + 1));
          for (int i = 0; i < u.n; i++) { F.L[i] = u.L[i]; F.L[i].e = u.L[i].e * r; }
          return F;
        }
        F = one(simp(a)); F.L[0].e = r; return F;
      }
      { const gnd *A = a->o == 'c' ? a : simp(a); const gnd *B = simp(b); return one(B2('^', A, B)); }
    case 'f': { const gnd *u = simp(a); if (q->f == F_SQRT) { F = one(u); F.L[0].e = .5; return F; } return one(FN1(q->f, u)); }
    case '+': case '-': { const gnd *u = simp(q); return u->o == '+' || u->o == '-' ? one(u) : fac(u); }
  }
  return one(q);
}
static int rk(const fct *t) { return !hasx(t->b) ? 0 : fabs(t->e) != .5 && polc(t->b) ? 1 : fabs(t->e) == .5 ? 2 : 3; }
static int cmp_rk(const void *a, const void *b) { return rk(*(const fct *const *)a) - rk(*(const fct *const *)b); }
static const gnd *sd(fac_t F, int g, double n)
{
  const gnd *r = NULL; if (n != 1) r = NN(n);
  const fct **L = (const fct **)al(sizeof(fct *) * (size_t)(F.n + 1)); int m = 0;
  for (int i = 0; i < F.n; i++) if (F.L[i].e * g > 0) L[m++] = &F.L[i];
  msort(L, m, sizeof *L, cmp_rk);
  for (int i = 0; i < m; i++) {
    double e = fabs(L[i]->e);
    const gnd *z = e == 1 ? L[i]->b : e == .5 ? FN1(F_SQRT, L[i]->b) : B2('^', L[i]->b, rn(e));
    r = r ? B2('*', r, z) : z;
  }
  return r;
}
static const gnd *bld(fac_t F)
{
  if (fabs(F.c) < 1e-13) return NN(0);
  double p, q; if (!frac(fabs(F.c), &p, &q)) { p = fabs(F.c); q = 1; }
  const gnd *N = sd(F, 1, p), *M = sd(F, -1, q);
  if (!N) N = NN(1);
  const gnd *z = M ? B2('/', N, M) : N;
  return F.c < 0 ? NEG(z) : z;
}
typedef struct { const char *key; double c; fac_t F; } skey;
static vec *SR_;
static int cmp_str(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
static void sgo(const gnd *z, double g)
{
  if (z->o == '+' || z->o == '-') { sgo(z->a, g); sgo(z->b, z->o == '+' ? g : -g); return; }
  if (z->o == 'N') { sgo(z->a, -g); return; }
  fac_t u = fac(z);
  const char **K = (const char **)al(sizeof(char *) * (size_t)(u.n + 1));
  for (int i = 0; i < u.n; i++) {
    char h[20]; uint64_t bits; memcpy(&bits, &u.L[i].e, 8);
    for (int j = 0; j < 16; j++) h[j] = "0123456789abcdef"[(bits >> (60 - 4 * j)) & 15u];
    h[16] = 0;
    K[i] = S(u.L[i].s, "^", h);
  }
  msort(K, u.n, sizeof *K, cmp_str);
  const char *key = join(K, u.n, "|");
  for (int i = 0; i < SR_->n; i++) { skey *w = &VAT(*SR_, skey, i); if (!strcmp(w->key, key)) { w->c += g * u.c; return; } }
  skey *w = (skey *)vpush(SR_); w->key = key; w->c = g * u.c; w->F = u;
}
static int cmp_pos(const void *x, const void *y) { return (((const skey *)y)->c > 0) - (((const skey *)x)->c > 0); }
static const gnd *simp(const gnd *q)
{
  if (rat(q)) return rn(val(q));
  if (q->o == '+' || q->o == '-') {
    poly *P = polc(q);
    int all = P != NULL; if (P) for (int i = 0; i < P->n; i++) if (!frac(P->c[i], NULL, NULL)) all = 0;
    if (all) {
      double *C = (double *)al(sizeof(double) * (size_t)P->n); int *I = (int *)al(sizeof(int) * (size_t)P->n), n = 0, pos = 0;
      for (int i = P->n - 1; i >= 0; i--) if (fabs(P->c[i]) > 1e-13) { C[n] = P->c[i]; I[n] = i; n++; }
      for (int i = 0; i < n; i++) if (C[i] > 0) pos = 1;
      if (n > 1 && C[0] < 0 && pos) for (int i = 0, j = n - 1; i < j; i++, j--) { double t = C[i]; C[i] = C[j]; C[j] = t; int u = I[i]; I[i] = I[j]; I[j] = u; }
      if (!n) return NN(0);
      const gnd *r = NULL;
      for (int i = 0; i < n; i++) {
        fac_t F; F.c = C[i]; F.n = I[i] ? 1 : 0; F.L = (fct *)al(sizeof(fct));
        F.L[0].b = &XX; F.L[0].e = I[i]; F.L[0].s = "x";
        const gnd *z = bld(F); r = r ? mAdd(r, z, 0) : z;
      }
      return r;
    }
    vec R = vnew(sizeof(skey)); vec *old = SR_; SR_ = &R;
    sgo(q, 1);
    SR_ = old;
    skey *K = (skey *)al(sizeof(skey) * (size_t)(R.n + 1)); int n = 0;
    for (int i = 0; i < R.n; i++) if (fabs(VAT(R, skey, i).c) > 1e-13) K[n++] = VAT(R, skey, i);
    msort(K, n, sizeof *K, cmp_pos);
    if (!n) return NN(0);
    const gnd *r = NULL;
    for (int i = 0; i < n; i++) { fac_t F = K[i].F; F.c = K[i].c; const gnd *z = bld(F); r = r ? mAdd(r, z, 0) : z; }
    return r;
  }
  return bld(fac(q));
}
static const char *dTxt(const gnd *q)
{
  poly *P = polc(q);
  if (P) { gtl *L = tl_new(); for (int i = P->n - 1; i >= 1; i--) tpush(L, P->c[i] * i, xn(i - 1), NULL); return show(L); }
  return pr(simp(der(q)), 0);
}
static const char *dx(const gnd *q) { return pr(simp(der(q)), 0); }

/* ---------------------------------------------------------------- zéros, extremums */
typedef struct gfun { double (*f)(const struct gfun *, double); const gnd *a, *b; const gtl *L; const double *P; int n; double l, h; } gfun;
#define CALL(F, x) ((F)->f((F), (x)))
static double f_tree(const gfun *F, double x) { return gs_eval(F->a, x); }
static double f_diff(const gfun *F, double x) { return gs_eval(F->a, x) - gs_eval(F->b, x); }
static double f_poly(const gfun *F, double x) { double s = 0; for (int i = F->n - 1; i >= 0; i--) s = s * x + F->P[i]; return s; }
static gfun FT(const gnd *q) { gfun F; memset(&F, 0, sizeof F); F.f = f_tree; F.a = q; return F; }
typedef struct { double x, y; int s; } gex;
/* Cache des zéros / extremums (le calcul fait 1200 évaluations et plus, en double émulé) : seulement pour les
 * courbes lues (arbres sous PM), clé = fonction, arbres, fenêtre. Mêmes résultats, juste pas recalculés. */
#define ZC_N 10
#define ZC_M 40
typedef struct { double (*fn)(const struct gfun *, double); const gnd *a, *b; double l, r; int kind, n; gex e[ZC_M]; } zcent;
static zcent *ZC;                                     /* dans l'arène (SDRAM), sous PM */
static int zc_next;
static void zc_clear(void) { ZC = NULL; zc_next = 0; }
static void zc_alloc(void) { ZC = NULL; if (AN - AP > sizeof(zcent) * ZC_N + 65536) { ZC = (zcent *)al(sizeof(zcent) * ZC_N); memset(ZC, 0, sizeof(zcent) * ZC_N); } }
static int zc_ok(const gfun *f)
{
  if (!ZC || (f->f != f_tree && f->f != f_diff)) return 0;
  const unsigned char *a = (const unsigned char *)f->a, *b = (const unsigned char *)f->b;
  return PM && a >= AM && a < AM + PM && (!b || (b >= AM && b < AM + PM));
}
static int zc_get(const gfun *f, double l, double r, int kind, vec *R)
{
  for (int i = 0; i < ZC_N; i++)
    if (ZC[i].fn == f->f && ZC[i].a == f->a && ZC[i].b == f->b && ZC[i].l == l && ZC[i].r == r && ZC[i].kind == kind) {
      for (int j = 0; j < ZC[i].n; j++) {
        if (kind) *(gex *)vpush(R) = ZC[i].e[j]; else *(double *)vpush(R) = ZC[i].e[j].x;
      }
      return 1;
    }
  return 0;
}
static void zc_put(const gfun *f, double l, double r, int kind, const vec *R)
{
  if (R->n > ZC_M) return;
  int i = zc_next; zc_next = (zc_next + 1) % ZC_N;
  ZC[i].fn = f->f; ZC[i].a = f->a; ZC[i].b = f->b; ZC[i].l = l; ZC[i].r = r; ZC[i].kind = kind; ZC[i].n = R->n;
  for (int j = 0; j < R->n; j++) { if (kind) ZC[i].e[j] = VAT(*R, gex, j); else { ZC[i].e[j].x = VAT(*R, double, j); ZC[i].e[j].y = 0; ZC[i].e[j].s = 0; } }
}
static vec extr0(const gfun *f, double l, double r);
static vec zeros0(const gfun *f, double l, double r);
static vec extr(const gfun *f, double l, double r)
{
  int c = zc_ok(f); vec R = vnew(sizeof(gex));
  if (c && zc_get(f, l, r, 1, &R)) return R;
  R = extr0(f, l, r); if (c) zc_put(f, l, r, 1, &R);
  return R;
}
static vec zeros(const gfun *f, double l, double r)
{
  int c = zc_ok(f); vec R = vnew(sizeof(double));
  if (c && zc_get(f, l, r, 0, &R)) return R;
  R = zeros0(f, l, r); if (c) zc_put(f, l, r, 0, &R);
  return R;
}
static vec extr0(const gfun *f, double l, double r)
{
  const int M = 1200; double h = (r - l) / M, *V = (double *)al(sizeof(double) * (M + 2)); vec R = vnew(sizeof(gex));
  for (int i = 0; i <= M; i++) V[i] = CALL(f, l + i * h);
  for (int i = 1; i < M; i++) {
    double a = V[i - 1], b = V[i], c = V[i + 1];
    if (!(isfinite(a) && isfinite(b) && isfinite(c))) continue;
    int s = b > a && b >= c ? 1 : b < a && b <= c ? -1 : 0;
    if (!s || (b == c && i + 2 <= M && V[i + 2] == c)) continue;
    double x = l + (i - 1) * h, y = l + (i + 1) * h;
    for (int j = 0; j < 60; j++) { double p = x + (y - x) / 3, q = y - (y - x) / 3; if (s * CALL(f, p) < s * CALL(f, q)) x = p; else y = q; }
    double m = (x + y) / 2, v = CALL(f, m);
    if (isfinite(v) && fabs(v - b) <= fabs(b - a) + fabs(b - c) + 1e-9) { gex *e = (gex *)vpush(&R); e->x = m; e->y = v; e->s = s; }
  }
  return R;
}
static int cmp_d(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y ? 1 : 0; }
static vec zeros0(const gfun *f, double l, double r)
{
  const int M = 1200; double h = (r - l) / M; vec R = vnew(sizeof(double));
  double p = CALL(f, l);
  for (int i = 1; i <= M; i++) {
    double x = l + (i - 1) * h, y = l + i * h, v = CALL(f, y);
    if (p == 0) *(double *)vpush(&R) = x;
    else if (p * v < 0 && isfinite(p) && isfinite(v)) {
      double A = p;
      for (int j = 0; j < 60; j++) { double m = (x + y) / 2, w = CALL(f, m); if (w == 0) { x = y = m; break; } if (A * w < 0) y = m; else { x = m; A = w; } }
      if (fabs(CALL(f, x)) < 1e-3 * (fabs(p) + fabs(v))) *(double *)vpush(&R) = (x + y) / 2;
    }
    p = v;
  }
  vec t = extr(f, l, r); double s = 0;
  for (int i = 0; i <= 40; i++) { double v = fabs(CALL(f, l + (r - l) * i / 40)); if (isfinite(v)) s = jmax(s, jmin(v, 1e3)); }
  for (int i = 0; i < t.n; i++) {
    gex *e = &VAT(t, gex, i);
    if (fabs(e->y) < 1e-9 * (1 + s)) { int near = 0; for (int j = 0; j < R.n; j++) if (fabs(VAT(R, double, j) - e->x) < h) near = 1; if (!near) *(double *)vpush(&R) = e->x; }
  }
  msort(R.v, R.n, sizeof(double), cmp_d);
  return R;
}

/* ---------------------------------------------------------------- lecture d'une courbe */
static gtl *priL(const gcur *u)                        /* priF : liste vérifiée ou NULL */
{
  gtl *L = merge(prim(u->q, 0));
  if (!L) L = merge(prim(simp(u->q), 0));
  if (!L) return NULL;
  int n = 0;
  for (int i = 0; i < 60; i++) {
    double x = -6 + i * .2037 + .013, y = gs_eval(u->q, x), d = (tsum(L, x + 1e-4) - tsum(L, x - 1e-4)) / 2e-4;
    if (!isfinite(y) || !isfinite(d)) continue;
    n++; if (fabs(d - y) > 1e-3 * (1 + fabs(y))) return NULL;
  }
  return n > 3 ? L : NULL;
}
static int jtrim_empty(const char *s) { const unsigned char *p = (const unsigned char *)s; int l; while (*p) { if ((l = wsl(p))) p += l; else return 0; } return 1; }
int gs_read(gcur *c, const char *s, char nm, int i)
{
  TRY(-1);
  memset(c, 0, sizeof *c); c->nm = nm; c->i = i; c->s = S(s);
  /* t.replace(/^\s*([fgh]\s*\(x\)|y)\s*=/i,'') */
  const unsigned char *p = (const unsigned char *)s; int l;
  { const unsigned char *q = p; while ((l = wsl(q))) q += l;
    int m = 0, ch = q[0] | 32;
    if (ch == 'f' || ch == 'g' || ch == 'h') { const unsigned char *z = q + 1; while ((l = wsl(z))) z += l; if (z[0] == '(' && (z[1] | 32) == 'x' && z[2] == ')') { q = z + 3; m = 1; } }
    else if (ch == 'y') { q++; m = 1; }
    if (m) { while ((l = wsl(q))) q += l; if (*q == '=') p = q + 1; } }
  int ne = 0; for (const char *z = (const char *)p; *z; z++) if (*z == '=') ne++;
  if (ne > 1) fail("Un seul signe = par \xC3\xA9quation.");
  if (!ne) { c->q = parse((const char *)p); c->txt = pr(c->q, 0); }
  else {
    const char *e = strchr((const char *)p, '='); size_t n0 = (size_t)(e - (const char *)p);
    char *A = (char *)al(n0 + 1); memcpy(A, p, n0); A[n0] = 0; const char *B = e + 1;
    if (jtrim_empty(A) || jtrim_empty(B)) fail("L'\xC3\xA9quation n'est pas finie.");
    const gnd *a = parse(A), *b = parse(B);
    c->q = !hasx(b) && val(b) == 0 ? a : B2('-', a, b);
    c->txt = pr(c->q, 0); c->eq0 = pr(a, 0); c->eq1 = pr(b, 0);
  }
  c->d = der(c->q); c->dt = dTxt(c->q);
  c->P = priL(c); c->pt = c->P ? show(c->P) : NULL;
  DONE; return 0;
}
double gs_F(const gcur *c, double x) { return c->P ? tsum(c->P, x) : NAN; }
int gs_const(const char *s, double *v)
{
  size_t m = AP; TRY(-1);
  const gnd *q = parse(s); double w = hasx(q) ? NAN : val(q);
  DONE; AP = m; *v = w; return 0;
}
int gs_parse_ok(const char *s) { size_t m = AP; TRY(-1); parse(s); DONE; AP = m; return 0; }
int gs_number(const char *s, double *v)
{
  size_t m = AP; TRY(-1);
  const gnd *q = parse(s); double w = hasx(q) ? NAN : val(q);
  DONE; AP = m;
  if (!(fabs(w) <= 1e6)) { strcpy(ERRB, "Entrez un nombre, par exemple 2 ou \xCF\x80/2."); return -1; }
  *v = w; return 0;
}
double gs_nice(double q) { double e = pow(10, floor(log10(q))); const double m[4] = {1, 2, 5, 10}; for (int i = 0; i < 4; i++) if (m[i] * e >= q * .999) return m[i] * e; return 10 * e; }

/* ---------------------------------------------------------------- F.f : lignes de l'onglet Courbes */
static void put_(char *o, size_t n, const char *s)      /* copie UTF-8 tronquée proprement */
{
  size_t k = strlen(s); if (k >= n) { k = n - 1; while (k && ((unsigned char)s[k] & 0xC0) == 0x80) k--; }
  memcpy(o, s, k); o[k] = 0;
}
static void row_(grow *R, const char *id, const char *nom, const char *f, const char *calc, const char *v)
{
  R->id = id; R->nom = nom; put_(R->f, sizeof R->f, f); put_(R->calc, sizeof R->calc, calc); put_(R->v, sizeof R->v, v);
}
static const char *nb_(int n, const char *s) { return n > 12 ? "12 +" : n ? S(istr(n), " ", s, n > 1 ? "s" : "") : "aucun"; }
static const char *NMs(char c) { char b[2] = {c, 0}; return S(b); }
int gs_rows_f(const gcur *L, int nL, int cur, double x, double l, double r, grow *R)
{
  TRY(0);
  const gcur *u = &L[cur]; const char *nm = NMs(u->nm);
  double y = gs_eval(u->q, x), m = gs_eval(u->d, x), p = y - m * x;
  gfun F = FT(u->q); vec Z = zeros(&F, l, r), E = extr(&F, l, r);
  vec I = vnew(sizeof(gex)); int nO = 0; vec On = vnew(sizeof(const char *));
  for (int k = 0; k < nL; k++) {
    if (L[k].i == u->i) continue;
    nO++;
    vs(&On, S(nm, "(x) = ", NMs(L[k].nm), "(x)"));
    gfun D; memset(&D, 0, sizeof D); D.f = f_diff; D.a = u->q; D.b = L[k].q;
    vec z = zeros(&D, l, r);
    for (int j = 0; j < z.n; j++) { gex *e = (gex *)vpush(&I); e->x = VAT(z, double, j); e->y = gs_eval(u->q, e->x); e->s = L[k].nm; }
  }
  const char *pr2 = "\xE2\x80\xB2";   /* ′ */
  row_(R + 0, "val", "Valeur au point M", S(nm, "(x) = ", u->txt), S("en x = ", n4(x)), isfinite(y) ? n4(y) : "non d\xC3\xA9" "finie");
  { const char *f;
    if (isfinite(m) && isfinite(y)) { gtl *T = tl_new(); tpush(T, tofixed(m, 4), "x", NULL); tpush(T, tofixed(p, 4), "", NULL); f = S("y = ", show(T)); }
    else f = "pas de tangente ici";
    row_(R + 1, "tng", "Tangente en M", f, S("pente = ", nm, pr2, "(", n4(x), ")"), isfinite(m) && isfinite(y) ? n4(m) : "\xE2\x80\x94"); }
  row_(R + 2, "der", "D\xC3\xA9riv\xC3\xA9" "e", S(nm, pr2, "(x) = ", u->dt), "touchez pour tracer la d\xC3\xA9riv\xC3\xA9" "e en pointill\xC3\xA9", isfinite(m) ? n4(m) : "\xE2\x80\x94");
  { const char *c;
    if (Z.n > 12) c = "x = tr\xC3\xA8s nombreux : zoomez";
    else if (Z.n) { vec V = vnew(sizeof(const char *)); for (int j = 0; j < Z.n; j++) vs(&V, n4(VAT(Z, double, j))); c = S("x = ", vjoin(V, " ; ")); }
    else c = "la courbe ne coupe pas l'axe dans la fen\xC3\xAAtre";
    row_(R + 3, "zer", "Z\xC3\xA9ros", S(nm, "(x) = 0"), c, nb_(Z.n, "z\xC3\xA9ro")); }
  { const char *c;
    if (E.n > 12) c = "tr\xC3\xA8s nombreux : zoomez";
    else if (E.n) { vec V = vnew(sizeof(const char *)); for (int j = 0; j < E.n; j++) { gex *e = &VAT(E, gex, j); vs(&V, S(e->s > 0 ? "max" : "min", " (", n4(e->x), " ; ", n4(e->y), ")")); } c = vjoin(V, " ; "); }
    else c = "aucun dans la fen\xC3\xAAtre";
    row_(R + 4, "ext", "Maximums et minimums", S(nm, pr2, "(x) = 0 et change de signe"), c, nb_(E.n, "extremum")); }
  { double Fx = u->P ? tsum(u->P, x) : NAN;
    row_(R + 5, "pri", "Primitive", u->P ? S("F(x) = ", u->pt, " + C") : "pas de primitive simple", "touchez pour tracer F en pointill\xC3\xA9", u->P && isfinite(Fx) ? n4(Fx) : "\xE2\x80\x94"); }
  { const char *f = nO ? vjoin(On, " ou ") : "ajoutez une 2\xE1\xB5\x89 fonction", *c;
    if (I.n > 12) c = "tr\xC3\xA8s nombreux : zoomez";
    else if (I.n) { vec V = vnew(sizeof(const char *)); for (int j = 0; j < I.n; j++) { gex *e = &VAT(I, gex, j); vs(&V, S(nO > 1 ? S(NMs((char)e->s), " : ") : "", "(", n4(e->x), " ; ", n4(e->y), ")")); } c = vjoin(V, " ; "); }
    else c = nO ? "aucune dans la fen\xC3\xAAtre" : "pour chercher les points communs";
    row_(R + 6, "itr", "Intersections", f, c, nb_(I.n, "point")); }
  DONE; gs_release(mk_); return 7;
}
int gs_zeros(const gcur *u, const gcur *v, double l, double r, double *x, int max)
{
  TRY(0);
  gfun F; memset(&F, 0, sizeof F);
  if (v) { F.f = f_diff; F.a = u->q; F.b = v->q; } else { F.f = f_tree; F.a = u->q; }
  vec Z = zeros(&F, l, r); int n = Z.n < max ? Z.n : max;
  for (int i = 0; i < n; i++) x[i] = VAT(Z, double, i);
  DONE; gs_release(mk_); return Z.n;
}
int gs_extr(const gcur *u, double l, double r, double *x, double *y, int *s, int max)
{
  TRY(0);
  gfun F = FT(u->q); vec E = extr(&F, l, r); int n = E.n < max ? E.n : max;
  for (int i = 0; i < n; i++) { gex *e = &VAT(E, gex, i); x[i] = e->x; y[i] = e->y; s[i] = e->s; }
  DONE; gs_release(mk_); return E.n;
}
typedef struct { double l, h; int M; double A[801]; } gpn;
void *gs_priN(const gcur *u, double l, double r)
{
  TRY(NULL);
  gpn *P = (gpn *)al(sizeof *P); P->M = 800; P->l = l; P->h = (r - l) / 800;
  double s = 0; P->A[0] = 0;
  for (int i = 0; i < 800; i++) { double y = gs_eval(u->q, l + (i + .5) * P->h); s = isfinite(y) && isfinite(s) ? s + y * P->h : NAN; P->A[i + 1] = s; }
  DONE; return P;
}
double gs_priN_at(const void *h, double x)
{
  const gpn *P = (const gpn *)h; double z = (x - P->l) / P->h; int i = (int)floor(z);
  if (!(z == z)) return NAN;
  return i < 0 || i >= P->M ? (i == P->M ? P->A[P->M] : NAN) : P->A[i] + (P->A[i + 1] - P->A[i]) * (z - i);
}
static int cmp_dd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y ? 1 : 0; }
void gs_autoY(const gcur *L, int nL, double l, double r, double hx, double W, double H, double *oy, double *hy)
{
  size_t m = AP; TRY();
  vec V = vnew(sizeof(double));
  for (int k = 0; k < nL; k++) for (int i = 0; i <= 300; i++) { double y = gs_eval(L[k].q, l + (r - l) * i / 300); if (isfinite(y)) *(double *)vpush(&V) = y; }
  msort(V.v, V.n, sizeof(double), cmp_dd);
#define QQ(t) (V.n ? VAT(V, double, (int)jround((V.n - 1) * (t))) : 0)
  double a = QQ(0), b = QQ(1), c = QQ(.12), d = QQ(.88);
#undef QQ
  if (b - a > 6 * (d - c) && d > c) { a = c - (d - c) * .5; b = d + (d - c) * .5; }
  a = jmin(a, 0); b = jmax(b, 0); if (b - a < 1e-9) { a -= 1; b += 1; }
  double h = (b - a) * .6, sq = hx * H / W;
  if (h < sq && h > sq * .3) h = sq; else if (h > sq && h < sq * 1.6) h = sq * 1.6;
  *oy = (a + b) / 2; *hy = h;
  DONE; AP = m;
}

/* ================================================================ démarches (Solutions et démarche) */
typedef struct adder { gsteps *St; int xm; struct adder *up; } adder;
static const char *xrep(const char *m) { char *o = S(m); for (char *p = o; *p; p++) if (*p == 'x') *p = 'X'; return o; }
static void add(adder *A, const char *t, const char *m)
{
  if (A->up) { add(A->up, t, A->xm ? xrep(m) : m); return; }
  if (A->St->n < GS_ST) { A->St->t[A->St->n] = t; A->St->m[A->St->n] = m; A->St->n++; }
}
typedef struct { double x; const char *t; double per; } gsol;
static vec sv(void) { return vnew(sizeof(gsol)); }
static void spush(vec *V, double x, const char *t) { gsol *s = (gsol *)vpush(V); s->x = x; s->t = t; s->per = 0; }
static vec *sbox(vec V) { vec *p = (vec *)al(sizeof *p); *p = V; return p; }
static vec *scat(vec *A, vec *B) { if (!A || !B) return NULL; vec R = sv(); for (int i = 0; i < A->n; i++) *(gsol *)vpush(&R) = VAT(*A, gsol, i); for (int i = 0; i < B->n; i++) *(gsol *)vpush(&R) = VAT(*B, gsol, i); return sbox(R); }

static double gcd(double a, double b) { a = fabs(a); b = fabs(b); while (tr_(b)) { double t = fmod(a, b); a = b; b = t; } return a; }
static const char *fr(double v)
{
  double p, q;
  if (!frac(v, &p, &q)) return n4(v);
  return S(p < 0 ? "\xE2\x88\x92" : "", istr(fabs(p)), q > 1 ? S("/", istr(q)) : "");
}
static const char *npi(double v)
{
  if (fabs(v) < 1e-12) return "0";
  double p, q;
  if (frac(v / PI, &p, &q) && q <= 12 && fabs(p) < 200)
    return S(p < 0 ? "\xE2\x88\x92" : "", fabs(p) == 1 ? "" : istr(fabs(p)), "\xCF\x80", q > 1 ? S("/", istr(q)) : "");
  return NULL;
}
static const char *nt(double v, const char *alt)
{
  if (frac(v, NULL, NULL)) return fr(v);
  const char *z = npi(v); if (z) return z;
  if (alt && *alt) return alt;
  return n4(v);
}
static void split2(double D, double *k_, double *m_)
{
  double k = 1;
  for (double i = 2; i * i <= D && i < 2000; i++) while (fmod(D, i * i) == 0) { D /= i * i; k *= i; }
  *k_ = k; *m_ = D;
}
static const char *rad(double v)
{
  double p, q;
  if (!frac(v, &p, &q) || p * q > 1e9) return S("\xE2\x88\x9A(", n4(v), ")");
  double k, m; split2(p * q, &k, &m); double g = gcd(k, q); k /= g; q /= g;
  return S(m == 1 ? istr(k) : S(k > 1 ? istr(k) : "", "\xE2\x88\x9A", istr(m)), q > 1 ? S("/", istr(q)) : "");
}
static const char *pst(const poly *P) { gtl *L = tl_new(); for (int i = P->n - 1; i >= 0; i--) tpush(L, P->c[i], xn(i), NULL); return show(L); }
static poly *ints(const poly *P)
{
  double l = 1, p, q;
  for (int i = 0; i < P->n; i++) { if (!frac(P->c[i], &p, &q)) return NULL; l = l * q / gcd(l, q); }
  poly *Z = pnew(P->n); double g = 0;
  for (int i = 0; i < P->n; i++) { Z->c[i] = jround(P->c[i] * l); g = gcd(g, Z->c[i]); }
  if (!tr_(g)) g = 1;
  double s = Z->c[Z->n - 1] < 0 ? -1 : 1;
  for (int i = 0; i < Z->n; i++) if (fabs(Z->c[i]) > 1e6) return NULL;
  for (int i = 0; i < Z->n; i++) Z->c[i] = Z->c[i] * s / g;
  return Z;
}
static const char *xm(double r) { return fabs(r) < 1e-12 ? "x" : S("(x ", r < 0 ? "+" : "\xE2\x88\x92", " ", fr(fabs(r)), ")"); }
static const char *br(const char *t) { return (strstr(t, " + ") || strstr(t, " \xE2\x88\x92 ")) ? S("(", t, ")") : t; }
static const char *SQ2 = "\xC2\xB2", *MI = "\xE2\x88\x92", *IMP = "   \xE2\x87\x92   ";

static int cmp_cand(const void *A, const void *B)
{
  double a = *(const double *)A, b = *(const double *)B, d = fabs(a) - fabs(b);
  if (d != 0) return d < 0 ? -1 : 1;
  d = b - a; return d < 0 ? -1 : d > 0 ? 1 : 0;
}
static double pev(const poly *P, double x) { double s = 0; for (int i = P->n - 1; i >= 0; i--) s = s * x + P->c[i]; return s; }
static vec *sPoly(poly *P0, adder *A)
{
  poly *P = trimP(P0); int d = P->n - 1;
  if (!d) {
    if (fabs(P->c[0]) < 1e-12) { add(A, "Toujours vrai", "0 = 0 : tous les r\xC3\xA9" "els du domaine sont solutions"); return NULL; }
    add(A, "Impossible", S(fr(P->c[0]), " = 0 est faux")); return sbox(sv());
  }
  if (d == 1) {
    double b = P->c[0], a = P->c[1], x = -b / a; vec V = vnew(sizeof(const char *));
    vs(&V, S(pst(P), " = 0"));
    if (tr_(b) && a != 1) vs(&V, S(a < 0 ? MI : "", tm(a, "x"), " = ", fr(-b)));
    if (!(a == 1 && !tr_(b))) vs(&V, S("x = ", nt(x, NULL)));
    add(A, "\xC3\x89quation du 1er degr\xC3\xA9", vjoin(V, IMP));
    vec R = sv(); spush(&R, x, nt(x, NULL)); return sbox(R);
  }
  int nz0 = 0, nn_ = 0; for (int i = 0; i < P->n; i++) if (tr_(P->c[i])) { if (!nn_) nz0 = i; nn_++; }
  if (nn_ == 1) { add(A, "Puissance de x", S(pst(P), " = 0   \xE2\x87\x92   x = 0")); vec R = sv(); spush(&R, 0, "0"); return sbox(R); }
  if (nz0 > 0) {
    int k = nz0; poly *Q = pnew(P->n - k); memcpy(Q->c, P->c + k, sizeof(double) * (size_t)Q->n);
    add(A, "Mise en facteur", S(pst(P), " = ", xn(k), " \xC3\x97 ", br(pst(Q)), "   \xE2\x87\x92   x = 0  ou  ", pst(Q), " = 0"));
    vec R = sv(); spush(&R, 0, "0"); return scat(sbox(R), sPoly(Q, A));
  }
  if ((nn_ == 2 && d > 2) || (d == 2 && !tr_(P->c[1]))) {
    double v = -P->c[0] / P->c[d];
    add(A, "On isole la puissance", S(xn(d), " = ", fr(v)));
    if (d % 2 == 0) {
      if (v < 0) { add(A, "Conclusion", "une puissance paire n'est jamais n\xC3\xA9gative : aucune solution r\xC3\xA9" "elle"); return sbox(sv()); }
      double x = jpow(v, 1.0 / d); const char *t = d == 2 ? rad(v) : frac(x, NULL, NULL) ? fr(x) : S(fr(v), "^(1/", istr(d), ")");
      add(A, d == 2 ? "Racine carr\xC3\xA9" "e" : "Racine", S("x = \xC2\xB1 ", t));
      vec R = sv(); spush(&R, -x, S(MI, t)); spush(&R, x, t); return sbox(R);
    }
    double x = sgn(v) * jpow(fabs(v), 1.0 / d);
    const char *t = frac(x, NULL, NULL) ? fr(x) : d == 3 ? S(v < 0 ? MI : "", "\xE2\x88\x9B(", fr(fabs(v)), ")") : S(v < 0 ? MI : "", "(", fr(fabs(v)), ")^(1/", istr(d), ")");
    add(A, "Racine", S("x = ", t)); vec R = sv(); spush(&R, x, t); return sbox(R);
  }
  if (d == 2) {
    poly *Z = ints(P); const poly *U = Z ? Z : P;
    double c = U->c[0], b = U->c[1], a = U->c[2], D = b * b - 4 * a * c;
#define FF(v) ((v) < 0 ? S("(", fr(v), ")") : fr(v))
    if (Z) { int ch = 0; for (int i = 0; i < Z->n; i++) if (fabs(Z->c[i] - P->c[i]) > 1e-12) ch = 1; if (ch) add(A, "On simplifie", S(pst(Z), " = 0")); }
    add(A, "Coefficients", S("a = ", fr(a), ",  b = ", fr(b), ",  c = ", fr(c)));
    add(A, "Discriminant", S("\xCE\x94 = b\xC2\xB2 \xE2\x88\x92 4ac = ", FF(b), SQ2, " \xE2\x88\x92 4 \xC3\x97 ", FF(a), " \xC3\x97 ", FF(c), " = ", fr(D)));
#undef FF
    if (D < -1e-12) { add(A, "Conclusion", "\xCE\x94 < 0 : aucune solution r\xC3\xA9" "elle"); return sbox(sv()); }
    if (fabs(D) < 1e-12) {
      double x = -b / 2 / a;
      add(A, "\xCE\x94 = 0, une solution double", S("x = \xE2\x88\x92" "b / 2a = ", fr(x)));
      add(A, "Forme factoris\xC3\xA9" "e", S(a == 1 ? "" : fr(a), xm(x), SQ2));
      vec R = sv(); spush(&R, x, fr(x)); return sbox(R);
    }
    vec R = sv();
    for (int si = 0; si < 2; si++) {
      double s = si ? 1 : -1, x = (-b + s * sqrt(D)) / 2 / a;
      if ((frac(x, NULL, NULL) && fabs(sqrt(D) - jround(sqrt(D))) < 1e-9) || !Z) { spush(&R, x, fr(x)); continue; }
      double k, m; split2(D, &k, &m); double g = gcd(gcd(b, k), 2 * a), B = -b / g, q = 2 * a / g; k /= g;
      const char *z = S(k > 1 ? istr(k) : "", "\xE2\x88\x9A", istr(m));
      const char *nu = tr_(B) ? S(fr(B), " ", s < 0 ? MI : "+", " ", z) : S(s < 0 ? MI : "", z);
      spush(&R, x, q > 1 ? S(tr_(B) ? S("(", nu, ")") : nu, "/", istr(q)) : nu);
    }
    add(A, "\xCE\x94 > 0, deux solutions", S("x = (\xE2\x88\x92" "b \xC2\xB1 \xE2\x88\x9A\xCE\x94) / 2a = (", fr(-b), " \xC2\xB1 ", rad(D), ") / ", fr(2 * a)));
    { vec V = vnew(sizeof(const char *));
      for (int i = 0; i < 2; i++) { gsol *r = &VAT(R, gsol, i); vs(&V, S("x", i ? "\xE2\x82\x82" : "\xE2\x82\x81", " = ", r->t, strstr(r->t, "\xE2\x88\x9A") ? S(" \xE2\x89\x88 ", n4(r->x)) : "")); }
      add(A, "Solutions", vjoin(V, "   et   ")); }
    if (frac(VAT(R, gsol, 0).x, NULL, NULL) && frac(VAT(R, gsol, 1).x, NULL, NULL))
      add(A, "Forme factoris\xC3\xA9" "e", S(a == 1 ? "" : S(fr(a), " "), xm(VAT(R, gsol, 0).x), xm(VAT(R, gsol, 1).x)));
    return sbox(R);
  }
  if (d == 4 && !tr_(P->c[1]) && !tr_(P->c[3])) {
    poly *Q = pnew(3); Q->c[0] = P->c[0]; Q->c[1] = P->c[2]; Q->c[2] = P->c[4];
    add(A, "Changement de variable", S("X = x\xC2\xB2 donne ", xrep(pst(Q)), " = 0"));
    adder B = {A->St, 1, A};
    vec *R0 = sPoly(Q, &B), R = sv();
    for (int i = 0; R0 && i < R0->n; i++) {
      gsol *r = &VAT(*R0, gsol, i);
      if (r->x < -1e-12) { add(A, "On revient \xC3\xA0 x", S("x\xC2\xB2 = ", r->t, " < 0 : impossible")); continue; }
      if (r->x < 1e-12) { spush(&R, 0, "0"); continue; }
      const char *t = frac(r->x, NULL, NULL) ? rad(r->x) : S("\xE2\x88\x9A(", r->t, ")");
      add(A, "On revient \xC3\xA0 x", S("x\xC2\xB2 = ", r->t, "   \xE2\x87\x92   x = \xC2\xB1 ", t));
      double x = sqrt(r->x); spush(&R, -x, S(MI, t)); spush(&R, x, t);
    }
    return sbox(R);
  }
  poly *Z = ints(P);
  if (Z && fabs(Z->c[0]) < 1e5 && fabs(Z->c[d]) < 1e5) {
    vec C = vnew(sizeof(double)), D0 = vnew(sizeof(double)), Dd = vnew(sizeof(double));
    for (int pass = 0; pass < 2; pass++) { double n = Z->c[pass ? d : 0]; vec *L = pass ? &Dd : &D0;
      for (double i = 1; i <= fabs(n) && L->n < 40; i++) if (fmod(n, i) == 0) *(double *)vpush(L) = i; }
    for (int i = 0; i < D0.n; i++) for (int j = 0; j < Dd.n; j++) { double p = VAT(D0, double, i), q = VAT(Dd, double, j); *(double *)vpush(&C) = p / q; *(double *)vpush(&C) = -p / q; }
    msort(C.v, C.n, sizeof(double), cmp_cand);
    for (int ci = 0; ci < C.n; ci++) {
      double x = VAT(C, double, ci), sm = 0;
      for (int i = 0; i < P->n; i++) sm = sm + fabs(P->c[i]) * jpow(fabs(x), i);
      if (fabs(pev(P, x)) < 1e-9 * (1 + sm)) {
        double r = x, s = 0; poly *Q = pnew(d);
        for (int i = d; i > 0; i--) { s = s * r + P->c[i]; Q->c[i - 1] = fabs(s) < 1e-12 ? 0 : s; }
        add(A, "Racine \xC3\xA9vidente", S("on essaie les diviseurs de ", istr(fabs(Z->c[0])), " : x = ", fr(r), " donne 0"));
        add(A, "Factorisation", S(xm(r), " \xC3\x97 ", br(pst(Q)), " = 0"));
        vec R = sv(); spush(&R, r, fr(r)); return scat(sbox(R), sPoly(Q, A));
      }
    }
  }
  double B = 0; for (int i = 0; i < P->n - 1; i++) { double v = fabs(P->c[i] / P->c[d]); B = i ? jmax(B, v) : v; } B += 1;
  gfun F; memset(&F, 0, sizeof F); F.f = f_poly; F.P = P->c; F.n = P->n;
  vec L = zeros(&F, -B, B);
  add(A, "Pas de racine simple", S("degr\xC3\xA9 ", istr(d), " : on cherche o\xC3\xB9 la courbe change de signe entre ", n4(-B), " et ", n4(B), ", puis on coupe l'intervalle en deux jusqu'\xC3\xA0 la pr\xC3\xA9" "cision voulue (dichotomie)"));
  vec R = sv();
  if (L.n) { vec V = vnew(sizeof(const char *)); for (int i = 0; i < L.n; i++) vs(&V, S("x \xE2\x89\x88 ", n4(VAT(L, double, i)))); add(A, "Solutions approch\xC3\xA9" "es", vjoin(V, "   ;   ")); }
  for (int i = 0; i < L.n; i++) spush(&R, VAT(L, double, i), S("\xE2\x89\x88 ", n4(VAT(L, double, i))));
  return sbox(R);
}
static int alld(const char *s) { if (!*s) return 0; for (; *s; s++) if (!isd((unsigned char)*s)) return 0; return 1; }
static vec *iso(const gnd *q, double v, const char *vt, adder *A);
static vec *go_(const gnd *u, double w, const char *t, const char *ti, adder *A) { add(A, ti, S(pr(u, 0), " = ", t)); return iso(u, w, t, A); }
static vec *no_(const char *m, adder *A) { add(A, "Conclusion", S(m, " : aucune solution")); return sbox(sv()); }
static vec *iso(const gnd *q, double v, const char *vt, adder *A)
{
  poly *P = polc(q); const gnd *a = q->a, *b = q->b; char o = q->o;
  if (o == 'x') { vec R = sv(); spush(&R, v, vt); return sbox(R); }
  if (P) {
    poly *L = lin(q);
    if (L && !frac(v, NULL, NULL)) {
      double m = L->c[0], p = L->c[1], x = (v - m) / p, fq;
      const char *u = tr_(m) ? S(vt, " ", m < 0 ? "+" : MI, " ", fr(fabs(m))) : vt;
      const char *np = npi(x), *t = np ? np : p == 1 ? u : S(br(u), "/", (p < 0 || (frac(p, NULL, &fq) && fq > 1)) ? S("(", fr(p), ")") : fr(p));
      add(A, "On isole x", S("x = ", t, np ? "" : S(" \xE2\x89\x88 ", n4(x))));
      vec R = sv(); spush(&R, x, t); return sbox(R);
    }
    poly *R = pnew(P->n); memcpy(R->c, P->c, sizeof(double) * (size_t)P->n); R->c[0] -= v;
    return sPoly(R, A);
  }
  int hb = o == 'f' ? 1 : !hasx(a);
  switch (o) {
    case 'N': return go_(a, -v, nt(-v, S(MI, "(", vt, ")")), "On change les signes", A);
    case '+': { const gnd *c = hb ? a : b, *u = hb ? b : a; if (hasx(c)) return NULL; double w = v - val(c); return go_(u, w, nt(w, NULL), "On passe la constante \xC3\xA0 droite", A); }
    case '-':
      if (!hasx(b)) { double w = v + val(b); return go_(a, w, nt(w, NULL), "On passe la constante \xC3\xA0 droite", A); }
      if (hasx(a)) return NULL;
      { double w = val(a) - v; return go_(b, w, nt(w, NULL), "On passe la constante \xC3\xA0 droite", A); }
    case '*': { const gnd *c = hb ? a : b, *u = hb ? b : a; if (hasx(c)) return NULL; double w = v / val(c); return go_(u, w, nt(w, NULL), S("On divise par ", pr(c, 0)), A); }
    case '/':
      if (!hasx(b)) { double w = v * val(b); return go_(a, w, nt(w, NULL), S("On multiplie par ", pr(b, 0)), A); }
      if (hasx(a)) return NULL;
      if (fabs(v) < 1e-12) return no_(S("une fraction de num\xC3\xA9rateur ", pr(a, 0), " ne s'annule jamais"), A);
      { double w = val(a) / v; return go_(b, w, nt(w, NULL), "On inverse", A); }
    case '^':
      if (!hasx(b)) {
        double r = val(b);
        if (isint(r) && fmod(r, 2) == 0) {
          if (r < 0 && !tr_(v)) return no_("impossible", A);
          if (v < -1e-12) return no_("une puissance paire n'est jamais n\xC3\xA9gative", A);
          double w = jpow(v, 1 / r); const char *t = r == 2 ? rad(v) : nt(w, NULL);
          if (fabs(v) < 1e-12) return go_(a, 0, "0", "Racine", A);
          add(A, "Deux cas", S(pr(a, 0), " = \xC2\xB1 ", t));
          vec *X = iso(a, w, t, A), *Y = iso(a, -w, S(MI, t), A);
          return scat(Y, X);
        }
        if (v < 0 && !isint(r)) return no_("une racine n'est jamais n\xC3\xA9gative", A);
        double w = sgn(v) * jpow(fabs(v), 1 / r); return go_(a, w, nt(w, NULL), "Racine", A);
      }
      if (hasx(a)) return NULL;
      { double Av = val(a);
        if (v <= 0) return no_(S(pr(q, 0), " est toujours positif"), A);
        double w = log(v) / log(Av); int e = a->o == 'c' && a->f == 1;
        return go_(b, w, nt(w, e ? S("ln(", vt, ")") : S("ln(", vt, ")/ln(", pr(a, 0), ")")), "On prend le logarithme", A); }
  }
  if (o != 'f') return NULL;
  switch (q->f) {
    case F_EXP: return v <= 0 ? no_("une exponentielle est toujours positive", A) : go_(a, log(v), nt(log(v), S("ln(", vt, ")")), "On prend le logarithme", A);
    case F_LN: return go_(a, exp(v), nt(exp(v), v == 1 ? "e" : alld(vt) ? S("e^", vt) : S("e^(", vt, ")")), "On prend l'exponentielle", A);
    case F_LOG: return go_(a, jpow(10, v), nt(jpow(10, v), S("10^(", vt, ")")), "On prend la puissance de 10", A);
    case F_SQRT: return v < 0 ? no_("une racine carr\xC3\xA9" "e n'est jamais n\xC3\xA9gative", A) : go_(a, v * v, nt(v * v, NULL), "On \xC3\xA9l\xC3\xA8ve au carr\xC3\xA9", A);
    case F_ABS: {
      if (v < 0) return no_("une valeur absolue n'est jamais n\xC3\xA9gative", A);
      if (fabs(v) < 1e-12) return go_(a, 0, "0", "Valeur absolue nulle", A);
      add(A, "Deux cas", S(pr(a, 0), " = \xC2\xB1 ", vt));
      vec *X = iso(a, v, vt, A), *Y = iso(a, -v, nt(-v, S(MI, "(", vt, ")")), A);
      return scat(Y, X);
    }
    case F_SIN: case F_COS: case F_TAN: {
      poly *L = lin(a); if (!L) return NULL;
      const char *fn = FNN[(int)q->f]; int tn = q->f == F_TAN;
      if (!tn && fabs(v) > 1 + 1e-12) return no_(S(fn, " reste entre \xE2\x88\x92" "1 et 1"), A);
      double w = jmax(-1, jmin(1, v)), An = q->f == F_SIN ? asin(w) : q->f == F_COS ? acos(w) : atan(v);
      const char *at = npi(An); if (!at) at = S("arc", fn, "(", vt, ")");
      double pe = (tn ? 1 : 2) * PI; double zy[2]; const char *zt[2]; int nz = 1; zy[0] = An; zt[0] = at;
      if (q->f == F_SIN) { if (!(fabs(fabs(w) - 1) < 1e-12)) { nz = 2; zy[1] = PI - An; zt[1] = npi(PI - An); if (!zt[1]) zt[1] = S("\xCF\x80 \xE2\x88\x92 ", at); } }
      else if (q->f == F_COS) { if (!(w == 1 || w == -1)) { nz = 2; zy[1] = -An; zt[1] = npi(-An); if (!zt[1]) zt[1] = S(MI, at); } }
      const char *pt = npi(pe / fabs(L->c[1])); if (!pt) pt = n4(pe / fabs(L->c[1]));
      const char *u = pr(a, 0);
      { vec V = vnew(sizeof(const char *)); for (int i = 0; i < nz; i++) vs(&V, S(u, " = ", zt[i], " + ", tn ? "" : "2", "k\xCF\x80")); add(A, "Cercle trigonom\xC3\xA9trique", vjoin(V, "   ou   ")); }
      vec R = sv();
      for (int i = 0; i < nz; i++) { double x = (zy[i] - L->c[0]) / L->c[1]; const char *nx = npi(x); gsol *s = (gsol *)vpush(&R); s->x = x; s->per = pe / fabs(L->c[1]); s->t = S(nx ? nx : n4(x), " + k \xC3\x97 ", pt); }
      if (a->o != 'x') { vec V = vnew(sizeof(const char *)); for (int i = 0; i < R.n; i++) vs(&V, S("x = ", VAT(R, gsol, i).t)); add(A, "On isole x", vjoin(V, "   ou   ")); }
      add(A, "k est un entier", "k = \xE2\x80\xA6, \xE2\x88\x92" "2, \xE2\x88\x92" "1, 0, 1, 2, \xE2\x80\xA6");
      return sbox(R);
    }
    case F_ASIN: return go_(a, sin(v), nt(sin(v), NULL), "Fonction inverse", A);
    case F_ACOS: return go_(a, cos(v), nt(cos(v), NULL), "Fonction inverse", A);
    case F_ATAN: return go_(a, tan(v), nt(tan(v), NULL), "Fonction inverse", A);
  }
  return NULL;
}
static vec *sgo_(const gnd *z, adder *A)
{
  poly *p = polc(z);
  if (p) {
    if ((z->o != '+' && z->o != '-') || cntx(z) > 1) {
      const char *t = pst(trimP(p));
      gsteps *St = A->St;
      if (strcmp(t, pr(z, 0)) && !(St->n && !strcmp(St->m[St->n - 1], S(t, " = 0")))) add(A, "On d\xC3\xA9veloppe et on r\xC3\xA9" "duit", S(t, " = 0"));
    }
    return sPoly(p, A);
  }
  if (z->o == 'N') return sgo_(z->a, A);
  if (z->o == '*') {
    if (!hasx(z->a)) return sgo_(z->b, A);
    if (!hasx(z->b)) return sgo_(z->a, A);
    add(A, "Produit nul", S(pr(z->a, 0), " = 0   ou   ", pr(z->b, 0), " = 0"));
    vec *X = sgo_(z->a, A), *Y = sgo_(z->b, A); return scat(X, Y);
  }
  if (z->o == '/' && hasx(z->a)) {
    if (hasx(z->b)) add(A, "Fraction nulle", S("le num\xC3\xA9rateur est nul : ", pr(z->a, 0), " = 0, avec ", pr(z->b, 0), " \xE2\x89\xA0 0"));
    return sgo_(z->a, A);
  }
  return cntx(z) == 1 ? iso(z, 0, "0", A) : NULL;
}
static int cmp_sx(const void *a, const void *b) { double d = ((const gsol *)a)->x - ((const gsol *)b)->x; return d < 0 ? -1 : d > 0 ? 1 : 0; }
static int has_any(const char *t) { return strstr(t, "\xE2\x88\x9A") || strstr(t, "\xE2\x88\x9B") || strchr(t, '^') || strchr(t, 'l') || strchr(t, 'n') || strstr(t, "arc"); }
static void solveF(const gcur *u, gsteps *St, double l, double r)
{
  adder A0 = {St, 0, NULL}, *A = &A0; const gnd *q = u->q;
  if (u->eq0) { add(A, "\xC3\x89quation", S(u->eq0, " = ", u->eq1)); if (strcmp(u->eq1, "0")) add(A, "On passe tout \xC3\xA0 gauche", S(u->txt, " = 0")); }
  else add(A, "\xC3\x89quation", S(u->txt, " = 0"));
  poly *P = polc(q); vec *R; int num = 0; const char *zone = "";
  int m0 = St->n;
  if (P) R = sgo_(q, A);
  else if (u->eq0 && q->o == '-' && !hasx(q->b) && cntx(q) == 1) R = iso(q->a, val(q->b), nt(val(q->b), pr(q->b, 0)), A);
  else R = sgo_(q, A);
  if (!R && !(P && trimP(P)->n == 1)) {
    St->n = m0; num = 1;
    double a0 = jmin(l, -30), b0 = jmax(r, 30);
    gfun F = FT(q); vec Z = zeros(&F, a0, b0);
    if (Z.n > 12) { a0 = l; b0 = r; Z = zeros(&F, l, r); }
    zone = S("entre ", n4(a0), " et ", n4(b0));
    add(A, "Pas de formule directe", S("x appara\xC3\xAEt \xC3\xA0 plusieurs endroits : on cherche ", zone, " o\xC3\xB9 la courbe coupe l'axe"));
    if (Z.n && Z.n <= 12) {
      double z = VAT(Z, double, 0), h = (r - l) / 200, a = z - h, b = z + h;
      if (gs_eval(q, a) * gs_eval(q, b) < 0) {
        add(A, "Changement de signe", S("f(", n4(a), ") = ", n4(gs_eval(q, a)), " et f(", n4(b), ") = ", n4(gs_eval(q, b)), " : une solution entre les deux"));
        vec M = vnew(sizeof(const char *));
        for (int i = 0; i < 4; i++) { double m = (a + b) / 2; vs(&M, n4(m)); if (gs_eval(q, a) * gs_eval(q, m) <= 0) b = m; else a = m; }
        add(A, "Dichotomie", S("on coupe en deux : ", vjoin(M, " \xE2\x86\x92 "), " \xE2\x86\x92 \xE2\x80\xA6 \xE2\x86\x92 ", n4(z)));
      }
    }
    vec V = sv(); for (int i = 0; i < Z.n; i++) spush(&V, VAT(Z, double, i), S("\xE2\x89\x88 ", n4(VAT(Z, double, i)))); R = sbox(V);
  }
  if (R) {
    msort(R->v, R->n, sizeof(gsol), cmp_sx);
    vec K = sv();
    for (int i = 0; i < R->n; i++) {
      gsol *s = &VAT(*R, gsol, i); double y = gs_eval(q, s->x); int ok;
      if (num) ok = 1;
      else if (isfinite(y)) ok = fabs(y) < 1e-5 * (1 + jpow(fabs(s->x), 2));
      else ok = !frac(s->x, NULL, NULL) && (fabs(gs_eval(q, s->x + 1e-7)) < 1e-2 || fabs(gs_eval(q, s->x - 1e-7)) < 1e-2);
      if (!ok) add(A, "Solution rejet\xC3\xA9" "e", S("x = ", s->t, " n'est pas dans le domaine"));
      else { int dup = 0; for (int j = 0; j < K.n; j++) if (fabs(VAT(K, gsol, j).x - s->x) < 1e-9 && !tr_(s->per)) dup = 1; if (!dup) *(gsol *)vpush(&K) = *s; }
    }
    const char *f;
    if (!K.n) f = num ? S("aucune solution trouv\xC3\xA9" "e ", zone) : "S = \xE2\x88\x85, aucune solution r\xC3\xA9" "elle";
    else if (K.n > 12) f = "tr\xC3\xA8s nombreuses : zoomez";
    else {
      vec V = vnew(sizeof(const char *));
      if (num) { for (int i = 0; i < K.n; i++) vs(&V, VAT(K, gsol, i).t); f = S("x ", vjoin(V, "   ou   x "), "   (cherch\xC3\xA9 ", zone, ")"); }
      else if (tr_(VAT(K, gsol, 0).per)) { for (int i = 0; i < K.n; i++) vs(&V, S("x = ", VAT(K, gsol, i).t)); f = vjoin(V, "   ou   "); }
      else { for (int i = 0; i < K.n; i++) { gsol *s = &VAT(K, gsol, i); vs(&V, S(s->t, has_any(s->t) && !strstr(s->t, "\xE2\x89\x88") ? S(" \xE2\x89\x88 ", n4(s->x)) : "")); } f = S("S = { ", vjoin(V, " ; "), " }"); }
    }
    add(A, "Solution finale", f);
  }
}
/* termes d'une somme */
typedef struct { const gnd *z; int g; } gtm;
static void terms_(const gnd *z, int g, vec *R)
{
  if (z->o == '+' || z->o == '-') { terms_(z->a, g, R); terms_(z->b, z->o == '+' ? g : -g, R); }
  else if (z->o == 'N') terms_(z->a, -g, R);
  else { gtm *t = (gtm *)vpush(R); t->z = z; t->g = g; }
}
static const char *RU(int f)
{
  switch (f) {
    case F_SIN: return "(sin u)\xE2\x80\xB2 = u\xE2\x80\xB2 \xC3\x97 cos u";
    case F_COS: return "(cos u)\xE2\x80\xB2 = \xE2\x88\x92u\xE2\x80\xB2 \xC3\x97 sin u";
    case F_TAN: return "(tan u)\xE2\x80\xB2 = u\xE2\x80\xB2 / cos\xC2\xB2 u";
    case F_EXP: return "(exp u)\xE2\x80\xB2 = u\xE2\x80\xB2 \xC3\x97 exp u";
    case F_LN: return "(ln u)\xE2\x80\xB2 = u\xE2\x80\xB2 / u";
    case F_LOG: return "(log u)\xE2\x80\xB2 = u\xE2\x80\xB2 / (u \xC3\x97 ln 10)";
    case F_SQRT: return "(\xE2\x88\x9Au)\xE2\x80\xB2 = u\xE2\x80\xB2 / (2\xE2\x88\x9Au)";
    case F_ABS: return "|u|\xE2\x80\xB2 = u\xE2\x80\xB2 \xC3\x97 u / |u|";
    case F_ASIN: return "(arcsin u)\xE2\x80\xB2 = u\xE2\x80\xB2 / \xE2\x88\x9A(1 \xE2\x88\x92 u\xC2\xB2)";
    case F_ACOS: return "(arccos u)\xE2\x80\xB2 = \xE2\x88\x92u\xE2\x80\xB2 / \xE2\x88\x9A(1 \xE2\x88\x92 u\xC2\xB2)";
    default: return "(arctan u)\xE2\x80\xB2 = u\xE2\x80\xB2 / (1 + u\xC2\xB2)";
  }
}
static const char *ru_usual(const char *s)            /* .replace(/u′ × |u′ \/ /g, …).replace(/u/g,'x') */
{
  const char *A = "u\xE2\x80\xB2 \xC3\x97 ", *B = "u\xE2\x80\xB2 / "; size_t la = strlen(A), lb = strlen(B);
  char *o = (char *)al(strlen(s) * 2 + 8); size_t k = 0;
  while (*s) {
    if (!strncmp(s, A, la)) { s += la; continue; }
    if (!strncmp(s, B, lb)) { memcpy(o + k, "1 / ", 4); k += 4; s += lb; continue; }
    o[k++] = *s++;
  }
  o[k] = 0; for (char *p = o; *p; p++) if (*p == 'u') *p = 'x';
  return o;
}
static const char *PRM = "\xE2\x80\xB2";
static void one1(const gnd *z, int d, adder *A)
{
  const char *t = pr(z, 0), *D = dx(z); const gnd *a = z->a, *b = z->b; poly *P = polc(z);
  const char *DONC = S("(", t, ")", PRM, " = ", D);
  if (!hasx(z)) { add(A, "Constante", S("(", t, ")", PRM, " = 0")); return; }
  if (z->o == 'N') { one1(a, d, A); return; }
  if (P) { poly *Q = trimP(P); int nzc = 0; for (int i = 0; i < Q->n; i++) if (tr_(Q->c[i])) nzc++;
    if (nzc == 1) { int k = Q->n - 1; add(A, k == 1 ? "Terme en x" : "Puissance : (x\xE2\x81\xBF)\xE2\x80\xB2 = n x\xE2\x81\xBF\xE2\x81\xBB\xC2\xB9", DONC); return; } }
  if (z->o == '*') {
    if (!hasx(a) || !hasx(b)) {
      const gnd *c = hasx(a) ? b : a, *v = hasx(a) ? a : b;
      add(A, "Constante en facteur", S("(", pr(c, 0), " \xC3\x97 u)", PRM, " = ", pr(c, 0), " \xC3\x97 u", PRM, ", avec u = ", pr(v, 0)));
      if (d < 3) one1(v, d + 1, A);
      add(A, "Donc", DONC); return;
    }
    add(A, "Produit : (u v)\xE2\x80\xB2 = u\xE2\x80\xB2 v + u v\xE2\x80\xB2", S("u = ", pr(a, 0), ",  u", PRM, " = ", dx(a), "   et   v = ", pr(b, 0), ",  v", PRM, " = ", dx(b)));
    add(A, "Donc", DONC); return;
  }
  if (z->o == '/') {
    if (!hasx(b)) {
      add(A, "Division par une constante", S("(u / ", pr(b, 0), ")", PRM, " = u", PRM, " / ", pr(b, 0), ", avec u = ", pr(a, 0)));
      if (d < 3) one1(a, d + 1, A);
      add(A, "Donc", DONC); return;
    }
    add(A, hasx(a) ? "Quotient : (u / v)\xE2\x80\xB2 = (u\xE2\x80\xB2 v \xE2\x88\x92 u v\xE2\x80\xB2) / v\xC2\xB2" : "Inverse : (k / v)\xE2\x80\xB2 = \xE2\x88\x92k v\xE2\x80\xB2 / v\xC2\xB2",
        S(hasx(a) ? S("u = ", pr(a, 0), ",  u", PRM, " = ", dx(a), "   et   ") : S("k = ", pr(a, 0), ",  "), "v = ", pr(b, 0), ",  v", PRM, " = ", dx(b)));
    add(A, "Donc", DONC); return;
  }
  if (z->o == '^') {
    if (!hasx(b)) add(A, "Puissance : (u\xE2\x81\xBF)\xE2\x80\xB2 = n u\xE2\x81\xBF\xE2\x81\xBB\xC2\xB9 u\xE2\x80\xB2", S("u = ", pr(a, 0), ",  u", PRM, " = ", dx(a), ",  n = ", pr(b, 0)));
    else if (!hasx(a)) add(A, a->o == 'c' && a->f == 1 ? "Exponentielle : (e\xE1\xB5\x98)\xE2\x80\xB2 = u\xE2\x80\xB2 e\xE1\xB5\x98" : "Exponentielle : (a\xE1\xB5\x98)\xE2\x80\xB2 = u\xE2\x80\xB2 ln(a) a\xE1\xB5\x98", S("u = ", pr(b, 0), ",  u", PRM, " = ", dx(b)));
    else add(A, "Forme u\xE1\xB5\x9B = exp(v ln u)", S("u = ", pr(a, 0), ",  v = ", pr(b, 0)));
    add(A, "Donc", DONC); return;
  }
  if (z->o == 'f') {
    if (a->o != 'x') add(A, S("Compos\xC3\xA9" "e : ", RU(z->f)), S("u = ", pr(a, 0), ",  u", PRM, " = ", dx(a)));
    else add(A, "D\xC3\xA9riv\xC3\xA9" "e usuelle", ru_usual(RU(z->f)));
    add(A, "Donc", DONC); return;
  }
  add(A, "Donc", DONC);
}
static void derF(const gcur *u, gsteps *St, double l, double r)
{
  adder A0 = {St, 0, NULL}, *A = &A0; const char *nm = NMs(u->nm);
  add(A, "Fonction", S(nm, "(x) = ", u->txt));
  vec L = vnew(sizeof(gtm)); terms_(u->q, 1, &L);
  if (L.n > 1) add(A, "R\xC3\xA8gle de la somme", "on d\xC3\xA9rive chaque terme s\xC3\xA9par\xC3\xA9ment");
  if (L.n <= 8) for (int i = 0; i < L.n; i++) one1(VAT(L, gtm, i).z, 0, A);
  add(A, "R\xC3\xA9sultat", S(nm, PRM, "(x) = ", u->dt));
  gfun F = FT(u->q); vec Z = extr(&F, l, r);
  if (Z.n && Z.n <= 8) { vec V = vnew(sizeof(const char *)); for (int i = 0; i < Z.n; i++) vs(&V, nt(tofixed(VAT(Z, gex, i).x, 6), NULL));
    add(A, "\xC3\x80 quoi \xC3\xA7" "a sert", S("la d\xC3\xA9riv\xC3\xA9" "e s'annule et change de signe en x = ", vjoin(V, " ; "), " : ce sont les sommets de la courbe")); }
  else add(A, "\xC3\x80 quoi \xC3\xA7" "a sert", S(nm, " monte quand ", nm, PRM, " > 0 et descend quand ", nm, PRM, " < 0"));
}
static const char *PU(int f)
{
  switch (f) {
    case F_SIN: return "sin u  \xE2\x86\x92  \xE2\x88\x92" "cos u / u\xE2\x80\xB2";
    case F_COS: return "cos u  \xE2\x86\x92  sin u / u\xE2\x80\xB2";
    case F_EXP: return "exp u  \xE2\x86\x92  exp u / u\xE2\x80\xB2";
    case F_LN: return "ln u  \xE2\x86\x92  (u ln u \xE2\x88\x92 u) / u\xE2\x80\xB2";
    case F_TAN: return "tan u  \xE2\x86\x92  \xE2\x88\x92ln|cos u| / u\xE2\x80\xB2";
    case F_SQRT: return "\xE2\x88\x9Au  \xE2\x86\x92  (2/3) u\xE2\x88\x9Au / u\xE2\x80\xB2";
  }
  return NULL;
}
static void priS(const gcur *u, gsteps *St)
{
  adder A0 = {St, 0, NULL}, *A = &A0;
  add(A, "On cherche", S("\xE2\x88\xAB ", br(u->txt), " dx"));
  if (!u->P) {
    add(A, "Pas de primitive simple", "aucune de mes r\xC3\xA8gles ne convient, et certaines fonctions, comme e^(\xE2\x88\x92x\xC2\xB2), n'en ont pas avec les fonctions usuelles");
    add(A, "Solution graphique", "en rouge : la surface accumul\xC3\xA9" "e depuis la gauche de la fen\xC3\xAAtre, calcul\xC3\xA9" "e par petites tranches. C'est une primitive valable.");
    return;
  }
  vec Ts = vnew(sizeof(gtm)); terms_(u->q, 1, &Ts);
  if (Ts.n > 1) add(A, "R\xC3\xA8gle de la somme", "on int\xC3\xA8gre chaque terme s\xC3\xA9par\xC3\xA9ment");
  for (int ti = 0; Ts.n <= 8 && ti < Ts.n; ti++) {
    const gnd *z = VAT(Ts, gtm, ti).z;
    gtl *Am = merge(prim(z, 0)); if (!Am) continue;
    const char *t = pr(z, 0), *res = show(Am);
    if (hasx(z)) for (;;) {
      if (z->o == '*' && !hasx(z->a)) z = z->b;
      else if (z->o == '*' && !hasx(z->b)) z = z->a;
      else if (z->o == 'N') z = z->a;
      else if (z->o == '/' && !hasx(z->b)) z = z->a;
      else break;
    }
    const gnd *a = z->a, *b = z->b; poly *P = polc(z); const char *ru = "", *de = "";
    if (!hasx(z)) ru = "Constante : k  \xE2\x86\x92  k x";
    else if (P) ru = "Puissance : x\xE2\x81\xBF  \xE2\x86\x92  x\xE2\x81\xBF\xE2\x81\xBA\xC2\xB9 / (n + 1)";
    else if (z->o == '*') {
      ru = "Par parties : \xE2\x88\xAB u v\xE2\x80\xB2 = u v \xE2\x88\x92 \xE2\x88\xAB u\xE2\x80\xB2 v";
      const gnd *p = polc(a) ? a : b, *w = polc(a) ? b : a; gtl *Wt = merge(prim(w, 0));
      if (polc(p) && Wt) { int lg = ISF(w, F_LN); const gnd *U = lg ? w : p, *V = lg ? p : w;
        de = S("u = ", pr(U, 0), ",  u", PRM, " = ", dx(U), "   et   v", PRM, " = ", pr(V, 0), ",  v = ", show(merge(prim(V, 0)))); }
    }
    else if (strstr(res, "ln|") && z->o != 'f') ru = "Inverse : 1/u  \xE2\x86\x92  ln|u| / u\xE2\x80\xB2";
    else if (strstr(res, "arctan")) ru = "1/(x\xC2\xB2 + a\xC2\xB2)  \xE2\x86\x92  arctan(x/a) / a";
    else if (strstr(res, "arcsin")) ru = "\xE2\x88\x9A(a\xC2\xB2 \xE2\x88\x92 x\xC2\xB2) : moiti\xC3\xA9 d'un disque, formule avec arcsin";
    else if (z->o == 'f') ru = S("Usuelle : ", PU(z->f) ? PU(z->f) : "formule du cours");
    else if (z->o == '^' && hasx(b)) ru = a->o == 'c' && a->f == 1 ? "Exponentielle : e\xE1\xB5\x98  \xE2\x86\x92  e\xE1\xB5\x98 / u\xE2\x80\xB2" : "Exponentielle : a\xE1\xB5\x98  \xE2\x86\x92  a\xE1\xB5\x98 / (u\xE2\x80\xB2 ln a)";
    else if (z->o == '^' && a->o == 'f' && (a->f == F_SIN || a->f == F_COS))
      ru = val(b) == 2 ? S("Lin\xC3\xA9" "arisation : ", FNN[(int)a->f], "\xC2\xB2 u = (1 ", a->f == F_SIN ? MI : "+", " cos 2u) / 2") : "1/cos\xC2\xB2 u  \xE2\x86\x92  tan u / u\xE2\x80\xB2";
    else ru = "Puissance : u\xE2\x81\xBF  \xE2\x86\x92  u\xE2\x81\xBF\xE2\x81\xBA\xC2\xB9 / ((n + 1) u\xE2\x80\xB2)";
    if (*de) add(A, ru, de);
    add(A, *de ? "Donc" : ru, S("\xE2\x88\xAB ", br(t), " dx = ", res));
  }
  add(A, "R\xC3\xA9sultat", S("F(x) = ", u->pt, " + C"));
  add(A, "La constante C", "elle d\xC3\xA9" "cale la courbe vers le haut ou le bas ; ici C = 0 sur la figure");
  add(A, "V\xC3\xA9rification", S("on d\xC3\xA9rive F et on retrouve ", NMs(u->nm), "(x) = ", u->txt));
}
/* allure */
static int pos_(const gnd *z)
{
  poly *P = polc(z); if (!P) return 0;
  poly *T = trimP(P); double c = T->n > 0 ? T->c[0] : 0, m = T->n > 1 ? T->c[1] : 0, d = T->n > 2 ? T->c[2] : 0;
  return T->n == 3 && d > 0 && m * m - 4 * d * c < 0;
}
static void dpush(vec *R, const char *t) { for (int i = 0; i < R->n; i++) if (!strcmp(VAT(*R, const char *, i), t)) return; vs(R, t); }
static void dom(const gnd *q, vec *R)
{
  const gnd *a = q->a, *b = q->b;
  if (q->o == '/' && hasx(b) && !pos_(b)) dpush(R, S(pr(b, 0), " \xE2\x89\xA0 0"));
  if (q->o == '^' && hasx(a) && !hasx(b)) { double r = val(b); if (r < 0) dpush(R, S(pr(a, 0), " \xE2\x89\xA0 0")); if (!isint(r) && fabs(r - 1.0 / 3) > 1e-9) dpush(R, S(pr(a, 0), " \xE2\x89\xA5 0")); }
  if (q->o == '^' && hasx(a) && hasx(b)) dpush(R, S(pr(a, 0), " > 0"));
  if (q->o == 'f' && hasx(a)) {
    if (q->f == F_LN || q->f == F_LOG) dpush(R, S(pr(a, 0), " > 0"));
    if (q->f == F_SQRT && !pos_(a)) dpush(R, S(pr(a, 0), " \xE2\x89\xA5 0"));
    if (q->f == F_TAN) dpush(R, S("cos(", pr(a, 0), ") \xE2\x89\xA0 0"));
    if (q->f == F_ASIN || q->f == F_ACOS) dpush(R, S("\xE2\x88\x92" "1 \xE2\x89\xA4 ", pr(a, 0), " \xE2\x89\xA4 1"));
  }
  if (q->o == 'n' || q->o == 'c' || q->o == 'x') return;
  dom(a, R); if (b) dom(b, R);
}
static const char *lim(const gnd *q, double s)        /* NULL : non définie ; "" : pas de limite */
{
  poly *P = polc(q);
  if (P) { poly *R = trimP(P); int d = R->n - 1; return d ? (R->c[d] * (d % 2 ? s : 1) > 0 ? "+\xE2\x88\x9E" : "\xE2\x88\x92\xE2\x88\x9E") : fr(R->c[0]); }
  static const double X[7] = {12.34, 37.7, 123.4, 1057.3, 9871.7, 101234.5, 1.0347e6};
  double V[7]; int n = 7;
  for (int i = 0; i < 7; i++) V[i] = gs_eval(q, s * X[i]);
  int n0 = -1; for (int i = 0; i < 7; i++) if (isnan(V[i])) { n0 = i; break; }
  if (n0 == 0) return NULL;
  if (n0 > 0) n = n0;
  if (n < 3) return NULL;
  double a = V[n - 3], b = V[n - 2], c = V[n - 1];
  if (fabs(c) == INFINITY) return c > 0 ? "+\xE2\x88\x9E" : "\xE2\x88\x92\xE2\x88\x9E";
  if (fabs(c - b) < 1e-3 * (1 + fabs(c)) && fabs(b - a) < .05 * (1 + fabs(c))) {
    double L = tofixed(c, 3), fq;
    return (fabs(c - b) < 1e-9 || fabs(L) < 1e-9 || (frac(L, NULL, &fq) && fq < 10)) ? nt(L, NULL) : n4(L);
  }
  int ev = 1; for (int i = 1; i < n; i++) if (!(fabs(V[i]) >= fabs(V[i - 1]) * .999)) ev = 0;
  if (fabs(c) > fabs(b) && fabs(b) > fabs(a) && a * b > 0 && b * c > 0 && fabs(c - b) > .8 * fabs(b - a) && ev) return c > 0 ? "+\xE2\x88\x9E" : "\xE2\x88\x92\xE2\x88\x9E";
  return "";
}
static vec poles(const gfun *f, double l, double r)
{
  const int M = 1200; double h = (r - l) / M; vec R = vnew(sizeof(double));
  double p = CALL(f, l);
  for (int i = 1; i <= M; i++) {
    double x = l + i * h, y = CALL(f, x);
    if (isfinite(p) && isfinite(y) && fabs(y - p) > 0) {
      double a = x - h, b = x, A = p, B = y, s = fabs(p) + fabs(y), f3 = fabs(CALL(f, x - 3 * h));
      if (p * y < 0 || s > 50 * (tr_(f3) ? f3 : 1)) {
        for (int j = 0; j < 40; j++) { double m = (a + b) / 2, w = CALL(f, m); if (!isfinite(w)) { a = b = m; break; } if (fabs(w - A) > fabs(w - B)) { b = m; B = w; } else { a = m; A = w; } }
        if (!isfinite(CALL(f, (a + b) / 2)) || fabs(A - B) > 100 * s) *(double *)vpush(&R) = (a + b) / 2;
      }
    } else if ((isfinite(p) != 0) != (isfinite(y) != 0)) {
      double a = x - h, b = x; int Lf = isfinite(p) != 0;
      for (int j = 0; j < 60; j++) { double m = (a + b) / 2; if ((isfinite(CALL(f, m)) != 0) == Lf) a = m; else b = m; }
      double z = Lf ? a : b;
      if (isfinite(CALL(f, x - 2 * h)) && isfinite(CALL(f, x + h))) { int inc = 0; for (int k = 0; k < R.n; k++) if (VAT(R, double, k) == z) inc = 1; if (!inc && Lf) *(double *)vpush(&R) = z; }
      else *(double *)vpush(&R) = z;
    }
    p = y;
  }
  return R;
}
typedef struct { double x; int k; double v; int hv; } gpt3;   /* k 0 bord, 1 extremum, 2 pôle */
static int cmp_p3(const void *a, const void *b) { double d = ((const gpt3 *)a)->x - ((const gpt3 *)b)->x; return d < 0 ? -1 : d > 0 ? 1 : 0; }
static void allF(const gcur *u, gsteps *St, double l, double r)
{
  adder A0 = {St, 0, NULL}, *A = &A0; const char *nm = NMs(u->nm); const gnd *q = u->q;
  gfun F = FT(q);
  { vec D = vnew(sizeof(const char *)); dom(q, &D); add(A, "Domaine de d\xC3\xA9" "finition", D.n ? S("il faut ", vjoin(D, "  et  ")) : "\xE2\x84\x9D, tous les r\xC3\xA9" "els"); }
  { static const double X0[7] = {.31, .73, 1.17, 1.9, 2.6, 3.7, 5.1}; double X[7]; int nx = 0;
    for (int i = 0; i < 7; i++) if (isfinite(gs_eval(q, X0[i])) || isfinite(gs_eval(q, -X0[i]))) X[nx++] = X0[i];
    int sy[2];
    for (int k = 0; k < 2; k++) { double g = k ? -1 : 1; int ok = nx > 2;
      for (int i = 0; ok && i < nx; i++) { double fx = gs_eval(q, X[i]); if (!(isfinite(fx) && fabs(gs_eval(q, -X[i]) - g * fx) < 1e-9 * (1 + fabs(fx)))) ok = 0; }
      sy[k] = ok; }
    add(A, "Sym\xC3\xA9trie", !hasx(q) ? "fonction constante" : sy[0] ? S(nm, "(\xE2\x88\x92x) = ", nm, "(x) : paire, courbe sym\xC3\xA9trique par rapport \xC3\xA0 l'axe vertical")
        : sy[1] ? S(nm, "(\xE2\x88\x92x) = \xE2\x88\x92", nm, "(x) : impaire, courbe sym\xC3\xA9trique par rapport \xC3\xA0 O") : "ni paire, ni impaire"); }
  { const char *Ls[2] = {lim(q, -1), lim(q, 1)}, *sd2[2] = {"\xE2\x88\x92\xE2\x88\x9E", "+\xE2\x88\x9E"}, *w[2];
    for (int i = 0; i < 2; i++) w[i] = !Ls[i] ? S(nm, " n'est pas d\xC3\xA9" "finie vers ", sd2[i]) : !*Ls[i] ? S("pas de limite trouv\xC3\xA9" "e en ", sd2[i], " (la courbe oscille ou varie lentement)") : S("en ", sd2[i], ", ", nm, "(x) tend vers ", Ls[i]);
    add(A, "Limites", S(w[0], "   ;   ", w[1])); }
  add(A, "D\xC3\xA9riv\xC3\xA9" "e", S(nm, PRM, "(x) = ", u->dt));
  double y0 = gs_eval(q, 0); vec Z = zeros(&F, l, r), E = extr(&F, l, r);
  { const char *z;
    if (Z.n && Z.n <= 10) { vec V = vnew(sizeof(const char *)); for (int i = 0; i < Z.n; i++) vs(&V, n4(VAT(Z, double, i))); z = S(nm, "(x) = 0 en x = ", vjoin(V, " ; ")); }
    else z = Z.n ? "z\xC3\xA9ros tr\xC3\xA8s nombreux" : "pas de z\xC3\xA9ro dans la fen\xC3\xAAtre";
    add(A, "Points sur les axes", S(isfinite(y0) ? S(nm, "(0) = ", n4(y0)) : S(nm, "(0) n'existe pas"), "   ;   ", z)); }
  { const char *z;
    if (E.n && E.n <= 10) { vec V = vnew(sizeof(const char *)); for (int i = 0; i < E.n; i++) { gex *e = &VAT(E, gex, i); vs(&V, S(e->s > 0 ? "maximum" : "minimum", " (", n4(e->x), " ; ", n4(e->y), ")")); } z = vjoin(V, "   ;   "); }
    else z = E.n ? "tr\xC3\xA8s nombreux : zoomez" : "aucun dans la fen\xC3\xAAtre";
    add(A, "Sommets", z); add(A, "Tableau de variations", E.n <= 10 ? "dans la fen\xC3\xAAtre visible :" : "zoomez pour l'afficher"); }
  St->hn = 0;
  vec po0 = poles(&F, l, r), po = vnew(sizeof(double));
  for (int i = 0; i < po0.n; i++) if (VAT(po0, double, i) < 1e90) *(double *)vpush(&po) = VAT(po0, double, i);
  if (E.n <= 10 && po.n <= 10) {
    int np = 0; gpt3 *pts = (gpt3 *)al(sizeof(gpt3) * (size_t)(E.n + po.n + 2));
    pts[np].x = l; pts[np].k = 0; pts[np].hv = 0; np++;
    for (int i = 0; i < E.n; i++) { pts[np].x = VAT(E, gex, i).x; pts[np].k = 1; pts[np].v = VAT(E, gex, i).y; pts[np].hv = 1; np++; }
    for (int i = 0; i < po.n; i++) { pts[np].x = VAT(po, double, i); pts[np].k = 2; pts[np].hv = 0; np++; }
    pts[np].x = r; pts[np].k = 0; pts[np].hv = 0; np++;
    msort(pts, np, sizeof(gpt3), cmp_p3);
    gpt3 *P2 = (gpt3 *)al(sizeof(gpt3) * (size_t)np); int n2 = 0;
    for (int i = 0; i < np; i++) if (!i || pts[i].x - pts[i - 1].x > 1e-6 * (r - l)) P2[n2++] = pts[i];
    vec R1 = vnew(sizeof(const char *)), R2 = vnew(sizeof(const char *)), R3 = vnew(sizeof(const char *));
    for (int i = 0; i < n2; i++) {
      gpt3 *p = &P2[i]; double y = gs_eval(q, p->x);
      vs(&R1, n4(p->x));
      vs(&R2, p->k == 1 ? (isfinite(gs_eval(u->d, p->x)) ? "0" : "\xE2\x80\x96") : p->k == 2 ? "\xE2\x80\x96" : "");
      int cl = p->k == 2 && isfinite(y) && (fabs(gs_eval(q, p->x + 1e-6) - y) < .05 || fabs(gs_eval(q, p->x - 1e-6) - y) < .05);
      vs(&R3, p->k == 2 && !cl ? "\xE2\x80\x96" : isfinite(y) ? n4(p->hv ? p->v : y) : "");
      if (i < n2 - 1) {
        double a = p->x, b = P2[i + 1].x, m = gs_eval(q, a + (b - a) * .4), qq = gs_eval(q, a + (b - a) * .6);
        vs(&R1, ""); int ok = isfinite(m) && isfinite(qq);
        vs(&R2, ok ? (qq > m ? "+" : qq < m ? MI : "0") : "");
        vs(&R3, ok ? (qq > m ? "\xE2\x86\x97" : qq < m ? "\xE2\x86\x98" : "\xE2\x86\x92") : "\xE2\x88\x85");
      }
    }
    St->hn = R1.n; St->H[0] = (const char **)R1.v; St->H[1] = (const char **)R2.v; St->H[2] = (const char **)R3.v;
  }
}
gsteps *gs_steps(const gcur *u, int md, double l, double r)
{
  TRY(NULL);
  gsteps *St = (gsteps *)al(sizeof *St); memset(St, 0, sizeof *St);
  if (md == 0) solveF(u, St, l, r); else if (md == 1) derF(u, St, l, r); else if (md == 2) priS(u, St); else allF(u, St, l, r);
  DONE; return St;
}

/* ================================================================ Intégrale */
int gs_int(gint *I, const char *f)
{
  TRY(-1);
  memset(I, 0, sizeof *I);
  I->q = parse(f); I->txt = pr(I->q, 0); I->P = merge(prim(I->q, 0));
  DONE; return 0;
}
static double fI(const gint *I, double x) { return gs_eval(I->q, x); }
double gs_Fi(const gint *I, double x) { return I->P ? tsum(I->P, x) : NAN; }
void gs_calc(gint *I, double a, double b)
{
  TRY();
  const int M = 2000; double lo = jmin(a, b), hi = jmax(a, b), sg = b < a ? -1 : 1, h = (hi - lo) / M;
  I->bad_ = 0; I->bad = 0; I->v = I->pos = I->neg = 0; I->hasF = 0;
  if (h > 0) {
    double m = 0, xm = lo, *V = (double *)al(sizeof(double) * 2001); int nv = 0;
    for (int i = 0; i <= M; i++) { double x = i == M ? hi : lo + i * h, y = fI(I, x); V[nv++] = y; if (!isfinite(y)) { I->bad_ = 1; I->bad = x; break; } if (fabs(y) > m) { m = fabs(y); xm = x; } }
    if (!I->bad_ && tr_(m)) {
      double z = h, t = m, x0 = xm;
      for (int r = 0; r < 14; r++) {
        for (int i = -10; i <= 10; i++) { double x = jmax(lo, jmin(hi, x0 + z * i / 10)), y = fabs(fI(I, x)); if (!(y <= t)) { t = y; xm = x; } }
        x0 = xm; z /= 6; if (!isfinite(t)) break;
      }
      if (!(t < m * 1e4)) { I->bad_ = 1; I->bad = x0; }
    }
    if (!I->bad_) {
      double s[3] = {0, 0, 0};
      for (int k = 0; k < 3; k++) {
#define WW(y) (k == 0 ? (y) : k == 1 ? jmax(0, (y)) : jmax(0, -(y)))
        double acc = WW(fI(I, lo)) + WW(fI(I, hi));
        for (int i = 0; i < M; i++) { acc += 4 * WW(fI(I, lo + (i + .5) * h)); if (i) acc += 2 * WW(V[i]); }
        s[k] = acc * h / 6;
#undef WW
      }
      I->v = sg * s[0]; I->pos = s[1]; I->neg = s[2];
      if (I->P) {
        double d = gs_Fi(I, b) - gs_Fi(I, a);
        if (fabs(d - I->v) < 1e-3 * (1e-3 + fabs(I->pos) + I->neg)) {
          I->hasF = 1; I->v = d;
          if (!tr_(I->neg) || !tr_(I->pos)) { if (tr_(I->neg)) I->neg = fabs(d); else I->pos = fabs(d); }
        }
      }
    }
  } else {
    if (!isfinite(fI(I, a))) { I->bad_ = 1; I->bad = a; }
    else if (I->P) I->hasF = 1;
  }
  DONE; gs_release(mk_);
}
double gs_riem(const gint *I, double a, double b, int m, int t)
{
  double d = (b - a) / m, s = 0;
  for (int i = 0; i < m; i++) s += t ? (fI(I, a + i * d) + fI(I, a + (i + 1) * d)) / 2 : fI(I, a + i * d);
  return s * d;
}
const char *gs_prim_txt(const gcur *c)
{
  TRY(NULL);
  gtl *L = merge(prim(c->q, 0)); const char *r = L ? show(L) : NULL;
  DONE; return r;
}
static const char *pa(double v) { return v < -5e-5 ? S("(", n4(v), ")") : n4(v); }
static const char *fv(double v)
{
  double p, q;
  if (frac(v, &p, &q) && q > 1 && fabs(v) < 1e4) return S(p < 0 ? MI : "", istr(fabs(p)), "/", istr(q), " \xE2\x89\x88 ", n4(v));
  return n4(v);
}
int gs_rows_i(const gint *I, double a, double b, int N, grow *R)
{
  TRY(0);
  int no = I->bad_; const char *dash = "\xE2\x80\x94", *un = no ? S("f n'est pas d\xC3\xA9" "finie en x \xE2\x89\x88 ", n4(I->bad)) : "";
  double s = no ? 0 : gs_riem(I, a, b, N, 0), t = no ? 0 : gs_riem(I, a, b, N, 1);
#define V_(x) (no ? dash : n4(x))
  row_(R + 0, "int", "Int\xC3\xA9grale", "\xE2\x88\xAB f(x) dx de a \xC3\xA0 b = F(b) \xE2\x88\x92 F(a)", no ? un : I->hasF ? S(n4(gs_Fi(I, b)), " \xE2\x88\x92 ", pa(gs_Fi(I, a))) : "valeur calcul\xC3\xA9" "e num\xC3\xA9riquement", V_(I->v));
  row_(R + 1, "aire", "Surface totale", "surface au-dessus + surface au-dessous", no ? un : S(n4(I->pos), " + ", n4(I->neg), ", toujours positive"), V_(I->pos + I->neg));
  row_(R + 2, "rect", "M\xC3\xA9thode des rectangles", "S = \xCE\x94x \xC3\x97 ( f(x\xE2\x82\x80) + f(x\xE2\x82\x81) + \xE2\x80\xA6 )", no ? un : S(istr(N), " rectangles de largeur ", n4((b - a) / N), ", \xC3\xA9" "cart ", n4(fabs(s - I->v))), V_(s));
  row_(R + 3, "trap", "M\xC3\xA9thode des trap\xC3\xA8zes", "T = \xCE\x94x \xC3\x97 \xCE\xA3 ( f(x\xE1\xB5\xA2) + f(x\xE1\xB5\xA2\xE2\x82\x8A\xE2\x82\x81) ) / 2", no ? un : S(istr(N), " trap\xC3\xA8zes, \xC3\xA9" "cart ", n4(fabs(t - I->v))), V_(t));
  row_(R + 4, "moy", "Valeur moyenne", "m = \xE2\x88\xAB f(x) dx / (b \xE2\x88\x92 a)", no ? un : a == b ? "a et b sont \xC3\xA9gaux" : S(n4(I->v), " / ", pa(b - a)), a == b ? dash : V_(I->v / (b - a)));
  row_(R + 5, "acc", "Surface accumul\xC3\xA9" "e", "A(x) = \xE2\x88\xAB f(t) dt de a \xC3\xA0 x", no ? un : "la courbe violette monte quand f est positive", V_(I->v));
#undef V_
  DONE; gs_release(mk_); return 6;
}
static int nm_num(const char *t)                       /* /[^\d\s.,−-]/.test(t) est faux */
{
  const unsigned char *p = (const unsigned char *)t; int l;
  while (*p) {
    if (isd(*p) || *p == '.' || *p == ',' || *p == '-') { p++; continue; }
    if ((l = wsl(p))) { p += l; continue; }
    if (p[0] == 0xE2 && p[1] == 0x88 && p[2] == 0x92) { p += 3; continue; }
    return 0;
  }
  return 1;
}
static const char *nmI(const char *t, double v)       /* nm() : texte saisi (pi -> π) ou n4 */
{
  if (nm_num(t)) return n4(v);
  char *o = (char *)al(strlen(t) * 2 + 1); size_t k = 0;
  for (const char *p = t; *p;) { if ((p[0] | 32) == 'p' && (p[1] | 32) == 'i') { memcpy(o + k, "\xCF\x80", 2); k += 2; p += 2; } else o[k++] = *p++; }
  o[k] = 0; return o;
}
int gs_sum_i(const gint *I, double a, double b, const char *as, const char *bs, const char **t, const char **m, int max)
{
  TRY(0);
  int n = 0;
#define L_(x, y) do { if (n < max) { t[n] = (x); m[n] = (y); n++; } } while (0)
  L_("\xC3\x89quation", S("f(x) = ", I->txt));
  if (I->bad_) L_("Probl\xC3\xA8me", S("f n'est pas d\xC3\xA9" "finie en x \xE2\x89\x88 ", n4(I->bad), " : pas d'int\xC3\xA9grale sur cet intervalle."));
  else if (I->hasF) {
    L_("Primitive", S("F(x) = ", show(I->P)));
    L_("En b", S("F(", nmI(bs, b), ") = ", n4(gs_Fi(I, b))));
    L_("En a", S("F(", nmI(as, a), ") = ", n4(gs_Fi(I, a))));
    L_("R\xC3\xA9sultat", S("F(b) \xE2\x88\x92 F(a) = ", fv(I->v)));
  } else {
    L_("Primitive", "pas de primitive simple trouv\xC3\xA9" "e, l'app additionne 2 000 petites tranches (Simpson)");
    L_("R\xC3\xA9sultat", S("\xE2\x89\x88 ", n4(I->v)));
  }
#undef L_
  DONE; return n;
}
