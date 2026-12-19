/* STM32 Studio — appli « geo » (Cercle et triangles) : formules, sans LVGL.
 * Copie fidèle des formules de Cercle_et_triangles.html (même résultats à 2 décimales),
 * compilable aussi sur PC pour les essais (tools/geo_test). */
#ifndef GEO_CALC_H
#define GEO_CALC_H
#include <stddef.h>

#define GEO_PI 3.14159265358979323846
#define GEO_D  (180.0 / GEO_PI)

/* nombres affichés comme le HTML (fr-FR, virgule, espace des milliers) */
void geo_n(char *o, double x);      /* 2 décimales, 2 chiffres significatifs sous 0,1 */
void geo_n4(char *o, double x);     /* 4 décimales (trigo, courbes) */
void geo_fix(char *o, double x, int p);   /* « 12.345678 » pour le fichier de config */
void geo_f4(char *o, double x);     /* f4.format() du HTML : 4 décimales, « -0 », « NaN », « ∞ » */
int geo_shortest(char *d, double ax);
void geo_fmt(char *o, double x, int p);   /* Intl fr-FR, au plus p décimales (p = 2 : nf.format) */
void geo_sig(char *o, double x, int ns);  /* Intl fr-FR, ns chiffres significatifs au plus */
double geo_prec(double x, int ns);        /* +x.toPrecision(ns) */ /* écriture décimale la plus courte de ax > 0 : chiffres d, renvoie la place de la virgule */

typedef struct { double x, y; } gpt;
typedef struct { double a, b, c, A, B, C, s, p, R, r; gpt U, I, G, O; } gtri;
void geo_tri(const gpt P[3], gtri *T);

/* une ligne de la liste des formules */
typedef struct { const char *id, *nom; char f[128], calc[400], v[40]; } grow;
#define GEO_ROWS 12
int geo_rows_c(double r, int al, grow *R);            /* onglet Cercle : 9 lignes */
int geo_rows_t(const gpt P[3], grow *R);              /* onglet Triangle : 11 lignes */
const char *geo_tri_kind(const gtri *T);              /* « equilateral », « isocele »… */

int geo_rows_g(double th, grow *R);                  /* onglet Trigo : 5 lignes */
/* onglet Théorèmes : q[h][..] = angles (degrés) des points du théorème h (1..8), r = rayon du cercle (cm) */
typedef double geo_q[9][5];
int geo_rows_h(const geo_q q, double r, grow *R);     /* 8 lignes, une par théorème */
int geo_th_ok(int h, const double *q);                /* ok() du HTML : position permise ? */
int geo_th_np(int h);                                 /* nombre de points du théorème h */
double geo_md(double x);                              /* angle ramené dans [0, 360[ */
double geo_sho(double a, double b);                   /* écart signé b - a dans ]-180, 180] */
void geo_sp(double a, double b, double c, double *s, double *w);   /* arc AB qui ne contient pas C */

/* saisie « Résoudre un triangle » : mode 0 = 3 côtés, 1 = b, c, A, 2 = c, A, B
 * v[] : a, b, c, A, B ; renvoie NULL ou le message d'erreur */
const char *geo_solve(int mode, const double v[5], gpt P[3]);
/* saisie du cercle : champ 0 rayon, 1 diamètre, 2 périmètre, 3 aire -> rayon */
double geo_circle_r(int field, double v);

#endif
