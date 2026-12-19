/* STM32 Studio — appli « geo » : calculs des onglets Forces et Probabilités.
 * Copie fidèle de Cercle_et_triangles.html (phy, F.n, stepN, prb, F.b, stepB) ; mêmes textes UTF-8. */
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "geo_fp.h"

static const double PI = GEO_PI, rd = GEO_PI / 180;
static double dmax(double a, double b) { return a > b ? a : b; }
static double dmin(double a, double b) { return a < b ? a : b; }
#define nb gp_nb
#define N_ gp_n
#define Q_ gp_n4
#define SCI gp_sci
#define BIG gp_big

/* ---------------------------------------------------------------- texte */
typedef struct { char *o; size_t n, k; } sbuf;
static void sb0(sbuf *b, char *o, size_t n) { b->o = o; b->n = n; b->k = 0; o[0] = 0; }
static void sa(sbuf *b, const char *s) { size_t l = strlen(s); if (b->k + l >= b->n) l = b->n - b->k - 1; memcpy(b->o + b->k, s, l); b->k += l; b->o[b->k] = 0; }
static void sf(sbuf *b, const char *f, ...)
{
  char t[600]; va_list ap; va_start(ap, f); vsnprintf(t, sizeof t, f, ap); va_end(ap); sa(b, t);
}
#define C1 (gp_xbuf())                              /* tampons en SDRAM (gp_bufs) */
#define NOM (gp_xbuf() + 600)
#define C1SZ 600
#define NOMSZ 64
static void row(grow *R, const char *id, const char *nom, const char *f, const char *v) { gp_row(R, id, nom, f, C1, v); }
static const char *supn(double k) { char *o = nb(); gp_sup(o, (int)k); return o; }

const char *gp_js(double v)                          /* String(nombre) */
{
  char *o = nb();
  if (isnan(v)) { strcpy(o, "NaN"); return o; }
  if (isinf(v)) { strcpy(o, v < 0 ? "-Infinity" : "Infinity"); return o; }
  if (v == 0) { strcpy(o, "0"); return o; }
  char d[24]; int P = geo_shortest(d, fabs(v)), n = (int)strlen(d), k = 0;
  if (v < 0) o[k++] = '-';
  if (P > 21 || P < -5) {                            /* notation exponentielle de JS */
    o[k++] = d[0]; if (n > 1) { o[k++] = '.'; for (int i = 1; i < n; i++) o[k++] = d[i]; }
    snprintf(o + k, 64 - (size_t)k, "e%c%d", P - 1 < 0 ? '-' : '+', abs(P - 1)); return o;
  }
  if (P <= 0) { o[k++] = '0'; o[k++] = '.'; for (int i = 0; i < -P; i++) o[k++] = '0'; for (int i = 0; i < n; i++) o[k++] = d[i]; }
  else { for (int i = 0; i < P; i++) o[k++] = i < n ? d[i] : '0'; if (n > P) { o[k++] = '.'; for (int i = P; i < n; i++) o[k++] = d[i]; } }
  o[k] = 0; return o;
}
double gp_fixed(double v, int f)                     /* +v.toFixed(f) : arrondi de la valeur exacte */
{
  if (v == 0 || !isfinite(v) || fabs(v) >= 1e21) return v;
  char d[24]; int P = geo_shortest(d, fabs(v)), ns = P + f;
  if (ns >= (int)strlen(d)) return v;
  if (ns <= 0) { double u = pow(10, -f); return fabs(v) >= u / 2 && ns == 0 ? (v < 0 ? -u : u) : 0 * v; }
  return geo_prec(v, ns);
}
const char *gp_pc(double v)
{
  double x = v * 100; const char *s; char t[64];
  if (x != 0 && !isnan(x) && fabs(x) < .01) s = SCI(x);
  else if (fabs(x) < 1) { geo_sig(t, x, 3); s = t; }
  else s = gp_nf(x);
  char *o = nb(); snprintf(o, 64, "%.60s %%", s); return o;
}
const char *gp_ntg(double v) { const char *b = BIG(v); return strlen(b) > 11 ? SCI(v) : b; }
static const char *ch(double v)
{
  if (v <= 0) return "impossible";
  if (v >= 1 - 1e-12) return "certain";
  const char *s = v > .1 ? gp_nf(1 / v) : gp_ntg(gp_round(1 / v)); char *o = nb(); snprintf(o, 64, "environ 1 chance sur %s", s); return o;
}
const char *gp_dur(double s)
{
  char *o = nb(); const char *a;
  if (!isfinite(s)) { strcpy(o, "—"); return o; }
  if (s < 1e-3) { a = SCI(s); snprintf(o, 64, "%s s", a); }
  else if (s < 120) { a = N_(s); snprintf(o, 64, "%s s", a); }
  else if (s < 7200) { a = N_(s / 60); snprintf(o, 64, "%s min", a); }
  else if (s < 172800) { a = N_(s / 3600); snprintf(o, 64, "%s h", a); }
  else if (s < 6.3e7) { a = N_(s / 86400); snprintf(o, 64, "%s jours", a); }
  else { a = SCI(s / 3.15576e7); snprintf(o, 64, "%s ans", a); }
  return o;
}
const char *gp_inp(double v)                         /* inp() */
{
  char *o = nb(), d[24]; double a = fabs(v);
  if (a != 0 && (a >= 1e7 || a < 1e-3)) {             /* toExponential(4), zéros enlevés */
    double r = geo_prec(v, 5); int P = geo_shortest(d, fabs(r)), n = (int)strlen(d), k = 0;
    if (v < 0) o[k++] = '-';
    o[k++] = d[0]; if (n > 1) { o[k++] = ','; for (int i = 1; i < n; i++) o[k++] = d[i]; }
    snprintf(o + k, 64 - (size_t)k, "e%d", P - 1); return o;
  }
  strcpy(o, gp_js(geo_prec(v, 7))); char *c = strchr(o, '.'); if (c) *c = ','; return o;
}
double gp_numS(const char *t)                        /* numS() : × 10^ ou x10 -> e, exposants Unicode, virgule */
{
  char s[64]; int n = 0;
  for (const unsigned char *p = (const unsigned char *)t; *p && n < 60; ) {
    if (*p == ' ') { p++; continue; }
    if ((*p == 'x' || *p == 'X' || *p == '*' || (p[0] == 0xC3 && p[1] == 0x97)) ) {    /* × 10^ */
      const unsigned char *q = p + (*p == 0xC3 ? 2 : 1); while (*q == ' ') q++;
      if (q[0] == '1' && q[1] == '0') { q += 2; if (*q == '^') q++; s[n++] = 'e'; p = q; continue; }
    }
    if (p[0] == 0xE2 && p[1] == 0x88 && p[2] == 0x92) { s[n++] = '-'; p += 3; continue; }   /* − */
    if (p[0] == 0xE2 && p[1] == 0x81 && p[2] == 0xBB) { s[n++] = '-'; p += 3; continue; }   /* ⁻ */
    if (p[0] == 0xC2 && (p[1] == 0xB2 || p[1] == 0xB3 || p[1] == 0xB9)) { s[n++] = p[1] == 0xB2 ? '2' : p[1] == 0xB3 ? '3' : '1'; p += 2; continue; }
    if (p[0] == 0xE2 && p[1] == 0x81 && (p[2] == 0xB0 || (p[2] >= 0xB4 && p[2] <= 0xB9))) { s[n++] = p[2] == 0xB0 ? '0' : (char)('4' + p[2] - 0xB4); p += 3; continue; }
    s[n++] = *p == ',' ? '.' : (char)*p; p++;
  }
  s[n] = 0; if (!n) return NAN;
  char *e; double v = strtod(s, &e); return *e ? NAN : v;
}

/* ================================================================ Forces */
const gnp GN_P[NK_N] = {
  {"h", "Hauteur h", "m", .5, 1000, 1, 0}, {"m", "Masse m", "kg", .01, 1e5, 1, 0}, {"α", "Angle α", "°", 1, 80, 0, 1}, {"μ", "Frottement μ", "", 0, 1, 0, .01},
  {"L", "Longueur L", "m", .5, 200, 1, 0}, {"θ", "Angle θ", "°", 1, 89, 0, 1}, {"v₀", "Vitesse v₀", "m/s", 1, 500, 1, 0},
  {"h₀", "Hauteur de départ h₀", "m", 0, 100, 0, 1}, {"d", "Distance d", "m", .01, 1e13, 1, 0}, {"m₁", "Masse m₁", "kg", .01, 1e32, 1, 0},
  {"m₂", "Masse m₂", "kg", .01, 1e32, 1, 0}, {"v", "Vitesse v", "km/h", 5, 400, 0, 5}, {"r", "Rayon du virage r", "m", 3, 2000, 1, 0},
  {"m", "Masse du véhicule m", "kg", 50, 1e5, 1, 0}, {"t", "Temps de freinage t", "s", .1, 30, 0, .1}};
const char *const GN_PLN[7] = {"Terre", "Lune", "Mars", "Vénus", "Jupiter", "Saturne", "Autre"};
const double GN_PLG[6] = {9.81, 1.62, 3.71, 8.87, 24.79, 10.44};
const char *const GN_SCN[5] = {"Poids et chute", "Plan incliné", "Tir", "Attraction G", "Force G"};
static const int NPAR[5][5] = {{NK_H, NK_M}, {NK_AL, NK_MU, NK_M, NK_L}, {NK_TH, NK_V0, NK_H0, NK_M}, {NK_D, NK_M1, NK_M2}, {NK_V, NK_R, NK_MV, NK_TF}};
static const int NPN[5] = {2, 4, 4, 3, 4};
int gn_par(int sc, int *k) { for (int i = 0; i < NPN[sc]; i++) k[i] = NPAR[sc][i]; return NPN[sc]; }
const char *gn_hl0(int sc) { static const char *const H[5] = {"pds", "acc", "por", "fgr", "ng"}; return H[sc]; }

void geo_phy_n(const gfor *y, gphy *R)
{
  const double *v = y->v, g = y->g; memset(R, 0, sizeof *R); R->g = g;
  if (y->sc == GN_CHU) { R->P = v[NK_M] * g; R->T = sqrt(2 * v[NK_H] / g); R->v = g * R->T; R->E = R->P * v[NK_H]; }
  if (y->sc == GN_PEN) {
    double a = v[NK_AL] * rd; R->P = v[NK_M] * g; R->Pt = R->P * sin(a); R->N = R->P * cos(a); R->fm = v[NK_MU] * R->N; R->go = R->Pt > R->fm + 1e-9;
    R->f = R->go ? R->fm : R->Pt; R->a = R->go ? (R->Pt - R->fm) / v[NK_M] : 0; R->T = R->go ? sqrt(2 * v[NK_L] / R->a) : INFINITY; R->v = R->go ? R->a * R->T : 0;
    R->lim = atan(v[NK_MU]) / rd;
  }
  if (y->sc == GN_TIR) {
    double a = v[NK_TH] * rd; R->vx = v[NK_V0] * cos(a); R->vy = v[NK_V0] * sin(a); R->T = (R->vy + sqrt(R->vy * R->vy + 2 * g * v[NK_H0])) / g;
    R->x = R->vx * R->T; R->hm = v[NK_H0] + R->vy * R->vy / 2 / g; R->ts = R->vy / g; R->vi = hypot(R->vx, R->vy - g * R->T); R->P = v[NK_M] * g;
  }
  if (y->sc == GN_GRA) {
    double d = v[NK_D], M = v[NK_M1] + v[NK_M2]; R->F = 6.674e-11 * v[NK_M1] * v[NK_M2] / (d * d); R->a1 = R->F / v[NK_M1]; R->a2 = R->F / v[NK_M2];
    R->r1 = d * v[NK_M2] / M; R->r2 = d * v[NK_M1] / M; R->T = 2 * PI * sqrt(d * d * d / (6.674e-11 * M)); R->vo = 2 * PI * R->r2 / R->T;
  }
  if (y->sc == GN_VIR) {
    double s = v[NK_V] / 3.6; R->vm = s; R->a = s * s / v[NK_R]; R->n = R->a / 9.81; R->F = v[NK_MV] * R->a; R->T = 2 * PI * v[NK_R] / s;
    R->re = hypot(1, R->n); R->af = s / v[NK_TF]; R->nf = R->af / 9.81; R->df = s * v[NK_TF] / 2;
  }
}
int geo_rows_n(const gfor *y, grow *R)
{
  gphy r; geo_phy_n(y, &r); const double *v = y->v, g = y->g; sbuf b; char vv[64];
#define CALC(...) do { sb0(&b, C1, C1SZ); sf(&b, __VA_ARGS__); } while (0)
#define VAL(...) snprintf(vv, sizeof vv, __VA_ARGS__)
  if (y->sc == GN_CHU) {
    CALC("%s × %s ; force égale à %s kg sur une balance terrestre", SCI(v[NK_M]), Q_(g), SCI(r.P / 9.81)); VAL("%s N", SCI(r.P)); row(R + 0, "pds", "Poids", "P = m × g", vv);
    CALC("√(2 × %s / %s) ; la masse ne compte pas", Q_(v[NK_H]), Q_(g)); VAL("%s s", N_(r.T)); row(R + 1, "tps", "Durée de la chute", "t = √(2h / g)", vv);
    CALC("%s × %s ; soit %s km/h", Q_(g), N_(r.T), N_(r.v * 3.6)); VAL("%s m/s", N_(r.v)); row(R + 2, "vit", "Vitesse à l'arrivée", "v = g × t = √(2 g h)", vv);
    CALC("%s × %s", SCI(r.P), Q_(v[NK_H])); VAL("%s J", SCI(r.E)); row(R + 3, "ene", "Énergie", "E = m × g × h", vv);
    return 4;
  }
  if (y->sc == GN_PEN) {
    if (r.go) { CALC("%s × (%s − %s × %s)", Q_(g), Q_(sin(v[NK_AL] * rd)), Q_(v[NK_MU]), Q_(cos(v[NK_AL] * rd))); VAL("%s m/s²", N_(r.a)); }
    else { CALC("le frottement suffit à retenir le bloc"); VAL("immobile"); }
    row(R + 0, "acc", "Accélération", "a = g × (sin α − μ cos α)", vv);
    CALC("%s × %s", SCI(v[NK_M]), Q_(g)); VAL("%s N", SCI(r.P)); row(R + 1, "pds", "Poids", "P = m × g", vv);
    CALC("%s × sin(%s°)", SCI(r.P), Q_(v[NK_AL])); VAL("%s N", SCI(r.Pt)); row(R + 2, "tan", "Poids le long de la pente", "Px = P × sin α", vv);
    CALC("%s × cos(%s°)", SCI(r.P), Q_(v[NK_AL])); VAL("%s N", SCI(r.N)); row(R + 3, "nor", "Réaction du support", "N = P × cos α", vv);
    if (r.go) CALC("%s × %s", Q_(v[NK_MU]), SCI(r.N)); else CALC("maximum possible μ × N = %s N", SCI(r.fm));
    VAL("%s N", SCI(r.f)); row(R + 4, "fro", "Frottement", r.go ? "f = μ × N" : "f = Px (équilibre)", vv);
    CALC("au-dessus de cet angle, le bloc glisse"); VAL("%s°", N_(r.lim)); row(R + 5, "lim", "Angle limite", "tan α = μ", vv);
    if (r.go) { CALC("vitesse %s m/s", N_(r.v)); VAL("%s s", N_(r.T)); } else { CALC("le bloc ne bouge pas"); VAL("—"); }
    row(R + 6, "bas", "Arrivée en bas", "t = √(2L / a)   v = a × t", vv);
    return 7;
  }
  if (y->sc == GN_TIR) {
    int h0 = v[NK_H0] != 0;
    if (h0) CALC("%s × %s", N_(r.vx), N_(r.T)); else CALC("%s² × sin(%s°) / %s ; maximum à 45°", Q_(v[NK_V0]), Q_(2 * v[NK_TH]), Q_(g));
    VAL("%s m", SCI(gp_fixed(r.x, 2))); row(R + 0, "por", "Portée", h0 ? "x = v₀ cos θ × t" : "x = v₀² × sin(2θ) / g", vv);
    CALC("atteinte à t = %s s", N_(r.ts)); VAL("%s m", SCI(gp_fixed(r.hm, 2))); row(R + 1, "hau", "Hauteur maximale", "H = h₀ + (v₀ sin θ)² / 2g", vv);
    CALC("v₀y = %s m/s", N_(r.vy)); VAL("%s s", N_(r.T)); row(R + 2, "tps", "Durée du vol", h0 ? "t = (v₀y + √(v₀y² + 2 g h₀)) / g" : "t = 2 v₀ sin θ / g", vv);
    CALC("vx = %s m/s (constante), vy = %s m/s", N_(r.vx), N_(r.vy)); VAL("%s m/s", N_(v[NK_V0])); row(R + 3, "vxy", "Vitesse de départ", "vx = v₀ cos θ   vy = v₀ sin θ", vv);
    CALC("soit %s km/h", N_(r.vi * 3.6)); VAL("%s m/s", N_(r.vi)); row(R + 4, "imp", "Vitesse à l'arrivée", "v = √(vx² + vy²)", vv);
    CALC("%s × %s", SCI(v[NK_M]), Q_(g)); VAL("%s N", SCI(r.P)); row(R + 5, "pds", "Poids, seule force", "P = m × g", vv);
    return 6;
  }
  if (y->sc == GN_GRA) {
    CALC("6,674 × 10⁻¹¹ × %s × %s / (%s)²", SCI(v[NK_M1]), SCI(v[NK_M2]), SCI(v[NK_D])); VAL("%s N", SCI(r.F)); row(R + 0, "fgr", "Force d'attraction", "F = G × m₁ × m₂ / d²", vv);
    CALC("soit %s G", SCI(r.a2 / 9.81)); VAL("%s m/s²", SCI(r.a2)); row(R + 1, "ac2", "Accélération de m₂", "a₂ = G × m₁ / d²", vv);
    CALC("même force, mais chaque masse accélère à sa façon"); VAL("%s m/s²", SCI(r.a1)); row(R + 2, "ac1", "Accélération de m₁", "a₁ = G × m₂ / d²", vv);
    CALC("orbite circulaire, rayon %s m", SCI(r.r2)); VAL("%s m/s", SCI(r.vo)); row(R + 3, "orb", "Vitesse de m₂ en orbite", "v = 2π r₂ / T", vv);
    CALC("durée d'un tour complet"); VAL("%s", gp_dur(r.T)); row(R + 4, "per", "Période", "T = 2π √( d³ / (G (m₁ + m₂)) )", vv);
    return 5;
  }
  CALC("%s", r.n > 1 ? "un pneu de route dérape en général avant 1 G" : r.n > .7 ? "proche de la limite d'un pneu de route sur sol sec" : "sol sec : sous la limite habituelle d'un pneu de route");
  VAL("%s G", N_(r.n)); row(R + 0, "ng", "Force G dans le virage", "n = v² / (r × 9,81)", vv);
  CALC("v = %s / 3,6 = %s m/s ; %s² / %s", Q_(v[NK_V]), N_(r.vm), N_(r.vm), Q_(v[NK_R])); VAL("%s m/s²", N_(r.a)); row(R + 1, "ace", "Accélération centripète", "a = v² / r", vv);
  CALC("%s × %s ; soit %s kg", SCI(v[NK_MV]), N_(r.a), SCI(r.F / 9.81)); VAL("%s N", SCI(r.F)); row(R + 2, "fce", "Force vers le centre", "F = m × a", vv);
  CALC("poids vers le bas et virage sur le côté, ensemble"); VAL("%s G", N_(r.re)); row(R + 3, "res", "Poids ressenti", "√(1² + n²)", vv);
  CALC("arrêt en %s s, distance v × t / 2 = %s m", Q_(v[NK_TF]), N_(r.df)); VAL("%s G", N_(r.nf)); row(R + 4, "fre", "Freinage jusqu'à l'arrêt", "n = v / (t × 9,81)", vv);
  return 5;
#undef CALC
#undef VAL
}
static sbuf SO;                                      /* démarche en cours */
static void st(const char *t, const char *f, ...)
{
  char m[700]; va_list ap; va_start(ap, f); vsnprintf(m, sizeof m, f, ap); va_end(ap);
  sa(&SO, t); sa(&SO, "\t"); sa(&SO, m); sa(&SO, "\n");
}
int geo_steps_n(const gfor *y, char *o, size_t sz)
{
  gphy r; geo_phy_n(y, &r); const double *v = y->v, g = y->g; sb0(&SO, o, sz);
  if (y->sc == GN_CHU) {
    st("Système étudié", "une masse de %s kg lâchée sans vitesse, à %s m", SCI(v[NK_M]), Q_(v[NK_H]));
    st("Bilan des forces", "une seule force : le poids P, vers le bas (on néglige l'air)");
    st("2ᵉ loi de Newton", "P = m × a   ⇒   m × g = m × a   ⇒   a = g = %s m/s²", Q_(g));
    st("Équations du mouvement", "v(t) = %s × t     y(t) = %s − ½ × %s × t²", Q_(g), Q_(v[NK_H]), Q_(g));
    st("Au sol, y = 0", "t = √(2 × %s / %s) = %s s", Q_(v[NK_H]), Q_(g), N_(r.T));
    st("Résultat", "poids %s N, arrivée à %s m/s après %s s", SCI(r.P), N_(r.v), N_(r.T));
  }
  if (y->sc == GN_PEN) {
    st("Système étudié", "un bloc de %s kg sur une pente de %s°", SCI(v[NK_M]), Q_(v[NK_AL]));
    st("Bilan des forces", "le poids P, la réaction N perpendiculaire à la pente, le frottement f vers le haut de la pente");
    st("Perpendiculaire à la pente", "N = P cos α = %s N", SCI(r.N));
    st("Le long de la pente", "P sin α = %s N tire vers le bas", SCI(r.Pt));
    st("Le bloc glisse-t-il ?", "frottement maximum μ N = %s N ; %s %s %s : %s", SCI(r.fm), SCI(r.Pt), r.go ? ">" : "≤", SCI(r.fm), r.go ? "oui" : "non");
    if (r.go) st("2ᵉ loi de Newton", "m a = P sin α − f   ⇒   a = (%s − %s) / %s", SCI(r.Pt), SCI(r.f), SCI(v[NK_M]));
    if (r.go) st("Résultat", "a = %s m/s² ; en bas après %s s à %s m/s", N_(r.a), N_(r.T), N_(r.v));
    else st("Résultat", "équilibre : il faut dépasser %s° pour glisser", N_(r.lim));
  }
  if (y->sc == GN_TIR) {
    char d[80] = ""; if (v[NK_H0] != 0) snprintf(d, sizeof d, ", depuis %s m", Q_(v[NK_H0]));
    st("Système étudié", "un objet lancé à %s m/s, angle %s°%s", Q_(v[NK_V0]), Q_(v[NK_TH]), d);
    st("Bilan des forces", "après le départ, une seule force : le poids (on néglige l'air)");
    st("2ᵉ loi de Newton", "ax = 0     ay = −g = −%s m/s²", Q_(g));
    st("Vitesse", "vx = %s     vy = %s − %s t", N_(r.vx), N_(r.vy), Q_(g));
    d[0] = 0; if (v[NK_H0] != 0) snprintf(d, sizeof d, "%s + ", Q_(v[NK_H0]));
    st("Position", "x = %s t     y = %s%s t − %s t²", N_(r.vx), d, N_(r.vy), N_(g / 2));
    st("Sommet, vy = 0", "t = %s s, hauteur %s m", N_(r.ts), N_(r.hm));
    st("Au sol, y = 0", "t = %s s", N_(r.T));
    st("Résultat", "portée %s m, hauteur %s m", N_(r.x), N_(r.hm));
  }
  if (y->sc == GN_GRA) {
    st("Loi de Newton", "deux masses s'attirent avec F = G × m₁ × m₂ / d²");
    st("Constante G", "G = 6,674 × 10⁻¹¹ N·m²/kg² : la même partout dans l'univers");
    st("Remplacement", "F = 6,674 × 10⁻¹¹ × %s × %s / (%s)²", SCI(v[NK_M1]), SCI(v[NK_M2]), SCI(v[NK_D]));
    st("Action et réaction", "m₁ attire m₂ avec %s N, et m₂ attire m₁ avec la même force", SCI(r.F));
    st("Différence entre G et g", "g = G × m₁ / d² : c'est l'accélération à la distance d de m₁, ici %s m/s²", SCI(r.a2));
    st("Résultat", "F = %s N ; un tour en %s", SCI(r.F), gp_dur(r.T));
  }
  if (y->sc == GN_VIR) {
    st("Système étudié", "un véhicule de %s kg à %s km/h, virage de %s m", SCI(v[NK_MV]), Q_(v[NK_V]), Q_(v[NK_R]));
    st("Conversion", "%s / 3,6 = %s m/s", Q_(v[NK_V]), N_(r.vm));
    st("Pourquoi une force ?", "tourner change la direction de la vitesse : il faut une force vers le centre, donnée par les pneus");
    st("Accélération centripète", "a = v² / r = %s² / %s = %s m/s²", N_(r.vm), Q_(v[NK_R]), N_(r.a));
    st("En nombre de G", "n = %s / 9,81 = %s (1 G = le poids habituel)", N_(r.a), N_(r.n));
    st("Résultat", "%s G, soit %s N vers le centre", N_(r.n), SCI(r.F));
  }
  return (int)SO.k;
}
double gn_fr(int k, double v)
{
  const gnp *P = &GN_P[k]; double f = P->lg ? log(v / P->lo) / log(P->hi / P->lo) : (v - P->lo) / (P->hi - P->lo);
  return dmax(0, dmin(1, f));
}
double gn_inv(int k, double f)
{
  const gnp *P = &GN_P[k]; f = dmax(0, dmin(1, f));
  if (P->lg) return geo_prec(P->lo * pow(P->hi / P->lo, f), 2);
  return dmax(P->lo, gp_fixed(gp_round((P->lo + (P->hi - P->lo) * f) / P->st) * P->st, 4));
}
void gn_nud(gfor *y, int k, int x)
{
  const gnp *P = &GN_P[k]; double v = y->v[k];
  if (P->lg) { double u = pow(10, floor(log10(v) + (x < 0 ? -1e-9 : 1e-9)) - 1); v = geo_prec(v + x * u, 8); }
  else v = gp_fixed(v + x * P->st, 4);
  y->v[k] = dmax(P->lo, dmin(P->hi, v));
}

/* ================================================================ Probabilités */
const gbp GB_P[BK_NB] = {
  {"n", "Nombre de dés", 1, 6, 1, 0}, {"S", "Somme visée", 1, 36, 1, 0}, {"n", "Nombre de lancers n", 1, 40, 1, 0}, {"p", "Probabilité de succès p", 0, 1, .01, 0},
  {"k", "Nombre de succès k", 0, 40, 1, 0}, {"R", "Boules rouges", 0, 20, 1, 0}, {"B", "Boules bleues", 0, 20, 1, 0}, {"t", "Nombre de tirages t", 1, 10, 1, 0},
  {"k", "Rouges voulues k", 0, 10, 1, 0}, {"P(A)", "P(A)", 0, 1, .01, 0}, {"P(B|A)", "P(B) si A", 0, 1, .01, 0}, {"P(B|Ā)", "P(B) si non A", 0, 1, .01, 0},
  {"μ", "Moyenne μ", -1000, 1000, 1, 0}, {"σ", "Écart-type σ", .1, 200, .5, 0}, {"a", "De a =", -5000, 5000, 1, 0}, {"b", "à b =", -5000, 5000, 1, 0},
  {"n", "Objets n", 1, 12, 1, 0}, {"k", "On en choisit k", 0, 12, 1, 0}, {"L", "Longueur du code L", 1, 12, 1, 0}, {"k", "Essais autorisés k", 1, 1e6, 1, 1},
  {"v", "Essais par seconde v", .1, 1e9, .1, 1}};
const char *const GB_SCN[7] = {"Dés", "Pièces", "Urne", "Arbre (si… alors)", "Loi normale", "Dénombrement", "Coffre à code"};
const char *const GB_ALN[5] = {"Chiffres (0 à 9)", "Lettres (A à Z)", "Alphanumérique : chiffres + lettres", "Alphanumérique avec minuscules", "Avec symboles (94 caractères)"};
static const int BPAR[7][4] = {{BK_ND, BK_S}, {BK_N, BK_P, BK_K}, {BK_R, BK_B, BK_T, BK_KR}, {BK_PA, BK_PB, BK_PC}, {BK_MU, BK_SG, BK_A, BK_Z}, {BK_NO, BK_KC}, {BK_LG, BK_ES, BK_VS}};
static const int BPN[7] = {2, 3, 4, 3, 4, 2, 3};
int gb_par(int sc, int *k) { for (int i = 0; i < BPN[sc]; i++) k[i] = BPAR[sc][i]; return BPN[sc]; }
const char *gb_hl0(int sc) { return sc == GB_ARB ? "bay" : sc == GB_DEN ? "com" : "evt"; }
static const char ALPS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
int gb_alen(int al) { static const int L[5] = {10, 26, 36, 62, 94}; return L[al]; }
const char *gb_alp(int al) { return al == 1 ? ALPS + 10 : ALPS; }
double gb_Nc(const gprob *y)
{
  int a = gb_alen(y->al); double r = 1;
  if (!y->nr) return pow(a, y->v[BK_LG]);
  for (int i = 0; i < (int)y->v[BK_LG]; i++) r *= a - i;
  return r;
}
void gb_bl(const gprob *y, int k, double *a, double *b, double *s)
{
  const double *v = y->v; *a = GB_P[k].lo; *b = GB_P[k].hi; *s = GB_P[k].st;
  if (k == BK_S) { *a = v[BK_ND]; *b = 6 * v[BK_ND]; *s = 1; }
  else if (k == BK_K) { *a = 0; *b = v[BK_N]; *s = 1; }
  else if (k == BK_T) { *a = 1; *b = y->re ? 10 : dmax(1, dmin(10, v[BK_R] + v[BK_B])); *s = 1; }
  else if (k == BK_KR) { *a = 0; *b = v[BK_T]; *s = 1; }
  else if (k == BK_KC) { *a = 0; *b = v[BK_NO]; *s = 1; }
  else if (k == BK_LG) { *a = 1; *b = y->nr ? dmin(12, gb_alen(y->al)) : 12; *s = 1; }
  else if (k == BK_ES) { *a = 1; *b = dmax(1, dmin(1e6, gb_Nc(y))); *s = 1; }
  else if (k == BK_A || k == BK_Z) { *a = v[BK_MU] - 5 * v[BK_SG]; *b = v[BK_MU] + 5 * v[BK_SG]; *s = v[BK_SG] >= 20 ? 1 : v[BK_SG] >= 2 ? .5 : .05; }
  else if (k == BK_MU) { *a = -200; *b = 200; *s = 1; }
  else if (k == BK_SG) { *a = .5; *b = 50; *s = .5; }
}
void gb_fix(gprob *y)
{
  static const int K[7] = {BK_S, BK_K, BK_T, BK_KR, BK_KC, BK_LG, BK_ES};
  if (y->v[BK_R] + y->v[BK_B] < 1) y->v[BK_B] = 1;
  for (int i = 0; i < 7; i++) { double a, b, s; gb_bl(y, K[i], &a, &b, &s); y->v[K[i]] = dmax(a, dmin(b, gp_round(y->v[K[i]]))); }
  if (y->v[BK_A] > y->v[BK_Z]) { double t = y->v[BK_A]; y->v[BK_A] = y->v[BK_Z]; y->v[BK_Z] = t; }
}
/* codeN : i-ième code (jusqu'à 94^12 ≈ 4,8e23 : entier sur 3 mots de 32 bits) */
static unsigned bdiv(uint32_t *w, unsigned d)
{
  uint64_t r = 0; for (int i = 2; i >= 0; i--) { uint64_t c = (r << 32) | w[i]; w[i] = (uint32_t)(c / d); r = c % d; } return (unsigned)r;
}
void gb_code(const gprob *y, double i, char *o)
{
  const char *A0 = gb_alp(y->al); int a = gb_alen(y->al), L = (int)y->v[BK_LG]; char A[96]; memcpy(A, A0, (size_t)a); A[a] = 0;
  double v = floor(dmax(0, i)); uint32_t w[3]; double h = floor(v / 18446744073709551616.0); v -= h * 18446744073709551616.0;
  double m = floor(v / 4294967296.0); w[2] = (uint32_t)h; w[1] = (uint32_t)m; w[0] = (uint32_t)(v - m * 4294967296.0);
  if (!y->nr) { for (int j = L - 1; j >= 0; j--) o[j] = A[bdiv(w, (unsigned)a)]; o[L] = 0; return; }
  int d[12]; for (int j = L - 1; j >= 1; j--) d[j] = (int)bdiv(w, (unsigned)(a - j));
  d[0] = w[2] || w[1] || w[0] > 1000 ? 1000 : (int)w[0];
  int n = a;
  for (int j = 0; j < L; j++) { int k = d[j] < n - 1 ? d[j] : n - 1; o[j] = A[k]; memmove(A + k, A + k + 1, (size_t)(n - k)); n--; }
  o[L] = 0;
}
int gb_hit(const gprob *y, int i, int k) { return y->ev == 0 ? i == k : y->ev == 1 ? i >= k : i <= k; }
double gb_CB(double n, double k)
{
  if (k < 0 || k > n) return 0;
  k = dmin(k, n - k); double r = 1; for (int i = 1; i <= k; i++) r = r * (n - k + i) / i;
  return gp_round(r);
}
double gb_fac(double n) { double r = 1; for (int i = 2; i <= n; i++) r *= i; return r; }
static double phi(double z)
{
  if (fabs(z) > 8) return z > 0 ? 1 : 0;
  const int M = 400; double h = z / M, s = 1 + exp(-z * z / 2);
  for (int i = 1; i < M; i++) { double x = i * h; s += (i % 2 ? 4 : 2) * exp(-x * x / 2); }
  return .5 + s * h / 3 / sqrt(2 * PI);
}
void geo_prb(const gprob *y, gpr *R)
{
  const double *v = y->v; memset(R, 0, sizeof *R);
  if (y->sc == GB_DES) {
    int nd = (int)v[BK_ND]; double P[40] = {1}; int L = 1;
    for (int i = 0; i < nd; i++) { double Q[40] = {0}; for (int j = 0; j < L; j++) for (int d = 1; d <= 6; d++) Q[j + d] += P[j]; L += 6; memcpy(P, Q, sizeof P); }
    R->o = nd; R->np = L - nd; for (int i = 0; i < R->np; i++) R->w[i] = P[i + nd];
    R->tot = pow(6, nd); for (int i = 0; i < R->np; i++) R->P[i] = R->w[i] / R->tot;
    R->k = (int)v[BK_S]; R->E = 3.5 * nd; R->s = sqrt(35.0 / 12 * nd);
  }
  if (y->sc == GB_PIE) {
    double n = v[BK_N], p = v[BK_P]; R->o = 0; R->np = (int)n + 1;
    for (int i = 0; i <= n; i++) R->P[i] = gb_CB(n, i) * pow(p, i) * pow(1 - p, n - i);
    R->k = (int)v[BK_K]; R->E = n * p; R->s = sqrt(n * p * (1 - p));
  }
  if (y->sc == GB_URN) {
    double N = v[BK_R] + v[BK_B], p = v[BK_R] / N, t = v[BK_T]; R->N = N; R->o = 0; R->k = (int)v[BK_KR]; R->np = (int)t + 1;
    for (int i = 0; i <= t; i++) R->P[i] = y->re ? gb_CB(t, i) * pow(p, i) * pow(1 - p, t - i) : gb_CB(v[BK_R], i) * gb_CB(v[BK_B], t - i) / gb_CB(N, t);
    R->E = t * p;
  }
  if (R->np) { double s = 0; for (int i = 0; i < R->np; i++) if (gb_hit(y, i + R->o, R->k)) s += R->P[i]; R->ev = dmin(1, s); }
  if (y->sc == GB_ARB) {
    double pa = v[BK_PA], pb = v[BK_PB], pc = v[BK_PC];
    R->L[0] = pa * pb; R->L[1] = pa * (1 - pb); R->L[2] = (1 - pa) * pc; R->L[3] = (1 - pa) * (1 - pc);
    R->B = R->L[0] + R->L[2]; R->AB = R->L[0] / R->B; R->An = R->L[1] / (1 - R->B);
  }
  if (y->sc == GB_NOR) { R->za = (v[BK_A] - v[BK_MU]) / v[BK_SG]; R->zb = (v[BK_Z] - v[BK_MU]) / v[BK_SG]; R->fa = phi(R->za); R->fb = phi(R->zb); R->ev = R->fb - R->fa; }
  if (y->sc == GB_COF) { R->C = gb_Nc(y); R->ev = dmin(1, v[BK_ES] / R->C); R->T = R->C / v[BK_VS]; R->H = log2(R->C); R->al = -expm1(v[BK_ES] * log1p(-1 / R->C)); }
  if (y->sc == GB_DEN) { R->C = gb_CB(v[BK_NO], v[BK_KC]); R->A = R->C * gb_fac(v[BK_KC]); }
}
static const char *evs(const gprob *y) { return y->ev == 0 ? "=" : y->ev == 1 ? "≥" : "≤"; }
static const char *I_(double v) { return gp_js(v); }
static const char *pl(double v) { return v > 1 ? "s" : ""; }
int geo_rows_b(const gprob *y, const gsim *M, grow *R)
{
  gpr r; geo_prb(y, &r); const double *v = y->v; const char *e = evs(y); sbuf b; char vv[64], s0[64], s1[200];
#define CALC(...) do { sb0(&b, C1, C1SZ); sf(&b, __VA_ARGS__); } while (0)
  /* simT */
  if (!M || !M->N) { strcpy(s0, "—"); strcpy(s1, "lancez l'animation pour simuler"); }
  else if (y->sc == GB_ARB) { double a = M->c[0], c = M->c[2]; strcpy(s0, a + c ? gp_pc(a / (a + c)) : "—");
    { const char *x1 = BIG(M->N), *x2 = BIG(a + c), *x3 = BIG(a); snprintf(s1, sizeof s1, "%s essais : B est arrivé %s fois, dont %s avec A", x1, x2, x3); } }
  else { strcpy(s0, gp_pc(M->h / M->N)); { const char *x1 = BIG(M->h), *x2 = BIG(M->N); snprintf(s1, sizeof s1, "%s réussite%s sur %s essais", x1, pl(M->h), x2); } }
#define SIM(i) do { sb0(&b, C1, C1SZ); sa(&b, s1); gp_row(R + (i), "sim", y->sc == GB_ARB ? "Simulation de P(A|B)" : "Résultat de la simulation", y->sc == GB_ARB ? "parmi les B, part des A" : "fréquence = réussites / essais", C1, s0); } while (0)
  if (y->sc == GB_DES) {
    snprintf(NOM, NOMSZ, "P(somme %s %s)", e, I_(v[BK_S]));
    CALC("%s / %s ; %s", BIG(gp_round(r.ev * r.tot)), BIG(r.tot), ch(r.ev)); row(R + 0, "evt", NOM, "P = cas favorables / cas possibles", gp_pc(r.ev));
    SIM(1);
    CALC("3,5 × %s", I_(v[BK_ND])); row(R + 2, "esp", "Somme moyenne", "E = 3,5 × n", Q_(r.E));
    CALC("mesure la dispersion autour de la moyenne"); row(R + 3, "ect", "Écart-type", "σ = √(35 n / 12)", N_(r.s));
    CALC("1 − (5/6)%s", supn(v[BK_ND])); row(R + 4, "six", "Au moins un 6", "1 − (5/6)ⁿ", gp_pc(1 - pow(5.0 / 6, v[BK_ND])));
    return 5;
  }
  if (y->sc == GB_PIE) {
    double n = v[BK_N], p = v[BK_P], k = v[BK_K];
    snprintf(NOM, NOMSZ, "P(X %s %s)", e, I_(k));
    if (y->ev == 0) CALC("%s × %s%s × %s%s", gp_ntg(gb_CB(n, k)), Q_(p), supn(k), Q_(1 - p), supn(n - k)); else CALC("somme des barres rouges");
    row(R + 0, "evt", NOM, "P(X = k) = C(n, k) pᵏ (1 − p)ⁿ⁻ᵏ", gp_pc(r.ev));
    SIM(1);
    CALC("%s × %s", I_(n), Q_(p)); row(R + 2, "esp", "Nombre moyen de succès", "E = n × p", Q_(r.E));
    CALC("√(%s × %s × %s)", I_(n), Q_(p), Q_(1 - p)); row(R + 3, "ect", "Écart-type", "σ = √(n p (1 − p))", N_(r.s));
    CALC("1 − %s%s", Q_(1 - p), supn(n)); row(R + 4, "moi", "Au moins un succès", "1 − (1 − p)ⁿ", gp_pc(1 - pow(1 - p, n)));
    return 5;
  }
  if (y->sc == GB_URN) {
    double R_ = v[BK_R], B_ = v[BK_B], t = v[BK_T], kr = v[BK_KR], N = r.N;
    snprintf(NOM, NOMSZ, "P(rouges %s %s)", e, I_(kr));
    if (y->ev != 0) CALC("somme des barres rouges"); else if (y->re) CALC("p = %s/%s", I_(R_), I_(N));
    else CALC("%s × %s / %s", gp_ntg(gb_CB(R_, kr)), gp_ntg(gb_CB(B_, t - kr)), gp_ntg(gb_CB(N, t)));
    row(R + 0, "evt", NOM, y->re ? "P = C(t, k) pᵏ (1 − p)ᵗ⁻ᵏ, p = R / N" : "P = C(R, k) × C(B, t − k) / C(N, t)", gp_pc(r.ev));
    SIM(1);
    CALC("%s / %s", I_(R_), I_(N)); row(R + 2, "un", "Première boule rouge", "p = R / N", gp_pc(R_ / N));
    CALC("%s × %s / %s", I_(t), I_(R_), I_(N)); row(R + 3, "esp", "Nombre moyen de rouges", "E = t × R / N", N_(r.E));
    CALC("1 − %s", gp_pc(r.P[0])); row(R + 4, "moi", "Au moins une rouge", "1 − P(aucune rouge)", gp_pc(1 - r.P[0]));
    return 5;
  }
  if (y->sc == GB_ARB) {
    CALC("%s / %s", Q_(r.L[0]), Q_(r.B)); row(R + 0, "bay", "P(A) sachant B (Bayes)", "P(A|B) = P(A∩B) / P(B)", r.B != 0 ? gp_pc(r.AB) : "—");
    CALC("%s + %s", Q_(r.L[0]), Q_(r.L[2])); row(R + 1, "tot", "P(B), probabilités totales", "P(B) = P(A) P(B|A) + P(Ā) P(B|Ā)", gp_pc(r.B));
    CALC("%s × %s", Q_(v[BK_PA]), Q_(v[BK_PB])); row(R + 2, "int", "P(A et B)", "P(A∩B) = P(A) × P(B|A)", gp_pc(r.L[0]));
    CALC("%s / %s", Q_(r.L[1]), Q_(1 - r.B)); row(R + 3, "non", "P(A) sachant non B", "P(A|B̄) = P(A∩B̄) / P(B̄)", r.B < 1 ? gp_pc(r.An) : "—");
    SIM(4);
    return 5;
  }
  if (y->sc == GB_NOR) {
    char za[64], zb[64]; strcpy(za, N_(r.za)); gp_minus(za); strcpy(zb, N_(r.zb)); gp_minus(zb);
    { const char *a = Q_(v[BK_A]), *z = Q_(v[BK_Z]); snprintf(NOM, NOMSZ, "P(%s ≤ X ≤ %s)", a, z); }
    CALC("Φ(%s) − Φ(%s) = %s − %s", zb, za, Q_(r.fb), Q_(r.fa)); row(R + 0, "evt", NOM, "P = Φ((b − μ)/σ) − Φ((a − μ)/σ)", gp_pc(r.ev));
    SIM(1);
    { char *n2 = gp_xbuf() + 664; snprintf(n2, 64, "P(X > %s)", Q_(v[BK_Z])); CALC("1 − %s", Q_(r.fb)); row(R + 2, "sup", n2, "1 − Φ((b − μ)/σ)", gp_pc(1 - r.fb)); }
    { char *n3 = gp_xbuf() + 728; snprintf(n3, 64, "P(X < %s)", Q_(v[BK_A])); CALC("%s écarts-types de la moyenne", za); row(R + 3, "inf", n3, "Φ((a − μ)/σ)", gp_pc(r.fa)); }
    CALC("95 %% des valeurs entre %s et %s", Q_(v[BK_MU] - 2 * v[BK_SG]), Q_(v[BK_MU] + 2 * v[BK_SG])); row(R + 4, "r68", "Règle 68 – 95 – 99,7", "μ ± σ,  μ ± 2σ,  μ ± 3σ", "95 %");
    return 5;
  }
  if (y->sc == GB_COF) {
    int a = gb_alen(y->al); double lg = v[BK_LG], es = v[BK_ES], vs = v[BK_VS];
    { const char *x = BIG(es); snprintf(NOM, NOMSZ, "Ouvrir en %s essai%s", x, pl(es)); }
    CALC("%s / %s ; %s", BIG(es), gp_ntg(r.C), ch(r.ev)); row(R + 0, "evt", NOM, "P = k / N, en testant des codes différents", gp_pc(r.ev));
    if (y->nr) CALC("%d! / %s!", a, I_(a - lg)); else CALC("%d%s : %d caractères, longueur %s", a, supn(lg), a, I_(lg));
    row(R + 1, "tot", "Nombre de codes possibles", y->nr ? "N = a! / (a − L)!, sans répétition" : "N = aᴸ", gp_ntg(r.C));
    CALC("à %s essai%s par seconde, sans blocage ; en moyenne la moitié : %s", SCI(vs), pl(vs), gp_dur(r.T / 2)); row(R + 2, "tem", "Temps pour tout essayer", "t = N / v", gp_dur(r.T));
    CALC("en testant les codes un par un, sans blocage"); row(R + 3, "moy", "Nombre moyen d'essais", "(N + 1) / 2", gp_ntg((r.C + 1) / 2));
    CALC("si on peut retester deux fois le même code"); row(R + 4, "al2", "Essais au hasard, avec oublis", "P = 1 − (1 − 1/N)ᵏ", gp_pc(r.al));
    CALC("chaque bit de plus double le travail"); snprintf(vv, sizeof vv, "%s bits", N_(r.H)); row(R + 5, "bit", "Force du code", "log₂ N", vv);
    SIM(6);
    return 7;
  }
  double no = v[BK_NO], kc = v[BK_KC];
  CALC("%s! / (%s! × %s!)", I_(no), I_(kc), I_(no - kc)); row(R + 0, "com", "Combinaisons (sans ordre)", "C(n, k) = n! / (k! (n − k)!)", gp_ntg(r.C));
  CALC("%s! / %s!", I_(no), I_(no - kc)); row(R + 1, "arr", "Arrangements (avec ordre)", "A(n, k) = n! / (n − k)!", gp_ntg(r.A));
  CALC("%s! = 1 × 2 × … × %s", I_(no), I_(no)); row(R + 2, "per", "Permutations des n objets", "n!", gp_ntg(gb_fac(no)));
  CALC("%s%s", I_(no), supn(kc)); row(R + 3, "rep", "Avec remise et ordre", "nᵏ", gp_ntg(pow(no, kc)));
  CALC("1 / %s", gp_ntg(r.C)); row(R + 4, "pro", "Deviner la bonne combinaison", "1 / C(n, k)", gp_pc(1 / r.C));
  return 5;
#undef CALC
#undef SIM
}
static void sumT(const gprob *y, const gpr *r)
{
  if (y->ev == 0) return;
  int ks[41], nk = 0, os[41], no = 0;
  for (int i = 0; i < r->np; i++) { if (gb_hit(y, i + r->o, r->k)) ks[nk++] = i + r->o; else os[no++] = i + r->o; }
  char m[700]; sbuf b; sb0(&b, m, sizeof m);
  if (nk <= 6) { for (int i = 0; i < nk; i++) { if (i) sa(&b, "   +   "); sf(&b, "P(%d) = %s", ks[i], gp_pc(r->P[ks[i] - r->o])); } st("On additionne les cas", "%s", m); }
  else if (no <= 4) { sa(&b, "P = 1 − ("); for (int i = 0; i < no; i++) { if (i) sa(&b, " + "); sa(&b, gp_pc(r->P[os[i] - r->o])); } sa(&b, ")"); st("Événement contraire", "%s", m); }
  else st("On additionne les cas", "de %d à %d : %d valeurs", ks[0], ks[nk - 1], nk);
}
int geo_steps_b(const gprob *y, char *o, size_t sz)
{
  gpr r; geo_prb(y, &r); const double *v = y->v; const char *e = evs(y); char t[160]; sb0(&SO, o, sz);
  if (y->sc == GB_DES) {
    double nd = v[BK_ND], s = v[BK_S];
    st("Expérience", "on lance %s dé%s équilibré%s et on fait la somme", I_(nd), pl(nd), pl(nd));
    st("Cas possibles", "6%s = %s, tous aussi probables", supn(nd), BIG(r.tot));
    if (y->ev == 0) {
      char l[120] = ""; if (nd == 2) { strcpy(l, " : "); int f = 1; for (int i = 1; i <= 6; i++) if (s - i >= 1 && s - i <= 6) { snprintf(l + strlen(l), sizeof l - strlen(l), "%s%d+%d", f ? "" : ", ", i, (int)s - i); f = 0; } }
      st("Cas favorables", "%s façons d'obtenir %s%s", BIG(r.w[(int)(s - nd)]), I_(s), l);
    } else st("Cas favorables", "%s façons d'obtenir une somme %s %s", BIG(gp_round(r.ev * r.tot)), e, I_(s));
    st("Résultat", "P = %s / %s = %s", BIG(gp_round(r.ev * r.tot)), BIG(r.tot), gp_pc(r.ev));
  }
  if (y->sc == GB_PIE) {
    double n = v[BK_N], p = v[BK_P], k = v[BK_K], u = pow(p, k) * pow(1 - p, n - k);
    st("Expérience", "%s lancers indépendants, succès avec p = %s", I_(n), Q_(p));
    st("Loi binomiale", "X = nombre de succès. Les lancers sont indépendants et p ne change pas.");
    st("Choisir la place des succès", "C(%s, %s) = %s façons de placer %s succès", I_(n), I_(k), gp_ntg(gb_CB(n, k)), I_(k));
    st("Probabilité d'une façon", "%s%s × %s%s = %s", Q_(p), supn(k), Q_(1 - p), supn(n - k), SCI(u));
    snprintf(t, sizeof t, "Pour X = %s", I_(k)); st(t, "%s × %s = %s", gp_ntg(gb_CB(n, k)), SCI(u), gp_pc(r.P[(int)k]));
    sumT(y, &r);
    st("Résultat", "P(X %s %s) = %s", e, I_(k), gp_pc(r.ev));
  }
  if (y->sc == GB_URN) {
    double R_ = v[BK_R], B_ = v[BK_B], tt = v[BK_T], kr = v[BK_KR];
    st("Expérience", "%s rouges et %s bleues, %s tirage%s %s remise", I_(R_), I_(B_), I_(tt), pl(tt), y->re ? "avec" : "sans");
    if (y->re) {
      st("Avec remise", "chaque tirage a la même probabilité p = %s/%s : loi binomiale", I_(R_), I_(r.N));
      snprintf(t, sizeof t, "Pour k = %s", I_(kr)); st(t, "C(%s, %s) × p%s × (1 − p)%s = %s", I_(tt), I_(kr), supn(kr), supn(tt - kr), gp_pc(r.P[(int)kr]));
    } else {
      st("Sans remise", "l'urne change à chaque tirage : on compte les combinaisons");
      st("Cas possibles", "C(%s, %s) = %s", I_(r.N), I_(tt), gp_ntg(gb_CB(r.N, tt)));
      snprintf(t, sizeof t, "Cas favorables pour k = %s", I_(kr));
      st(t, "C(%s, %s) × C(%s, %s) = %s", I_(R_), I_(kr), I_(B_), I_(tt - kr), gp_ntg(gb_CB(R_, kr) * gb_CB(B_, tt - kr)));
    }
    sumT(y, &r);
    st("Résultat", "P(rouges %s %s) = %s", e, I_(kr), gp_pc(r.ev));
  }
  if (y->sc == GB_ARB) {
    st("Arbre", "on multiplie le long d'un chemin, on additionne les chemins");
    st("Chemin A puis B", "%s × %s = %s", Q_(v[BK_PA]), Q_(v[BK_PB]), Q_(r.L[0]));
    st("Chemin non A puis B", "%s × %s = %s", Q_(1 - v[BK_PA]), Q_(v[BK_PC]), Q_(r.L[2]));
    st("Probabilité totale de B", "%s + %s = %s", Q_(r.L[0]), Q_(r.L[2]), Q_(r.B));
    if (r.B != 0) { st("Formule de Bayes", "P(A|B) = %s / %s", Q_(r.L[0]), Q_(r.B)); st("Sur 1 000 cas", "environ %s fois B, dont %s avec A", N_(r.B * 1000), N_(r.L[0] * 1000)); }
    if (r.B != 0) st("Résultat", "P(A sachant B) = %s", gp_pc(r.AB)); else st("Résultat", "B est impossible");
    if (fabs(v[BK_PB] - v[BK_PC]) < 1e-9) st("Remarque", "P(B) est la même avec ou sans A : A et B sont indépendants");
  }
  if (y->sc == GB_NOR) {
    char mu[80], za[64], zb[64]; if (v[BK_MU] < 0) snprintf(mu, sizeof mu, "(%s)", Q_(v[BK_MU])); else strcpy(mu, Q_(v[BK_MU]));
    strcpy(za, N_(r.za)); gp_minus(za); strcpy(zb, N_(r.zb)); gp_minus(zb);
    st("Loi normale", "moyenne μ = %s, écart-type σ = %s", Q_(v[BK_MU]), Q_(v[BK_SG]));
    st("On centre et on réduit", "z = (x − μ) / σ : nombre d'écarts-types jusqu'à la moyenne");
    st("Pour b", "z = (%s − %s) / %s = %s   ⇒   Φ = %s", Q_(v[BK_Z]), mu, Q_(v[BK_SG]), zb, Q_(r.fb));
    st("Pour a", "z = (%s − %s) / %s = %s   ⇒   Φ = %s", Q_(v[BK_A]), mu, Q_(v[BK_SG]), za, Q_(r.fa));
    st("Résultat", "%s − %s = %s", Q_(r.fb), Q_(r.fa), gp_pc(r.ev));
  }
  if (y->sc == GB_DEN) {
    double no = v[BK_NO], kc = v[BK_KC];
    st("Question", "choisir %s objet%s parmi %s", I_(kc), pl(kc), I_(no));
    if (kc != 0) { char l[200] = ""; for (int i = 0; i < kc; i++) snprintf(l + strlen(l), sizeof l - strlen(l), "%s%d", i ? " × " : "", (int)no - i); st("Avec ordre", "%s = %s", l, gp_ntg(r.A)); }
    else st("Avec ordre", "1 seule façon : ne rien prendre");
    st("Enlever l'ordre", "chaque groupe est compté %s! = %s fois : on divise", I_(kc), gp_ntg(gb_fac(kc)));
    st("Résultat", "C(%s, %s) = %s / %s = %s", I_(no), I_(kc), gp_ntg(r.A), gp_ntg(gb_fac(kc)), gp_ntg(r.C));
  }
  if (y->sc == GB_COF) {
    int m = gb_alen(y->al), lg = (int)v[BK_LG]; double es = v[BK_ES]; char l[200] = "";
    st("Le coffre", "un code de %d caractère%s, pris au hasard dans %d caractères possibles", lg, pl(lg), m);
    if (y->nr) { for (int i = 0; i < lg; i++) snprintf(l + strlen(l), sizeof l - strlen(l), "%s%d", i ? " × " : "", m - i); st("Compter les codes", "sans répétition : %s = %s", l, gp_ntg(r.C)); }
    else {
      if (lg <= 4) for (int i = 0; i < lg; i++) snprintf(l + strlen(l), sizeof l - strlen(l), "%s%d", i ? " × " : "", m); else snprintf(l, sizeof l, "%d%s", m, supn(lg));
      st("Compter les codes", "%d choix pour chaque place : %s = %s", m, l, gp_ntg(r.C));
    }
    st("Un seul essai", "1 / %s = %s", gp_ntg(r.C), gp_pc(1 / r.C));
    { const char *x = BIG(es); snprintf(t, sizeof t, "Avec %s essai%s différent%s", x, pl(es), pl(es)); } st(t, "%s / %s = %s", BIG(es), gp_ntg(r.C), gp_pc(r.ev));
    if (y->nr && lg >= m) st("Un caractère de plus", "impossible sans répétition"); else st("Un caractère de plus", "il y aurait %d fois plus de codes", y->nr ? m - lg : m);
    st("Temps sans blocage", "%s / %s = %s pour tout essayer", gp_ntg(r.C), SCI(v[BK_VS]), gp_dur(r.T));
    st("Résultat", "%s de chances d'ouvrir en %s essai%s", gp_pc(r.ev), BIG(es), pl(es));
    st("Attention", "ce calcul suppose un code au hasard. 1234, 0000 ou une année de naissance sont essayés en premier : leur vraie sécurité est bien plus faible");
  }
  return (int)SO.k;
}
void gb_move(gprob *y, int k, double f)              /* moveB() : f = position sur la barre, 0..1 */
{
  double a, b, s; gb_bl(y, k, &a, &b, &s); f = dmax(0, dmin(1, f));
  if (GB_P[k].lg) { double v = a * pow(b / a, f); y->v[k] = dmax(a, dmin(b, geo_prec(v, 2))); if (s == 1) y->v[k] = gp_round(y->v[k]); gb_fix(y); return; }
  y->v[k] = gp_fixed(gp_round((a + (b - a) * f) / s) * s, 4); y->v[k] = dmax(a, dmin(b, y->v[k])); gb_fix(y);
}
void gb_nud(gprob *y, int k, int x)                  /* nudB() */
{
  double a, b, s; gb_bl(y, k, &a, &b, &s);
  if (GB_P[k].lg) { double v = y->v[k], u = dmax(s, pow(10, floor(log10(v) + (x < 0 ? -1e-9 : 1e-9)) - 1)); y->v[k] = dmax(a, dmin(b, geo_prec(v + x * u, 8))); gb_fix(y); return; }
  y->v[k] = dmax(a, dmin(b, gp_fixed(y->v[k] + x * s, 4))); gb_fix(y);
}
double gb_fr(const gprob *y, int k)                  /* position du curseur, 0..1 */
{
  double a, b, s; gb_bl(y, k, &a, &b, &s);
  if (GB_P[k].lg) return b > a ? dmax(0, dmin(1, log(y->v[k] / a) / log(b / a))) : 1;
  return dmax(0, dmin(1, (y->v[k] - a) / (b - a != 0 ? b - a : 1)));
}
