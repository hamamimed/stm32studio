/* Essais de geo_phy.c (onglets Piston, Électricité) contre le HTML : lit phy_cases.txt (ref_phy.js),
 * recalcule chaque cas et compare ligne à ligne (textes en ASCII via geo_tr, nombres à 1e-9 près).
 * gcc -O2 -Wall -Wextra -I../../src phy_test.c ../../src/geo_phy.c ../../src/geo_fp.c ../../src/geo_sym.c ../../src/geo_calc.c -lm -o phy_test */
#include "geo_fp.h"
#include "geo_sym.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char got[96][1600]; static int ng;
static void emit_row(const grow *r)
{
  char a[600], *o = got[ng++]; snprintf(o, 1600, "R\t%s", r->id);
  const char *s[4] = {r->nom, r->f, r->calc, r->v};
  for (int i = 0; i < 4; i++) { geo_tr(a, sizeof a, s[i]); strcat(o, "\t"); strcat(o, a); }
}
static void emit_steps(const char *s)
{
  char a[1500];
  for (const char *p = s; *p; ) { const char *e = strchr(p, '\n'); char t[1400]; int n = (int)(e - p); memcpy(t, p, (size_t)n); t[n] = 0;
    geo_tr(a, sizeof a, t); snprintf(got[ng++], 1600, "T\t%s", a); p = e + 1; }
}
static void emit_nums(const double *v, int n)
{
  char *o = got[ng++]; int k = sprintf(o, "=");
  for (int i = 0; i < n; i++) k += sprintf(o + k, " %.17g", v[i]);
}
static int idx(const char *s, const char *const *L, int n) { for (int i = 0; i < n; i++) if (!strcmp(s, L[i])) return i; return -1; }
static int numeq(double a, double b) { return a == b || fabs(a - b) <= 1e-9 * (1 + fabs(a)); }

int main(int argc, char **argv)
{
  static char gpb[GP_BUFSZ]; gp_bufs(gpb);
  FILE *f = fopen(argc > 1 ? argv[1] : "phy_cases.txt", "rb"); if (!f) { perror("cases"); return 2; }
  char line[4000], hdr[400] = ""; int cases = 0, lines = 0, bad = 0, gi = 0;
  gpis Y; gelec E; gfor N; gprob B; char mode = 0; static char stp[8000];
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (line[0] == '#') {
      strcpy(hdr, line); cases++; ng = 0; gi = 0; mode = line[1];
      if (mode == 'P') {
        memset(&Y, 0, sizeof Y); sscanf(line + 3, "%lf %lf %lf %lf %lf %lf %d", &Y.P, &Y.D, &Y.d, &Y.c, &Y.r, &Y.q, &Y.dir);
        grow R[GEO_ROWS]; int n = geo_rows_p(&Y, R); for (int i = 0; i < n; i++) emit_row(R + i);
      } else if (mode == 'F') {
        double kg; memset(&Y, 0, sizeof Y); sscanf(line + 3, "%d %d %lf %lf %lf %lf %lf", &Y.m, &Y.dir, &Y.P, &Y.D, &Y.d, &Y.r, &kg);
        const char *m = gp_force(&Y, kg);
        if (m) { char t[400]; geo_tr(t, sizeof t, m); snprintf(got[ng++], 1600, "E\t%s", t); }
        else snprintf(got[ng++], 1600, "= %.17g %.17g", Y.P, Y.D);
      } else if (mode == 'E') {
        char ty[8], mat[8], iso[8], po[8], st[8]; memset(&E, 0, sizeof E);
        sscanf(line + 3, "%7s %d %lf %lf %d %lf %lf %lf %7s %7s %7s %lf %d %lf %7s %d %lf %lf %lf %d %lf %lf",
               ty, &E.ph, &E.U, &E.P, &E.au, &E.eta, &E.cos, &E.L, mat, iso, po, &E.T, &E.gr, &E.dv, st, &E.pp, &E.g, &E.cv, &E.f, &E.iea, &E.ie, &E.la);
        static const char *const TY[] = {"as", "sy", "re"}, *const ST[] = {"dir", "yd", "var"}, *const MT[] = {"Cu", "Al"}, *const IS[] = {"PVC", "XLPE"}, *const PO[] = {"B2", "C"};
        E.ty = idx(ty, TY, 3); E.st = idx(st, ST, 3); E.mat = idx(mat, MT, 2); E.iso = idx(iso, IS, 2); E.po = idx(po, PO, 2); E.lm = 50;
        grow R[GEO_ROWS]; int n = geo_rows_e(&E, R); for (int i = 0; i < n; i++) emit_row(R + i);
        char s[1400], t[1400]; geo_e_sum(&E, s, sizeof s);
        /* « Nom : valeur » par ligne -> « Nom|valeur|… » comme le relevé du HTML */
        char *o = t; *o = 0; for (char *p = s; *p; ) { char *e = strchr(p, '\n'), *c = strstr(p, " : "); if (!e) e = p + strlen(p);
          o += sprintf(o, "%s%.*s|%.*s", o == t ? "" : "|", (int)(c - p), p, (int)(e - c - 3), c + 3); p = *e ? e + 1 : e; }
        geo_tr(s, sizeof s, t); snprintf(got[ng++], 1600, "S\t%s", s);
        snprintf(got[ng++], 1600, "V %.17g %.17g %.17g", E.eta, E.cos, E.ie);
      } else if (mode == 'N') {
        memset(&N, 0, sizeof N); int n = 0, p = 3; double *v = N.v;
        sscanf(line + p, "%d %lf%n", &N.sc, &N.g, &n); p += n;
        for (int i = 0; i < NK_N; i++) { sscanf(line + p, "%lf%n", v + i, &n); p += n; }
        grow R[GEO_ROWS]; int nr = geo_rows_n(&N, R); for (int i = 0; i < nr; i++) emit_row(R + i);
        geo_steps_n(&N, stp, sizeof stp); emit_steps(stp);
      } else if (mode == 'M') {
        int k, x; double v, fr; sscanf(line + 3, "%d %lf %lf %d", &k, &v, &fr, &x);
        memset(&N, 0, sizeof N); N.v[k] = v; gn_nud(&N, k, x); double r[2] = {gn_inv(k, fr), N.v[k]}; emit_nums(r, 2);
      } else if (mode == 'B') {
        memset(&B, 0, sizeof B); int n = 0, p = 3, ex[4], ne = 0; double xx[4];
        sscanf(line + p, "%d %d %d %d %d %d%n", &B.sc, &B.ev, &B.re, &B.al, &B.nr, &B.bk, &n); p += n;
        for (int i = 0; i < BK_NB; i++) { sscanf(line + p, "%lf%n", B.v + i, &n); p += n; }
        while (ne < 4 && sscanf(line + p, "%lf%n", xx + ne, &n) == 1) { p += n; ex[ne] = (int)xx[ne]; ne++; }
        if (ne == 4) {                                   /* curseur ou bouton */
          int pk[4]; gb_par(B.sc, pk); int k = pk[ex[0]];
          if (ex[1]) { double W = xx[3], px = 40 + xx[2] * (W - 80); gb_move(&B, k, (px - 40) / (W - 80)); } else gb_nud(&B, k, ex[2]);
          emit_nums(B.v, BK_NB);
        } else {
          grow R[GEO_ROWS]; int nr = geo_rows_b(&B, NULL, R); for (int i = 0; i < nr; i++) emit_row(R + i);
          geo_steps_b(&B, stp, sizeof stp); emit_steps(stp);
        }
      } else if (mode == 'C') {
        int al, lg, nr; double i; memset(&B, 0, sizeof B); sscanf(line + 3, "%d %d %d %lf", &al, &lg, &nr, &i); B.al = al; B.v[BK_LG] = lg; B.nr = nr;
        char c[16]; gb_code(&B, i, c); snprintf(got[ng++], 1600, "K\t%s", c);
      } else if (mode == 'I') {
        double I = strtod(line + 3, NULL), P = geo_e_fromI(&E, I);
        if (P == 0) strcpy(got[ng++], "E"); else snprintf(got[ng++], 1600, "= %.17g", P);
      }
      continue;
    }
    if (line[0] == '!') {                                /* simulation en cours : on refait les lignes */
      gsim M; memset(&M, 0, sizeof M); sscanf(line + 2, "%lf %lf %lf %lf %lf %lf", &M.N, &M.h, M.c, M.c + 1, M.c + 2, M.c + 3);
      ng = 0; gi = 0; grow R[GEO_ROWS]; int nr = geo_rows_b(&B, &M, R); for (int i = 0; i < nr; i++) emit_row(R + i);
      continue;
    }
    lines++;
    const char *g = gi < ng ? got[gi] : "(rien)"; gi++;
    int ok = !strcmp(line, g);
    if (!ok && (line[0] == '=' || line[0] == 'V') && line[0] == g[0]) {
      double a[32] = {0}, b[32] = {0}; int na = 0, nb = 0, n; const char *p = line + 1, *q = g + 1;
      while (na < 32 && sscanf(p, "%lf%n", a + na, &n) == 1) { p += n; na++; }
      while (nb < 32 && sscanf(q, "%lf%n", b + nb, &n) == 1) { q += n; nb++; }
      ok = na == nb; for (int i = 0; i < na && ok; i++) ok = numeq(a[i], b[i]);
    }
    if (!ok && bad++ < 25) printf("%s\n  attendu : %s\n  obtenu  : %s\n", hdr, line, g);
  }
  printf("%d cas, %d lignes, %d différences\n", cases, lines, bad);
  return bad != 0;
}
