/* STM32 Studio — appli « geo » : calculs des onglets Piston et Électricité.
 * Copie fidèle de Cercle_et_triangles.html (F.p, elec(), F.e, panE) ; mêmes textes UTF-8. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "geo_phy.h"

static const double PI = GEO_PI;
static void cpy(char *o, size_t sz, const char *s) { size_t n = strlen(s); if (n >= sz) n = sz - 1; memcpy(o, s, n); o[n] = 0; }
static double dmax(double a, double b) { return a > b ? a : b; }

/* ---------------------------------------------------------------- nombres (tampons tournants) */
/* tampons dans la zone donnée par gp_bufs (SDRAM sur la carte : la RAM interne est pleine) */
static char (*NB)[64], *T1, *T2; static int nbk;
void gp_bufs(void *p) { NB = p; T1 = (char *)p + 24 * 64; T2 = T1 + 400; }
static char *nb(void) { nbk = (nbk + 1) % 24; return NB[nbk]; }
double gp_round(double x) { double r = floor(x); if (x - r >= .5) r += 1; return r; }   /* Math.round */
const char *gp_n(double x) { char *o = nb(); geo_n(o, x); return o; }
const char *gp_n4(double x) { char *o = nb(); geo_n4(o, x); return o; }
const char *gp_nf(double x) { char *o = nb(); geo_fmt(o, x, 2); return o; }
const char *gp_big(double v) { return gp_nf(v >= 1000 ? gp_round(v) : v >= 100 ? gp_round(v * 10) / 10 : v); }
static const char *SUPD[10] = {"⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷", "⁸", "⁹"};
static void sup(char *o, int k)                     /* sup() : exposant en caractères Unicode */
{
  char t[12]; int n = 0; unsigned a = (unsigned)(k < 0 ? -k : k);
  *o = 0; if (k < 0) strcat(o, "⁻");
  do { t[n++] = (char)(a % 10u); a /= 10u; } while (a);
  while (n) strcat(o, SUPD[(int)t[--n]]);
}
static void minus1(char *s)                         /* .replace('-', '−') : le premier seulement */
{
  char *p = strchr(s, '-'); if (!p) return;
  memmove(p + 3, p + 1, strlen(p + 1) + 1); memcpy(p, "−", 3);
}
const char *gp_sci(double v)
{
  char *o = nb();
  if (!isfinite(v)) { strcpy(o, "—"); return o; }
  double a = fabs(v);
  if (a != 0 && (a >= 1e6 || a < 1e-3)) {
    int e = (int)floor(log10(a)); double m = geo_prec(v / pow(10, e), 3);
    if (fabs(m) >= 10) { m /= 10; e++; }
    char f[40], s[24], t[80]; geo_f4(f, m); sup(s, e); snprintf(t, sizeof t, "%s × 10%s", f, s); minus1(t); cpy(o, 64, t); return o;
  }
  if (a != 0 && a < 1) geo_sig(o, v, 3); else strcpy(o, gp_big(geo_prec(v, 5)));
  minus1(o); return o;
}

/* ---------------------------------------------------------------- lignes */
static grow *row(grow *R, const char *id, const char *nom, const char *f, const char *calc, const char *v)
{
  R->id = id; R->nom = nom;
  cpy(R->f, sizeof R->f, f); cpy(R->calc, sizeof R->calc, calc); cpy(R->v, sizeof R->v, v);
  return R;
}

/* pour geo_fp.c */
char *gp_nb(void) { return nb(); }
char *gp_xbuf(void) { return T2 + 400; }
void gp_sup(char *o, int k) { sup(o, k); }
void gp_minus(char *s) { minus1(s); }
void gp_row(grow *R, const char *id, const char *nom, const char *f, const char *calc, const char *v) { row(R, id, nom, f, calc, v); }

/* ================================================================ Piston */
double gp_Ap(const gpis *y) { return PI * y->D * y->D / 400; }
double gp_Aa(const gpis *y) { return PI * (y->D * y->D - y->d * y->d) / 400; }
static double FN_(const gpis *y, double A) { return y->P * 10 * A * y->r / 100; }   /* 1 bar = 10 N/cm² */
double gp_kgf(const gpis *y, double A) { return FN_(y, A) / GP_G9; }
double gp_aAct(const gpis *y) { return y->dir > 0 ? gp_Ap(y) : gp_Aa(y); }
const char *gp_kg(double v) { char t[64]; snprintf(t, 64, "%s kg", gp_big(v)); return strcpy(nb(), t); }
static const char *pf(const gpis *y, double A)
{
  const char *a = gp_n(y->P), *b = gp_n(A), *c = gp_n(y->r), *d = gp_big(FN_(y, A)); char t[64];
  snprintf(t, 64, "%s × 1,02 × %s × %s %% , soit %s N", a, b, c, d); return strcpy(nb(), t);
}
int geo_rows_p(const gpis *y, grow *R)
{
  double A = gp_Ap(y), B = gp_Aa(y), LA = A * y->c / 1e4, LB = B * y->c / 1e4, vA = y->q * 1000 / 60 / A, vB = y->q * 1000 / 60 / B;
  char v[64];
  row(R + 0, "push", "Force en poussant", "F (kg) = P (bar) × 1,02 × A (cm²) × rendement", pf(y, A), gp_kg(gp_kgf(y, A)));
  row(R + 1, "pull", "Force en tirant", "F (kg) = P (bar) × 1,02 × A′ (cm²) × rendement", y->d != 0 ? pf(y, B) : "pas de tige : même surface des deux côtés", gp_kg(gp_kgf(y, B)));
  snprintf(T1, 400, "π × %s² / 4, avec D en cm", gp_n(y->D / 10)); snprintf(v, sizeof v, "%s cm²", gp_n(A));
  row(R + 2, "surf", "Surface du piston", "A = π × D² / 4", T1, v);
  snprintf(T1, 400, "π × (%s² − %s²) / 4", gp_n(y->D / 10), gp_n(y->d / 10)); snprintf(v, sizeof v, "%s cm²", gp_n(B));
  row(R + 3, "ann", "Surface côté tige", "A′ = π × (D² − d²) / 4", T1, v);
  snprintf(T1, 400, "%s MPa, %s psi", gp_n(y->P / 10), gp_big(y->P * 14.5038)); snprintf(v, sizeof v, "%s kg/cm²", gp_n(y->P * 1.0197162));
  row(R + 4, "pres", "Pression, autres unités", "1 bar = 1,02 kg/cm² = 0,1 MPa = 14,5 psi", T1, v);
  snprintf(T1, 400, "sortie %s L, rentrée %s L", gp_n(LA), gp_n(LB)); snprintf(v, sizeof v, "%s L", gp_n(LA));
  row(R + 5, "vol", "Volume pour une course", "V = A × course", T1, v);
  snprintf(T1, 400, "%s L/min ; sortie en %s s, rentrée en %s s", gp_n(y->q), gp_n(y->c / 10 / vA), gp_n(y->c / 10 / vB)); snprintf(v, sizeof v, "%s cm/s", gp_n(vA));
  row(R + 6, "vit", "Vitesse de sortie", "v = débit / A", T1, v);
  return 7;
}
const char *gp_force(gpis *y, double v)
{
  static char m[160];
  if (!(v > 0)) return "Entrez une force supérieure à 0 kg.";
  if (y->m == 0) {
    double P = v * GP_G9 / (10 * gp_aAct(y) * y->r / 100);
    if (P > 1500 || P < .1) { snprintf(m, sizeof m, "Il faudrait %s bar : hors limites. Changez le diamètre du piston.", gp_n(P)); return m; }
    y->P = P;
  } else {
    double A = v * GP_G9 / (10 * y->P * y->r / 100), D = sqrt(A * 400 / PI + (y->dir < 0 ? y->d * y->d : 0));
    if (D > 1000 || D < 5) { snprintf(m, sizeof m, "Il faudrait un piston de %s mm : hors limites. Changez la pression.", gp_n(D)); return m; }
    if (D <= y->d) { snprintf(m, sizeof m, "Un piston de %s mm suffirait, mais la tige fait %s mm. Réduisez la tige.", gp_n(D), gp_n(y->d)); return m; }
    y->D = D;
  }
  return NULL;
}

/* ================================================================ Électricité */
static const double SEC[15] = {1.5, 2.5, 4, 6, 10, 16, 25, 35, 50, 70, 95, 120, 150, 185, 240};
/* Iz (A), CEI 60364-5-52, 30 °C : [métal Cu/Al][pose B2/C][isolant PVC/XLPE][2 ou 3 conducteurs chargés] */
static const double IZ[2][2][2][2][15] = {
 {{{{16.5,23,30,38,52,69,90,111,133,168,201,232,258,294,344},{15,20,27,34,46,62,80,99,118,149,179,206,225,255,297}},
   {{22,30,40,51,69,91,119,146,175,221,265,305,334,384,459},{19.5,26,35,44,60,80,105,128,154,194,233,268,300,340,398}}},
  {{{19.5,27,36,46,63,85,112,138,168,213,258,299,344,392,461},{17.5,24,32,41,57,76,96,119,144,184,223,259,299,341,403}},
   {{24,33,45,58,80,107,138,171,209,269,328,382,441,506,599},{22,30,40,52,71,96,119,147,179,229,278,322,371,424,500}}}},
 {{{{0,0,0,0,0,54,71,86,104,131,157,181,201,230,269},{0,0,0,0,0,48,62,77,92,116,139,160,176,199,232}},
   {{0,0,0,0,0,72,94,115,138,175,210,242,261,300,358},{0,0,0,0,0,64,84,103,124,156,188,216,240,272,318}}},
  {{{0,0,0,0,0,66,83,103,125,160,195,226,261,298,352},{0,0,0,0,0,59,73,90,110,140,170,197,227,259,305}},
   {{0,0,0,0,0,84,101,126,154,198,241,280,324,371,439},{0,0,0,0,0,76,90,112,136,174,211,245,283,323,382}}}}};
const double GE_PKW[29] = {.12,.18,.25,.37,.55,.75,1.1,1.5,2.2,3,4,5.5,7.5,11,15,18.5,22,30,37,45,55,75,90,110,132,160,200,250,315};
static const double CAL[22] = {1,2,4,6,10,16,20,25,32,40,50,63,80,100,125,160,200,250,315,400,500,630};
static const double AC3[19] = {9,12,18,25,32,40,50,65,80,95,115,150,185,225,265,330,400,500,630};
static const double AC1[16] = {25,32,40,50,60,80,100,125,160,200,250,315,400,500,630,800};
static double KG(int g) { return g == 1 ? 1 : g == 2 ? .8 : g == 3 ? .7 : g == 4 ? .65 : g == 6 ? .55 : .5; }
static const double TYP[15][3] = {{.12,60,.63},{.37,73,.70},{.75,82.5,.75},{1.5,85.3,.79},{2.2,86.7,.81},{4,88.6,.82},{7.5,90.4,.84},{11,91.4,.85},{15,92.1,.86},{22,93,.86},{37,93.9,.87},{75,95,.87},{132,95.6,.88},{200,96,.88},{400,96,.88}};
static const double VT[13][2] = {{.18,1.1},{.37,2.1},{.55,2.8},{.75,3.6},{1.1,5},{1.5,6.5},{2.2,8.7},{3,11.1},{4,13.7},{5.5,20.7},{7.5,26.5},{11,36.6},{15,47.3}};
static const double VM[7][2] = {{.18,3.4},{.37,6},{.55,7.9},{.75,10.1},{1.1,13.8},{1.5,17.8},{2.2,24}};
static double up(const double *L, int n, double v) { for (int i = 0; i < n; i++) if (L[i] >= v - 1e-9) return L[i]; return 0; }   /* 0 = undefined */
#define UP(L, v) up(L, (int)(sizeof L / sizeof L[0]), v)
static int isV(const gelec *y) { return y->ty != GE_RE && y->st == GE_VAR; }
static int mph(const gelec *y) { return isV(y) ? 3 : y->ph; }                    /* mot3(y).ph */
static double B3(int ph) { return ph == 3 ? sqrt(3) : 1; }

void geo_typ(const gelec *y, double P, double *eta, double *cos_)   /* typ(P, mot3(y)) */
{
  int ph = mph(y);
  if (y->ty == GE_RE) { *eta = 100; *cos_ = 1; return; }
  if (ph == 1 && y->ty == GE_AS) { *eta = P < .5 ? 62 : 72; *cos_ = .92; return; }
  int i = 0; while (i < 15 && !(TYP[i][0] >= P)) i++; if (i >= 15) i = 14;
  const double *b = TYP[i], *a = TYP[i > 0 ? i - 1 : 0]; double t = a == b ? 0 : dmax(0, log(P / a[0]) / log(b[0] / a[0]));
  *eta = gp_round((a[1] + (b[1] - a[1]) * t) * 10) / 10;
  *cos_ = y->ty == GE_SY ? .9 : gp_round((a[2] + (b[2] - a[2]) * t) * 100) / 100;
}
static double inVar(double P, const gelec *y)
{
  const double (*L)[2] = y->ph == 3 ? VT : VM; int n = y->ph == 3 ? 13 : 7, i = 0; double v;
  while (i < n && !(L[i][0] >= P - 1e-9)) i++;
  if (i >= n) v = y->ph == 3 ? dmax(L[n - 1][1], 1.9 * P) : L[n - 1][1] / L[n - 1][0] * P;
  else if (!i) v = L[0][1] * dmax(.4, P / L[0][0]);
  else v = L[i - 1][1] + (L[i][1] - L[i - 1][1]) * (P - L[i - 1][0]) / (L[i][0] - L[i - 1][0]);
  return v * ((y->ph == 3 ? 400 : 230) / y->U);
}
static double kT_, kG_, ro_;
static double du(const gelec *y, int ph, double len, double s, double i, double c, double z)
{
  return (ph == 3 ? sqrt(3) : 2) * (ro_ * len / s * c + 8e-5 * len * z) * i / y->U * 100;
}
static void pick(const gelec *y, gcab *k, int ph, double len, double i, double c, double z, double cal, double lim)
{
  const double *iz = IZ[y->mat][y->po][y->iso][ph == 3 ? 1 : 0];
  k->jI = -1; k->j = -1;
  for (int j = 0; j < 15; j++) if (iz[j] != 0 && iz[j] * kT_ * kG_ >= cal) { if (k->jI < 0) k->jI = j; if (k->j < 0 && du(y, ph, len, SEC[j], i, c, z) <= lim) k->j = j; }
  double s = k->j < 0 ? 0 : SEC[k->j], pe = s <= 16 ? s : s <= 35 ? 16 : s / 2; int nbc = ph == 3 ? 3 : 2;
  k->s = s; k->iz = k->j < 0 ? 0 : iz[k->j]; k->Iz = k->j < 0 ? 0 : iz[k->j] * kT_ * kG_; k->du = s != 0 ? du(y, ph, len, s, i, c, z) : 0;
  if (s == 0) strcpy(k->cab, "—");
  else if (s <= 16) snprintf(k->cab, sizeof k->cab, "%dG%s", nbc + 1, gp_n(s));
  else snprintf(k->cab, sizeof k->cab, "%d×%s + PE %s", nbc, gp_n(s), gp_n(UP(SEC, pe)));
}
void geo_elec(gelec *y, gel *e)
{
  int ph = mph(y);
  if (y->au) geo_typ(y, y->P, &y->eta, &y->cos);
  memset(e, 0, sizeof *e);
  e->mot = y->ty != GE_RE; e->st = e->mot ? (y->st == GE_YD && y->ph == 1 ? GE_DIR : y->st) : -1; e->vf = e->st == GE_VAR;
  e->Pa = y->P / (y->eta / 100); e->I = e->Pa * 1e3 / (B3(ph) * y->U * y->cos);
  double sn = sqrt(dmax(0, 1 - y->cos * y->cos));
  if (y->iea) y->ie = gp_round(inVar(y->P, y) * 100) / 100;
  e->Is = e->vf ? y->ie : e->I; e->In = UP(CAL, e->Is);
  double Tm = y->iso == 0 ? 70 : 90; kT_ = sqrt((Tm - y->T) / (Tm - 30)); kG_ = KG(y->gr); ro_ = y->mat == 0 ? .0225 : .036;
  e->kT = kT_; e->kG = kG_;
  if (e->vf) pick(y, &e->fd, y->ph, y->la, y->ie, .95, .31, e->In != 0 ? e->In : 1e9, y->dv / 2);
  pick(y, &e->K, ph, y->L, e->I, y->cos, sn, e->vf ? e->I : e->In != 0 ? e->In : 1e9, e->vf ? y->dv - e->fd.du : y->dv);
  e->kd = e->st == GE_DIR ? 7 : e->st == GE_YD ? 7.0 / 3 : e->vf ? 1.5 : 1; e->Id = e->I * e->kd;
  e->ns = 60 * y->f / y->pp; e->nr = e->ns * (y->ty == GE_AS ? 1 - y->g / 100 : 1);
  double t1 = sn / y->cos, t2 = sqrt(1 - y->cv * y->cv) / y->cv;
  e->Q = e->Pa * dmax(0, t1 - t2); e->C = e->Q * 1e9 / ((y->ph == 3 ? 3 : 1) * 2 * PI * y->f * y->U * y->U);
  e->dd = e->K.s != 0 ? du(y, ph, y->L, e->K.s, e->Id, e->mot && !e->vf ? .35 : y->cos, e->mot && !e->vf ? .94 : sn) : 0;
  e->T = 9550 * y->P / e->nr; e->I2 = e->Pa * 1e3 / (B3(ph) * y->U * dmax(y->cos, y->cv)); e->Q1 = e->Pa * t1;
}
const char *gp_A1(double v) { char t[64]; double k = v < 10 ? 100 : 10; snprintf(t, 64, "%s A", gp_big(gp_round(v * k) / k)); return strcpy(nb(), t); }
static const char *u1(double v) { double k = v < 10 ? 10 : 1; return gp_nf(gp_round(v * k) / k); }
static const char *istr(double v) { char *o = nb(); geo_fmt(o, v, 0); char *p; while ((p = strchr(o, ' '))) memmove(p, p + 1, strlen(p)); return o; }   /* String(entier) */

int geo_rows_e(gelec *y, grow *R)
{
  gel e; geo_elec(y, &e); int ph = mph(y); const char *r3 = ph == 3 ? "√3 × " : "", *dash = "—";
  double k = UP(AC3, e.I), k58 = UP(AC3, e.I * .58), k33 = UP(AC3, e.I / 3), k1 = UP(AC1, e.Is);
  char c0[64], c1[300], p0[64], p1[300], r0[64], r1[300], q0[64], q1[400], m0[64], m1[300], v[64];
  /* contacteur */
  if (!e.mot) { if (k1 != 0) snprintf(c0, 64, "AC-1 %s A", istr(k1)); else strcpy(c0, "> 800 A"); snprintf(c1, 300, "charge résistive : catégorie AC-1, calibre ≥ %s", gp_A1(e.I)); }
  else if (e.st == GE_YD) { if (k58 != 0) snprintf(c0, 64, "2×%s + %s A", istr(k58), k33 != 0 ? istr(k33) : "undefined"); else strcpy(c0, "> 630 A");
    snprintf(c1, 300, "AC-3 : ligne et triangle ≥ 0,58 × I = %s, étoile ≥ I / 3 = %s", gp_A1(e.I * .58), gp_A1(e.I / 3)); }
  else if (e.st == GE_VAR) { if (k1 != 0) snprintf(c0, 64, "AC-1 %s A", istr(k1)); else strcpy(c0, "> 800 A"); snprintf(c1, 300, "avant le variateur, calibre ≥ %s ; jamais entre lui et le moteur en marche", gp_A1(e.Is)); }
  else { if (k != 0) snprintf(c0, 64, "AC-3 %s A", istr(k)); else strcpy(c0, "> 630 A"); snprintf(c1, 300, "démarrage direct : catégorie AC-3, calibre ≥ %s", gp_A1(e.I)); }
  /* disjoncteur */
  if (e.In == 0) { strcpy(p0, "> 630 A"); strcpy(p1, "hors tableau : étude nécessaire"); }
  else if (!e.mot) { snprintf(p0, 64, "C %s A", istr(e.In)); snprintf(p1, 300, "disjoncteur %s courbe C, calibre ≥ %s", y->ph == 3 ? "tripolaire" : "bipolaire", gp_A1(e.I)); }
  else if (e.st == GE_VAR) { snprintf(p0, 64, "C %s A", istr(e.In)); snprintf(p1, 300, "calibre ≥ courant d'entrée %s, pas le courant moteur ; la notice du variateur passe avant", gp_A1(e.Is)); }
  else { snprintf(p0, 64, "D %s A", istr(e.In)); snprintf(p1, 300, "courbe D ou fusibles aM %s A avec relais thermique ; ou disjoncteur-moteur réglé à %s", istr(e.In), gp_A1(e.I)); }
  /* relais */
  if (!e.mot) { strcpy(r0, dash); strcpy(r1, "pas de moteur à protéger"); }
  else if (e.st == GE_VAR) { strcpy(r0, gp_A1(e.I)); strcpy(r1, "protection intégrée au variateur : entrez ce courant dans ses réglages"); }
  else if (e.st == GE_YD) { strcpy(r0, gp_A1(e.I * .58)); snprintf(r1, 300, "0,58 × I si le relais est dans le triangle ; %s s'il est en ligne", gp_A1(e.I)); }
  else { strcpy(r0, gp_A1(e.I)); strcpy(r1, "réglage = courant de la plaque du moteur"); }
  /* condensateur cos φ */
  if (!(y->ty != GE_RE)) { strcpy(q0, dash); strcpy(q1, "charge résistive : cos φ = 1"); }
  else if (e.st == GE_VAR) { strcpy(q0, dash); strcpy(q1, "jamais de condensateur à la sortie d'un variateur"); }
  else if (e.Q < 1e-6) { strcpy(q0, dash); snprintf(q1, 400, "cos φ = %s atteint déjà l'objectif %s", gp_n(y->cos), gp_n(y->cv)); }
  else { char a[64]; snprintf(q0, 64, "%s kvar", gp_n(e.Q));
    if (y->ph == 3) snprintf(a, 64, "3 × %s µF en triangle", u1(e.C)); else snprintf(a, 64, "%s µF", u1(e.C));
    snprintf(q1, 400, "%s ; courant %s → %s ; à brancher %s, avec son propre contacteur", a, gp_A1(e.I), gp_A1(e.I2), e.st == GE_YD ? "avant le démarreur étoile-triangle" : "avant le relais thermique"); }
  /* condensateur moteur mono */
  double z = (230 / y->U) * (230 / y->U);
  if (y->ty != GE_AS) { strcpy(m0, dash); strcpy(m1, "seulement pour un moteur asynchrone"); }
  else if (e.vf) { strcpy(m0, dash); strcpy(m1, "avec un variateur, pas de condensateur : il crée les 3 phases"); }
  else if (y->ph == 1) { snprintf(m0, 64, "≈ %s µF", u1(22.5 * y->P * z));
    snprintf(m1, 300, "permanent : %s à %s µF ; avec démarrage dur : ", u1(20 * y->P * z), u1(25 * y->P * z));
    snprintf(m1 + strlen(m1), 300 - strlen(m1), "%s à %s µF au total", u1(60 * y->P * z), u1(100 * y->P * z)); }
  else if (y->P > 2.2) { strcpy(m0, dash); strcpy(m1, "moteur triphasé trop puissant pour le mono : prenez un variateur"); }
  else { snprintf(m0, 64, "≈ %s µF", u1(70 * y->P)); strcpy(m1, "moteur tri 230/400 V couplé en triangle sur mono 230 V (Steinmetz) ; puissance réduite"); }

  /* lignes */
  snprintf(T1, 400, "I = P / (%sU × cos φ × η)", r3);
  snprintf(T2, 400, "%s / (%s%s × %s × %s)", gp_big(y->P * 1e3), r3, gp_n(y->U), gp_n(y->cos), gp_n4(y->eta / 100));
  row(R + 0, "cour", e.vf ? "Courant du moteur" : "Courant absorbé", T1, T2, gp_A1(e.I));
  if (e.K.s != 0) {
    snprintf(T2, 400, "%s × %s × %s = %s ≥ ", gp_n(e.K.iz), gp_n(e.kT), gp_n(e.kG), gp_A1(e.K.Iz));
    if (e.vf) strcat(T2, gp_A1(e.I)); else { strcat(T2, istr(e.In)); strcat(T2, " A"); }
    strcat(T2, " ; imposée par "); strcat(T2, e.K.j > e.K.jI ? "la chute de tension" : "le courant");
    snprintf(v, 64, "%s mm²", gp_n(e.K.s));
  } else { strcpy(T2, "aucune section jusqu'à 240 mm² ne convient"); strcpy(v, dash); }
  row(R + 1, "sect", e.vf ? "Câble variateur → moteur" : "Section du câble", e.vf ? "Iz × kT × kG ≥ courant moteur, câble blindé" : "Iz × kT × kG ≥ calibre, et chute ≤ limite", T2, v);
  snprintf(T1, 400, "ΔU = %s × I × L × (ρ cos φ / S + λ sin φ)", ph == 3 ? "√3" : "2");
  if (e.K.s != 0) {
    snprintf(T2, 400, "%s V sur %s m, limite %s %%", gp_n(e.K.du * y->U / 100), gp_n(y->L), gp_n(y->dv));
    if (e.vf) { snprintf(T2 + strlen(T2), 400 - strlen(T2), " ; plus %s %% avant le variateur", gp_n(e.fd.du)); if (y->L > 50) strcat(T2, " ; plus de 50 m : self moteur à prévoir selon la notice"); }
    else if (e.mot) snprintf(T2 + strlen(T2), 400 - strlen(T2), " ; au démarrage environ %s %%", gp_n(e.dd));
    snprintf(v, 64, "%s %%", gp_n(e.K.du));
  } else { strcpy(T2, dash); strcpy(v, dash); }
  row(R + 2, "chut", "Chute de tension", T1, T2, v);
  row(R + 3, "disj", "Disjoncteur", "calibre ≥ I et calibre ≤ Iz du câble", p1, p0);
  row(R + 4, "cont", "Contacteur", e.mot && e.st != GE_VAR ? "catégorie AC-3 (moteur)" : "catégorie AC-1", c1, c0);
  row(R + 5, "rela", "Relais thermique", "réglage sur le courant du moteur", r1, r0);
  snprintf(T1, 400, "Id ≈ %s × I", gp_n(e.kd));
  row(R + 6, "dem", "Courant de démarrage", T1,
      !e.mot ? "pas de pointe pour une résistance" : y->ty == GE_SY && e.st != GE_VAR ? "un moteur synchrone ne démarre seul que s'il a une cage ; sinon, variateur"
      : e.st == GE_YD ? "étoile-triangle : 3 fois moins qu'en direct, couple aussi divisé par 3" : e.st == GE_VAR ? "variateur : rampe douce, environ 1,5 × I"
      : "démarrage direct : ordre de grandeur, voir Id/In sur la plaque", gp_A1(e.Id));
  if (e.mot) {
    snprintf(T2, 400, "champ à %s tr/min", gp_n(e.ns));
    if (y->ty == GE_AS) snprintf(T2 + strlen(T2), 400 - strlen(T2), ", glissement %s %%", gp_n(y->g)); else strcat(T2, ", sans glissement");
    snprintf(T2 + strlen(T2), 400 - strlen(T2), " ; couple %s N·m", gp_n(e.T));
    snprintf(v, 64, "%s tr/min", gp_big(gp_round(e.nr)));
  } else { strcpy(T2, "pas de moteur"); strcpy(v, dash); }
  row(R + 7, "vit", "Vitesse et couple", y->ty == GE_AS ? "n = (60 f / p) × (1 − g)   C = 9550 P / n" : "n = 60 f / p   C = 9550 P / n", T2, v);
  row(R + 8, "cosc", "Condensateur pour le cos φ", y->ph == 3 ? "Qc = P (tan φ − tan φ′)   C = Qc / (3 × 2πf U²)" : "Qc = P (tan φ − tan φ′)   C = Qc / (2πf U²)", q1, q0);
  row(R + 9, "cmot", "Condensateur moteur en mono", "règle pratique en µF par kW à 230 V, la plaque prime", m1, m0);
  if (e.vf) {
    snprintf(T2, 400, "%s ; câble ", y->iea ? "estimation, sans self de ligne" : "valeur de la notice");
    if (e.fd.s != 0) { strcat(T2, e.fd.cab); strcat(T2, " mm²"); } else strcat(T2, "hors tableau");
    snprintf(T2 + strlen(T2), 400 - strlen(T2), ", %s m", gp_n(y->la));
    if (y->ph == 1 && y->P > 2.2) strcat(T2, " ; au-dessus de 2,2 kW, un variateur mono est rare");
  } else strcpy(T2, "choisissez le démarrage par variateur");
  row(R + 10, "ali", "Entrée du variateur", "courant d'entrée > courant moteur (redresseur)", T2, e.vf ? gp_A1(e.Is) : dash);
  return 11;
}
int geo_e_sum(gelec *y, char *o, size_t sz)
{
  grow R[11]; geo_rows_e(y, R); gel e; geo_elec(y, &e);
  const char *pole = y->ph == 3 ? "tripolaire" : "bipolaire"; char mt[64], a[200], b[200]; int n = 0;
  snprintf(mt, sizeof mt, "mm² %s %s", y->mat == 0 ? "cuivre" : "aluminium", y->iso == 0 ? "PVC" : "PRC");
  o[0] = 0;
#define ADD(x, v) do { snprintf(o + strlen(o), sz - strlen(o), "%s%s : %s", n++ ? "\n" : "", x, v); } while (0)
#define CB(k, l, out) do { if ((k).s != 0) snprintf(out, 200, "%s %s, %s m", (k).cab, mt, gp_n(l)); else strcpy(out, "aucune section ne convient"); } while (0)
  if (e.vf) {
    snprintf(a, 200, "%s, %s", R[3].v, pole); ADD("Disjoncteur", a);
    ADD("Contacteur", R[4].v);
    CB(e.fd, y->la, a); ADD("Câble réseau", a);
    snprintf(a, 200, "%s kW, entrée %s %s V, %s%s ; sortie ≥ ", gp_n(y->P), y->ph == 3 ? "tri" : "mono", gp_n(y->U), y->iea ? "≈ " : "", gp_A1(e.Is)); strcat(a, gp_A1(e.I)); ADD("Variateur", a);
    CB(e.K, y->L, b); strcat(b, ", blindé"); ADD("Câble moteur", b);
    snprintf(a, 200, "tri %s V, réglage %s%s", gp_n(y->U), gp_A1(e.I), y->ph == 1 ? " ; plaque 230/400 V : couplage triangle" : ""); ADD("Moteur", a);
    ADD("Différentiel", y->ph == 3 ? "type B, selon la notice" : "type A ou F, selon la notice");
  } else {
    ADD("Courant", gp_A1(e.I));
    CB(e.K, y->L, a); ADD("Câble", a);
    snprintf(a, 200, "%s%s%s", R[3].v, e.In != 0 ? ", " : "", e.In != 0 ? pole : ""); ADD("Disjoncteur", a);
    snprintf(a, 200, "%s%s", R[4].v, e.st == GE_YD ? " AC-3 (ligne, triangle, étoile)" : ""); ADD("Contacteur", a);
  }
  if (e.mot && !e.vf) { snprintf(a, 200, "réglé à %s%s", R[5].v, e.st == GE_YD ? " (dans le triangle)" : ""); ADD("Relais th.", a); }
  if (y->ph == 1 && y->ty == GE_AS && !e.vf) { snprintf(a, 200, "%s, 450 V~ minimum", R[9].v); ADD("Condens.", a); }
#undef ADD
#undef CB
  return n;
}
double geo_e_fromI(gelec *y, double v)
{
  if (!(v > 0 && v <= 2000)) return 0;
  double P = y->P;
  for (int i = 0; i < 30; i++) { double a, c; if (y->au) geo_typ(y, P, &a, &c); else { a = y->eta; c = y->cos; } P = v * B3(mph(y)) * y->U * c * a / 1e5; }
  return P > 1000 || P < .01 ? 0 : P;
}
