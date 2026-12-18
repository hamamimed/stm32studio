/* Essais sur PC de l'appli « geo » : compare les formules du firmware (src/geo_calc.c)
 * aux résultats du HTML (fichier écrit par ref.js).
 *   gcc -O2 -Wall -Wextra -I../../src geo_test.c ../../src/geo_calc.c -lm -o geo_test
 *   node ref.js "Cercle et triangles.html" > cases.txt && ./geo_test cases.txt */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "geo_calc.h"

static grow R[GEO_ROWS]; static int nr, ir, nfail, ncheck, line;
static char ctx[160];

static void fail(const char *what, const char *got, const char *exp)
{
  if (++nfail <= 40) printf("ligne %d [%s] %s\n   firmware : %s\n   HTML     : %s\n", line, ctx, what, got, exp);
}
static void check_row(char *s)
{
  char *f[6]; int k = 0;
  for (char *p = s; k < 6; ) { f[k++] = p; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
  if (k != 6) { fail("ligne illisible", "", s); return; }
  if (ir >= nr) { fail("ligne en trop", "", f[1]); return; }
  grow *r = &R[ir++];
  const char *got[5] = {r->id, r->nom, r->f, r->calc, r->v};
  static const char *const nm[5] = {"id", "nom", "formule", "calcul", "valeur"};
  for (int i = 0; i < 5; i++) { ncheck++; if (strcmp(got[i], f[i + 1])) { char w[64]; snprintf(w, sizeof w, "%s de %s", nm[i], f[1]); fail(w, got[i], f[i + 1]); } }
}
int main(int argc, char **argv)
{
  FILE *in = fopen(argc > 1 ? argv[1] : "cases.txt", "r");
  if (!in) { perror("cases.txt"); return 2; }
  static char s[1024]; gpt P[3];
  while (fgets(s, sizeof s, in)) {
    line++; s[strcspn(s, "\r\n")] = 0;
    if (s[0] == 'R') { check_row(s); continue; }
    if (s[0] == 'O') {                                  /* O h q... attendu */
      double q[6] = {0}; int h, n = 0, k; char *p = s + 2; h = (int)strtol(p, &p, 10);
      while (*p) { char *e; double v = strtod(p, &e); if (e == p) break; q[n++] = v; p = e; if (n == 6) break; }
      int exp = (int)q[n - 1]; k = geo_th_ok(h, q); ncheck++;
      if (k != exp) { char g[8], x[8]; snprintf(g, 8, "%d", k); snprintf(x, 8, "%d", exp); snprintf(ctx, sizeof ctx, "%.150s", s); fail("ok()", g, x); }
      continue;
    }
    if (s[0] != 'K' && s[0] != 'E' && ir != nr) { char w[16]; snprintf(w, sizeof w, "%d / %d", ir, nr); fail("lignes manquantes", w, ""); }
    if (s[0] == 'C') { double r; int al; sscanf(s + 2, "%lf %d", &r, &al); nr = geo_rows_c(r, al, R); ir = 0; }
    else if (s[0] == 'T') { sscanf(s + 2, "%lf %lf %lf %lf %lf %lf", &P[0].x, &P[0].y, &P[1].x, &P[1].y, &P[2].x, &P[2].y); nr = geo_rows_t(P, R); ir = 0; }
    else if (s[0] == 'K') { gtri T; geo_tri(P, &T); ncheck++; if (strcmp(geo_tri_kind(&T), s + 2)) fail("type de triangle", geo_tri_kind(&T), s + 2); continue; }
    else if (s[0] == 'S') {
      int m; double v[5]; sscanf(s + 2, "%d %lf %lf %lf %lf %lf", &m, &v[0], &v[1], &v[2], &v[3], &v[4]);
      const char *e = geo_solve(m, v, P); nr = e ? 0 : geo_rows_t(P, R); ir = 0;
      long pos = ftell(in); char nx[8] = ""; if (fgets(nx, sizeof nx, in)) { ncheck++; if ((nx[0] == 'E') != (e != NULL)) fail("saisie triangle", e ? e : "accepte", nx[0] == 'E' ? "refuse" : "accepte"); if (nx[0] != 'E') fseek(in, pos, SEEK_SET); else line++; }
    }
    else if (s[0] == 'G') { nr = geo_rows_g(strtod(s + 2, NULL), R); ir = 0; }
    else if (s[0] == 'H') {
      static geo_q q; char *p = s + 2; double r = strtod(p, &p);
      for (int h = 1; h <= 8; h++) for (int i = 0; i < 5; i++) { q[h][i] = 0; }
      for (int h = 1; h <= 8; h++) { int i = 0; do { char *e; q[h][i++] = strtod(p, &e); p = e; } while (*p == ',' && p++ && i < 5); }
      nr = geo_rows_h((const double (*)[5])q, r, R); ir = 0;
    }
    else if (s[0] == 'I') { int f; double v; sscanf(s + 2, "%d %lf", &f, &v); nr = geo_rows_c(geo_circle_r(f, v), 70, R); ir = 0; }
    snprintf(ctx, sizeof ctx, "%.150s", s);
  }
  if (ir != nr) fail("lignes manquantes en fin de fichier", "", "");
  printf("%d comparaisons, %d differences\n", ncheck, nfail);
  return nfail != 0;
}
