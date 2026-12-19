/* STM32 Studio — appli « geo » : formules et mise en forme des nombres (voir geo_calc.h) */
#include "geo_calc.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define PI GEO_PI
static const double D = 180.0 / GEO_PI;   /* comme « D = 180 / PI » du HTML */

/* ---------------------------------------------------------------- nombres
 * Intl.NumberFormat arrondit (au plus proche, 5 vers le haut) l'écriture décimale la plus
 * courte du nombre : 1.005 -> « 1,01 ». Sans printf flottant : on compare x à des décimaux
 * relus par strtod (exact : un décimal D est l'écriture courte de x seulement si strtod(D) == x). */
static int u64s(char *o, uint64_t v)
{
  char t[24]; int n = 0;
  do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  for (int i = 0; i < n; i++) o[i] = t[n - 1 - i];
  o[n] = 0; return n;
}
static void decs(char *o, uint64_t m, int p)        /* m / 10^p -> « 12.345 » */
{
  char d[32]; int n = u64s(d, m);
  if (n <= p) { memmove(d + (p + 1 - n), d, (size_t)n + 1); memset(d, '0', (size_t)(p + 1 - n)); n = p + 1; }
  memcpy(o, d, (size_t)(n - p)); o[n - p] = '.'; memcpy(o + n - p + 1, d + n - p, (size_t)p); o[n + 1] = 0;
}
static int cmpd(double ax, uint64_t m, int p)
{
  char s[40]; decs(s, m, p); double d = strtod(s, NULL);
  return ax > d ? 1 : ax < d ? -1 : 0;
}
int geo_shortest(char *d, double ax);
static uint64_t rnd(double ax, int p)                /* round(ax × 10^p), règle d'Intl */
{
  double sc = 1; for (int i = 0; i < p; i++) sc *= 10;
  if (ax * sc >= 1e15) {                             /* grands nombres : on arrondit l'écriture la plus courte */
    char d[24]; int P = geo_shortest(d, ax), n = (int)strlen(d); uint64_t m = 0;
    for (int i = 0; i < P + p; i++) m = m * 10u + (uint64_t)(i < n && i >= 0 ? d[i] - '0' : 0);
    if (P + p >= 0 && P + p < n && d[P + p] >= '5') m++;
    return m;
  }
  uint64_t m = (uint64_t)floor(ax * sc);
  while (cmpd(ax, m + 1, p) >= 0) m++;
  while (m && cmpd(ax, m, p) < 0) m--;
  return cmpd(ax, m * 10u + 5u, p + 1) >= 0 ? m + 1 : m;
}
static void put(char *o, int neg, uint64_t m, int p)  /* « -1 234,5 » */
{
  uint64_t sc = 1; for (int i = 0; i < p; i++) sc *= 10u;
  uint64_t ip = m / sc, fp = m % sc;
  char d[24], *q = o; int n = u64s(d, ip);
  if (neg && m) *q++ = '-';
  for (int i = 0; i < n; i++) { if (i && (n - i) % 3 == 0) *q++ = ' '; *q++ = d[i]; }
  if (fp) {
    char f[24]; int k = p; *q++ = ',';
    for (int i = p - 1; i >= 0; i--) { f[i] = (char)('0' + fp % 10u); fp /= 10u; }
    while (k > 0 && f[k - 1] == '0') k--;
    memcpy(q, f, (size_t)k); q += k;
  }
  *q = 0;
}
void geo_n(char *o, double x)
{
  double ax = fabs(x);
  if (ax < 1e-9) { strcpy(o, "0"); return; }
  if (ax < .1) {                                     /* 2 chiffres significatifs */
    int e = -1; double t = ax * 10;                  /* 10^e <= ax < 10^(e+1), e <= -2 (sans log10) */
    while (t < 1 && e > -12) { t *= 10; e--; }
    if (e < -1 && cmpd(ax, 1, -(e + 1)) >= 0) e++;
    if (cmpd(ax, 1, -e) < 0) e--;
    int p = 1 - e; put(o, x < 0, rnd(ax, p), p); return;
  }
  put(o, x < 0, rnd(ax, 2), 2);
}
void geo_n4(char *o, double x)
{
  if (fabs(x) < 5e-5) { strcpy(o, "0"); return; }
  put(o, x < 0, rnd(fabs(x), 4), 4);
}
static double sdist(double ax, uint64_t m, int ex)    /* |ax - m × 10^ex|, en unités de 10^ex (m exact en deux morceaux) */
{
  double mh = (double)(m & ~(uint64_t)0xFFFF), ml = (double)(m & 0xFFFF);
  if (ex < 0 && ex >= -22) { double sc = pow(10, -ex), P = ax * sc, E = fma(ax, sc, -P); return fabs(((P - mh) - ml) + E); }
  if (ex >= 0 && ex <= 22) { double sc = pow(10, ex), r = fma(-mh, sc, ax); return fabs(fma(-ml, sc, r)) / sc; }
  return 0;
}
int geo_shortest(char *d, double ax)
{
  int e10 = (int)floor(log10(ax));
  for (int p = 1; p <= 17; p++) {
    int ex = e10 + 1 - p;                            /* ax ~ m x 10^ex, m de p chiffres */
    double m0 = floor(ax / pow(10, ex) + .5), bd = 0; uint64_t best = 0;
    if (m0 < 1 || m0 >= 1.8e19) continue;
    int kw = p >= 16 ? 64 : 2;                       /* à 16-17 chiffres, ax / 10^ex est approché à quelques dizaines près */
    for (int kk = -kw; kk <= kw; kk++) {             /* entiers exacts : au-delà de 2^53 un double les arrondit */
      uint64_t m = (uint64_t)m0 + (uint64_t)(int64_t)kk; if (m < 1) continue;
      char s[48]; int q = u64s(s, m), e = ex;
      s[q++] = 'e'; if (e < 0) { s[q++] = '-'; e = -e; }
      u64s(s + q, (uint64_t)e);
      if (strtod(s, NULL) != ax) continue;
      double dd = sdist(ax, m, ex);                   /* le plus proche de ax, comme Number.toString */
      if (!best || dd < bd) { best = m; bd = dd; }
    }
    if (best) {
      char s[24]; int n = u64s(s, best), np = n;
      while (n > 1 && s[n - 1] == '0') n--;
      memcpy(d, s, (size_t)n); d[n] = 0;
      return np + ex;                                /* chiffres de m + exposant = place de la virgule */
    }
  }
  strcpy(d, "0"); return 1;
}
void geo_f4(char *o, double x)
{
  if (isnan(x)) { strcpy(o, "NaN"); return; }
  int neg = signbit(x) != 0; double ax = fabs(x);
  if (neg) *o++ = '-';
  if (isinf(x)) { strcpy(o, "\xE2\x88\x9E"); return; }
  if (ax < 1e14) { put(o, 0, rnd(ax, 4), 4); return; }
  char d[24]; int P = geo_shortest(d, ax), n = (int)strlen(d), k = 0;
  for (int i = 0; i < P; i++) { if (i && (P - i) % 3 == 0) o[k++] = ' '; o[k++] = i < n ? d[i] : '0'; }
  if (n > P) { o[k++] = ','; for (int i = P; i < n && i < P + 4; i++) o[k++] = d[i]; }
  o[k] = 0;
}
/* Intl fr-FR, au plus p décimales (nf.format du HTML pour p = 2) */
void geo_fmt(char *o, double x, int p)
{
  if (isnan(x)) { strcpy(o, "NaN"); return; }
  if (isinf(x)) { strcpy(o, x < 0 ? "-\xE2\x88\x9E" : "\xE2\x88\x9E"); return; }
  if (fabs(x) >= 1e15) {                             /* entier : écriture la plus courte complétée de zéros, comme Intl */
    char d[24], *q = o; int P = geo_shortest(d, fabs(x)), n = (int)strlen(d);
    if (x < 0) *q++ = '-';
    for (int i = 0; i < P; i++) { if (i && (P - i) % 3 == 0) *q++ = ' '; *q++ = i < n ? d[i] : '0'; }
    *q = 0; return;
  }
  put(o, x < 0, rnd(fabs(x), p), p);
}
/* Intl fr-FR, maximumSignificantDigits ns : arrondi de l'écriture la plus courte */
void geo_sig(char *o, double x, int ns)
{
  if (x == 0 || isnan(x)) { strcpy(o, isnan(x) ? "NaN" : "0"); return; }
  char d[24], r[32]; int P = geo_shortest(d, fabs(x)), n = (int)strlen(d), k;
  for (k = 0; k < ns; k++) r[k] = k < n ? d[k] : '0';
  if (ns < n && d[ns] >= '5') {                      /* retenue */
    int i = ns - 1; while (i >= 0 && r[i] == '9') r[i--] = '0';
    if (i < 0) { memmove(r + 1, r, (size_t)ns); r[0] = '1'; P++; } else r[i]++;
  }
  r[ns] = 0; k = ns; while (k > 1 && r[k - 1] == '0') k--; r[k] = 0;
  /* r = chiffres, virgule après P chiffres (P peut être <= 0) */
  char *q = o; if (x < 0) *q++ = '-';
  if (P <= 0) { *q++ = '0'; *q++ = ','; for (int i = 0; i < -P; i++) *q++ = '0'; strcpy(q, r); return; }
  for (int i = 0; i < P; i++) { if (i && (P - i) % 3 == 0) *q++ = ' '; *q++ = i < k ? r[i] : '0'; }
  if (k > P) { *q++ = ','; for (int i = P; i < k; i++) *q++ = r[i]; }
  *q = 0;
}
/* +x.toPrecision(ns) du HTML : arrondi de la valeur exacte, égalité vers le haut */
double geo_prec(double x, int ns)
{
  if (x == 0 || !isfinite(x)) return x;
  char d[24], t[48]; double ax = fabs(x); int P = geo_shortest(d, ax), n = (int)strlen(d);
  if (n <= ns) return x;
  uint64_t m = 0; for (int i = 0; i < ns; i++) m = m * 10u + (uint64_t)(d[i] - '0');
  int up = d[ns] > '5' || (d[ns] == '5' && n > ns + 1);
  if (d[ns] == '5' && n == ns + 1) {                 /* égalité dans l'écriture courte : on regarde la valeur exacte */
    char s[48]; int q = u64s(s, m * 10u + 5u), e = P - ns - 1; s[q++] = 'e'; if (e < 0) { s[q++] = '-'; e = -e; } u64s(s + q, (uint64_t)e);
    up = ax >= strtod(s, NULL);
  }
  if (up) m++;
  { int q = u64s(t, m), e = P - ns; t[q++] = 'e'; if (e < 0) { t[q++] = '-'; e = -e; } u64s(t + q, (uint64_t)e); }
  double v = strtod(t, NULL); return x < 0 ? -v : v;
}
void geo_fix(char *o, double x, int p)
{
  char s[40]; if (x < 0) *o++ = '-';
  decs(s, rnd(fabs(x), p), p); strcpy(o, s);
}

/* ---------------------------------------------------------------- triangle (tri() du HTML) */
static double dist(gpt a, gpt b) { return hypot(a.x - b.x, a.y - b.y); }
static double clamp1(double v) { return v < -1 ? -1 : v > 1 ? 1 : v; }
static double ac(double x, double y, double z) { return acos(clamp1((y * y + z * z - x * x) / (2 * y * z))) * D; }
static double q2(gpt v) { return v.x * v.x + v.y * v.y; }
void geo_tri(const gpt P[3], gtri *T)
{
  gpt A = P[0], B = P[1], C = P[2];
  double a = dist(B, C), b = dist(A, C), c = dist(A, B);
  double s = fabs((B.x - A.x) * (C.y - A.y) - (C.x - A.x) * (B.y - A.y)) / 2, p = (a + b + c) / 2;
  double d = 2 * (A.x * (B.y - C.y) + B.x * (C.y - A.y) + C.x * (A.y - B.y));
  T->U.x = (q2(A) * (B.y - C.y) + q2(B) * (C.y - A.y) + q2(C) * (A.y - B.y)) / d;
  T->U.y = (q2(A) * (C.x - B.x) + q2(B) * (A.x - C.x) + q2(C) * (B.x - A.x)) / d;
  T->a = a; T->b = b; T->c = c; T->A = ac(a, b, c); T->B = ac(b, a, c); T->C = ac(c, a, b);
  T->s = s; T->p = p; T->R = a * b * c / (4 * s); T->r = s / p;
  T->I.x = (a * A.x + b * B.x + c * C.x) / (2 * p); T->I.y = (a * A.y + b * B.y + c * C.y) / (2 * p);
  T->G.x = (A.x + B.x + C.x) / 3; T->G.y = (A.y + B.y + C.y) / 3;
  T->O.x = A.x + B.x + C.x - 2 * T->U.x; T->O.y = A.y + B.y + C.y - 2 * T->U.y;
}
static double mx3(double a, double b, double c) { return a > b ? (a > c ? a : c) : (b > c ? b : c); }
const char *geo_tri_kind(const gtri *T)
{
#define EQ(x, y) (fabs((x) - (y)) < .005 * ((x) > (y) ? (x) : (y)))
  int cn = EQ(T->a, T->b) + EQ(T->b, T->c) + EQ(T->a, T->c);
  int R = fabs(mx3(T->A, T->B, T->C) - 90) < .05;
#undef EQ
  return cn > 1 ? "equilateral" : cn && R ? "rectangle isocele" : cn ? "isocele" : R ? "rectangle" : "quelconque";
}

/* ---------------------------------------------------------------- lignes de formules */
/* les textes sont ceux du HTML, en ASCII : ² -> ^2, × -> *, π -> pi, α -> alpha, √ -> rac, sans accents */
typedef char nb[32];
static grow *row(grow *R, const char *id, const char *nom, const char *f)
{
  R->id = id; R->nom = nom; strncpy(R->f, f, sizeof R->f - 1); R->f[sizeof R->f - 1] = 0;
  R->calc[0] = R->v[0] = 0; return R;
}
static void unit(char *o, double x, const char *u) { geo_n(o, x); strcat(o, u); }
#define CM(o, x) unit(o, x, " cm")
#define C2(o, x) unit(o, x, " cm2")
#define DG(o, x) unit(o, x, "\xC2\xB0")

int geo_rows_c(double r, int al, grow *R)
{
  double a = al, t = a / D; nb N, M, Q; grow *w;
  geo_n(N, r);
  w = row(R + 0, "diam", "Diametre", "D = 2 * r");                    snprintf(w->calc, sizeof w->calc, "2 * %s", N); CM(w->v, 2 * r);
  w = row(R + 1, "perim", "Perimetre", "P = 2 * pi * r");             snprintf(w->calc, sizeof w->calc, "2 * pi * %s", N); CM(w->v, 2 * PI * r);
  w = row(R + 2, "aire", "Aire du disque", "A = pi * r^2");           snprintf(w->calc, sizeof w->calc, "pi * %s^2", N); C2(w->v, PI * r * r);
  w = row(R + 3, "arc", "Longueur de l'arc", "L = 2pi*r * alpha / 360"); snprintf(w->calc, sizeof w->calc, "2pi * %s * %d / 360", N, al); CM(w->v, r * t);
  w = row(R + 4, "secteur", "Aire du secteur", "A = pi*r^2 * alpha / 360"); snprintf(w->calc, sizeof w->calc, "pi * %s^2 * %d / 360", N, al); C2(w->v, r * r * t / 2);
  geo_n(M, a / 2);
  w = row(R + 5, "corde", "Corde AB", "AB = 2r * sin(alpha / 2)");    snprintf(w->calc, sizeof w->calc, "2 * %s * sin(%s\xC2\xB0)", N, M); CM(w->v, 2 * r * sin(t / 2));
  w = row(R + 6, "fleche", "Fleche", "f = r * (1 - cos(alpha / 2))"); snprintf(w->calc, sizeof w->calc, "%s * (1 - cos(%s\xC2\xB0))", N, M); CM(w->v, r * (1 - cos(t / 2)));
  geo_n(Q, t);
  w = row(R + 7, "segment", "Aire du segment circulaire", "A = (r^2 / 2) * (alpha rad - sin alpha)");
  snprintf(w->calc, sizeof w->calc, "(%s^2 / 2) * (%s - sin(%d\xC2\xB0))", N, Q, al); C2(w->v, r * r / 2 * (t - sin(t)));
  w = row(R + 8, "inscrit", "Angle inscrit", "AMB = alpha / 2");      snprintf(w->calc, sizeof w->calc, "%d\xC2\xB0 / 2 : moitie de l'angle au centre", al); DG(w->v, a / 2);
  return 9;
}

static double med(double x, double y, double z) { double v = 2 * y * y + 2 * z * z - x * x; return sqrt(v > 0 ? v : 0) / 2; }
int geo_rows_t(const gpt P[3], grow *R)
{
  gtri T; geo_tri(P, &T);
  double a = T.a, b = T.b, c = T.c, s = T.s, p = T.p, u = a, v = b, w2 = c, z;
  if (u > v) { z = u; u = v; v = z; } if (v > w2) { z = v; v = w2; w2 = z; } if (u > v) { z = u; u = v; v = z; }
  double e = w2 * w2 - u * u - v * v; int rt = fabs(mx3(T.A, T.B, T.C) - 90) < .05;
  nb A_, B_, C_, X, Y, Z; grow *w;
  geo_n(A_, a); geo_n(B_, b); geo_n(C_, c);
  w = row(R + 0, "per", "Perimetre", "P = a + b + c"); snprintf(w->calc, sizeof w->calc, "%s + %s + %s", A_, B_, C_); CM(w->v, 2 * p);
  geo_n(X, 2 * s / c);
  w = row(R + 1, "aire", "Aire", "A = base * hauteur / 2"); snprintf(w->calc, sizeof w->calc, "%s * %s / 2, avec la base c", C_, X); C2(w->v, s);
  geo_n(X, p);
  w = row(R + 2, "heron", "Aire par Heron", "A = rac( p(p - a)(p - b)(p - c) )"); snprintf(w->calc, sizeof w->calc, "demi-perimetre p = %s cm", X); C2(w->v, s);
  DG(X, T.A); DG(Y, T.B); DG(Z, T.C);
  w = row(R + 3, "ang", "Somme des angles", "A + B + C = 180\xC2\xB0"); snprintf(w->calc, sizeof w->calc, "%s + %s + %s", X, Y, Z); strcpy(w->v, "180\xC2\xB0");
  {
    nb W, W2, U, V, UV; geo_n(W, w2); geo_n(W2, w2 * w2); geo_n(U, u); geo_n(V, v); geo_n(UV, u * u + v * v);
    w = row(R + 4, "pyth", "Pythagore", rt ? "hypotenuse^2 = somme des 2 autres^2" : "Comparer le plus grand cote^2 aux 2 autres^2");
    snprintf(w->calc, sizeof w->calc, "%s^2 = %s et %s^2 + %s^2 = %s", W, W2, U, V, UV);
    strcpy(w->v, rt ? "Rectangle" : e > 0 ? "Un angle obtus" : "Angles aigus");
  }
  w = row(R + 5, "kashi", "Al-Kashi, angle C", "cos C = (a^2 + b^2 - c^2) / (2ab)");
  snprintf(w->calc, sizeof w->calc, "(%s^2 + %s^2 - %s^2) / (2 * %s * %s)", A_, B_, C_, A_, B_); DG(w->v, T.C);
  w = row(R + 6, "sinus", "Loi des sinus", "a / sin A = b / sin B = c / sin C = 2R"); snprintf(w->calc, sizeof w->calc, "%s / sin(%s)", A_, X); CM(w->v, 2 * T.R);
  geo_n(X, 2 * s / a); geo_n(Y, 2 * s / b); geo_n(Z, 2 * s / c);
  w = row(R + 7, "haut", "Hauteurs", "h = 2 * Aire / cote"); snprintf(w->calc, sizeof w->calc, "depuis A : %s, B : %s, C : %s cm", X, Y, Z); strcpy(w->v, "H");
  geo_n(X, med(a, b, c)); geo_n(Y, med(b, a, c)); geo_n(Z, med(c, a, b));
  w = row(R + 8, "med", "Medianes", "ma = 1/2 rac(2b^2 + 2c^2 - a^2)"); snprintf(w->calc, sizeof w->calc, "depuis A : %s, B : %s, C : %s cm", X, Y, Z); strcpy(w->v, "G");
  geo_n(X, s); geo_n(Y, p);
  w = row(R + 9, "r", "Cercle inscrit et bissectrices", "r = Aire / p"); snprintf(w->calc, sizeof w->calc, "%s / %s", X, Y); CM(w->v, T.r);
  w = row(R + 10, "R", "Cercle circonscrit et mediatrices", "R = abc / (4 * Aire)"); snprintf(w->calc, sizeof w->calc, "%s * %s * %s / (4 * %s)", A_, B_, C_, X); CM(w->v, T.R);
  return 11;
}

/* ---------------------------------------------------------------- saisies (solve() et inv du HTML) */
const char *geo_solve(int mode, const double v[5], gpt P[3])
{
  double a = v[0], b = v[1], c = v[2], A = v[3], B = v[4];
  static const char *const need[3] = {"abc", "bcA", "cAB"};
  for (const char *q = need[mode]; *q; q++) {
    double x = *q == 'a' ? a : *q == 'b' ? b : *q == 'c' ? c : *q == 'A' ? A : B;
    if (!(x > 0 && x <= 1e6)) return "Entrez un nombre superieur a 0.";
  }
  if (mode == 0) {
    if (a + b <= c * 1.00001 || a + c <= b * 1.00001 || b + c <= a * 1.00001) return "Triangle impossible : chaque cote doit etre plus petit que la somme des deux autres.";
    A = acos((b * b + c * c - a * a) / (2 * b * c)) * D;
  }
  if (mode == 1 && A >= 180) return "L'angle doit etre inferieur a 180\xC2\xB0.";
  if (mode == 2) { if (A + B >= 180) return "La somme de A et B doit etre inferieure a 180\xC2\xB0."; b = c * sin(B / D) / sin((180 - A - B) / D); }
  P[0].x = 0; P[0].y = 0; P[1].x = c; P[1].y = 0; P[2].x = b * cos(A / D); P[2].y = b * sin(A / D);
  return NULL;
}
double geo_circle_r(int field, double v)
{
  return field == 1 ? v / 2 : field == 2 ? v / 2 / PI : field == 3 ? sqrt(v / PI) : v;
}

/* ---------------------------------------------------------------- Trigo (F.g, ex du HTML) */
/* valeurs exactes pour les angles remarquables : cos, sin, tan avec leur signe, ou 0 */
static int ex(double d, char o[3][16])
{
  d = fmod(fmod(d, 360) + 360, 360);
  double q = d > 180 ? 360 - d : d, z = q > 90 ? 180 - q : q;
  static const double ZS[5] = {0, 30, 45, 60, 90};
  static const char *const VS[5][2] = {{"0", "1"}, {"1/2", "rac3/2"}, {"rac2/2", "rac2/2"}, {"rac3/2", "1/2"}, {"1", "0"}},
                    *const TN[5] = {"0", "rac3/3", "1", "rac3", "non definie"};
  int j = -1; for (int i = 0; i < 5; i++) if (z == ZS[i]) j = i;
  if (j < 0) return 0;
  int ns = d > 180, nc = q > 90;
  const char *v[3] = {VS[j][1], VS[j][0], TN[j]}; int ng[3] = {nc, ns, ns != nc};
  for (int i = 0; i < 3; i++) {
    if (i == 2 && j == 4) ng[i] = 0;
    snprintf(o[i], 16, "%s%s", ng[i] && strcmp(v[i], "0") ? "-" : "", v[i]);
  }
  return 1;
}
int geo_rows_g(double th, grow *R)
{
  double t = th / D, c = cos(t), s = sin(t); char x[3][16]; int e = ex(th, x); nb A, B; grow *w;
  w = row(R + 0, "cos", "Cosinus", "cos theta = adjacent / hypotenuse");
  snprintf(w->calc, sizeof w->calc, "abscisse de M%s%s", e ? " : " : "", e ? x[0] : ""); geo_n4(w->v, c);
  w = row(R + 1, "sin", "Sinus", "sin theta = oppose / hypotenuse");
  snprintf(w->calc, sizeof w->calc, "ordonnee de M%s%s", e ? " : " : "", e ? x[1] : ""); geo_n4(w->v, s);
  w = row(R + 2, "tan", "Tangente", "tan theta = sin theta / cos theta");
  if (fabs(c) < 1e-9) { strcpy(w->calc, "cos theta = 0, division impossible"); strcpy(w->v, "Non definie"); }
  else { geo_n4(A, s); geo_n4(B, c); snprintf(w->calc, sizeof w->calc, "%s / %s%s%s", A, B, e ? " : " : "", e ? x[2] : ""); geo_n4(w->v, s / c); }
  w = row(R + 3, "id", "Identite fondamentale", "cos^2 theta + sin^2 theta = 1");
  geo_n4(A, c * c); geo_n4(B, s * s); snprintf(w->calc, sizeof w->calc, "%s + %s : Pythagore dans OHM", A, B); strcpy(w->v, "1");
  w = row(R + 4, "rad", "Radians", "theta rad = theta\xC2\xB0 * pi / 180");
  geo_n(A, th); snprintf(w->calc, sizeof w->calc, "%s * pi / 180", A); geo_n4(w->v, t); strcat(w->v, " rad");
  return 5;
}

/* ---------------------------------------------------------------- Théorèmes (F.h, sp, sho, ok du HTML) */
double geo_md(double x) { return fmod(fmod(x, 360) + 360, 360); }
double geo_sho(double a, double b) { double s = geo_md(b - a); return s > 180 ? s - 360 : s; }
void geo_sp(double a, double b, double c, double *s, double *w)
{
  double z = geo_md(b - a);
  if (geo_md(c - a) < z) { *s = b; *w = 360 - z; } else { *s = a; *w = z; }
}
static double ia(double a, double b, double c) { double s, w; geo_sp(a, b, c, &s, &w); return w / 2; }
int geo_th_np(int h) { static const int N[9] = {0, 3, 2, 5, 4, 1, 2, 3, 2}; return h >= 1 && h <= 8 ? N[h] : 0; }
int geo_th_ok(int h, const double *q)
{
  if (h == 6) return q[1] >= 1.2 && q[1] <= 6;
  int n = geo_th_np(h);
  for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (fabs(geo_sho(q[i], q[j])) < 10) return 0;
  if (h == 2) return fabs(geo_sho(q[0] + 180, q[1])) >= 10;
  if (h == 8) return fabs(geo_sho(q[0], q[1])) < 166;
  if (h == 3) { double s0, w, s; geo_sp(q[0], q[1], q[2], &s0, &w);
    for (int i = 3; i < 5; i++) { geo_sp(q[0], q[1], q[i], &s, &w); if (s != s0) return 0; } return 1; }
  if (h == 4) { double a1 = geo_md(q[1] - q[0]), a2 = geo_md(q[2] - q[0]), a3 = geo_md(q[3] - q[0]); return a1 < a2 && a2 < a3; }
  return 1;
}
int geo_rows_h(const geo_q Q, double r, grow *R)
{
  const double *q1 = Q[1], *x = Q[3], *y = Q[4], *q7 = Q[7], *q8 = Q[8]; double d = Q[6][1];
  double w8 = ia(q8[0], q8[1], q8[0] + geo_sho(q8[0], q8[1]) / 2 + 180) / D;
  nb A, B, C, E; grow *w;
  double a1 = ia(q1[0], q1[1], q1[2]);
  w = row(R + 0, "1", "1. Angle au centre", "AOB = 2 * ACB"); DG(A, 2 * a1); DG(B, a1);
  snprintf(w->calc, sizeof w->calc, "%s = 2 * %s", A, B); strcpy(w->v, A);
  w = row(R + 1, "2", "2. Angle dans un demi-cercle", "ACB = 90\xC2\xB0");
  strcpy(w->calc, "180\xC2\xB0 / 2, car AB est un diametre"); strcpy(w->v, "90\xC2\xB0");
  w = row(R + 2, "3", "3. Angles du meme segment", "ACB = ADB = AEB");
  strcpy(w->calc, "ils interceptent le meme arc AB"); DG(w->v, ia(x[0], x[1], x[2]));
  w = row(R + 3, "4", "4. Quadrilatere inscrit", "A + C = 180\xC2\xB0 et B + D = 180\xC2\xB0");
  DG(A, ia(y[1], y[3], y[0])); DG(B, ia(y[1], y[3], y[2])); DG(C, ia(y[0], y[2], y[1])); DG(E, ia(y[0], y[2], y[3]));
  snprintf(w->calc, sizeof w->calc, "%s + %s et %s + %s", A, B, C, E); strcpy(w->v, "180\xC2\xB0");
  w = row(R + 4, "5", "5. Tangente et rayon", "OT _|_ tangente en T");
  strcpy(w->calc, "quel que soit le point T"); strcpy(w->v, "90\xC2\xB0");
  w = row(R + 5, "6", "6. Deux tangentes depuis un point", "PS = PT = rac(OP^2 - r^2)");
  geo_n(A, d * r); geo_n(B, r); snprintf(w->calc, sizeof w->calc, "rac(%s^2 - %s^2), avec r = %s cm", A, B, B); CM(w->v, r * sqrt(d * d - 1));
  w = row(R + 6, "7", "7. Angle tangente et corde", "angle (tangente, AB) = ACB");
  DG(A, ia(q7[0], q7[1], q7[2])); snprintf(w->calc, sizeof w->calc, "%s = %s", A, A); strcpy(w->v, A);
  w = row(R + 7, "8", "8. Perpendiculaire a une corde", "OM _|_ AB donc AM = MB = rac(r^2 - OM^2)");
  geo_n(A, r); geo_n(B, r * cos(w8)); snprintf(w->calc, sizeof w->calc, "rac(%s^2 - %s^2), avec r = %s cm", A, B, A); CM(w->v, r * sin(w8));
  return 8;
}
