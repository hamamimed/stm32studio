/* Essais de geo_sym.c (onglets Courbes et Intégrale) contre le HTML : lit sym_cases.txt (ref_sym.js),
 * recalcule chaque cas et compare ligne à ligne (textes en ASCII via geo_tr, nombres à 1e-9 près).
 * gcc -O2 -Wall -Wextra -I../../src sym_test.c ../../src/geo_sym.c ../../src/geo_calc.c -lm -o sym_test */
#include "geo_sym.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARENA (384 * 1024)
static char out[4000][1200]; static int no;
static void emit(const char *first, ...)
{
  char *o = out[no++]; o[0] = 0; const char *p = first; int k = 0;
  __builtin_va_list ap; __builtin_va_start(ap, first);
  while (p) { char t[1200]; geo_tr(t, sizeof t, p); if (k++) strcat(o, "\t"); strncat(o, t, 1199 - strlen(o)); p = __builtin_va_arg(ap, const char *); }
  __builtin_va_end(ap);
}
static void emitn(double x, double a, double b, double c)
{
  char *o = out[no++]; sprintf(o, "N\t%.17g\t%.17g\t%.17g\t%.17g", x, a, b, c);
}
static int numeq(const char *e, const char *g)
{
  double x[5], y[5]; int n = 0; char A[1200], B[1200]; strcpy(A, e); strcpy(B, g);
  char *s1, *s2, *p = strtok_r(A, "\t", &s1), *q = strtok_r(B, "\t", &s2);
  while (p && q && n < 5) { x[n] = strtod(p, NULL); y[n] = strtod(q, NULL); n++; p = strtok_r(NULL, "\t", &s1); q = strtok_r(NULL, "\t", &s2); }
  for (int i = 1; i < n; i++) {
    if (isnan(x[i]) && isnan(y[i])) continue;
    if (x[i] == y[i]) continue;
    if (fabs(x[i] - y[i]) <= 1e-9 * (1 + fabs(x[i]))) continue;
    return 0;
  }
  return 1;
}
static int trim_empty(const char *s) { for (; *s; s++) if (*s != ' ' && *s != '\t') return 0; return 1; }
static const char *SN[] = {"sol", "der", "pri", "all"};

int main(int argc, char **argv)
{
  FILE *f = fopen(argc > 1 ? argv[1] : "sym_cases.txt", "rb"); if (!f) { perror("cases"); return 2; }
  static char mem[ARENA]; gs_arena(mem, sizeof mem);
  static char line[1 << 16]; static char exp_[4000][1200]; int ne = 0, ncase = 0, bad = 0, lines = 0, shown = 0;
  char head[2000] = "";
  for (int eof = 0; !eof;) {
    char *r = fgets(line, sizeof line, f); if (!r) eof = 1;
    if (r) { size_t L = strlen(line); while (L && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = 0; }
    if (eof || line[0] == '#') {
      if (head[0]) {                                   /* calcule le cas précédent */
        no = 0; size_t mk = gs_mark(); char *fld[12]; int nf = 0; char h2[2000]; strcpy(h2, head);
        for (char *p = h2, *t; nf < 12 && (t = strsep(&p, "\t")); ) fld[nf++] = t;
        if (!strcmp(fld[0], "#P")) {
          gcur c;
          if (gs_read(&c, fld[1], 'f', 0)) emit("E", gs_error(), NULL);
          else {
            if (c.eq0) emit("Q", c.txt, c.eq0, c.eq1, NULL); else emit("Q", c.txt, NULL);
            emit("D", c.dt, NULL); emit("F", c.pt ? c.pt : "-", NULL);
            const char *m = gs_prim_txt(&c); emit("M", m ? m : "-", NULL);
            static const double XS[] = {-3.7, -2, -1, -0.5, 0, 0.3, 1, 1.5, 2, 3.14, 5.2};
            for (int i = 0; i < 11; i++) emitn(XS[i], gs_eval(c.q, XS[i]), gs_eval(c.d, XS[i]), gs_F(&c, XS[i]));
          }
        } else if (!strcmp(fld[0], "#C")) {
          gcur L[3]; int nL = 0; const char *nm = "fgh";
          for (int i = 0; i < 3; i++) if (!trim_empty(fld[1 + i])) { if (gs_read(&L[nL], fld[1 + i], nm[i], i)) { printf("lecture impossible : %s\n", fld[1 + i]); } else nL++; }
          int sel = atoi(fld[4]); double x = strtod(fld[5], NULL), ox = strtod(fld[6], NULL), hx = strtod(fld[7], NULL);
          gs_keep();                                  /* comme sur la carte : cache des zéros actif */
          int cur = sel < nL - 1 ? sel : nL - 1; grow R[8]; int n = gs_rows_f(L, nL, cur, x, ox - hx, ox + hx, R);
          n = gs_rows_f(L, nL, cur, x, ox - hx, ox + hx, R);   /* 2e appel : servi par le cache */
          for (int i = 0; i < n; i++) emit("R", R[i].id, R[i].nom, R[i].f, R[i].calc, R[i].v, NULL);
          for (int md = 0; md < 4; md++) {
            size_t m2 = gs_mark(); gsteps *St = gs_steps(&L[cur], md, ox - hx, ox + hx);
            if (!St) { emit("T", SN[md], "ERREUR", gs_error(), NULL); continue; }
            for (int i = 0; i < St->n; i++) emit("T", SN[md], St->t[i], St->m[i], NULL);
            if (St->hn) for (int k = 0; k < 3; k++) {
              char *o = out[no++]; strcpy(o, "H");
              for (int i = 0; i < St->hn; i++) { char t[200]; geo_tr(t, sizeof t, St->H[k][i]); strcat(o, "\t"); strcat(o, t); }
            }
            gs_release(m2);
          }
        } else if (!strcmp(fld[0], "#I")) {
          gint I; double a, b; int n = atoi(fld[4]);
          if (gs_int(&I, fld[1]) || gs_number(fld[2], &a) || gs_number(fld[3], &b)) emit("E", gs_error(), NULL);
          else {
            gs_calc(&I, a, b); grow R[8]; int k = gs_rows_i(&I, a, b, n, R);
            for (int i = 0; i < k; i++) emit("R", R[i].id, R[i].nom, R[i].f, R[i].calc, R[i].v, NULL);
            const char *t[8], *m[8]; int ns = gs_sum_i(&I, a, b, fld[2], fld[3], t, m, 8);
            for (int i = 0; i < ns; i++) emit("U", t[i], m[i], NULL);
          }
        }
        if (mk == 0) gs_arena(mem, sizeof mem); else gs_release(mk);   /* oublie aussi les courbes durables */
        ncase++;
        int nmax = no > ne ? no : ne, bad1 = 0;
        for (int i = 0; i < nmax; i++) {
          const char *e = i < ne ? exp_[i] : "(rien)", *g = i < no ? out[i] : "(rien)"; lines++;
          int ok = !strcmp(e, g) || (e[0] == 'N' && g[0] == 'N' && numeq(e, g));
          if (!ok) { bad++; if (!bad1++ && shown < 40) { shown++; printf("--- %s\n  HTML : %s\n  C    : %s\n", head, e, g); } }
        }
      }
      if (!eof) { strncpy(head, line, sizeof head - 1); ne = 0; }
      continue;
    }
    if (ne < 4000) { strncpy(exp_[ne], line, 1199); exp_[ne][1199] = 0; ne++; }
  }
  printf("%d cas, %d lignes, %d differences, memoire max %u octets\n", ncase, lines, bad, (unsigned)gs_peak());
  return bad != 0;
}
