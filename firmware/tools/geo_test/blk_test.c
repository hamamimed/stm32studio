/* Essais des blocs « Formules » : compare geo_blk.c aux résultats de ref_blk.js (blocs du studio, vérifiés contre le HTML)
 * gcc -O2 -Wall -Wextra -I../../src blk_test.c ../../src/geo_blk.c -lm -o blk_test && ./blk_test blk_cases.txt */
#include "geo_blk.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int same(double x, double y) { return (isnan(x) && isnan(y)) || x == y || fabs(x - y) <= 1e-9 * fmax(1, fabs(y)); }
int main(int argc, char **argv)
{
  FILE *f = fopen(argc > 1 ? argv[1] : "blk_cases.txt", "r");
  if (!f) { perror("cas"); return 2; }
  char l[400]; int n = 0, bad = 0;
  while (fgets(l, sizeof l, f)) {
    char *p = l; int code = (int)strtol(p, &p, 10); double v[5];
    for (int i = 0; i < 5; i++) v[i] = strtod(p, &p);     /* strtod lit « nan » */
    double o2, o1 = geo_blk(code, v[0], v[1], v[2], &o2); n++;
    if (!same(o1, v[3]) || !same(o2, v[4])) { if (bad++ < 20) printf("formule %d (%g, %g, %g) : C %.17g %.17g, attendu %.17g %.17g\n", code, v[0], v[1], v[2], o1, o2, v[3], v[4]); }
  }
  fclose(f);
  printf("%d cas, %d différences\n", n, bad);
  return bad != 0;
}
