/* STM32 Studio — appli « geo » : onglets Forces et Probabilités (calculs, lignes, démarches).
 * Copie fidèle de Cercle_et_triangles.html (phy, F.n, stepN, prb, F.b, stepB) ; textes UTF-8 identiques.
 * Compilable sur PC (tools/geo_test). Utilise les tampons de geo_phy (gp_bufs). */
#ifndef GEO_FP_H
#define GEO_FP_H
#include "geo_phy.h"

const char *gp_pc(double v);      /* pc() */
const char *gp_dur(double s);     /* dur() */
const char *gp_ntg(double v);     /* ntg() */
const char *gp_js(double v);      /* String(nombre) */
const char *gp_inp(double v);     /* inp() : valeur d'un champ de saisie */
double gp_numS(const char *t);    /* numS() : 5,97e24, 6,674 × 10^-11… ; NaN si invalide */
double gp_fixed(double v, int f); /* +v.toFixed(f) */

/* ---- Forces (S.N) ---- */
enum { GN_CHU, GN_PEN, GN_TIR, GN_GRA, GN_VIR };
enum { NK_H, NK_M, NK_AL, NK_MU, NK_L, NK_TH, NK_V0, NK_H0, NK_D, NK_M1, NK_M2, NK_V, NK_R, NK_MV, NK_TF, NK_N };
typedef struct { int sc; double g; int pl; double v[NK_N]; } gfor;      /* pl : 0..5 planète, 6 « Autre » */
typedef struct { double g, P, T, v, E, Pt, N, fm, f, a, lim, vx, vy, x, hm, ts, vi, F, a1, a2, r1, r2, vo, vm, n, re, af, nf, df; int go; } gphy;
typedef struct { const char *sh, *nom, *u; double lo, hi; int lg; double st; } gnp;
extern const gnp GN_P[NK_N];
extern const char *const GN_PLN[7];
extern const double GN_PLG[6];
extern const char *const GN_SCN[5];
int gn_par(int sc, int *k);                       /* paramètres du scénario (NK_…), renvoie leur nombre */
const char *gn_hl0(int sc);                       /* formule choisie au départ */
void geo_phy_n(const gfor *y, gphy *R);
int geo_rows_n(const gfor *y, grow *R);
int geo_steps_n(const gfor *y, char *o, size_t sz);   /* « titre\tmessage\n » */
double gn_fr(int k, double v);                    /* nfr() */
double gn_inv(int k, double f);                   /* ninv() */
void gn_nud(gfor *y, int k, int x);               /* nudN() */

/* ---- Probabilités (S.B) ---- */
enum { GB_DES, GB_PIE, GB_URN, GB_ARB, GB_NOR, GB_DEN, GB_COF };
enum { BK_ND, BK_S, BK_N, BK_P, BK_K, BK_R, BK_B, BK_T, BK_KR, BK_PA, BK_PB, BK_PC, BK_MU, BK_SG, BK_A, BK_Z, BK_NO, BK_KC, BK_LG, BK_ES, BK_VS, BK_NB };
typedef struct { int sc, ev, re, al, nr, bk; double v[BK_NB]; } gprob;   /* ev : 0 « = », 1 « ≥ », 2 « ≤ » ; al : 0..4 */
typedef struct { const char *sh, *nom; double lo, hi, st; int lg; } gbp;
extern const gbp GB_P[BK_NB];
extern const char *const GB_SCN[7];
extern const char *const GB_ALN[5];
typedef struct { int o, k, np; double P[41], w[31], tot, E, s, ev, N, L[4], B, AB, An, za, zb, fa, fb, C, A, T, H, al; } gpr;
typedef struct { double N, h, c[42]; } gsim;     /* simulation : essais, réussites, compte par case */
int gb_par(int sc, int *k);
const char *gb_hl0(int sc);
void gb_bl(const gprob *y, int k, double *a, double *b, double *s);   /* bl() */
void gb_fix(gprob *y);                            /* fixB() */
int gb_alen(int al);
const char *gb_alp(int al);
double gb_Nc(const gprob *y);
void gb_code(const gprob *y, double i, char *o);  /* codeN() */
int gb_hit(const gprob *y, int i, int k);
void geo_prb(const gprob *y, gpr *R);
int geo_rows_b(const gprob *y, const gsim *M, grow *R);  /* M : NULL ou simulation en cours */
int geo_steps_b(const gprob *y, char *o, size_t sz);
double gb_CB(double n, double k);
double gb_fac(double n);
void gb_move(gprob *y, int k, double f);
void gb_nud(gprob *y, int k, int x);
double gb_fr(const gprob *y, int k);
#endif
