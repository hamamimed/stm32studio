/* STM32 Studio — appli « geo », onglets Courbes et Intégrale : calcul symbolique.
 * Copie fidèle du script de Cercle_et_triangles.html (parse, pr, polc, prim, der, simp,
 * zeros, extr, solveF, derF, priS, allF…). Les textes sont ceux du HTML (UTF-8) ;
 * geo_tr() les met en ASCII + ° pour les polices de la carte.
 * Toute la mémoire vient d'une zone fournie par l'appelant (gs_arena) : gs_mark / gs_release
 * libèrent d'un coup ce qu'un calcul a pris. Compilable sur PC (tools/geo_test). */
#ifndef GEO_SYM_H
#define GEO_SYM_H
#include <stddef.h>
#include "geo_calc.h"

typedef struct gnd gnd;                                  /* nœud d'expression */
typedef struct { double c; const char *s; const gnd *g; } gterm;   /* c × s(x), g pour calculer s(x) */
typedef struct { int n, cap; gterm *t; } gtl;           /* liste de termes ; NULL = pas de primitive */

void gs_arena(void *mem, size_t bytes);
size_t gs_mark(void);
void gs_release(size_t m);
void gs_keep(void);                 /* ce qui est alloué jusqu'ici est durable (courbes lues) : active le cache des zéros */
size_t gs_used(void);
size_t gs_peak(void);                                   /* plus haut niveau atteint */
const char *gs_error(void);                              /* message de la dernière erreur */
double gs_eval(const gnd *q, double x);
void gs_n4(char *o, double v);                           /* n4() du HTML (UTF-8) */
double gs_nice(double q);                                /* nice() du HTML : 1, 2, 5 × 10^k */
void geo_tr(char *o, size_t sz, const char *s);          /* UTF-8 -> ASCII + ° (² -> ^2, π -> pi, ≈ -> ~…) */
int gs_number(const char *s, double *v);                 /* saisie de a, b, x min… : 0 si c'est un nombre */
int gs_const(const char *s, double *v);                  /* valeur sans x (NaN si x) ; -1 si illisible */
int gs_parse_ok(const char *s);                          /* 0 si l'équation se lit (sinon gs_error) */

/* ---- Courbes : une fonction f, g ou h */
typedef struct {
  char nm; int i; const char *s;                         /* nom, rang (0..2), texte saisi */
  const gnd *q, *d;                                      /* expression, dérivée */
  const char *txt, *eq0, *eq1, *dt;                      /* pr(q), membres de l'équation (ou NULL), dérivée en texte */
  const gtl *P; const char *pt;                          /* primitive vérifiée (priF) ou NULL, son texte */
} gcur;
int gs_read(gcur *c, const char *s, char nm, int i);     /* read() + dfn() + priF() ; -1 si erreur */
double gs_F(const gcur *c, double x);                    /* primitive, NaN sans primitive */
int gs_rows_f(const gcur *L, int nL, int cur, double x, double l, double r, grow *R);   /* F.f : 7 lignes */
#define GS_ST 64
typedef struct { int n; const char *t[GS_ST], *m[GS_ST]; int hn; const char **H[3]; } gsteps;
gsteps *gs_steps(const gcur *u, int md, double l, double r);   /* md 0 sol, 1 der, 2 pri, 3 all ; NULL si erreur */
int gs_zeros(const gcur *u, const gcur *v, double l, double r, double *x, int max);   /* zéros de u (ou de u - v) */
int gs_extr(const gcur *u, double l, double r, double *x, double *y, int *s, int max);
void *gs_priN(const gcur *u, double l, double r);        /* primitive numérique (dessin) */
double gs_priN_at(const void *h, double x);
void gs_autoY(const gcur *L, int nL, double l, double r, double hx, double W, double H, double *oy, double *hy);

/* ---- Intégrale */
typedef struct { const gnd *q; const char *txt; const gtl *P; int bad_; double bad, v, pos, neg; int hasF; } gint;
int gs_int(gint *I, const char *f);                      /* curve() ; -1 si erreur */
void gs_calc(gint *I, double a, double b);               /* calc() */
double gs_Fi(const gint *I, double x);
int gs_rows_i(const gint *I, double a, double b, int n, grow *R);   /* F.i : 6 lignes */
int gs_sum_i(const gint *I, double a, double b, const char *as, const char *bs, const char **t, const char **m, int max);  /* panI */
double gs_riem(const gint *I, double a, double b, int m, int t);
const char *gs_prim_txt(const gcur *c);                  /* essais : show(merge(prim(q))) ou NULL */

#endif
