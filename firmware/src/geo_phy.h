/* STM32 Studio — appli « geo » : onglets Piston, Électricité (puis Forces, Probabilités).
 * Copie fidèle des calculs de Cercle_et_triangles.html ; textes en UTF-8 identiques au HTML
 * (geo_tr les met en ASCII à l'affichage). Compilable sur PC (tools/geo_test). */
#ifndef GEO_PHY_H
#define GEO_PHY_H
#include "geo_calc.h"

#define GP_BUFSZ (24 * 64 + 800 + 800)
void gp_bufs(void *p);          /* zone de travail de GP_BUFSZ octets, à donner avant tout calcul */

/* nombres comme le HTML */
const char *gp_n(double x);     /* n() */
const char *gp_n4(double x);    /* n4() */
const char *gp_nf(double x);    /* nf.format() */
const char *gp_big(double x);   /* big() */
const char *gp_sci(double x);   /* sci() */
double gp_round(double x);      /* Math.round */
char *gp_nb(void);
char *gp_xbuf(void);            /* 800 octets de plus pour geo_fp */              /* tampon tournant de 64 octets */
void gp_sup(char *o, int k);    /* sup() : exposant Unicode */
void gp_minus(char *s);         /* .replace('-', '−') */
void gp_row(grow *R, const char *id, const char *nom, const char *f, const char *calc, const char *v);

/* ---- Piston (S.Y) ---- */
typedef struct { double P, D, d, c, r, q, s; int dir; int m; double pm; } gpis;   /* m : 0 = pression, 1 = diamètre */
#define GP_G9 9.80665
double gp_Ap(const gpis *y);          /* cm² */
double gp_Aa(const gpis *y);
double gp_kgf(const gpis *y, double A);
double gp_aAct(const gpis *y);
int geo_rows_p(const gpis *y, grow *R);    /* 7 lignes */
const char *gp_kg(double v);               /* big(v) + " kg" */
/* saisie « Force (kg) » : calcule P (m = 0) ou D (m = 1) ; NULL ou message d'erreur (UTF-8) */
const char *gp_force(gpis *y, double kg);

/* ---- Électricité (S.E) ---- */
enum { GE_AS, GE_SY, GE_RE };          /* ty */
enum { GE_DIR, GE_YD, GE_VAR };        /* st */
typedef struct { int ty, ph; double U, P; int au; double eta, cos, L; int mat, iso, po; double T; int gr; double dv;
  int st, pp; double g, cv, f, lm; int iea; double ie, la; } gelec;
typedef struct { double s; int j, jI; double iz, Iz, du; char cab[48]; } gcab;
typedef struct {
  gcab K, fd; int mot, st, vf; double Pa, I, Is, In, kT, kG, dd, kd, Id, ns, nr, T, Q, C, I2, Q1;
} gel;
void geo_elec(gelec *y, gel *e);                 /* elec() : met à jour eta, cos, ie si automatiques */
int geo_rows_e(gelec *y, grow *R);               /* 11 lignes */
const char *gp_A1(double v);
int geo_e_sum(gelec *y, char *o, size_t sz);     /* « Matériel choisi » : lignes « Nom : valeur » */
double geo_e_fromI(gelec *y, double I);          /* saisie du courant -> puissance (0 si impossible) */
extern const double GE_PKW[29];
void geo_typ(const gelec *y, double P, double *eta, double *cos);
#endif
