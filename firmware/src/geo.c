/* STM32 Studio — appli « geo » : Cercle et triangles (portage de Cercle_et_triangles.html)
 * Onglets Cercle, Triangle, Trigo, Théorèmes, Courbes et Intégrale (calcul symbolique : geo_sym.c),
 * Piston et Électricité (geo_phy.c), Forces et Probabilités (geo_fp.c).
 * Figure à gauche (toile LVGL), formules à droite ; toucher une formule la colore en rouge
 * sur la figure ; les points rouges se glissent au doigt (glissement relatif, comme le HTML).
 * Formules et nombres : geo_calc.c. État sauvegardé dans 0:/geo.cfg. */
#include "main.h"
#include "lvgl.h"
#include "ff.h"
#include "geo.h"
#include "geo_calc.h"
#include "geo_sym.h"
#include "geo_phy.h"
#include "geo_fp.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define PI GEO_PI
#define DEG GEO_D
#define SC 0.8f                      /* tailles du HTML (police 16) -> police 14 */
#define FONT (&lv_font_montserrat_14)
#define BAR 34                       /* barre d'outils */
#define SAYH 18                      /* ligne d'aide sous la figure */

/* couleurs du thème sombre du HTML */
enum { K_INK, K_DIM, K_BLUE, K_RED, K_GRN, K_VIO, K_GRID, K_SOFT, K_BG };
static const uint32_t COL[] = {0xEEF1F6, 0xA9B2C0, 0x7FBCF2, 0xFF7B80, 0x6FD08F, 0xCF9BF0, 0x1F2A37, 0x18202B, 0x0F1217};
#define OPA(f) ((lv_opa_t)((f) * 255 + .5f))

/* ---------------------------------------------------------------- état (S du HTML) */
#define TABS "ctghfipenb"
#define NTAB 10
static const char *const TABN = "Cercle\nTriangle\nTrigo\nTheoremes\nCourbes\nIntegrale\nPiston\nElectricite\nForces\nProbabilites";
static struct {
  char t;                            /* onglet : 'c' cercle, 't' triangle, 'g' trigo, 'h' théorèmes */
  double r; int al;                  /* cercle */
  gpt P[3]; int m, snap;             /* triangle */
  double th;                         /* trigo : angle theta en degrés */
  geo_q q;                           /* théorèmes : angles des points de chaque théorème */
  char hl[NTAB][10]; int sl[NTAB];   /* formule surlignée et point choisi, par onglet */
  int slh[9];                        /* théorèmes : point choisi, par théorème */
  struct { char fs[3][64]; double x, ox, oy, hx, hy; } C;            /* courbes f, g, h (S.C du HTML) */
  struct { char f[64], as[24], bs[24]; double a, b; int n; } I;      /* intégrale (S.I du HTML) */
  gpis Y;                            /* piston (S.Y du HTML) */
  gelec E;                           /* électricité (S.E du HTML) */
  gfor N;                            /* forces (S.N du HTML) */
  gprob B;                           /* probabilités (S.B du HTML) */
} S;
static const char *const HL0[NTAB] = {"secteur", "aire", "sin", "1", "val", "int", "push", "sect", "pds", "evt"};
static int ti(void) { return (int)(strchr(TABS, S.t) - TABS); }
static const char *hl(void) { return S.hl[ti()]; }
static int thn(void) { int h = atoi(S.hl[3]); return h >= 1 && h <= 8 ? h : 1; }     /* théorème affiché */
static const char *const THP[9] = {"", "ABC", "AC", "ABCDE", "ABCD", "T", "P", "ABC", "AB"};  /* noms des points */
static const int TH4[9] = {0, 2, 1, 3, 2, 0, 0, 2, 1};      /* point animé et choisi au départ (TH[h][4]) */
static int npar(void) { int kp[5]; return S.t == 'n' ? gn_par(S.N.sc, kp) : gb_par(S.B.sc, kp); }
static const char *pnames(void) { return S.t == 'n' || S.t == 'b' ? "abcd" + 4 - npar() : S.t == 'c' ? "AB" : S.t == 't' ? "ABC" : S.t == 'g' || S.t == 'f' ? "M" : S.t == 'i' ? "ab" : S.t == 'p' ? "PDdC" : S.t == 'e' ? "PL" : THP[thn()]; }
static int *selp(void) { return S.t == 'h' ? &S.slh[thn()] : &S.sl[ti()]; }
static int sel(void) { int n = (int)strlen(pnames()), v = *selp(); return v < 0 ? 0 : v >= n ? n - 1 : v; }

static void defaults(void)
{
  static const double Q0[9][5] = {{0}, {210, 330, 90}, {180, 60}, {210, 330, 160, 110, 70}, {200, 320, 50, 120}, {35}, {0, 1.9}, {270, 30, 150}, {215, 325}};
  memset(&S, 0, sizeof S);
  S.t = 'c'; S.r = 5; S.al = 70; S.snap = 1; S.th = 40;
  S.P[1].x = 6; S.P[2].x = 2; S.P[2].y = 4;
  memcpy(S.q, Q0, sizeof Q0);
  for (int i = 0; i < NTAB; i++) strcpy(S.hl[i], HL0[i]);
  S.sl[1] = 2; for (int h = 1; h <= 8; h++) S.slh[h] = TH4[h];
  strcpy(S.C.fs[0], "x^2 - 3"); strcpy(S.C.fs[1], "x/2 + 1"); S.C.x = 1; S.C.hx = 5; S.C.hy = 4;
  strcpy(S.I.f, "x^2"); strcpy(S.I.as, "0"); strcpy(S.I.bs, "2"); S.I.b = 2; S.I.n = 8; S.sl[5] = 1;
  { gpis y = {100, 50, 28, 300, 90, 10, .45, 1, 0, 250}; S.Y = y; }
  { gelec y = {GE_AS, 3, 400, 7.5, 1, 90.4, .84, 30, 0, 0, 0, 30, 1, 5, GE_DIR, 2, 3, .95, 50, 50, 1, 2.1, 5}; S.E = y; }
  { gfor y = {GN_CHU, 9.81, 0, {20, 10, 30, .2, 5, 40, 20, 0, 3.844e8, 5.972e24, 7.342e22, 90, 80, 1200, 4}}; S.N = y; }
  { gprob y = {GB_DES, 0, 0, 0, 0, 1, {2, 7, 10, .5, 5, 5, 7, 3, 2, .01, .95, .05, 170, 8, 165, 180, 5, 2, 4, 3, .2}}; S.B = y; }
}

/* ---------------------------------------------------------------- objets */
static lv_obj_t *root, *cv, *list, *say, *tools, *dd, *pop, *animb;
static struct { int on, dir; uint32_t t; } anim;
static uint16_t *buf;
static int AW, AH, W, H, PW, PH;          /* zone de l'appli, figure, fenêtres de saisie */
static char fixt, tcfg, nlist;             /* nlist : liste étroite (élément d'écran), le nom sur sa ligne */                    /* onglet imposé (applis cercle, triangle…), onglet de geo.cfg */
static double k = 30, ky = 30, ox, oy, step = 1;           /* ky : échelle verticale (Courbes, Intégrale) */
static gpt HP[5]; static int nhp;
static struct { int on, i, go, m; lv_coord_t x, y; float hx, hy; double gx, gox, goy, v; } drag;
static int dirty; static uint32_t t_dirty, t_list;
/* gros tableaux dans le tas LVGL (SDRAM) : la RAM interne est pleine à 96 % */
typedef struct { gsim M; int ok, nl, np, fset; double l[40], acc, sp, ix, f, u; struct { float u; uint8_t w[2]; int i, h; } p[16]; gprob key; } gbs;   /* simulation (BS du HTML) */
static struct gw { grow rows[GEO_ROWS]; char txb[80][40]; float px[320], py[320], xs[320]; gpt rg[310]; char io[4096], thb[400], ex[4096], tr[640], gpb[GP_BUFSZ]; double pxy[200]; gbs bs; char nlab[5][48]; } *G;
_Static_assert(sizeof(struct gw) <= 0x18000, "G depasse 96 Ko");
#define ROWS (G->rows)
static int nrows, list_tab = -1, list_n;

/* ---------------------------------------------------------------- Courbes et Intégrale : expressions lues
 * zone de calcul de geo_sym (256 Ko de SDRAM) : en bas les courbes et l'intégrale lues, au-dessus les calculs */
#define ARENA (256 * 1024)
/* G et l'arène vivent à des adresses fixes en SDRAM (libre de 0xC0786000 à la fin ; 0xC0786000..0xC0787FFF : flux WAV et écran de la F4 vers la F4, f4link.c), et non dans le tas LVGL :
 * une écriture tardive dans une zone de geo ne peut plus abîmer un objet LVGL. */
#define GEO_G  ((struct gw *)0xC0788000u)            /* 96 Ko au plus */
#define GEO_ZA ((void *)0xC07A0000u)                 /* ARENA : 256 Ko, jusqu'à 0xC07E0000 */
static void *ZA; static gcur CL[3]; static int nCL; static gint GI; static int gi_ok, sym_ver, cal_ver = -1; static double cal_a, cal_b;
static const int CCOL[3] = {K_BLUE, K_GRN, K_VIO};
static int blank(const char *s) { for (; *s; s++) if (*s != ' ') return 0; return 1; }
static void sym_build(void)
{
  if (!ZA) return;
  gs_arena(ZA, ARENA); nCL = 0;
  for (int i = 0; i < 3; i++) if (!blank(S.C.fs[i]) && !gs_read(&CL[nCL], S.C.fs[i], "fgh"[i], i)) nCL++;
  gi_ok = !gs_int(&GI, S.I.f); gs_keep(); sym_ver++;
}
static const gcur *cu(void) { int i = S.sl[4]; return nCL ? &CL[i < nCL - 1 ? i : nCL - 1] : NULL; }   /* courbe choisie */
static double fI(double x) { return gi_ok ? gs_eval(GI.q, x) : NAN; }
static void icalc(void)                              /* calc() du HTML, refait seulement si f, a ou b changent */
{
  if (gi_ok && (cal_ver != sym_ver || cal_a != S.I.a || cal_b != S.I.b)) { gs_calc(&GI, S.I.a, S.I.b); cal_ver = sym_ver; cal_a = S.I.a; cal_b = S.I.b; }
}
static void n4a(char *o, double v) { char t[64]; gs_n4(t, v); geo_tr(o, 40, t); }   /* n4() en ASCII */
static lv_obj_t *rowo[GEO_ROWS], *ptb[5];

static void touch(void) { dirty = 1; t_dirty = HAL_GetTick(); }

/* ---------------------------------------------------------------- repère (X, Y, fit, grid du HTML) */
static float X(gpt p) { return (float)(W / 2.0 + (p.x - ox) * k); }
static float Y(gpt p) { return (float)(H / 2.0 - (p.y - oy) * ky); }
static gpt pt(double x, double y) { gpt p = {x, y}; return p; }
static gpt pol(gpt o, double r, double a) { return pt(o.x + r * cos(a), o.y + r * sin(a)); }
static gpt mid(gpt a, gpt b, double t) { return pt(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t); }
static double dist(gpt a, gpt b) { return hypot(a.x - b.x, a.y - b.y); }
static gpt foot(gpt p, gpt a, gpt b)
{
  double ux = b.x - a.x, uy = b.y - a.y, t = ((p.x - a.x) * ux + (p.y - a.y) * uy) / (ux * ux + uy * uy);
  return mid(a, b, t);
}
static double dmin(double a, double b) { return a < b ? a : b; }
static double dmax(double a, double b) { return a > b ? a : b; }

static void fitI(void);
static void fit(void)
{
  double x0, x1, y0, y1;
  if (strchr("penb", S.t)) { k = ky = 1; ox = W / 2.0; oy = H / 2.0; step = 1; return; }
  if (S.t == 'f') { ox = S.C.ox; oy = S.C.oy; k = W / 2.0 / S.C.hx; ky = H / 2.0 / S.C.hy; return; }
  if (S.t == 'i') { fitI(); return; }
  if (S.t == 'c') { x0 = y0 = -S.r; x1 = y1 = S.r; }
  else if (S.t == 'g' || S.t == 'h') {
    x0 = y0 = -1.15; x1 = y1 = 1.15;
    if (S.t == 'h' && thn() == 6) { gpt p = pol(pt(0, 0), S.q[6][1], S.q[6][0] / DEG); x0 = dmin(x0, p.x); x1 = dmax(x1, p.x); y0 = dmin(y0, p.y); y1 = dmax(y1, p.y); }
  }
  else {
    gtri T; geo_tri(S.P, &T); gpt L[5]; int n = 3; double e = dmax(T.a, dmax(T.b, T.c));
    memcpy(L, S.P, sizeof S.P);
    if (!strcmp(hl(), "R") && T.R < 2 * e) { L[n++] = pt(T.U.x - T.R, T.U.y - T.R); L[n++] = pt(T.U.x + T.R, T.U.y + T.R); }
    if (!strcmp(hl(), "haut") && dist(T.O, T.G) < 2 * e) L[n++] = T.O;
    x0 = x1 = L[0].x; y0 = y1 = L[0].y;
    for (int i = 1; i < n; i++) { x0 = dmin(x0, L[i].x); x1 = dmax(x1, L[i].x); y0 = dmin(y0, L[i].y); y1 = dmax(y1, L[i].y); }
  }
  ox = (x0 + x1) / 2; oy = (y0 + y1) / 2;
  k = dmin((W - 70) / (x1 - x0), (H - 56) / (y1 - y0)); ky = k;
  static const double P10[21] = {1e-12, 1e-11, 1e-10, 1e-9, 1e-8, 1e-7, 1e-6, 1e-5, 1e-4, 1e-3, 1e-2, 1e-1, 1, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8},
                      M[4] = {1, 2, 5, 10};
  double q = 26 / k, e; int j = 0; while (j < 20 && P10[j + 1] <= q) j++; e = P10[j];   /* 10^floor(log10(q)) */
  step = 10 * e; for (int i = 0; i < 4; i++) if (M[i] * e >= q * .999) { step = M[i] * e; break; }
}

/* ---------------------------------------------------------------- dessin
 * passe 0 : fond, quadrillage et surfaces écrits directement dans la toile (avec transparence)
 * passe 1 : traits, arcs, points et textes par le moteur LVGL (anticrénelés) */
static int pass; static lv_layer_t layer;
static int ntx;

static uint16_t c565(uint32_t h) { return (uint16_t)(((h >> 19) & 0x1F) << 11 | ((h >> 10) & 0x3F) << 5 | ((h >> 3) & 0x1F)); }
static void blend(uint16_t *d, uint32_t c, int a)
{
  int r = (*d >> 11) & 31, g = (*d >> 5) & 63, b = *d & 31;
  int cr = (int)(c >> 19) & 31, cg = (int)(c >> 10) & 63, cb = (int)(c >> 3) & 31;
  r += (cr - r) * a / 255; g += (cg - g) * a / 255; b += (cb - b) * a / 255;
  *d = (uint16_t)(r << 11 | g << 5 | b);
}
static void span(int y, float xa, float xb, uint32_t c, int a)
{
  if (y < 0 || y >= H) return;
  int i0 = (int)ceilf(xa - .5f), i1 = (int)floorf(xb - .5f);
  if (i0 < 0) i0 = 0;
  if (i1 >= W) i1 = W - 1;
  for (int x = i0; x <= i1; x++) blend(buf + y * W + x, c, a);
}
static void fill_poly(const gpt *P, int n, int c, float opa)      /* remplissage pair-impair */
{
  if (pass != 0 || n < 3) return;
  float *px = G->px, *py = G->py, *xs = G->xs; if (n > 310) n = 310;
  float y0 = 1e9f, y1 = -1e9f;
  for (int i = 0; i < n; i++) { px[i] = X(P[i]); py[i] = Y(P[i]); if (py[i] < y0) y0 = py[i]; if (py[i] > y1) y1 = py[i]; }
  int ya = (int)ceilf(y0 - .5f), yb = (int)floorf(y1 - .5f); if (ya < 0) ya = 0; if (yb >= H) yb = H - 1;
  for (int y = ya; y <= yb; y++) {
    float yc = y + .5f; int m = 0;
    for (int i = 0, j = n - 1; i < n; j = i++)
      if ((py[i] > yc) != (py[j] > yc)) xs[m++] = px[j] + (yc - py[j]) * (px[i] - px[j]) / (py[i] - py[j]);
    for (int a = 1; a < m; a++) { float v = xs[a]; int b = a - 1; while (b >= 0 && xs[b] > v) { xs[b + 1] = xs[b]; b--; } xs[b + 1] = v; }
    for (int a = 0; a + 1 < m; a += 2) span(y, xs[a], xs[a + 1], COL[c], OPA(opa));
  }
}
static void fill_disc(gpt o, double r, int c, float opa)
{
  if (pass != 0) return;
  float cx = X(o), cy = Y(o), R = (float)(r * k);
  for (int y = (int)(cy - R) - 1; y <= (int)(cy + R) + 1; y++) {
    float d = y + .5f - cy; if (d * d > R * R) continue; float h = sqrtf(R * R - d * d);
    span(y, cx - h, cx + h, COL[c], OPA(opa));
  }
}
static void grid(void)
{
  uint16_t g = c565(COL[K_GRID]); double hx = W / 2.0 / k, hy = H / 2.0 / k;
  for (long i = (long)ceil((ox - hx) / step); i * step <= ox + hx; i++) { int x = (int)lroundf(X(pt(i * step, 0))); if (x >= 0 && x < W) for (int y = 0; y < H; y++) buf[y * W + x] = g; }
  for (long i = (long)ceil((oy - hy) / step); i * step <= oy + hy; i++) { int y = (int)lroundf(Y(pt(0, i * step))); if (y >= 0 && y < H) for (int x = 0; x < W; x++) buf[y * W + x] = g; }
}

static int clip(float *x0, float *y0, float *x1, float *y1)    /* Liang-Barsky, marge de 40 px */
{
  float t0 = 0, t1 = 1, dx = *x1 - *x0, dy = *y1 - *y0;
  float p[4] = {-dx, dx, -dy, dy}, q[4] = {*x0 + 40, W + 40 - *x0, *y0 + 40, H + 40 - *y0};
  for (int i = 0; i < 4; i++) {
    if (p[i] == 0) { if (q[i] < 0) return 0; continue; }
    float r = q[i] / p[i];
    if (p[i] < 0) { if (r > t1) return 0; if (r > t0) t0 = r; } else { if (r < t0) return 0; if (r < t1) t1 = r; }
  }
  float ax = *x0 + t0 * dx, ay = *y0 + t0 * dy; *x1 = *x0 + t1 * dx; *y1 = *y0 + t1 * dy; *x0 = ax; *y0 = ay;
  return 1;
}
static lv_opa_t sopa = LV_OPA_COVER;                 /* opacité des traits (courbe estompée de l'animation) */
static void seg(float x0, float y0, float x1, float y1, int c, int w)
{
  lv_draw_line_dsc_t d; lv_draw_line_dsc_init(&d);
  d.color = lv_color_hex(COL[c]); d.width = w; d.round_start = d.round_end = 1; d.opa = sopa;
  d.p1.x = (lv_value_precise_t)lroundf(x0); d.p1.y = (lv_value_precise_t)lroundf(y0);
  d.p2.x = (lv_value_precise_t)lroundf(x1); d.p2.y = (lv_value_precise_t)lroundf(y1);
  lv_draw_line(&layer, &d);
}
static void ln(gpt a, gpt b, int c, float w, int dash)
{
  if (pass != 1) return;
  float x0 = X(a), y0 = Y(a), x1 = X(b), y1 = Y(b);
  if (!clip(&x0, &y0, &x1, &y1)) return;
  int wi = w < 1.5f ? 1 : (int)lroundf(w * .85f);
  if (!dash) { seg(x0, y0, x1, y1, c, wi); return; }
  float L = hypotf(x1 - x0, y1 - y0); if (L < 1) return;
  for (float s = 0; s < L; s += 9) { float e = s + 5 > L ? L : s + 5; seg(x0 + (x1 - x0) * s / L, y0 + (y1 - y0) * s / L, x0 + (x1 - x0) * e / L, y0 + (y1 - y0) * e / L, c, wi); }
}
static void pl(const gpt *P, int n, int c, float w) { for (int i = 1; i < n; i++) ln(P[i - 1], P[i], c, w, 0); }
static int norm360(double a) { long v = lround(a) % 360; return (int)(v < 0 ? v + 360 : v); }
/* arc de centre o, rayon r (unités), de l'angle a à b (radians, sens direct) */
static void arcd(gpt o, double r, double a, double b, int c, float w)
{
  if (pass != 1) return;
  double R = r * k; if (R < 1) return; if (R > 4000) R = 4000;
  if (b < a) { double t = a; a = b; b = t; }
  lv_draw_arc_dsc_t d; lv_draw_arc_dsc_init(&d);
  d.color = lv_color_hex(COL[c]); d.width = w < 1.5f ? 1 : (int32_t)lroundf(w * .85f); d.rounded = 1;
  d.center.x = (int32_t)lroundf(X(o)); d.center.y = (int32_t)lroundf(Y(o)); d.radius = (uint16_t)lround(R);
  if (b - a >= 2 * PI - 1e-9) { d.start_angle = 0; d.end_angle = 360; }
  else { d.start_angle = norm360(-b * DEG); d.end_angle = norm360(-a * DEG); if (d.end_angle == d.start_angle) return; }
  lv_draw_arc(&layer, &d);
}
static void circ(gpt o, double r, int c, float w, int fillc)
{
  if (fillc >= 0) fill_disc(o, r, fillc, .18f);
  arcd(o, r, 0, 2 * PI, c, w);
}
static void disc_px(float x, float y, int r, int c, int bw, int bc, lv_opa_t opa)
{
  lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
  d.radius = LV_RADIUS_CIRCLE; d.bg_color = lv_color_hex(COL[c]); d.bg_opa = opa;
  d.border_width = bw; d.border_color = lv_color_hex(COL[bc]);
  lv_area_t a = {(int32_t)lroundf(x) - r, (int32_t)lroundf(y) - r, (int32_t)lroundf(x) + r, (int32_t)lroundf(y) + r};
  lv_draw_rect(&layer, &d, &a);
}
static void dot(gpt p, int c) { if (pass == 1) disc_px(X(p), Y(p), 3, c, 0, c, LV_OPA_COVER); }
#define SMALL (&lv_font_montserrat_12)
/* texte centré en (x, y) pixels ; clamp : gardé dans la toile */
static void txs(float x, float y, const char *t, int c, const lv_font_t *f, int clamp)
{
  if (pass != 1 || ntx >= 80) return;
  char *s = G->txb[ntx++]; strncpy(s, t, 39); s[39] = 0;
  lv_point_t sz; lv_text_get_size(&sz, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  float w = sz.x / 2.f + 3;
  if (clamp) { x = fmaxf(w, fminf(W - w, x)); y = fmaxf(10, fminf(H - 10, y)); }
  lv_draw_label_dsc_t d; lv_draw_label_dsc_init(&d);
  d.font = f; d.color = lv_color_hex(COL[c]); d.text = s; d.align = LV_TEXT_ALIGN_CENTER;
  lv_area_t a = {(int32_t)lroundf(x - sz.x / 2.f) - 2, (int32_t)lroundf(y - sz.y / 2.f), (int32_t)lroundf(x + sz.x / 2.f) + 2, (int32_t)lroundf(y + sz.y / 2.f)};
  lv_draw_label(&layer, &d, &a);
}
static void tx(gpt p, const char *t, int c, float dx, float dy) { txs(X(p) + dx * SC, Y(p) + dy * SC, t, c, FONT, 1); }
static void arcpts(gpt o, double r, double a, double b, gpt *out)   /* 73 points, comme arc() */
{
  for (int i = 0; i < 73; i++) out[i] = pol(o, r, a + (b - a) * i / 72);
}

/* ---------------------------------------------------------------- figures (DR du HTML) */
static int on(const char *x) { return !strcmp(hl(), x); }
static int tr0(double v) { return v != 0 && !isnan(v); }
static char sayb[96];

static int dr_c(void)
{
  double r = S.r, t = S.al / DEG, m = t / 2; char s[40], v[32];
  gpt O = pt(0, 0), A = pt(r, 0), B = pol(O, r, t), ar[74];
  circ(O, r, on("perim") ? K_RED : K_BLUE, on("perim") ? 5 : 2.5f, on("aire") ? K_RED : -1);
  arcpts(O, r, 0, t, ar + 1);
  if (on("secteur")) { ar[0] = O; fill_poly(ar, 74, K_RED, .2f); }
  if (on("segment")) fill_poly(ar + 1, 73, K_RED, .2f);
  if (on("arc") || on("secteur") || on("segment")) arcd(O, r, 0, t, K_RED, 4);
  ln(O, A, K_BLUE, 2, 0); ln(O, B, K_BLUE, 2, 0);
  ln(A, B, on("corde") || on("segment") ? K_RED : K_BLUE, on("corde") ? 4 : 2, !(on("corde") || on("segment")));
  if (on("diam")) ln(pt(-r, 0), A, K_RED, 4, 0);
  if (on("fleche")) { ln(pol(O, r * cos(m), m), pol(O, r, m), K_RED, 4, 0); tx(pol(O, r, m), "f", K_RED, (float)(18 * cos(m)), (float)(-18 * sin(m))); }
  if (on("inscrit")) {
    gpt M = pol(O, r, m + PI); ln(M, A, K_RED, 3, 0); ln(M, B, K_RED, 3, 0); dot(M, K_RED);
    tx(M, "M", K_RED, (float)(16 * cos(m + PI)), (float)(-16 * sin(m + PI)));
    geo_n(v, S.al / 2.0); strcat(v, "\xC2\xB0"); tx(M, v, K_RED, (float)(46 * cos(m)), (float)(-46 * sin(m)));
  }
  arcd(O, 28 * SC / k, 0, t, K_BLUE, 2); dot(O, K_INK); tx(O, "O", K_INK, -12, 14);
  tx(pol(O, 50 * SC / k, m), "alpha", K_INK, 0, 0);
  geo_n(v, r); snprintf(s, sizeof s, "r = %s", v); tx(pt(r / 2, 0), s, K_BLUE, 8, 16);
  tx(A, "A", K_INK, 20, 16); tx(B, "B", K_INK, (float)(22 * cos(t)), (float)(-22 * sin(t)));
  snprintf(sayb, sizeof sayb, "%s. Glissez pour bouger %s.", sel() ? "B : angle" : "A : rayon", sel() ? "B" : "A");
  HP[0] = A; HP[1] = B; return 2;
}

static void sq(gpt f, gpt a, gpt p)          /* petit carré d'angle droit */
{
  double z = 9 * SC / k, d = dist(f, p);
  if (dist(f, a) <= 1e-9 || d < 1e-9) return;
  gpt i = mid(f, a, z / dist(f, a)), j = mid(f, p, z / d), Q[3] = {i, pt(i.x + j.x - f.x, i.y + j.y - f.y), j};
  pl(Q, 3, K_RED, 1.5f);
}
static int dr_t(void)
{
  gtri T; geo_tri(S.P, &T); const gpt *P = S.P; char s[40], v[32];
  static const int E[3][2] = {{1, 2}, {0, 2}, {0, 1}};
  const double ang[3] = {T.A, T.B, T.C}, sid[3] = {T.a, T.b, T.c};
  int W3 = on("per") || on("heron") || on("pyth") || on("sinus");
  if (on("aire") || on("heron")) fill_poly(P, 3, K_RED, .2f); else fill_poly(P, 3, K_BLUE, .07f);
  for (int i = 0; i < 3; i++) ln(P[i], P[(i + 1) % 3], W3 ? K_RED : K_BLUE, W3 ? 4 : 2.5f, 0);
  for (int i = 0; i < 3; i++) {
    gpt p = P[i], u = P[E[i][0]], w = P[E[i][1]];
    if (on("haut") || (on("aire") && i == 2)) {
      gpt f = foot(p, u, w);
      ln(f, dist(f, u) < dist(f, w) ? u : w, K_RED, 1.5f, 1); ln(p, f, K_RED, 3, 0); sq(f, dist(f, u) > dist(f, w) ? u : w, p);
      if (on("haut")) ln(p, T.O, K_RED, 1.5f, 1); else tx(mid(p, f, .5), "h", K_RED, 14, 0);
    }
    if (on("med")) { ln(p, mid(u, w, .5), K_RED, 3, 0); dot(mid(u, w, .5), K_RED); }
    if (on("r")) ln(p, T.I, K_RED, 2, 1);
    if (on("R")) { ln(mid(u, w, .5), T.U, K_RED, 2, 1); dot(mid(u, w, .5), K_RED); }
    double a1 = atan2(u.y - p.y, u.x - p.x), da = atan2(w.y - p.y, w.x - p.x) - a1;
    da = da > PI ? da - 2 * PI : da < -PI ? da + 2 * PI : da;
    int hot = on("ang") || on("sinus") || (on("kashi") && i == 2), rr = fabs(fabs(da) * DEG - 90) < .05, c = hot ? K_RED : K_BLUE;
    if (rr) { gpt Q[3] = {pol(p, 14 * SC / k, a1), pol(p, 14 * SC * sqrt(2) / k, a1 + da / 2), pol(p, 14 * SC / k, a1 + da)}; pl(Q, 3, c, 2); }
    else arcd(p, 20 * SC / k, a1, a1 + da, c, hot ? 4 : 2);
    if (!on("haut") && !on("med")) { geo_n(v, ang[i]); strcat(v, "\xC2\xB0"); tx(pol(p, 44 * SC / k, a1 + da / 2), v, c, 0, 0); }
    double q = dist(p, T.I); if (q == 0) q = 1;
    char nm[2] = {(char)('A' + i), 0}; tx(p, nm, K_INK, (float)((p.x - T.I.x) / q * 24), (float)(-(p.y - T.I.y) / q * 24));
    gpt M = mid(u, w, .5), f = foot(T.I, u, w); double z = dist(T.I, f); if (z == 0) z = 1;
    geo_n(v, sid[i]); snprintf(s, sizeof s, "%c = %s", 'a' + i, v);
    tx(M, s, W3 ? K_RED : K_BLUE, (float)((f.x - T.I.x) / z * 30), (float)(-(f.y - T.I.y) / z * 16));
  }
  if (on("r")) { circ(T.I, T.r, K_RED, 3, -1); dot(T.I, K_RED); tx(T.I, "I", K_RED, 0, -14); }
  if (on("R")) { circ(T.U, T.R, K_RED, 3, -1); dot(T.U, K_RED); tx(T.U, "O", K_RED, 0, -14); }
  if (on("med")) { dot(T.G, K_INK); tx(T.G, "G", K_INK, 15, -13); }
  if (on("haut")) { dot(T.O, K_INK); tx(T.O, "H", K_INK, 15, -13); }
  snprintf(sayb, sizeof sayb, "Triangle %s. Glissez pour bouger %c.", geo_tri_kind(&T), 'A' + sel());
  for (int i = 0; i < 3; i++) HP[i] = P[i];
  return 3;
}

/* ---------------------------------------------------------------- Trigo (DR.g du HTML) */
static void dg(char *o, double v) { geo_n(o, v); strcat(o, "\xC2\xB0"); }
static int dr_g(void)
{
  double t = S.th / DEG, c = cos(t), s = sin(t); gpt O = pt(0, 0), M = pt(c, s), Hh = pt(c, 0), ar[73];
  int td = fabs(c) > 1e-9, id = on("id"), oc = on("cos") || id, os = on("sin") || id; char v[32];
  ln(pt(-9, 0), pt(9, 0), K_DIM, 1.5f, 0); ln(pt(0, -9), pt(0, 9), K_DIM, 1.5f, 0); circ(O, 1, K_BLUE, 2.5f, -1);
  { gpt T3[3] = {O, Hh, M}; fill_poly(T3, 3, id ? K_RED : K_BLUE, id ? .2f : .08f); }
  ln(O, M, id ? K_RED : K_BLUE, id ? 4 : 2.5f, 0);
  ln(O, Hh, oc ? K_RED : K_BLUE, oc ? 5 : 3, 0); ln(Hh, M, os ? K_RED : K_BLUE, os ? 5 : 3, 0); ln(M, pt(0, s), K_DIM, 1.5f, 1);
  if (on("tan") && td) {
    gpt q = pt(1, s / c); ln(pt(1, -9), pt(1, 9), K_DIM, 1, 0); ln(O, q, K_RED, 1.5f, 1); ln(pt(1, 0), q, K_RED, 5, 0);
    tx(pt(1, dmax(-1, dmin(1, q.y / 2))), "tan", K_RED, 24, 0);
  }
  arcpts(O, 30 * SC / k, 0, t, ar); pl(ar, 73, on("rad") ? K_RED : K_BLUE, 2);
  if (on("rad")) { arcpts(O, 1, 0, t, ar); pl(ar, 73, K_RED, 4); }
  tx(pol(O, 48 * SC / k, t / 2), "theta", K_INK, 0, 0);
  tx(pt(c / 2, 0), "cos", on("cos") ? K_RED : K_BLUE, 0, s < 0 ? -14 : 15);
  tx(pt(c, s / 2), "sin", on("sin") ? K_RED : K_BLUE, c < 0 ? -20 : 20, 0);
  tx(pt(1, 0), "1", K_DIM, 12, 14); tx(pt(0, 1), "1", K_DIM, -12, -12);
  tx(M, "M", K_INK, (float)(22 * c), (float)(-22 * s)); dot(O, K_INK); tx(O, "O", K_INK, c < 0 ? 12 : -12, s < 0 ? -14 : 14);
  if (fabs(c) > .15 && fabs(s) > .15) tx(Hh, "H", K_INK, c < 0 ? -13 : 13, s < 0 ? -14 : 14);
  dg(v, S.th); snprintf(sayb, sizeof sayb, "theta = %s. Glissez partout pour bouger M.", v);
  HP[0] = M; return 1;
}

/* ---------------------------------------------------------------- Théorèmes (DR.h du HTML) */
/* marque de l'angle en v entre p et w (arc ou petit carré), avec sa valeur si txt */
static void an(gpt v, gpt p, gpt w, int c, double R, int txt)
{
  double a = atan2(p.y - v.y, p.x - v.x), d = geo_sho(a * DEG, atan2(w.y - v.y, w.x - v.x) * DEG) / DEG; char s[32];
  if (fabs(fabs(d) * DEG - 90) < .01) { gpt Q[3] = {pol(v, 15 * SC / k, a), pol(v, 15 * SC * sqrt(2) / k, a + d / 2), pol(v, 15 * SC / k, a + d)}; pl(Q, 3, c, 2.5f); }
  else { gpt A[73]; arcpts(v, R * SC / k, a, a + d, A); pl(A, 73, c, 2.5f); }
  if (txt) { dg(s, fabs(d) * DEG); tx(pol(v, (R + 24) * SC / k, a + d / 2), s, c, 0, 0); }
}
static void lab(gpt p, const char *t, int c) { double l = hypot(p.x, p.y); if (l == 0) l = 1; tx(p, t, c, (float)(p.x / l * 23), (float)(-p.y / l * 23)); }
static void cen(float dx, float dy) { dot(pt(0, 0), K_INK); tx(pt(0, 0), "O", K_INK, dx, dy); }
static void AR(double a, double w) { gpt A[73]; arcpts(pt(0, 0), 1, a / DEG, (a + w) / DEG, A); pl(A, 73, K_RED, 6); }
static void tg(gpt p) { double a = atan2(p.y, p.x); ln(pol(p, 3, a + PI / 2), pol(p, 3, a - PI / 2), K_GRN, 3, 0); }
static void polyo(const gpt *P, int n, int c, float w) { for (int i = 0; i < n; i++) ln(P[i], P[(i + 1) % n], c, w, 0); }
static int dr_h(void)
{
  int h = thn(), np = (int)strlen(THP[h]); const double *q = S.q[h]; gpt O = pt(0, 0), P[5]; char v[32];
  if (h == 6) P[0] = pol(O, q[1], q[0] / DEG); else for (int i = 0; i < np; i++) P[i] = pol(O, 1, q[i] / DEG);
  gpt A = P[0], B = P[np > 1 ? 1 : 0], C = P[np > 2 ? 2 : 0], E = P[np > 3 ? 3 : 0], K = P[np > 4 ? 4 : 0];
  circ(O, 1, K_BLUE, 2.5f, -1);
  if (h == 1) {
    double s, w; geo_sp(q[0], q[1], q[2], &s, &w); double m = (s + w / 2) / DEG; gpt T1[3] = {O, A, C}, T2[3] = {O, B, C}, ar[73];
    AR(s, w); fill_poly(T1, 3, K_VIO, .15f); fill_poly(T2, 3, K_BLUE, .15f);
    ln(C, A, K_BLUE, 3, 0); ln(C, B, K_BLUE, 3, 0); ln(O, C, K_VIO, 2, 1); ln(O, A, K_RED, 3, 0); ln(O, B, K_RED, 3, 0);
    arcpts(O, 24 * SC / k, s / DEG, (s + w) / DEG, ar); pl(ar, 73, K_RED, 2.5f);
    dg(v, w); tx(pol(O, 46 * SC / k, m), v, K_RED, 0, 0); an(C, A, B, K_BLUE, 30, 1); dot(O, K_INK); tx(pol(O, 17 * SC / k, m + PI * .75), "O", K_INK, 0, 0);
  }
  if (h == 2) {
    gpt Z = pt(-A.x, -A.y), T[3] = {A, Z, B}; fill_poly(T, 3, K_BLUE, .1f);
    ln(A, Z, K_RED, 4, 0); ln(A, B, K_BLUE, 3, 0); ln(Z, B, K_BLUE, 3, 0); an(B, A, Z, K_RED, 22, 1);
    cen(0, B.y > 0 ? 18 : -18); dot(Z, K_INK); lab(Z, "B", K_INK);
  }
  if (h == 3) {
    double s, w; geo_sp(q[0], q[1], q[2], &s, &w); AR(s, w); ln(A, B, K_RED, 3, 0);
    const gpt pp[3] = {C, E, K}; const int cc[3] = {K_GRN, K_BLUE, K_VIO};
    for (int i = 0; i < 3; i++) { ln(pp[i], A, cc[i], 3, 0); ln(pp[i], B, cc[i], 3, 0); an(pp[i], A, B, cc[i], 24, 1); }
    dot(O, K_INK);
  }
  if (h == 4) { fill_poly(P, 4, K_BLUE, .08f); polyo(P, 4, K_BLUE, 3); an(A, B, E, K_RED, 24, 1); an(C, B, E, K_RED, 24, 1); an(B, A, C, K_GRN, 24, 1); an(E, A, C, K_GRN, 24, 1); }
  if (h == 5) { tg(A); ln(O, A, K_RED, 4, 0); an(A, O, pol(A, 1, q[0] / DEG + PI / 2), K_RED, 22, 1); cen(0, 16); }
  if (h == 6) {
    double a = q[0] / DEG, vv = acos(1 / q[1]); gpt Q = pol(O, 1, a + vv), T = pol(O, 1, a - vv);
    ln(O, A, K_DIM, 2, 1); ln(O, Q, K_BLUE, 3, 0); ln(O, T, K_BLUE, 3, 0); ln(A, Q, K_RED, 4, 0); ln(A, T, K_RED, 4, 0);
    an(Q, O, A, K_BLUE, 20, 0); an(T, O, A, K_BLUE, 20, 0); dot(Q, K_INK); dot(T, K_INK); lab(Q, "S", K_INK); lab(T, "T", K_INK);
    tx(O, "O", K_INK, (float)(-15 * cos(a)), (float)(15 * sin(a))); dot(O, K_INK);
    geo_n(v, S.r * sqrt(q[1] * q[1] - 1));
    tx(mid(Q, A, .5), v, K_RED, (float)(30 * cos(a + vv)), (float)(-20 * sin(a + vv)));
    tx(mid(T, A, .5), v, K_RED, (float)(30 * cos(a - vv)), (float)(-20 * sin(a - vv)));
  }
  if (h == 7) {
    double s, w; geo_sp(q[0], q[1], q[2], &s, &w); int d = s == q[0] ? 1 : -1;
    tg(A); AR(s, w); fill_poly(P, 3, K_BLUE, .08f); ln(C, A, K_BLUE, 3, 0); ln(C, B, K_BLUE, 3, 0); ln(A, B, K_RED, 4, 0);
    an(C, A, B, K_RED, 26, 1); an(A, B, pol(A, 1, q[0] / DEG + d * PI / 2), K_RED, 30, 1); dot(O, K_INK);
  }
  if (h == 8) {
    gpt M = mid(A, B, .5); double a = atan2(B.y - A.y, B.x - A.x) + PI / 2, l = hypot(M.x, M.y); if (l == 0) l = 1;
    ln(O, A, K_DIM, 2, 1); ln(O, B, K_DIM, 2, 1); ln(A, B, K_BLUE, 4, 0); ln(O, M, K_RED, 4, 0); an(M, O, B, K_RED, 20, 0);
    gpt t1 = mid(A, M, .5), t2 = mid(M, B, .5);
    ln(pol(t1, 8 * SC / k, a), pol(t1, -8 * SC / k, a), K_VIO, 3, 0); ln(pol(t2, 8 * SC / k, a), pol(t2, -8 * SC / k, a), K_VIO, 3, 0);
    dot(M, K_INK); tx(M, "M", K_INK, (float)(M.x / l * 18), (float)(-M.y / l * 18)); dot(O, K_INK); tx(O, "O", K_INK, (float)(-M.x / l * 16), (float)(M.y / l * 16));
  }
  for (int i = 0; i < np; i++) { char nm[2] = {THP[h][i], 0}; lab(P[i], nm, K_INK); }
  snprintf(sayb, sizeof sayb, "Glissez partout pour bouger %c.", THP[h][sel()]);
  memcpy(HP, P, sizeof(gpt) * (size_t)np); return np;
}
/* énoncé et explication des théorèmes (TH du HTML, sans accents) */
static const char *const THE[9][2] = {{"", ""},
  {"L'angle au centre vaut le double de l'angle inscrit qui intercepte le meme arc.", "OA = OB = OC, donc OAC et OBC sont isoceles. En prolongeant CO, chaque angle exterieur en O vaut deux fois l'angle en C."},
  {"Si AB est un diametre, tout triangle ABC inscrit est rectangle en C.", "L'angle au centre AOB est plat : 180\xC2\xB0. L'angle inscrit en vaut la moitie : 90\xC2\xB0."},
  {"Tous les angles inscrits du meme cote d'une corde AB sont egaux.", "Chacun vaut la moitie du meme angle au centre AOB."},
  {"Dans un quadrilatere inscrit, deux angles opposes sont supplementaires.", "Les angles en A et C interceptent deux arcs qui forment le cercle entier, 360\xC2\xB0. La moitie donne 180\xC2\xB0."},
  {"La tangente est perpendiculaire au rayon au point de contact T.", "T est le point de la tangente le plus proche de O, et le plus court chemin vers une droite est la perpendiculaire."},
  {"Les deux tangentes menees d'un point exterieur P ont la meme longueur.", "OSP et OTP sont rectangles, avec la meme hypotenuse OP et OS = OT. Ils sont donc superposables."},
  {"L'angle entre la tangente en A et la corde AB egale l'angle inscrit ACB, de l'autre cote de la corde.", "La tangente est perpendiculaire a OA et le triangle OAB est isocele : l'angle qui reste vaut la moitie de l'angle au centre AOB."},
  {"La perpendiculaire menee du centre a une corde la coupe en son milieu M.", "OA = OB, donc OAB est isocele : sa hauteur issue de O est aussi sa mediane."}};

/* ---------------------------------------------------------------- Courbes et Intégrale (DR.f, DR.i du HTML) */
static void gridxy(double sx, double sy)             /* quadrillage aux pas sx, sy (unités) */
{
  if (pass != 0) return;
  uint16_t g = c565(COL[K_GRID]); double xl = ox - W / 2.0 / k, xr = ox + W / 2.0 / k, yb = oy - H / 2.0 / ky, yt = oy + H / 2.0 / ky;
  for (long i = (long)ceil(xl / sx); i * sx <= xr; i++) { int x = (int)lroundf(X(pt(i * sx, 0))); if (x >= 0 && x < W) for (int y = 0; y < H; y++) buf[y * W + x] = g; }
  for (long i = (long)ceil(yb / sy); i * sy <= yt; i++) { int y = (int)lroundf(Y(pt(0, i * sy))); if (y >= 0 && y < H) for (int x = 0; x < W; x++) buf[y * W + x] = g; }
}
static void ntick(char *o, double v)                 /* nt() de DR.f : 0, 1e+5 ou n4 */
{
  double a = fabs(v);
  if (a < 1e-12) { strcpy(o, "0"); return; }
  if (a >= 1e5 || a < 1e-3) {
    int e = (int)floor(log10(a)); double m = floor(a / pow(10, e) + .5); if (m >= 10) { m = 1; e++; }
    snprintf(o, 24, "%s%de%c%d", v < 0 ? "-" : "", (int)m, e < 0 ? '-' : '+', e < 0 ? -e : e); return;
  }
  n4a(o, v);
}
static int aon;                                      /* animation de l'allure en cours (ANI du HTML) */
static double ani, anx;
typedef double (*fx_t)(const void *, double);
static double fx_cur(const void *u, double x) { return gs_eval(((const gcur *)u)->q, x); }
static double fx_der(const void *u, double x) { return gs_eval(((const gcur *)u)->d, x); }
static double fx_pri(const void *u, double x) { return gs_F((const gcur *)u, x); }
static double fx_prn(const void *h, double x) { return gs_priN_at(h, x); }
static double fx_int(const void *u, double x) { (void)u; return fI(x); }
/* plot() du HTML : courbe coupée aux trous et aux sauts, bords affinés (ed), pointillés (dash), arrêtée à ANI (an) */
static void plot(fx_t f, const void *u, int c, float w, int dash, int an, int ed)
{
  if (pass != 1) return;
  double xl = ox - W / 2.0 / k, lo = oy - 3.0 * H / ky, hi = oy + 3.0 * H / ky, py = 0, pv = NAN, last = 0;
  int n = 0, wi = w < 1.5f ? 1 : (int)lroundf(w * .85f); float lx = 0, ly = 0, L = 0;
  /* trait plein : les points presque alignés sont regroupés (écart < 0,35 px) -> beaucoup moins de segments LVGL */
  float ax = 0, ay = 0; int pend = 0;
#define FLUSH() do { if (pend) { seg(ax, ay, lx, ly, c, wi); ax = lx; ay = ly; } } while (0)   /* pend reste : le point courant attend */
#define PUT(x_, y_) do { float qx = X(pt((x_), 0)), qy = Y(pt(0, dmax(lo, dmin(hi, (y_))))); \
    if (!n) { ax = qx; ay = qy; pend = 0; } \
    else if (dash) { if (fmodf(L, 12) < 7) seg(lx, ly, qx, qy, c, wi); L += hypotf(qx - lx, qy - ly); } \
    else if (pend) { float dx = qx - ax, dy = qy - ay, d = hypotf(dx, dy); \
      if (d > 60 || fabsf((lx - ax) * dy - (ly - ay) * dx) > .35f * d || (lx - ax) * dx + (ly - ay) * dy < 0) FLUSH(); } \
    else pend = 1; \
    lx = qx; ly = qy; n++; } while (0)
  for (int i = 0; i <= W + 1; i += 2) {
    double x = xl + i / k, y = f(u, x);
    if (an && aon && x > ani) break;
    if (!isfinite(y)) {
      if (n && ed) { double a = last, b = x; for (int j = 0; j < 30; j++) { double m = (a + b) / 2; if (isfinite(f(u, m))) a = m; else b = m; } PUT(a, f(u, a)); }
      FLUSH(); n = 0; L = 0; pv = x; continue;
    }
    if (n && fabs(y - py) * ky > H * 1.2 && y * py < 0) { FLUSH(); n = 0; L = 0; }
    if (!n && ed && !isnan(pv)) { double a = x, b = pv; for (int j = 0; j < 30; j++) { double m = (a + b) / 2; if (isfinite(f(u, m))) a = m; else b = m; } PUT(a, f(u, a)); }
    pv = NAN; PUT(x, y); py = y; last = x;
  }
  FLUSH();
#undef PUT
#undef FLUSH
}
static int dr_f(void)
{
  const gcur *u = cu(); char b[96];
  double xl = ox - W / 2.0 / k, xr = ox + W / 2.0 / k, yb = oy - H / 2.0 / ky, yt = oy + H / 2.0 / ky, sx = gs_nice(52 / k), sy = gs_nice(38 / ky);
  double l = S.C.ox - S.C.hx, r = S.C.ox + S.C.hx, x = S.C.x;
  gridxy(sx, sy);
  if (pass != 1) return 1;
  ln(pt(xl, 0), pt(xr, 0), K_DIM, 1.8f, 0); ln(pt(0, yb), pt(0, yt), K_DIM, 1.8f, 0);
  HP[0] = pt(x, 0);
  if (!u) { strcpy(sayb, "Entrez une equation (Saisir)."); return 1; }
  size_t mk = gs_mark(); const void *FPh = NULL; fx_t FP = NULL;
  for (int j = 0; j < nCL; j++) if (CL[j].i != u->i) plot(fx_cur, &CL[j], CCOL[CL[j].i], 2.5f, 0, 0, 1);
  if (on("pri")) { if (u->P) { FP = fx_pri; FPh = u; } else if ((FPh = gs_priN(u, l, r))) FP = fx_prn; }
  if (on("der")) plot(fx_der, u, K_RED, 2.5f, 1, 1, 1);
  if (FP) plot(FP, FPh, K_RED, 2.5f, 1, 1, 1);
  if (aon) { sopa = OPA(.22f); plot(fx_cur, u, CCOL[u->i], 2, 0, 0, 1); sopa = LV_OPA_COVER; }
  plot(fx_cur, u, CCOL[u->i], 3.5f, 0, 1, 1);
  { float ay = fmaxf(16, fminf(H - 10, Y(pt(0, 0)) + 14));               /* graduations */
    for (long i = (long)ceil(xl / sx); i * sx <= xr; i++) { float p = X(pt(i * sx, 0)); if (i && p > 16 && p < W - 14) { ntick(b, i * sx); txs(p, ay, b, K_DIM, SMALL, 0); } }
    for (long i = (long)ceil(yb / sy); i * sy <= yt; i++) {
      float q = Y(pt(0, i * sy)), tl; ntick(b, i * sy); tl = strlen(b) * 3.6f;
      float p = fmaxf(tl + 6, fminf(W - tl - 6, X(pt(0, 0)) - tl - 7));
      if (q > 12 && q < H - 12 && fabsf(q - ay) > 12) txs(p, q, b, K_DIM, SMALL, 0);
    } }
  double y = gs_eval(u->q, x); int df = isfinite(y); gpt M = pt(x, df ? y : 0);
  if (df && !on("der")) { ln(pt(x, 0), M, K_INK, 1.3f, 1); ln(pt(0, y), M, K_INK, 1.3f, 1); }
  if (on("tng") && df) { double m = gs_eval(u->d, x); if (isfinite(m)) ln(pt(xl, y + m * (xl - x)), pt(xr, y + m * (xr - x)), K_RED, 3, 0); }
  double PX[13], PY[13]; int PS[13], np = 0, zr = on("zer");
  if (zr) { np = gs_zeros(u, NULL, l, r, PX, 13); for (int j = 0; j < np && j < 13; j++) { PY[j] = 0; PS[j] = 0; } }
  else if (on("ext")) np = gs_extr(u, l, r, PX, PY, PS, 13);
  else if (on("itr")) for (int v = 0; v < nCL; v++) {
    if (CL[v].i == u->i) continue;
    int m0 = np < 13 ? np : 13, c = gs_zeros(u, &CL[v], l, r, PX + m0, 13 - m0);
    for (int j = m0; j < m0 + c && j < 13; j++) { PY[j] = gs_eval(u->q, PX[j]); PS[j] = 0; }
    np += c;
  }
  if (aon && df) {
    double m = gs_eval(u->d, x);
    if (isfinite(m)) { double a = atan2(m * ky, k), d = 46 * SC; ln(pt(x - d * cos(a) / k, y - d * sin(a) / ky), pt(x + d * cos(a) / k, y + d * sin(a) / ky), m > 0 ? K_GRN : K_RED, 4, 0); }
    if (FP && isfinite(FP(FPh, x))) dot(pt(x, FP(FPh, x)), K_RED);
  }
  if (on("der") && df && isfinite(gs_eval(u->d, x))) dot(pt(x, gs_eval(u->d, x)), K_RED);
  if (np <= 12) for (int j = 0; j < np; j++) {
    if (aon && PX[j] > ani) continue;
    gpt p = pt(PX[j], PY[j]); disc_px(X(p), Y(p), 6, K_BG, 3, K_RED, LV_OPA_COVER);
    if (np < 6) { if (zr) n4a(b, PX[j]); else { char s1[32], s2[32]; geo_n(s1, PX[j]); geo_n(s2, PY[j]); snprintf(b, sizeof b, "(%s ; %s)", s1, s2); }
      tx(p, b, K_RED, 0, PS[j] < 0 ? 22 : -20); }
  }
  { float LX[3], LY[3]; int nl = 0; static const double TT[5] = {.78, .14, .64, .3, .5};          /* noms des courbes */
    for (int v = 0; v < nCL; v++) for (int t = 0; t < 5; t++) {
      double z = xl + (xr - xl) * TT[t], w = gs_eval(CL[v].q, z); float qx = X(pt(z, 0)), qy = Y(pt(0, w)); int hit = 0;
      if (!isfinite(w) || !(qy > 24 && qy < H - 24)) continue;
      for (int j = 0; j < nl; j++) if (fabsf(LX[j] - qx) < 30 && fabsf(LY[j] - qy) < 24) hit = 1;
      if (hit) continue;
      LX[nl] = qx; LY[nl] = qy; nl++; char nm[2] = {CL[v].nm, 0}; tx(pt(z, w), nm, CCOL[CL[v].i], -12, -14); break;
    } }
  if (df) tx(M, "M", K_INK, 17, -17);
  { char v1[40], v2[40]; double m = gs_eval(u->d, x); n4a(v1, x); n4a(v2, y);              /* ligne d'aide */
    if (aon && df) {
      if (on("pri")) snprintf(sayb, sizeof sayb, "%c %s", u->nm, y > 0 ? "> 0 : F monte" : y < 0 ? "< 0 : F descend" : "= 0");
      else if (isfinite(m)) { char v3[40]; n4a(v3, m); snprintf(sayb, sizeof sayb, "%c %s : %c' = %s", u->nm, fabs(m) < 1e-3 ? "est plate" : m > 0 ? "monte" : "descend", u->nm, v3); }
      else snprintf(sayb, sizeof sayb, "%c(%s) = %s", u->nm, v1, v2);
    } else if (df) snprintf(sayb, sizeof sayb, "%c(%s) = %s", u->nm, v1, v2);
    else snprintf(sayb, sizeof sayb, "%c n'est pas definie en x = %s", u->nm, v1); }
  gs_release(mk);
  HP[0] = M; return 1;
}
static double ilo, ihi;
static void reg(int mode, int c)                     /* surface entre la courbe (y, y+ ou y-) et l'axe */
{
  if (pass != 0) return;
  gpt *P = G->rg; int n = 0; double lo = oy - 3.0 * H / ky, hi = oy + 3.0 * H / ky;
  P[n++] = pt(ilo, 0);
  for (int i = 0; i <= 240; i++) { double x = ilo + (ihi - ilo) * i / 240, y = fI(x); y = mode == 1 ? dmax(0, y) : mode == 2 ? dmin(0, y) : y; P[n++] = pt(x, dmax(lo, dmin(hi, y))); }
  P[n++] = pt(ihi, 0); fill_poly(P, n, c, .28f);
}
static double bigx(int s, int *ok)                   /* big() de DR.i : milieu de la plus grande bosse */
{
  double B = 0, X0 = 0, run = 0, st = ilo;
  for (int i = 0; i <= 200; i++) {
    double x = ilo + (ihi - ilo) * i / 200, y = s * fI(x);
    if (y > 0) {
      if (!tr0(run)) st = x;
      run += y;
      if (run > B) { B = run; double m = 0, w = 0; for (int j = 0; j <= 40; j++) { double q = st + (x - st) * j / 40, v = dmax(0, s * fI(q)); m += q * v; w += v; } X0 = m / w; }
    } else run = 0;
  }
  *ok = B != 0; return X0;
}
static int dr_i(void)
{
  icalc();
  double a = S.I.a, b = S.I.b, xl = ox - W / 2.0 / k, xr = ox + W / 2.0 / k, yb = oy - H / 2.0 / ky, yt = oy + H / 2.0 / ky;
  double sx = gs_nice(52 / k), sy = gs_nice(38 / ky), lo = oy - 3.0 * H / ky, hi = oy + 3.0 * H / ky; int N = S.I.n, ok = gi_ok && !GI.bad_; char t[64], v[40];
#define CY(y_) dmax(lo, dmin(hi, (y_)))
  ilo = dmin(a, b); ihi = dmax(a, b);
  gridxy(sx, sy);
  ln(pt(xl, 0), pt(xr, 0), K_DIM, 1.5f, 0); ln(pt(0, yb), pt(0, yt), K_DIM, 1.5f, 0);
  if (ok && ihi > ilo) {
    if (on("rect") || on("trap")) {
      double d = (b - a) / N;
      for (int i = 0; i < N; i++) {
        double x = a + i * d, y = fI(x), z = on("trap") ? fI(x + d) : y; gpt P[4] = {pt(x, 0), pt(x, CY(y)), pt(x + d, CY(z)), pt(x + d, 0)};
        int c = y + z < 0 ? K_RED : K_BLUE; fill_poly(P, 4, c, .28f); polyo(P, 4, c, 1.2f);
      }
    } else if (on("moy")) {
      double m = GI.v / (b - a); gpt P[4] = {pt(ilo, 0), pt(ilo, m), pt(ihi, m), pt(ihi, 0)};
      reg(0, K_BLUE); fill_poly(P, 4, K_RED, .28f); polyo(P, 4, K_RED, 1.2f); ln(pt(ilo, m), pt(ihi, m), K_RED, 4, 0);
      n4a(v, m); snprintf(t, sizeof t, "m = %s", v); tx(pt((ilo + ihi) / 2, m), t, K_RED, 0, -14);
    } else {
      reg(1, K_BLUE); reg(2, K_RED);
      if (!on("acc") && pass == 1) for (int s = 1; s >= -1; s -= 2) {
        int f; double x = bigx(s, &f); if (f && fabs(fI(x)) * ky > 34 * SC) tx(pt(x, fI(x) / 2.4), s > 0 ? "+" : "-", s > 0 ? K_BLUE : K_RED, 0, 0);
      }
    }
    if (on("acc") && pass == 1) {
      gpt *A = G->rg; double s = 0, z = fI(a); A[0] = pt(a, 0);
      for (int i = 1; i <= 300; i++) { double x = a + (b - a) * i / 300, y = fI(x); s += (z + y) / 2 * (b - a) / 300; z = y; A[i] = pt(x, CY(s)); }
      pl(A, 301, K_VIO, 3.5f); tx(A[300], "A(x)", K_VIO, b > a ? -26 : 26, -16);
    }
    ln(pt(a, 0), pt(a, CY(fI(a))), K_INK, 1.5f, 1); ln(pt(b, 0), pt(b, CY(fI(b))), K_INK, 1.5f, 1);
  }
  plot(fx_int, NULL, K_BLUE, 3, 0, 0, 0);
  if (pass == 1) {
    for (long i = (long)ceil(xl / sx); i * sx <= xr; i++) { float x = X(pt(i * sx, 0)); if (x > 34 && x < W - 14) { n4a(v, i * sx); txs(x, H - 10, v, K_DIM, SMALL, 0); } }
    for (long i = (long)ceil(yb / sy); i * sy <= yt; i++) { float y = Y(pt(0, i * sy)); if (y > 14 && y < H - 24) { n4a(v, i * sy); txs(20, y, v, K_DIM, SMALL, 0); } }
    n4a(v, a); snprintf(t, sizeof t, "a = %s", v); tx(pt(a, 0), t, K_INK, 0, 24);
    n4a(v, b); snprintf(t, sizeof t, "b = %s", v); tx(pt(b, 0), t, K_INK, 0, fabsf(X(pt(a, 0)) - X(pt(b, 0))) < 80 ? 44 : 24);
    if (!gi_ok) strcpy(sayb, "Entrez une equation (Saisir).");
    else if (ok) { n4a(v, GI.v); snprintf(sayb, sizeof sayb, "Integrale = %s. Glissez pour bouger %c.", v, "ab"[sel()]); }
    else { n4a(v, GI.bad); snprintf(sayb, sizeof sayb, "f n'est pas definie en x ~ %s. Changez a ou b.", v); }
  }
#undef CY
  HP[0] = pt(a, 0); HP[1] = pt(b, 0); return 2;
}

static double jround(double v);
/* ---------------------------------------------------------------- Piston et Électricité : figures en pixels
 * (k = 1, comme le HTML : les coordonnées du SVG sont celles de la toile ; tout est tracé en passe 1, dans l'ordre) */
static int pix(void) { return S.t == 'p' || S.t == 'e' || S.t == 'n' || S.t == 'b'; }
static int lw_(float w) { return w < 1.5f ? 1 : (int)lroundf(w * .85f); }
static void Lp(double a, double b, double c, double d, int col, float w) { if (pass == 1) seg((float)a, (float)b, (float)c, (float)d, col, lw_(w)); }
static void Ld(double a, double b, double c, double d, int col, float w)   /* pointillés 7 5 */
{
  if (pass != 1) return;
  double L = hypot(c - a, d - b); if (L < 1) return;
  for (double s = 0; s < L; s += 12) { double e = s + 7 > L ? L : s + 7; seg((float)(a + (c - a) * s / L), (float)(b + (d - b) * s / L), (float)(a + (c - a) * e / L), (float)(b + (d - b) * e / L), col, lw_(w)); }
}
static void Rp(double x, double y, double w, double h, int fc, float fo, int sc, float sw, int r)
{
  if (pass != 1 || w <= 0 || h <= 0) return;
  lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d); d.radius = r;
  if (fc >= 0) { d.bg_color = lv_color_hex(COL[fc]); d.bg_opa = OPA(fo); } else d.bg_opa = LV_OPA_TRANSP;
  if (sc >= 0) { d.border_width = lw_(sw); d.border_color = lv_color_hex(COL[sc]); d.border_opa = LV_OPA_COVER; } else d.border_width = 0;
  lv_area_t a = {(int32_t)lround(x), (int32_t)lround(y), (int32_t)lround(x + w) - 1, (int32_t)lround(y + h) - 1};
  lv_draw_rect(&layer, &d, &a);
}
static void Tri(double x1, double y1, double x2, double y2, double x3, double y3, int c)
{
  if (pass != 1) return;
  lv_draw_triangle_dsc_t d; lv_draw_triangle_dsc_init(&d); d.bg_color = lv_color_hex(COL[c]); d.bg_opa = LV_OPA_COVER;
  d.p[0].x = (lv_value_precise_t)lround(x1); d.p[0].y = (lv_value_precise_t)lround(y1); d.p[1].x = (lv_value_precise_t)lround(x2);
  d.p[1].y = (lv_value_precise_t)lround(y2); d.p[2].x = (lv_value_precise_t)lround(x3); d.p[2].y = (lv_value_precise_t)lround(y3);
  lv_draw_triangle(&layer, &d);
}
static void Arw(double x, double y, double l, int c, float w)        /* ar() : flèche horizontale */
{
  double g = l > 0 ? 1 : -1, e = w * 2.2;
  Lp(x, y, x + l - g * e, y, c, w); Tri(x + l, y, x + l - g * e * 1.3, y - e, x + l - g * e * 1.3, y + e, c);
}
static void Ahalf(double x, double y, double r, int c, float w)      /* demi-cercle à droite (arc SVG a r r 0 0 1 0 2r) */
{
  if (pass != 1 || r < 1) return;
  lv_draw_arc_dsc_t d; lv_draw_arc_dsc_init(&d); d.color = lv_color_hex(COL[c]); d.width = lw_(w);
  d.center.x = (int32_t)lround(x); d.center.y = (int32_t)lround(y); d.radius = (uint16_t)lround(r); d.start_angle = 270; d.end_angle = 90;
  lv_draw_arc(&layer, &d);
}
/* texte UTF-8 (converti en ASCII) ; z : taille du HTML ; a : 0 début, 1 milieu, 2 fin */
static void Tx(double x, double y, const char *utf8, int c, int z, int a)
{
  if (pass != 1) return;
  char t[64]; geo_tr(t, sizeof t, utf8); const lv_font_t *f = z >= 15 ? FONT : SMALL;
  if (ntx >= 80) return;
  char *q = G->txb[ntx++]; strncpy(q, t, 39); q[39] = 0;
  lv_point_t sz; lv_text_get_size(&sz, q, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  float w = sz.x / 2.f + 3, cx = (float)(a == 0 ? x + sz.x / 2.0 : a == 2 ? x - sz.x / 2.0 : x), cy = (float)y;
  cx = fmaxf(w, fminf(W - w, cx)); cy = fmaxf(10, fminf(H - 10, cy));
  lv_draw_label_dsc_t d; lv_draw_label_dsc_init(&d); d.font = f; d.text = q; d.align = LV_TEXT_ALIGN_CENTER;
  static const int8_t O[9][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}, {0, 0}};
  for (int i = 0; i < 9; i++) {                      /* détourage couleur du fond (paint-order: stroke du HTML) */
    d.color = lv_color_hex(COL[i < 8 ? K_BG : c]);
    lv_area_t r = {(int32_t)lroundf(cx - sz.x / 2.f) - 2 + O[i][0], (int32_t)lroundf(cy - sz.y / 2.f) + O[i][1], (int32_t)lroundf(cx + sz.x / 2.f) + 2 + O[i][0], (int32_t)lroundf(cy + sz.y / 2.f) + O[i][1]};
    lv_draw_label(&layer, &d, &r);
  }
}
static void sayu(const char *utf8) { geo_tr(sayb, sizeof sayb, utf8); }

static const double SB[8] = {10, 20, 40, 100, 200, 400, 800, 1600};
static int dr_p(void)
{
  if (pass != 1) return 0;
  gpis *y = &S.Y; int pu = y->dir > 0; char s[96];
  if (!drag.on || y->pm < y->P) { y->pm = 1600; for (int i = 0; i < 8; i++) if (SB[i] >= y->P * 1.2) { y->pm = SB[i]; break; } }
  int lo_ = H < 240;
  double sx = 46, sw = W - 92, sy = lo_ ? 36 : 42, px = sx + sw * y->P / y->pm, cy = H * (lo_ ? .57 : .55),
         hh = dmin(H * (lo_ ? .36 : .46), 44 + H * .3 * dmin(1, sqrt(y->D / 200))), rh = dmax(y->d != 0 ? 7 : 5, hh * y->d / y->D),
         x0 = 44, bl = (W - x0 - 96) * .56, wl = 8, pw = 15, trv = bl - 2 * wl - pw, xp = x0 + wl + trv * y->s, x1 = x0 + bl,
         top = cy - hh / 2, bot = cy + hh / 2, xr = x1 + 12 + trv * y->s, al = .16 + .5 * dmin(1, y->P / y->pm);
  /* échelle de pression */
  Lp(sx, sy, sx + sw, sy, K_GRID, 10); Lp(sx, sy, px, sy, K_RED, 10);
  for (int i = 0; i <= 4; i++) { Lp(sx + sw * i / 4, sy + 9, sx + sw * i / 4, sy + 14, K_DIM, 1.5f); if (!lo_) Tx(sx + sw * i / 4, sy + 24, gp_n(y->pm * i / 4), K_DIM, 13, 1); }
  snprintf(s, sizeof s, "%s bar", gp_n(y->P)); Tx(dmax(sx + 20, dmin(sx + sw - 20, px)), sy - 26, s, K_RED, 16, 1);
  /* chambres, piston, tige */
  Rp(x0 + wl, top, xp - x0 - wl, hh, pu ? K_RED : K_BLUE, pu ? (float)al : .1f, -1, 0, 0);
  Rp(xp + pw, top, x1 - wl - xp - pw, hh, pu ? K_BLUE : K_RED, pu ? .1f : (float)al, -1, 0, 0);
  Rp(x0, top - wl, bl, wl, K_BLUE, 1, -1, 0, 0); Rp(x0, bot, bl, wl, K_BLUE, 1, -1, 0, 0); Rp(x0, top - wl, wl, hh + 2 * wl, K_BLUE, 1, -1, 0, 0);
  Rp(x1 - wl, top - wl, wl, (hh - rh) / 2 + wl, K_BLUE, 1, -1, 0, 0); Rp(x1 - wl, cy + rh / 2, wl, (hh - rh) / 2 + wl, K_BLUE, 1, -1, 0, 0);
  for (int i = 1; i >= 0; i--) {                     /* orifices : A (fond) puis B (côté tige) */
    double x = i ? x0 + wl + 9 : x1 - wl - 9; int act = i == pu;
    Rp(x - 6, bot + wl, 12, 13, act ? K_RED : K_BLUE, 1, -1, 0, 0);
    if (act) Tri(x, bot + wl + 16, x - 8, bot + wl + 28, x + 8, bot + wl + 28, K_RED); else Tri(x, bot + wl + 28, x - 8, bot + wl + 16, x + 8, bot + wl + 16, K_BLUE);
  }
  Rp(xp + pw, cy - rh / 2, xr - xp - pw, rh, K_DIM, 1, K_INK, 1.2f, 0); Rp(xp, top + 1, pw, hh - 2, K_INK, 1, -1, 0, 2);
  if (on("surf") || on("push")) Rp(xp - 4, top + 1, 5, hh - 2, K_RED, 1, -1, 0, 0);
  if (on("ann") || on("pull")) { Rp(xp + pw - 1, top + 1, 5, (hh - rh) / 2 - 1, K_RED, 1, -1, 0, 0); Rp(xp + pw - 1, cy + rh / 2, 5, (hh - rh) / 2 - 1, K_RED, 1, -1, 0, 0); }
  if (on("vol")) { double a = x0 + wl, b = a + trv; Ld(a, top, b, top, K_RED, 3); Ld(b, top, b, bot, K_RED, 3); Ld(b, bot, a, bot, K_RED, 3); Ld(a, bot, a, top, K_RED, 3); }
  /* flèches de pression sur le piston */
  double room = pu ? xp - x0 - wl : x1 - wl - xp - pw;
  if (room > 24) for (int j = -1; j <= 1; j += 2) { double l = dmin(26, room - 8), yy = cy + j * .36 * hh; if (pu) Arw(xp - 6 - l, yy, l, K_RED, 2.5f); else Arw(xp + pw + 6 + l, yy, -l, K_RED, 2.5f); }
  /* charge */
  double f = gp_kgf(y, gp_aAct(y)), lw = dmin(82, W - xr - 4), lh = dmin(64, H * .24);
  Rp(xr, cy - lh / 2, lw, lh, K_BG, 1, K_INK, 2.5f, 5);
  Tx(xr + lw / 2, cy - 9, gp_big(f), on("push") || on("pull") ? K_RED : K_INK, f >= 1e5 ? 14 : 17, 1); Tx(xr + lw / 2, cy + 12, "kg", K_INK, 16, 1);
  if (pu) Arw(xr + lw / 2 - 26, cy - lh / 2 - 14, 52, K_RED, 5); else Arw(xr + lw / 2 + 26, cy - lh / 2 - 14, -52, K_RED, 5);
  /* cotes (D écrit à l'horizontale au-dessus du vérin : pas de texte tourné) */
  Lp(26, top, 26, bot, K_INK, 1.5f); Lp(20, top, 32, top, K_INK, 1.5f); Lp(20, bot, 32, bot, K_INK, 1.5f);
  snprintf(s, sizeof s, "D = %s", gp_n(y->D)); Tx(2, top - wl - 8, s, K_INK, 14, 0);
  snprintf(s, sizeof s, "d = %s", gp_n(y->d)); Tx(x1 + 14, bot + (lo_ ? 0 : 6), s, K_INK, 14, 0);
  { const char *a = gp_n(gp_round(y->c * y->s)), *b = gp_n(y->c); snprintf(s, sizeof s, "C = %s / %s mm", a, b); }
  Tx(x1 + 14, bot + (lo_ ? 20 : 28), s, K_INK, 14, 0);
  { const char *a = gp_kg(f), *b = gp_n(y->P); snprintf(s, sizeof s, "%s %s à %s bar.", pu ? "Pousse" : "Tire", a, b); } sayu(s);
  HP[0] = pt(px, H - sy); HP[1] = pt(x0 + bl * .5, H - top + wl / 2); HP[2] = pt(x1 + 12, H - cy + rh / 2); HP[3] = pt(xp + pw / 2, H - cy);
  return 4;
}
static void moveP(int i, gpt p)
{
  gpis *y = &S.Y;
  if (i == 0) { double v = (p.x - 46) / (W - 92) * y->pm, z = y->pm <= 10 ? .1 : y->pm <= 60 ? .5 : y->pm <= 250 ? 1 : 5; y->P = dmax(.1, dmin(1500, dmin(y->pm, jround(v / z) * z))); return; }
  if (i == 3) { double bl = (W - 140) * .56; y->s = dmax(0, dmin(1, (p.x - 7.5 - 52) / (bl - 31))); return; }
  double dy = drag.hy - (H - p.y); if (isnan(drag.v)) drag.v = dmax(2, i == 1 ? y->D : y->d);
  double v = jround(drag.v * exp(dy / 90));
  if (i == 1) y->D = dmax(5, dmax(y->d + 1, dmin(1000, v))); else y->d = dmax(0, dmin(y->D - 1, v < 3 ? 0 : v));
}
static void nudP(int i, int x)
{
  gpis *y = &S.Y;
  if (i == 0) { double z = y->P < 20 ? .1 : 1; y->P = dmax(.1, dmin(1500, jround(y->P / z + x) * z)); }
  else if (i == 1) y->D = dmax(5, dmax(floor(y->d) + 1, dmin(1000, jround(y->D) + x)));
  else if (i == 2) y->d = dmax(0, dmin(y->D - 1, jround(y->d) + x));
  else y->s = dmax(0, dmin(1, y->s + x * .04));
}

static const char *rv(const char *id) { for (int i = 0; i < nrows; i++) if (!strcmp(ROWS[i].id, id)) return ROWS[i].v; return ""; }
static const char *rvs(const char *id) { const char *s = rv(id); return !strncmp(s, "AC-", 3) && (s[3] == '1' || s[3] == '3') && s[4] == ' ' ? s + 5 : s; }
static void coil(double x, double y1, double y2, int c) { double s = (y2 - y1) / 4; for (int i = 0; i < 4; i++) Ahalf(x, y1 + s * (i + .5), s / 2, c, 3); }
static void capa(double x, double yy) { Lp(x - 15, yy - 5, x + 15, yy - 5, K_RED, 4); Lp(x - 15, yy + 5, x + 15, yy + 5, K_RED, 4); }
static int dr_e(void)
{
  if (pass != 1) return 0;
  gelec *y = &S.E; gel e; char s[96]; const char *h = hl();
  nrows = geo_rows_e(y, ROWS); geo_elec(y, &e);
  if (!drag.on || y->lm < y->L) { static const double LM[6] = {50, 100, 200, 400, 1000, 2000}; y->lm = 2000; for (int i = 0; i < 6; i++) if (LM[i] >= y->L * 1.2) { y->lm = LM[i]; break; } }
  int lo = H < 240;
  double x0 = 40, w = W - 80, yp = lo ? 34 : 40, yl = H - (lo ? 16 : 34), lp = log(400 / .1), px = x0 + w * dmax(0, dmin(1, log(y->P / .1) / lp)),
         lx = x0 + w * y->L / y->lm, yc = (yp + yl) / 2 - (lo ? 2 : 4);
  Lp(x0, yp, x0 + w, yp, K_GRID, 9); Lp(x0, yp, px, yp, K_RED, 9);
  snprintf(s, sizeof s, "P = %s kW", gp_n(y->P)); Tx(dmax(60, dmin(W - 60, px)), yp - 26, s, K_RED, 16, 1);
  Lp(x0, yl, x0 + w, yl, K_GRID, 9); Lp(x0, yl, lx, yl, K_RED, 9);
  snprintf(s, sizeof s, "L = %s m", gp_n(y->L)); Tx(lx > W / 2.0 ? lx - 78 : lx + 78, yl - (lo ? 15 : 20), s, K_RED, 16, 1);   /* HTML : yl sur petit écran, illisible sur la barre */
  int ph3 = (e.vf ? 3 : y->ph) == 3;
  if (!strcmp(h, "cosc") && !e.vf && e.Q > 1e-6 && e.st != GE_VAR) {
    double Hh = (yl - yp) - (lo ? 50 : 84), Wd = W - 190, kk = dmin(Wd / e.Pa, Hh / e.Q1), a = 70 + (Wd - kk * e.Pa) / 2, b = a + kk * e.Pa, g = yc + kk * e.Q1 / 2,
           q2 = g - kk * (e.Q1 - e.Q), q1 = g - kk * e.Q1;
    Ld(a, g, b, q1, K_DIM, 2.5f); Lp(a, g, b, q2, K_BLUE, 4); Lp(a, g, b, g, K_INK, 4); Lp(b, g, b, q2, K_BLUE, 4); Lp(b, q2, b, q1, K_RED, 6);
    snprintf(s, sizeof s, "P = %s kW", gp_n(e.Pa)); Tx((a + b) / 2, g + 15, s, K_INK, 13, 1);
    snprintf(s, sizeof s, "Qc = %s kvar", gp_n(e.Q)); Tx(b + 8, (q1 + q2) / 2, s, K_RED, 14, 0);
    { const char *u = gp_n(y->cos), *v = gp_n(y->cv); snprintf(s, sizeof s, "cos φ %s → %s", u, v); } Tx(a - 6, q1 + 4, s, K_INK, 14, 0);
  } else if (!strcmp(h, "cmot") && !e.vf && y->ty == GE_AS && (y->ph == 1 || y->P <= 2.2)) {
    double a = W * .16, b = W * .84, u = yc - (lo ? 32 : 48), v = yc + (lo ? 32 : 48), m = a + (b - a) * .3, z = a + (b - a) * .72;
    Lp(a, u, b - 30, u, K_INK, 2); Lp(a, v, b - 30, v, K_INK, 2); Tx(a - 12, u, "L", K_INK, 15, 1); Tx(a - 12, v, "N", K_INK, 15, 1);
    if (y->ph == 1) {
      Lp(m, u, m, yc - 20, K_INK, 2); coil(m, yc - 20, yc + 20, K_BLUE); Lp(m, yc + 20, m, v, K_INK, 2); Tx(m - 12, yc, "principal", K_BLUE, 13, 2);
      Lp(z, u, z, u + 12, K_INK, 2); capa(z, u + 17); Lp(z, u + 22, z, yc - 2, K_INK, 2); coil(z, yc - 2, yc + 26, K_VIO); Lp(z, yc + 26, z, v, K_INK, 2);
      Tx(z + 18, yc + 12, "auxiliaire", K_VIO, 13, 0); Tx(z + 24, u + 17, rv("cmot"), K_RED, 14, 0);
    } else {
      coil(m, yc - 20, yc + 20, K_BLUE); Lp(m, u, m, yc - 20, K_INK, 2); Lp(m, yc + 20, m, v, K_INK, 2); Lp(m, u, z, yc, K_BLUE, 3); Lp(m, v, z, yc, K_BLUE, 3);
      Tx(m - 12, yc, "moteur Δ", K_BLUE, 13, 2); Lp(z, yc, z, u + 22, K_INK, 2); capa(z, u + 12); Lp(z, u + 7, z, u, K_INK, 2); Tx(z + 24, u + 14, rv("cmot"), K_RED, 14, 0);
    }
  } else {
    double c[5] = {.09 * W, .28 * W, .47 * W, .65 * W, .91 * W}, r = lo ? 17 : 21, mx = c[4] - 4, y1 = yc + r + (lo ? 11 : 16);
#define ON(x) (!strcmp(h, x))
#define LB(x, a, b, k) do { Tx(x, y1, a, (k) ? K_RED : K_DIM, 13, 1); Tx(x, y1 + (lo ? 15 : 18), b, (k) ? K_RED : K_INK, 14, 1); } while (0)
    Lp(c[0], yc, c[3] + 12, yc, ON("cour") ? K_RED : K_INK, 2.5f);
    Lp(c[3] + 12, yc, mx - r, yc, ON("sect") || ON("chut") ? K_RED : K_BLUE, 2.5f + (float)dmin(7, sqrt(e.K.s != 0 ? e.K.s : 1) * .6));
    for (int i = 0; i < (y->ph == 3 ? 3 : 2); i++) Lp(c[0] + 8 + i * 6, yc + 6, c[0] + 14 + i * 6, yc - 6, K_INK, 2);
    disc_px((float)c[0] - 4, (float)yc, 5, K_INK, 2, K_INK, LV_OPA_COVER);
    snprintf(s, sizeof s, "%s V", gp_n(y->U)); LB(c[0] + 6, "Réseau", s, 0);
    int k = ON("disj") ? K_RED : K_BLUE;
    Lp(c[1] - 13, yc, c[1] + 13, yc, K_BG, 7); Lp(c[1] - 13, yc, c[1] + 11, yc - 13, k, 3);
    Lp(c[1] + 9, yc - 5, c[1] + 18, yc + 5, k, 2.5f); Lp(c[1] + 18, yc - 5, c[1] + 9, yc + 5, k, 2.5f); LB(c[1], "Disj.", rvs("disj"), ON("disj"));
    k = ON("cont") ? K_RED : K_BLUE;
    Lp(c[2] - 13, yc, c[2] + 13, yc, K_BG, 7); Lp(c[2] - 13, yc, c[2] + 11, yc - 13, k, 3); Ahalf(c[2] + 13, yc, 5, k, 2.5f);
    LB(c[2], "Contact.", e.st == GE_YD ? "Y-Δ" : rvs("cont"), ON("cont"));
    k = ON("rela") || ON("ali") ? K_RED : K_BLUE;
    if (e.mot) {
      Rp(c[3] - 12, yc - 11, 24, 22, K_BG, 1, k, 2.5f, 3);
      if (e.st == GE_VAR) Tx(c[3], yc, "~", k, 18, 1);
      else { double X0 = c[3] - 12; Lp(X0, yc, X0 + 7, yc, k, 2); Lp(X0 + 7, yc, X0 + 7, yc - 5, k, 2); Lp(X0 + 7, yc - 5, X0 + 16, yc - 5, k, 2); Lp(X0 + 16, yc - 5, X0 + 16, yc, k, 2); Lp(X0 + 16, yc, X0 + 24, yc, k, 2); }
      LB(c[3], e.st == GE_VAR ? "Variat." : "Relais", e.vf && ON("ali") ? gp_A1(e.Is) : rvs("rela"), ON("rela") || ON("ali"));
    }
    k = ON("dem") || ON("vit") ? K_RED : K_BLUE;
    if (e.mot) { disc_px((float)mx, (float)yc, (int)r, K_BG, lw_(3), k, LV_OPA_COVER); Tx(mx, yc - 5, y->ty == GE_SY ? "MS" : "M", k, 15, 1); Tx(mx, yc + 10, ph3 ? "3~" : "1~", k, 13, 1); }
    else { Rp(mx - r, yc - 11, 2 * r, 22, K_BG, 1, k, 3, 3); Tx(mx, yc, "R", k, 15, 1); }
    if (ON("vit") && e.mot) snprintf(s, sizeof s, "%ld tr", (long)gp_round(e.nr)); else strcpy(s, ON("dem") ? gp_A1(e.Id) : gp_A1(e.I));
    LB(mx - 4, ON("dem") ? "Démarr." : e.mot ? "Moteur" : "Charge", s, ON("dem") || ON("vit") || ON("cour"));
    if (ON("chut")) snprintf(s, sizeof s, "ΔU %s %%", gp_n(e.K.du));
    else if (e.K.s != 0) snprintf(s, sizeof s, "%s mm²", e.vf && e.K.s > 16 ? gp_n(e.K.s) : e.K.cab);
    else strcpy(s, "trop fort");
    Tx(dmin((c[3] + mx) / 2, W - 64), yc - r - (lo ? 5 : 12), s, ON("sect") || ON("chut") || e.K.s == 0 ? K_RED : K_INK, 14, 1);
    if (e.vf) {
      if (e.fd.s != 0) snprintf(s, sizeof s, "%s mm²", e.fd.s > 16 ? gp_n(e.fd.s) : e.fd.cab); else strcpy(s, "trop fort");
      Tx(c[2] + W * .02, yc - r - (lo ? 5 : 12), s, ON("ali") || e.fd.s == 0 ? K_RED : K_INK, 14, 1);
      if (ON("ali")) Lp(c[2] + 18, yc, c[3] - 13, yc, K_RED, 5);
    }
#undef ON
#undef LB
  }
  if (e.vf) { const char *a = gp_A1(e.Is), *b = gp_A1(e.I); snprintf(s, sizeof s, "Entrée ≈ %s, moteur %s.", a, b); }
  else { const char *a = gp_A1(e.I); if (e.K.s != 0) snprintf(s, sizeof s, "%s : câble %s mm².", a, e.K.cab); else snprintf(s, sizeof s, "%s : câble hors tableau.", a); }
  sayu(s);
  HP[0] = pt(px, H - yp); HP[1] = pt(lx, H - yl); return 2;
}
static double nrP(double v)                          /* puissance normalisée la plus proche (en log) */
{
  double a = GE_PKW[0];
  for (int i = 1; i < 29; i++) if (fabs(log(GE_PKW[i] / v)) < fabs(log(a / v))) a = GE_PKW[i];
  return a;
}
static void setPw(double v) { S.E.P = dmax(.01, dmin(1000, v)); }
static void moveE(int i, gpt p)
{
  gelec *y = &S.E; double f = dmax(0, dmin(1, (p.x - 40) / (W - 80)));
  if (i == 0) setPw(nrP(.1 * pow(4000, f)));
  else { double z = y->lm > 200 ? 5 : 1; y->L = dmax(1, jround(f * y->lm / z) * z); }
}
static void nudE(int i, int x)
{
  gelec *y = &S.E;
  if (i == 0) {
    double L = 0;
    if (x > 0) { for (int j = 0; j < 29; j++) if (GE_PKW[j] > y->P + 1e-9) { L = GE_PKW[j]; break; } }
    else for (int j = 0; j < 29; j++) if (GE_PKW[j] < y->P - 1e-9) L = GE_PKW[j];
    if (L != 0) setPw(L);
  } else y->L = dmax(1, dmin(2000, y->L + x));
}


/* ---------------------------------------------------------------- Forces et Probabilités : figures en pixels (DR.n, DR.b)
 * aplats en passe 0 (fill_poly), le reste en passe 1, dans l'ordre du HTML */
static void Quad(double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3, int c)
{
  Tri(x0, y0, x1, y1, x2, y2, c); Tri(x0, y0, x2, y2, x3, y3, c);
}
static void Apx(double x, double y, double r, int a0, int a1, int c, float w)   /* arc en degrés écran (sens horaire) */
{
  if (pass != 1 || r < 1) return;
  lv_draw_arc_dsc_t d; lv_draw_arc_dsc_init(&d); d.color = lv_color_hex(COL[c]); d.width = lw_(w);
  d.center.x = (int32_t)lround(x); d.center.y = (int32_t)lround(y); d.radius = (uint16_t)lround(r); d.start_angle = a0; d.end_angle = a1;
  lv_draw_arc(&layer, &d);
}
static void Cpx(double x, double y, double r, int fc, float fo, int sc, float sw)  /* disque plein et/ou cerclé */
{
  if (pass != 1 || r <= 0) return;
  disc_px((float)x, (float)y, (int)lround(r), fc < 0 ? K_BG : fc, sc < 0 ? 0 : lw_(sw), sc < 0 ? K_BG : sc, fc < 0 ? LV_OPA_TRANSP : OPA(fo));
}
static void Fpoly(const double *xy, int n, int c, float opa)    /* aplat (passe 0), points en pixels */
{
  if (pass != 0) return;
  gpt *P = G->rg; if (n > 300) n = 300;
  for (int i = 0; i < n; i++) P[i] = pt(xy[2 * i], H - xy[2 * i + 1]);
  fill_poly(P, n, c, opa);
}
/* vecteur V() de DR.n : trait, pointe, nom au bout */
static void Vec(double x, double y, double dx, double dy, int c, const char *s, int hot, int da)
{
  double l = hypot(dx, dy); if (l < 3) return;
  double u = dx / l, v = dy / l, w = hot ? 5 : 3, e = w * 2.4, ex = x + dx, ey = y + dy, bx = ex - u * e, by = ey - v * e;
  if (da) Ld(x, y, bx, by, c, (float)w); else Lp(x, y, bx, by, c, (float)w);
  Tri(ex, ey, bx - v * e * .6, by + u * e * .6, bx + v * e * .6, by - u * e * .6, c);
  if (s && *s) Tx(ex + u * 13 + (fabs(u) < .3 ? 12 : 0), ey + v * 12, s, c, 15, 1);
}
static void Ldot(double x0, double y0, double x1, double y1, int c, float w, double on_, double off) /* pointillés au pas voulu */
{
  if (pass != 1) return;
  double L = hypot(x1 - x0, y1 - y0); if (L < 1) return;
  for (double s = 0; s < L; s += on_ + off) { double e = s + on_ > L ? L : s + on_; seg((float)(x0 + (x1 - x0) * s / L), (float)(y0 + (y1 - y0) * s / L), (float)(x0 + (x1 - x0) * e / L), (float)(y0 + (y1 - y0) * e / L), c, lw_(w)); }
}
static void Bar(double x, double y, int c)           /* barre au-dessus d'une lettre (Ā, B̄) */
{
  Lp(x - 5, y - 10, x + 5, y - 10, c, 1.5f);
}

/* ---- Forces */
static double NT = -1;                               /* temps de l'animation (null : -1) */
static int dr_n(void)
{
  gfor *y = &S.N; gphy R; geo_phy_n(y, &R); int lo = H < 240, kp[5], np_ = gn_par(y->sc, kp), k_ = kp[sel() < np_ ? sel() : 0];
  const gnp *P = &GN_P[k_]; double yl = H - (lo ? 20 : 22), yb = H - (lo ? 52 : 62), lx = 40 + (W - 80) * gn_fr(k_, y->v[k_]);
  char s[96];
  Lp(40, yl, W - 40, yl, K_GRID, 9); Lp(40, yl, lx, yl, K_RED, 9);
  { const char *v = gp_sci(y->v[k_]); snprintf(s, sizeof s, "%s = %s%s%s", P->sh, v, strcmp(P->u, "°") ? " " : "", P->u); }
  Tx(W / 2.0, yl - (lo ? 12 : 25), s, K_RED, 16, 1);     /* HTML : sol à H - 40, nom à yl - 16 ; ici sol plus haut, le nom ne le chevauche plus */
  int run_ = NT >= 0; double T = R.T, tt = run_ ? dmin(NT, T) : 0, g = R.g;
  if (y->sc == GN_CHU) {
    double x = W * .42, r = 9 + dmin(9, 2 * log10(1 + y->v[NK_M])), y0 = 22 + r, y1 = yb - r, u = (tt / T) * (tt / T), yy = y0 + (y1 - y0) * u, v = g * tt;
    Lp(0, yb, W, yb, K_INK, 3); for (int i = 0; i < W; i += 16) Lp(i, yb + 9, i + 9, yb + 1, K_DIM, 1.2f);
    Lp(46, y0, 46, y1, K_DIM, 1.5f); Lp(40, y0, 52, y0, K_DIM, 1.5f); Lp(40, y1, 52, y1, K_DIM, 1.5f);
    snprintf(s, sizeof s, "h = %s m", gp_sci(y->v[NK_H])); Tx(46, (y0 + y1) / 2, s, K_INK, 14, 1);
    for (int i = 1; i <= 6; i++) if (!run_ || i / 6.0 * T <= tt) Cpx(x, y0 + (y1 - y0) * (i / 6.0) * (i / 6.0), r, K_BLUE, .16f, -1, 0);
    Cpx(x, yy, r, K_BLUE, 1, -1, 0); Vec(x, yy, 0, dmin(52, 14 + 9 * log10(1 + R.P)), K_RED, "P", on("pds"), 0);
    if (run_ && v != 0) Vec(x + r + 10, yy, 0, 10 + 40 * v / R.v, K_GRN, "v", on("vit"), 0);
    double X0 = W * .66;
    snprintf(s, sizeof s, "P = %s N", gp_sci(R.P)); Tx(X0, 34, s, K_RED, 16, 0);
    snprintf(s, sizeof s, "t = %s s", gp_n(run_ ? tt : T)); Tx(X0, 56, s, K_INK, 15, 0);
    snprintf(s, sizeof s, "v = %s m/s", gp_n(run_ ? v : R.v)); Tx(X0, 78, s, K_GRN, 15, 0);
    if (y->pl == 6) snprintf(s, sizeof s, "g = %s", gp_n(g)); else strcpy(s, GN_PLN[y->pl]); Tx(X0, 100, s, K_DIM, 14, 0);
    if (run_) snprintf(s, sizeof s, "Chute : %s m du sol.", gp_n(y->v[NK_H] * (1 - u)));
    else { const char *a = gp_sci(R.P), *b = gp_n(T); snprintf(s, sizeof s, "Poids %s N, chute en %s s.", a, b); }
  }
  if (y->sc == GN_PEN) {
    double a = y->v[NK_AL] * GEO_PI / 180, Lq = dmin((W - 90) / cos(a), (yb - (lo ? 30 : 52)) / sin(a)), x0 = (W - Lq * cos(a)) / 2, xt = x0, yt = yb - Lq * sin(a), xe = x0 + Lq * cos(a);
    { double q[6] = {xt, yt, xt, yb, xe, yb}; Fpoly(q, 3, K_BLUE, .12f); }
    Lp(xt, yt, xt, yb, K_BLUE, 2.5f); Lp(xt, yb, xe, yb, K_BLUE, 2.5f); Lp(xe, yb, xt, yt, K_BLUE, 2.5f);
    Apx(xe, yb, 34, 180, 180 + (int)lround(y->v[NK_AL]), K_INK, 1.5f);
    snprintf(s, sizeof s, "%s°", gp_n(y->v[NK_AL]));
    if (y->v[NK_AL] > 6) Tx(xe - 52 * cos(a / 2), yb - 52 * sin(a / 2) + 3, s, K_INK, 14, 1); else Tx(xe - 60, yb + 12, s, K_INK, 14, 1);
    double sp = run_ && R.go ? (tt / T) * (tt / T) : .38, b = lo ? 18 : 24, ux = cos(a), uy = sin(a), nx = sin(a), ny = -cos(a), m = .06 * Lq + sp * (.88 * Lq),
           bx = xt + ux * m, by = yt + uy * m, cx = bx + nx * b / 2, cy = by + ny * b / 2, h2 = b / 2;
    Quad(cx + (-ux - nx) * h2, cy + (-uy - ny) * h2, cx + (ux - nx) * h2, cy + (uy - ny) * h2, cx + (ux + nx) * h2, cy + (uy + ny) * h2, cx + (-ux + nx) * h2, cy + (-uy + ny) * h2, K_INK);
    double z = (lo ? 42 : 56) / R.P;
    Vec(cx, cy, 0, R.P * z, K_RED, "P", on("pds"), 0); Vec(cx, cy, nx * R.N * z, ny * R.N * z, K_BLUE, "N", on("nor"), 0);
    Vec(cx, cy, -ux * R.f * z, -uy * R.f * z, K_VIO, "f", on("fro") || on("lim"), 0);
    Vec(cx, cy, ux * R.Pt * z, uy * R.Pt * z, K_GRN, "Px", on("tan") || on("acc") || on("bas"), 1);
    if (!R.go) snprintf(s, sizeof s, "Le bloc reste immobile (limite %s°).", gp_n(R.lim));
    else if (run_) { const char *p = gp_n(tt), *q = gp_n(R.a * tt); snprintf(s, sizeof s, "t = %s s, v = %s m/s", p, q); }
    else snprintf(s, sizeof s, "Le bloc glisse : a = %s m/s².", gp_n(R.a));
  }
  if (y->sc == GN_TIR) {
    double xm = dmax(R.x, .1), hm = dmax(R.hm, .1), z = dmin((W - 70) / xm, (yb - (lo ? 26 : 36)) / hm), x0 = (W - xm * z) / 2, h0 = y->v[NK_H0];
#define PX_(u) (x0 + (u) * z)
#define PY_(v) (yb - (v) * z)
#define POS(t_, X_, Y_) do { X_ = R.vx * (t_); Y_ = dmax(0, h0 + R.vy * (t_) - g * (t_) * (t_) / 2); } while (0)
    Lp(0, yb, W, yb, K_INK, 3);
    if (h0 != 0) Rp(x0 - 14, PY_(h0), 14, h0 * z, K_BLUE, .25f, -1, 0, 0);
    double pu = 0, pv = 0, qu, qv; POS(0, pu, pv);
    for (int i = 1; i <= 80; i++) { POS(T * i / 80, qu, qv); if (run_) { if (i & 1) Lp(PX_(pu), PY_(pv), PX_(qu), PY_(qv), K_BLUE, 2); } else Lp(PX_(pu), PY_(pv), PX_(qu), PY_(qv), K_BLUE, 2.5f); pu = qu; pv = qv; }
    if (run_ && tt > 0) { POS(0, pu, pv); for (int i = 1; i <= 80; i++) { POS(tt * i / 80, qu, qv); Lp(PX_(pu), PY_(pv), PX_(qu), PY_(qv), K_BLUE, 4); pu = qu; pv = qv; } }
    double xs = PX_(R.vx * R.ts);
    Ldot(xs, PY_(R.hm), xs, yb, on("hau") ? K_RED : K_DIM, on("hau") ? 3 : 1.2f, 4, 4);
    snprintf(s, sizeof s, "H = %s m", gp_n(R.hm)); Tx(xs, PY_(R.hm) - 12, s, on("hau") ? K_RED : K_INK, 14, 1);
    Lp(PX_(0), yb + 5, PX_(R.x), yb + 5, on("por") ? K_RED : K_DIM, on("por") ? 5 : 2);
    double st = run_ ? tt : 0, vy = R.vy - g * st, vm = (lo ? 38 : 54) / dmax(y->v[NK_V0], R.vi), bx, by; POS(st, pu, pv); bx = PX_(pu); by = PY_(pv);
    Vec(bx, by, R.vx * vm, -vy * vm, K_GRN, "v", on("vxy") || on("imp"), 0); Vec(bx, by, 0, 26, K_RED, on("pds") || run_ ? "P" : "", on("pds"), 0);
    Cpx(bx, by, 7, K_INK, 1, -1, 0);
    if (!run_) { snprintf(s, sizeof s, "portée %s m", gp_n(R.x)); Tx(W / 2.0, lo ? yb - 12 : yb - 14, s, on("por") ? K_RED : K_INK, 14, 1); }
    if (run_) { const char *a = gp_n(tt), *b2 = gp_n(pu), *c = gp_n(pv); snprintf(s, sizeof s, "t = %s s, x = %s m, y = %s m", a, b2, c); }
    else { const char *a = gp_n(R.x), *b2 = gp_n(T); snprintf(s, sizeof s, "Portée %s m en %s s.", a, b2); }
#undef PX_
#undef PY_
#undef POS
  }
  if (y->sc == GN_GRA) {
    double m1 = y->v[NK_M1], m2 = y->v[NK_M2], cx = W / 2.0, cy = yb / 2 + 6, M = m1 + m2, sc = dmin(W * .2, yb * .42) * 2 * (.55 + .45 * gn_fr(NK_D, y->v[NK_D])),
           ph = run_ ? NT / T * 2 * GEO_PI : 0, e = lo ? .5 : .64, r1 = m2 / M * sc, r2 = m1 / M * sc, lg = dmax(m1, m2), rr[2];
    for (int i = 0; i < 2; i++) { double m = i ? m2 : m1, q = 5 + 13 * (log10(m) + 2) / 34; rr[i] = dmax(5, q * (m == lg ? 1.15 : 1) + (m == lg ? 4 : 0)); }
    double ax = cx - r1 * cos(ph), ay = cy + r1 * sin(ph) * e, bx = cx + r2 * cos(ph), by = cy - r2 * sin(ph) * e;
    for (int j = 0; j < 2; j++) { double r = j ? r2 : r1; if (r > 8) for (int i = 0; i < 72; i += 2) { double t0 = i * GEO_PI / 36, t1 = (i + 1) * GEO_PI / 36; Lp(cx + r * cos(t0), cy + r * e * sin(t0), cx + r * cos(t1), cy + r * e * sin(t1), K_GRID, 2); } }
    if (!run_) { Ldot(ax, ay, bx, by, K_DIM, 1.3f, 4, 4); snprintf(s, sizeof s, "d = %s m", gp_sci(y->v[NK_D])); Tx((ax + bx) / 2, cy + (lo ? dmax(rr[0], rr[1]) + 26 : 34), s, K_INK, 14, 1); }   /* HTML : cy + 24, sur m1 et m2 */
    Cpx(ax, ay, rr[0], K_BLUE, 1, -1, 0); Cpx(bx, by, rr[1], K_VIO, 1, -1, 0);
    double dx = bx - ax, dy = by - ay, l = hypot(dx, dy); if (l == 0) l = 1;
    double ux = dx / l, uy = dy / l, fl = dmin(44, dmax(10, l / 2 - dmax(rr[0], rr[1]) * .5 - 6));
    Vec(ax + ux * rr[0], ay + uy * rr[0], ux * fl, uy * fl, K_RED, "", on("fgr") || on("ac1"), 0);
    Vec(bx - ux * rr[1], by - uy * rr[1], -ux * fl, -uy * fl, K_RED, "", on("fgr") || on("ac2"), 0);
    if (on("orb") || run_) Vec(bx, by, -sin(ph) * 42, -cos(ph) * e * 42, K_GRN, "v", on("orb"), 0);
    Tx(ax, ay + rr[0] + 13, "m₁", K_BLUE, 15, 1); Tx(bx, by + rr[1] + 13, "m₂", K_VIO, 15, 1);
    snprintf(s, sizeof s, "F = %s N", gp_sci(R.F)); Tx(W / 2.0, 14, s, K_RED, 17, 1);
    if (run_) { const char *a = gp_dur(fmod(NT, T)), *b = gp_dur(T); snprintf(s, sizeof s, "%s sur %s", a, b); }
    else snprintf(s, sizeof s, "Les deux forces sont égales : %s N.", gp_sci(R.F));
  }
  if (y->sc == GN_VIR) {
    double cx = W / 2.0, cy = yb / 2 + 4, rp = (yb / 2 - (lo ? 14 : 20)) * (.62 + .38 * gn_fr(NK_R, y->v[NK_R])), ph = run_ ? NT / T * 2 * GEO_PI : .6,
           bx = cx + rp * cos(ph), by = cy - rp * sin(ph);
    Apx(cx, cy, rp + 13, 0, 360, K_GRID, 30.6f);
    { int n = (int)(2 * GEO_PI * rp / 9); if (n & 1) n++; for (int i = 0; i < n; i += 2) { double t0 = 2 * GEO_PI * i / n, t1 = 2 * GEO_PI * (i + 1) / n; Lp(cx + rp * cos(t0), cy + rp * sin(t0), cx + rp * cos(t1), cy + rp * sin(t1), K_BG, 2); } }
    Ldot(cx, cy, bx, by, K_DIM, 1.2f, 4, 4); Cpx(cx, cy, 3, K_INK, 1, -1, 0);
    { double g_ = (-ph * 180 / GEO_PI - 90) * GEO_PI / 180, c = cos(g_), sn = sin(g_);
#define RX(px, py) (bx + (px) * c - (py) * sn)
#define RY(px, py) (by + (px) * sn + (py) * c)
      Quad(RX(-13, -7), RY(-13, -7), RX(13, -7), RY(13, -7), RX(13, 7), RY(13, 7), RX(-13, 7), RY(-13, 7), K_BLUE);
      Quad(RX(1, -5), RY(1, -5), RX(7, -5), RY(7, -5), RX(7, 5), RY(7, 5), RX(1, 5), RY(1, 5), K_BG);
#undef RX
#undef RY
    }
    double L = dmin(rp - 12, 18 + 26 * dmin(2, R.n)), ux = -cos(ph), uy = sin(ph), q = dmin(34, 10 + 20 * R.n);
    Vec(bx + ux * 9, by + uy * 9, ux * L, uy * L, K_RED, "F", on("ace") || on("fce") || on("ng"), 0);
    Vec(bx - sin(ph) * 14, by - cos(ph) * 14, -sin(ph) * 40, -cos(ph) * 40, K_GRN, "v", on("fre"), 0);
    Vec(bx - ux * 9, by - uy * 9, -ux * q, -uy * q, K_VIO, "ressenti", on("res"), 1);
    snprintf(s, sizeof s, "%s G", gp_n(R.n)); Tx(W - 8, 20, s, K_RED, 24, 2);
    snprintf(s, sizeof s, "%s km/h", gp_n(y->v[NK_V])); Tx(8, 18, s, K_GRN, 15, 0);
    snprintf(s, sizeof s, "r = %s m", gp_n(y->v[NK_R])); Tx(8, 36, s, K_INK, 14, 0);
    { const char *a = gp_n(R.n), *b = gp_sci(R.F); snprintf(s, sizeof s, "%s G vers le centre, soit %s N.", a, b); }
  }
  sayu(s);
  HP[0] = pt(lx, H - yl); return 1;
}
static void moveN(gpt p) { int kp[5]; gn_par(S.N.sc, kp); int k_ = kp[sel()]; S.N.v[k_] = gn_inv(k_, (p.x - 40) / (W - 80)); }
static void nudN(int x) { int kp[5]; gn_par(S.N.sc, kp); gn_nud(&S.N, kp[sel()], x); }

/* ---- Probabilités : simulation (BS du HTML) */
static uint32_t rs = 2463534242u;
static double rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; uint32_t a = rs >> 5; rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (a * 67108864.0 + (rs >> 6)) / 9007199254740992.0; }
#define BS (G->bs)
static void newB(void) { memset(&BS, 0, sizeof BS); BS.ok = 1; BS.acc = BS.sp = 9; BS.key = S.B; }
static void putB(int i, int h) { if (i >= 0 && i < 42) BS.M.c[i]++; BS.M.N++; if (h) BS.M.h++; }
static int oneB(int *h)
{
  gprob *y = &S.B; double *v = y->v;
  if (y->sc == GB_DES) { int s = 0, n = (int)v[BK_ND]; for (int i = 0; i < n; i++) { BS.l[i] = 1 + floor(rnd() * 6); s += (int)BS.l[i]; } BS.nl = n; *h = gb_hit(y, s, (int)v[BK_S]); return s - n; }
  if (y->sc == GB_PIE) { int s = 0, n = (int)v[BK_N]; for (int i = 0; i < n; i++) { BS.l[i] = rnd() < v[BK_P]; s += (int)BS.l[i]; } BS.nl = n; *h = gb_hit(y, s, (int)v[BK_K]); return s; }
  if (y->sc == GB_URN) {
    double r = v[BK_R], b = v[BK_B]; int s = 0, t = (int)v[BK_T];
    for (int i = 0; i < t; i++) { int z = rnd() < r / (r + b); BS.l[i] = z; s += z; if (!y->re) { if (z) r--; else b--; } }
    BS.nl = t; *h = gb_hit(y, s, (int)v[BK_KR]); return s;
  }
  if (y->sc == GB_ARB) { int A = rnd() < v[BK_PA], B = rnd() < (A ? v[BK_PB] : v[BK_PC]); BS.l[0] = !A; BS.l[1] = !B; BS.nl = 2; *h = A && B; return (A ? 0 : 2) + (B ? 0 : 1); }
  double x = v[BK_MU] + v[BK_SG] * sqrt(-2 * log(1 - rnd())) * cos(2 * GEO_PI * rnd()); BS.l[0] = x; BS.nl = 1;
  *h = x >= v[BK_A] && x <= v[BK_Z]; return (int)dmax(0, dmin(31, floor((x - v[BK_MU]) / v[BK_SG] * 4 + 16)));
}
static int simB(double dt)                           /* une image de simulation ; 1 : fini */
{
  gprob *y = &S.B; int h, i;
  if (y->sc == GB_COF) {
    double N = gb_Nc(y), es = y->v[BK_ES];
    if (!BS.fset) { BS.f = 1 + floor(rnd() * N); BS.u = 0; BS.fset = 1; }
    double z = y->bk && BS.f > es ? es : BS.f; BS.u = dmin(1, BS.u + dt / (z <= 8 ? .55 * z + .3 : 5.5));
    if (BS.u < 1) return 0;
    putB(0, BS.f <= es); double p = dmin(1, es / N); for (int j = 0; j < 5000; j++) putB(0, rnd() < p);
    return 1;
  }
  if (y->sc == GB_DEN) { BS.acc += dt; if (BS.acc > (BS.ix < 10 ? .45 : .11)) { BS.acc = 0; if (BS.ix + 1 >= gb_CB(y->v[BK_NO], y->v[BK_KC])) return 1; BS.ix++; } return 0; }
  if (y->sc == GB_ARB) {
    BS.sp += dt;
    if (BS.sp > .17 && BS.M.N < 3000 && BS.np < 16) { BS.sp = 0; i = oneB(&h); BS.p[BS.np].u = 0; BS.p[BS.np].w[0] = (uint8_t)BS.l[0]; BS.p[BS.np].w[1] = (uint8_t)BS.l[1]; BS.p[BS.np].i = i; BS.p[BS.np].h = h; BS.np++; }
    int k2 = 0; for (int j = 0; j < BS.np; j++) { BS.p[j].u += (float)(dt / 1.5); if (BS.p[j].u >= 1) putB(BS.p[j].i, BS.p[j].h); else BS.p[k2++] = BS.p[j]; }
    BS.np = k2;
    if (BS.M.N > 25 && BS.M.N < 3000) { double l0 = BS.l[0], l1 = BS.l[1]; int m = (int)ceil(BS.M.N * .03); for (int j = 0; j < m; j++) { i = oneB(&h); putB(i, h); } BS.l[0] = l0; BS.l[1] = l1; }
    return BS.M.N >= 3000 && !BS.np;
  }
  BS.acc += dt;
  if (BS.acc > (BS.M.N < 8 ? .45 : .08)) { BS.acc = 0; int m = BS.M.N < 8 ? 1 : (int)ceil(BS.M.N * .07); for (int j = 0; j < m; j++) { i = oneB(&h); putB(i, h); } }
  return BS.M.N >= 5000;
}
static const gsim *simM(void) { return BS.ok && BS.M.N > 0 ? &BS.M : NULL; }

/* histogramme : barres claires = calcul, barres pleines = simulation */
static void hist(double x0, double w, double top, double base, const gpr *R, const gprob *y)
{
  const gsim *M = simM(); int m = R->np; double bw = w / m, mx = 0, hh = base - top - 14; char s[16];
  for (int i = 0; i < m; i++) { mx = dmax(mx, R->P[i]); if (M && M->N > 30) mx = dmax(mx, M->c[i] / M->N); }
  if (mx <= 0) mx = 1;
  Lp(x0, base, x0 + w, base, K_INK, 1.5f);
  int st = (int)ceil(m / (w / 22));
  for (int i = 0; i < m; i++) {
    double X0 = x0 + i * bw, b = hh * R->P[i] / mx; int c = gb_hit(y, i + R->o, R->k) ? K_RED : K_BLUE;
    Rp(X0 + bw * .1, base - b, bw * .8, b, c, .3f, -1, 0, 0);
    if (M) { double g = dmin(hh + 12, hh * (M->c[i] / M->N) / mx); Rp(X0 + bw * .3, base - g, bw * .4, g, c, 1, -1, 0, 0); }
    if (i % st == 0 || i + R->o == R->k) { snprintf(s, sizeof s, "%d", i + R->o); Tx(X0 + bw / 2, base + 11, s, i + R->o == R->k ? K_RED : K_DIM, 13, 1); }
    if (i + R->o == R->k && !M) Tx(X0 + bw / 2, base - b - 9, gp_pc(R->P[i]), K_RED, 13, 1);
  }
}
static int dr_b(void)
{
  gprob *y = &S.B; gpr R; geo_prb(y, &R); int lo = H < 240, kp[4], np_ = gb_par(y->sc, kp), k_ = kp[sel() < np_ ? sel() : 0];
  if (BS.ok && memcmp(&BS.key, y, sizeof *y)) BS.ok = 0;            /* valeurs changées : la simulation repart de zéro */
  const gsim *M = simM(); const char *h = hl(); const double *v = y->v;
  double yl = H - (lo ? 20 : 22), yb = H - (lo ? 42 : 64), lx = 40 + (W - 80) * gb_fr(y, k_);
  char s[120], e[8]; strcpy(e, y->ev == 0 ? "=" : y->ev == 1 ? "≥" : "≤");
  Lp(40, yl, W - 40, yl, K_GRID, 9); Lp(40, yl, lx, yl, K_RED, 9);
  { const char *a = gp_n4(v[k_]); snprintf(s, sizeof s, "%s = %s", GB_P[k_].sh, a); } Tx(W / 2.0, yl - (lo ? 15 : 25), s, K_RED, 16, 1);
  char ev_[64] = "";
#define SAY(...) do { snprintf(ev_, sizeof ev_, __VA_ARGS__); if (M) { const char *a_ = gp_big(M->N), *b_ = gp_pc(M->h / M->N), *c_ = gp_pc(R.ev); snprintf(s, sizeof s, "%s essais : simulé %s, calculé %s", a_, b_, c_); } else snprintf(s, sizeof s, "%s : %s", ev_, gp_pc(R.ev)); } while (0)
  if (y->sc == GB_DES) {
    static const int D0[6] = {5, 3, 6, 2, 4, 1}; static const uint16_t PIP[7] = {0, 0x10, 0x101, 0x111, 0x145, 0x155, 0x16D};
    int nd = (int)v[BK_ND]; double z = lo ? 26 : dmin(40, (W - 20) / nd - 8), x0 = W / 2.0 - (nd * (z + 8) - 8) / 2, yy = 8;
    for (int i = 0; i < nd; i++) {
      int d = BS.ok && BS.nl == nd ? (int)BS.l[i] : D0[i]; double X0 = x0 + i * (z + 8);
      Rp(X0, yy, z, z, K_BG, 1, K_INK, 2, (int)(z * .18));
      for (int j = 0; j < 9; j++) if (PIP[d] >> j & 1) Cpx(X0 + z * (.25 + .25 * (j % 3)), yy + z * (.25 + .25 * (j / 3)), z * .085 + .5, d == 6 ? K_RED : K_INK, 1, -1, 0);
    }
    hist(18, W - 36, yy + z + (lo ? 4 : 10), yb - 18, &R, y);
    SAY("P(somme %s %d)", e, (int)v[BK_S]);
  }
  if (y->sc == GB_PIE) {
    if (BS.ok && BS.nl == (int)v[BK_N]) { double z = dmin(15, (W - 20.0) / BS.nl); for (int i = 0; i < BS.nl; i++) Cpx(W / 2.0 + (i - (BS.nl - 1) / 2.0) * z, 12, z * .4, BS.l[i] != 0 ? K_RED : K_GRID, 1, -1, 0); }
    hist(14, W - 28, 24, yb - 18, &R, y);
    SAY("P(X %s %d)", e, (int)v[BK_K]);
  }
  if (y->sc == GB_URN) {
    double uw = lo ? 84 : dmin(110, W * .32), x0 = 10, u0 = 8, ub = lo ? yb - 18 : yb * .62; int N = (int)(v[BK_R] + v[BK_B]), r = (int)v[BK_R];
    int col = (int)dmax(4, ceil(sqrt(N * 1.3))); double z = dmin((uw - 10) / col, (ub - u0 - 12) / ceil((double)N / col));
    Lp(x0, u0, x0, ub - 10, K_INK, 3); Lp(x0 + 10, ub, x0 + uw - 10, ub, K_INK, 3); Lp(x0 + uw, ub - 10, x0 + uw, u0, K_INK, 3);
    Apx(x0 + 10, ub - 10, 10, 90, 180, K_INK, 3); Apx(x0 + uw - 10, ub - 10, 10, 0, 90, K_INK, 3);
    for (int i = 0; i < N; i++) Cpx(x0 + 5 + z * (i % col + .5), ub - 5 - z * (i / col + .5), z * .43, (i * r) % N < r ? K_RED : K_BLUE, 1, -1, 0);
    int t = (int)v[BK_T], L = BS.ok && BS.nl == t; double h0 = x0 + uw + 16, w0 = W - h0 - 8, zz = dmin(22, w0 / t);
    for (int i = 0; i < t; i++) { if (L) Cpx(h0 + zz * (i + .5), 20, zz * .42, BS.l[i] != 0 ? K_RED : K_BLUE, 1, -1, 0); else Cpx(h0 + zz * (i + .5), 20, zz * .4, -1, 0, K_DIM, 1.5f); }
    hist(h0, w0, 36, yb - 18, &R, y);
    SAY("P(rouges %s %d)", e, (int)v[BK_KR]);
  }
  if (y->sc == GB_ARB) {
#define HC(a) (!strcmp(h, a))
    double X0[3] = {16, W * .36, W * .66}, mY = (yb + 4) / 2, g = (yb - (lo ? 20 : 34)) / 4, ya[2] = {mY - g, mY + g}, ye[4] = {mY - g * 1.5, mY - g * .5, mY + g * .5, mY + g * 1.5},
           pr[4] = {v[BK_PB], 1 - v[BK_PB], v[BK_PC], 1 - v[BK_PC]};
    int hot[4] = {HC("bay") || HC("int") || HC("tot"), HC("non"), HC("bay") || HC("tot"), HC("non")};
    Lp(X0[0], mY, X0[1] - 12, ya[0], hot[0] ? K_RED : K_BLUE, 1.5f + 7 * (float)v[BK_PA]);
    Lp(X0[0], mY, X0[1] - 12, ya[1], HC("tot") || HC("bay") ? K_RED : K_BLUE, 1.5f + 7 * (float)(1 - v[BK_PA]));
    for (int i = 0; i < 4; i++) Lp(X0[1] + 12, ya[i / 2], X0[2] - 12, ye[i], hot[i] ? K_RED : K_BLUE, 1.5f + 7 * (float)pr[i]);
    Cpx(X0[0], mY, 5, K_INK, 1, -1, 0);
    Tx((X0[0] + X0[1]) / 2 - 4, (mY + ya[0]) / 2 - 11, gp_n4(v[BK_PA]), K_INK, 14, 1); Tx((X0[0] + X0[1]) / 2 - 4, (mY + ya[1]) / 2 + 12, gp_n4(1 - v[BK_PA]), K_INK, 14, 1);
    Tx(X0[1], ya[0], "A", K_INK, 18, 1); Tx(X0[1], ya[1], "A", K_INK, 18, 1); Bar(X0[1], ya[1], K_INK);
    for (int i = 0; i < 4; i++) {
      int b = i & 1;
      Tx((X0[1] + X0[2]) / 2, (ya[i / 2] + ye[i]) / 2 + (b ? 10 : -10), gp_n4(pr[i]), K_INK, 13, 1);
      Tx(X0[2], ye[i], "B", K_INK, 17, 1); if (b) Bar(X0[2], ye[i], K_INK);
      Tx(X0[2] + 16, ye[i] - (M ? 8 : 0), gp_pc(R.L[i]), hot[i] ? K_RED : K_INK, 14, 0);
      if (M) { snprintf(s, sizeof s, "%s fois", gp_big(M->c[i])); Tx(X0[2] + 16, ye[i] + 9, s, K_DIM, 13, 0); }
    }
    if (BS.ok) for (int j = 0; j < BS.np; j++) {
      double u = BS.p[j].u * 2; int a = BS.p[j].w[0], i = a * 2 + BS.p[j].w[1];
      double A = u < 1 ? X0[0] : X0[1], B = u < 1 ? mY : ya[a], C = u < 1 ? X0[1] : X0[2], D = u < 1 ? ya[a] : ye[i], w = u < 1 ? u : u - 1;
      Cpx(A + (C - A) * w, B + (D - B) * w, 5, BS.p[j].w[1] ? K_DIM : K_VIO, 1, -1, 0);
    }
    double z = M ? M->c[0] + M->c[2] : 0;
    if (z != 0) { const char *a = gp_pc(M->c[0] / z), *b = gp_pc(R.AB); snprintf(s, sizeof s, "P(A|B) : simulé %s, calculé %s.", a, b); }
    else if (R.B != 0) snprintf(s, sizeof s, "Si B arrive, A a %s de chances.", gp_pc(R.AB));
    else strcpy(s, "B est impossible.");
#undef HC
  }
  if (y->sc == GB_NOR) {
    double mu = v[BK_MU], sg = v[BK_SG], bs = yb - 18, tp = lo ? 8 : 26, xl = mu - 4 * sg, *xy = G->pxy;
#define XN(x) (14 + (W - 28) * ((x) - xl) / (8 * sg))
#define FN(x) exp(-(((x) - mu) / sg) * (((x) - mu) / sg) / 2)
#define YN(v_) (bs - (bs - tp - 6) * (v_))
    double A = dmax(xl, dmin(xl + 8 * sg, !strcmp(h, "sup") ? v[BK_Z] : !strcmp(h, "inf") ? xl : !strcmp(h, "r68") ? mu - 2 * sg : v[BK_A])),
           B = dmax(xl, dmin(xl + 8 * sg, !strcmp(h, "sup") ? xl + 8 * sg : !strcmp(h, "inf") ? v[BK_A] : !strcmp(h, "r68") ? mu + 2 * sg : v[BK_Z]));
    if (B > A) { for (int i = 0; i <= 90; i++) { double x = A + (B - A) * i / 90; xy[2 * i] = XN(x); xy[2 * i + 1] = YN(FN(x)); } xy[182] = XN(B); xy[183] = bs; xy[184] = XN(A); xy[185] = bs; Fpoly(xy, 93, K_RED, .28f); }
    if (M) {
      double w = (W - 28) / 32.0, mx = M->N * .25 / sqrt(2 * GEO_PI);
      for (int i = 0; i < 32; i++) { double c = xl + (i + .5) * sg / 4, g = dmin(bs - 4, (bs - tp - 6) * M->c[i] / dmax(mx, M->N < 30 ? 3 : 1)); Rp(14 + i * w + 1, bs - g, w - 2, g, c >= v[BK_A] && c <= v[BK_Z] ? K_RED : K_BLUE, .65f, -1, 0, 0); }
    }
    { double px = XN(xl), py = YN(FN(xl)); for (int i = 1; i <= 90; i++) { double x = xl + 8 * sg * i / 90, qx = XN(x), qy = YN(FN(x)); Lp(px, py, qx, qy, K_BLUE, 3); px = qx; py = qy; } }
    Lp(8, bs, W - 8, bs, K_INK, 1.5f);
    for (int i = -3; i <= 3; i++) { double x = XN(mu + i * sg); Lp(x, bs - 3, x, bs + 3, K_INK, 1.5f); strcpy(s, gp_n(mu + i * sg)); gp_minus(s); Tx(x, bs + 12, s, i ? K_DIM : K_INK, 13, 1); }
    for (int j = 0; j < 2; j++) { double x = j ? v[BK_Z] : v[BK_A]; if (fabs(x - mu) <= 4 * sg) { Lp(XN(x), bs, XN(x), YN(FN(x)) - 6, K_RED, 2); Tx(XN(x), YN(FN(x)) - 14, j ? "b" : "a", K_RED, 15, 1); } }
    { const char *a = gp_n4(v[BK_A]), *b = gp_n4(v[BK_Z]); SAY("P(%s ≤ X ≤ %s)", a, b); }
#undef XN
#undef FN
#undef YN
  }
  if (y->sc == GB_DEN) {
    int N = (int)v[BK_NO], K = (int)v[BK_KC], c[12], nc = 0; double ix = BS.ok ? BS.ix : 0, r = ix;
    for (int i = 0, kk = K; i < N && kk > 0; i++) { double w = gb_CB(N - i - 1, kk - 1); if (r < w) { c[nc++] = i; kk--; } else r -= w; }
    double cy = yb * (lo ? .42 : .44); int per = N > 6 ? (N + 1) / 2 : N, rows = N > 6 ? 2 : 1; double z = dmin(50, (W - 24.0) / per);
    for (int i = 0; i < N; i++) {
      int R_ = i / per, m = R_ ? N - per : per, sl = 0; for (int j = 0; j < nc; j++) if (c[j] == i) sl = 1;
      double x = W / 2.0 + ((i - R_ * per) - (m - 1) / 2.0) * z, yy = cy + (R_ - (rows - 1) / 2.0) * dmin(z, lo ? 36 : 50);
      Cpx(x, yy, dmin(z * .42, lo ? 15 : 20), sl ? K_RED : K_BG, 1, sl ? K_RED : K_BLUE, 2.5f);
      snprintf(s, sizeof s, "%d", i + 1); txs((float)x, (float)yy, s, sl ? K_BG : K_BLUE, FONT, 0);
    }
    { char l[64] = "{ "; for (int j = 0; j < nc; j++) snprintf(l + strlen(l), sizeof l - strlen(l), "%s%d", j ? ", " : "", c[j] + 1); strcat(l, " }");
      const char *a = gp_big(ix + 1), *b = gp_ntg(R.C); snprintf(s, sizeof s, "n° %s sur %s : %s", a, b, l);
      if (strlen(s) > 30) { char l2[48]; snprintf(l2, sizeof l2, "n° %s sur %s :", a, b); Tx(W / 2.0, yb - (lo ? 26 : 36), l2, K_INK, 16, 1); Tx(W / 2.0, yb - (lo ? 8 : 18), l, K_INK, 14, 1); }
      else Tx(W / 2.0, yb - (lo ? 8 : 18), s, K_INK, 16, 1); }
    { const char *a = gp_ntg(R.C); snprintf(s, sizeof s, "%s façon%s de choisir %d parmi %d.", a, R.C > 1 ? "s" : "", K, N); }
  }
  if (y->sc == GB_COF) {
    double N = R.C, es = v[BK_ES], F_ = BS.ok && BS.fset ? BS.f : 0, z = F_ != 0 ? (y->bk && F_ > es ? es : F_) : 0, u = F_ != 0 ? BS.u : 0,
           ix = F_ == 0 ? 0 : u >= 1 ? z : z <= 8 ? dmin(z, 1 + floor(u * z)) : dmax(1, floor(exp(u * log(z))));
    int lg = (int)v[BK_LG], op = u >= 1 && z == F_ && F_ != 0, bq = u >= 1 && !op; char co[16] = "";
    if (ix != 0) gb_code(y, ix - 1, co);
    double c = dmin(30, (W - 24.0) / lg), x0 = W / 2.0 - c * lg / 2, ch = lo ? 24 : 32;
    for (int i = 0; i < lg; i++) {
      Rp(x0 + i * c + 1.5, 6, c - 3, ch, K_SOFT, 1, op ? K_GRN : bq ? K_RED : K_BLUE, 2, 4);
      char t[2] = {co[0] ? co[i] : '*', 0}; txs((float)(x0 + (i + .5) * c), (float)(6 + ch / 2 + 1), t, op ? K_GRN : bq ? K_RED : K_INK, dmin(20, c * .62) >= 15 ? FONT : SMALL, 0);
    }
    double t0 = ch + 16, hh = yb - t0 - (lo ? 2 : 14), sw = dmin(hh * 1.12, W * .44), sx = 12, cx = sx + sw / 2, cy = t0 + hh / 2, r = dmin(sw, hh) * .24;
    Rp(sx, t0, sw, hh, K_BLUE, 1, -1, 0, 8); Rp(sx + 7, t0 + 7, sw - 14, hh - 14, K_BG, op ? 1 : .14f, -1, 0, 4);
    if (op) {
      double a = sx + 7, w = sw - 14, T_ = t0 + 7, Z = hh - 14;
      for (int i = 0; i < 3; i++) for (int j = 0; j < 3 - i; j++) Rp(a + w * .42 + j * w * .17 + i * w * .085, T_ + Z - 12 - i * 11, w * .15, 9, K_GRN, 1, -1, 0, 2);
      Quad(a, T_, a + w * .3, T_ + Z * .1, a + w * .3, T_ + Z * .9, a, T_ + Z, K_BLUE);
      Lp(a, T_, a + w * .3, T_ + Z * .1, K_BG, 2); Lp(a + w * .3, T_ + Z * .1, a + w * .3, T_ + Z * .9, K_BG, 2); Lp(a + w * .3, T_ + Z * .9, a, T_ + Z, K_BG, 2);
    } else {
      double an = ix != 0 ? log(1 + ix) * 2.4 : 0;
      Cpx(cx, cy, r, K_BG, 1, K_INK, 3);
      for (int i = 0; i < 4; i++) { double a = an + i * GEO_PI / 2; Lp(cx + r * .25 * cos(a), cy + r * .25 * sin(a), cx + r * 1.25 * cos(a), cy + r * 1.25 * sin(a), K_INK, 4); }
      Cpx(cx, cy, r * .28, K_INK, 1, -1, 0); Cpx(sx + sw - 20, t0 + 20, 6, bq ? K_RED : K_DIM, 1, -1, 0);
    }
    double X = sx + sw + 14, Y0 = t0 + (lo ? 12 : 16), dy = lo ? 21 : 26; const char *plz = es > 1 ? "s" : "";
    snprintf(s, sizeof s, "%s codes", gp_ntg(N)); Tx(X, Y0, s, K_BLUE, 16, 0);
    if (F_ != 0) { const char *a = gp_ntg(ix); if (y->bk) { const char *b = gp_big(es); snprintf(s, sizeof s, "essai %s / %s", a, b); } else snprintf(s, sizeof s, "essai %s", a); }
    else { const char *a = gp_big(es); snprintf(s, sizeof s, "%s essai%s permis", a, plz); }
    Tx(X, Y0 + dy, s, K_INK, 15, 0);
    if (F_ != 0) snprintf(s, sizeof s, "temps %s", gp_dur(ix / v[BK_VS])); else snprintf(s, sizeof s, "tout : %s", gp_dur(R.T));
    Tx(X, Y0 + 2 * dy, s, K_INK, 15, 0);
    Tx(X, Y0 + 3 * dy, op ? "OUVERT" : bq ? "BLOQUÉ" : F_ != 0 ? "recherche…" : gp_pc(R.ev), op ? K_GRN : K_RED, op || bq ? 20 : 16, 0);
    if (op) snprintf(s, sizeof s, "Code %s trouvé à l'essai %s.", co, gp_ntg(ix));
    else if (bq) { char c2[16]; gb_code(y, F_ - 1, c2); const char *a = gp_big(es); snprintf(s, sizeof s, "Bloqué après %s essai%s. Le code était %s.", a, plz, c2); }
    else if (F_ != 0) { const char *a = gp_ntg(ix); snprintf(s, sizeof s, "Essai %s : %s", a, co); }
    else { const char *a = gp_big(es), *b = gp_pc(R.ev); snprintf(s, sizeof s, "Ouvrir en %s essai%s : %s", a, plz, b); }
  }
#undef SAY
  sayu(s);
  HP[0] = pt(lx, H - yl); return 1;
}
static void moveB(gpt p) { int kp[4]; gb_par(S.B.sc, kp); gb_move(&S.B, kp[sel()], (p.x - 40) / (W - 80)); }
static void nudB(int x) { int kp[4]; gb_par(S.B.sc, kp); gb_nud(&S.B, kp[sel()], x); }

static int dr(void) { return S.t == 'n' ? dr_n() : S.t == 'b' ? dr_b() : S.t == 'p' ? dr_p() : S.t == 'e' ? dr_e() : S.t == 'c' ? dr_c() : S.t == 't' ? dr_t() : S.t == 'g' ? dr_g() : S.t == 'f' ? dr_f() : S.t == 'i' ? dr_i() : dr_h(); }
static void iext(double a, double b, double *l, double *h)   /* ext() du HTML */
{
  *l = *h = 0;
  for (int i = 0; i <= 300; i++) { double y = fI(a + (b - a) * i / 300); if (isfinite(y)) { *l = dmin(*l, y); *h = dmax(*h, y); } }
}
static void fitI(void)
{
  double a = S.I.a, b = S.I.b, lo = dmin(a, b), hi = dmax(a, b), y0, y1;
  if (hi - lo < 1e-6) { lo -= 1; hi += 1; }
  iext(lo, hi, &y0, &y1);
  if (on("acc")) { double s = 0; for (int i = 0; i < 200; i++) { double y = fI(a + (b - a) * (i + .5) / 200); if (isfinite(y)) s += y * (b - a) / 200; y0 = dmin(y0, s); y1 = dmax(y1, s); } }
  icalc(); if (gi_ok && GI.bad_) { y0 = dmax(y0, -10); y1 = dmin(y1, 10); }
  if (y1 - y0 < 1e-9) { y0 -= 1; y1 += 1; }
  k = (W - 130 * SC) / (hi - lo); ky = (H - 100 * SC) / (y1 - y0);
  if (k / ky < 2 && ky / k < 2) k = ky = dmin(k, ky);
  ox = (lo + hi) / 2; oy = (y0 + y1) / 2 - 12 * SC / ky;
}
static int rows_tab(int t, grow *R)
{
  if (t == 4) return nCL ? gs_rows_f(CL, nCL, (int)(cu() - CL), S.C.x, S.C.ox - S.C.hx, S.C.ox + S.C.hx, R) : 0;
  if (t == 5) { if (!gi_ok) return 0; icalc(); return gs_rows_i(&GI, S.I.a, S.I.b, S.I.n, R); }
  if (t == 6) return geo_rows_p(&S.Y, R);
  if (t == 7) return geo_rows_e(&S.E, R);
  if (t == 8) return geo_rows_n(&S.N, R);
  if (t == 9) return geo_rows_b(&S.B, simM(), R);
  return t == 0 ? geo_rows_c(S.r, S.al, R) : t == 1 ? geo_rows_t(S.P, R) : t == 2 ? geo_rows_g(S.th, R) : geo_rows_h((const double (*)[5])S.q, S.r, R);
}

/* ---------------------------------------------------------------- liste des formules */
static void list_ev(lv_event_t *e);
static void tools_build(void);
static void list_build(void)
{
  lv_obj_clean(list); list_tab = ti();
  for (int i = 0; i < nrows; i++) {
    lv_obj_t *r = lv_obj_create(list); rowo[i] = r;
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(r, 4, 0); lv_obj_set_style_pad_row(r, 1, 0); lv_obj_set_style_radius(r, 0, 0);
    lv_obj_set_style_border_width(r, 1, 0); lv_obj_set_style_border_side(r, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(COL[K_GRID]), 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(COL[K_SOFT]), 0); lv_obj_set_style_bg_opa(r, 0, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r, list_ev, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    static const uint32_t cc[5] = {0xEEF1F6, 0x7FBCF2, 0xEEF1F6, 0xA9B2C0, 0xEEF1F6};
    for (int j = 0; j < 5; j++) {
      lv_obj_t *l = lv_label_create(r); lv_obj_set_style_text_font(l, nlist ? SMALL : FONT, 0);
      lv_obj_set_style_text_color(l, lv_color_hex(cc[j]), 0); lv_label_set_text(l, "");
      if (j == 0 && !nlist) lv_obj_set_flex_grow(l, 1); else if (j != 1) lv_obj_set_width(l, LV_PCT(100));
      if (j == 4) lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
      if (j == 0) lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    }
  }
}
static void set_txt(lv_obj_t *l, const char *t) { if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t); }
static size_t ex_k;
static void ex_put(const char *utf8)                 /* ajoute au texte d'explication, en ASCII */
{
  if (ex_k + 2 >= sizeof G->ex) return;
  geo_tr(G->ex + ex_k, sizeof G->ex - ex_k, utf8); ex_k += strlen(G->ex + ex_k);
}
static int busy(void) { return drag.on || (anim.on && strchr("finb", S.t)); }
/* Courbes : démarche (Solutions et démarche du HTML) sous Zéros, Dérivée, Primitive, Extremums ;
 * tableau de valeurs sous Valeur. Intégrale : le résumé du calcul. */
static int explain(const char *id)
{
  if (busy()) return G->ex[0] != 0;                   /* pendant un geste : on garde le texte */
  ex_k = 0; G->ex[0] = 0;
  if (S.t == 'n' || S.t == 'b') {                    /* démarche (n_e, b_e du HTML) sous la formule choisie */
    char *b = G->io; (void)id;
    if (S.t == 'n') geo_steps_n(&S.N, b, sizeof G->io); else geo_steps_b(&S.B, b, sizeof G->io);
    for (char *q = b; *q; ) {
      char *e = strchr(q, '\n'), *t = strchr(q, '\t'); if (!e) break; *e = 0; if (t && t < e) *t = 0;
      if (q != b) ex_put("\n");
      ex_put(q); if (t && t < e) { ex_put(" : "); ex_put(t + 1); }
      q = e + 1;
    }
    return G->ex[0] != 0;
  }
  if (S.t == 'i') {
    if (!gi_ok) return 0;
    icalc(); size_t mk = gs_mark(); const char *t[8], *m[8]; int n = gs_sum_i(&GI, S.I.a, S.I.b, S.I.as, S.I.bs, t, m, 8);
    for (int i = 0; i < n; i++) { ex_put(t[i]); ex_put(" : "); ex_put(m[i]); if (i < n - 1) ex_put("\n"); }
    gs_release(mk); return n > 0;
  }
  const gcur *u = cu(); if (!u) return 0;
  double l = S.C.ox - S.C.hx, r = S.C.ox + S.C.hx; char b[48];
  if (!strcmp(id, "val")) {                          /* tableau de valeurs (panF) */
    double s = gs_nice((r - l) / 9); long a0 = (long)ceil(l / s - 1e-9); int n = 0;
    ex_put("x");
    for (int j = 0; j < nCL; j++) { char h[8] = {' ', '|', ' ', CL[j].nm, '(', 'x', ')', 0}; ex_put(h); }
    for (long i = a0; i * s <= r + 1e-9 && n < 12; i++, n++) {
      double x = i * s; if (x != 0) { int e = (int)floor(log10(fabs(x))); double sc = pow(10, 9 - e); x = floor(x * sc + .5) / sc; }
      ex_put("\n"); gs_n4(b, x); ex_put(b);
      for (int j = 0; j < nCL; j++) { double y = gs_eval(CL[j].q, x); ex_put(" | "); if (isfinite(y)) { gs_n4(b, y); ex_put(b); } else ex_put("-"); }
    }
    return 1;
  }
  int md = !strcmp(id, "zer") ? 0 : !strcmp(id, "der") ? 1 : !strcmp(id, "pri") ? 2 : !strcmp(id, "ext") ? 3 : -1;
  if (md < 0) return 0;
  char nm[2] = {u->nm, 0};
  ex_put("Courbe "); ex_put(nm); ex_put(" : ");
  if (u->eq0) { ex_put(u->eq0); ex_put(" = "); ex_put(u->eq1); } else { ex_put(nm); ex_put("(x) = "); ex_put(u->txt); }
  size_t mk = gs_mark(); gsteps *St = gs_steps(u, md, l, r);
  if (!St) { ex_put("\n"); ex_put(gs_error()); }
  else {
    for (int i = 0; i < St->n; i++) { ex_put("\n"); ex_put(St->t[i]); ex_put(" : "); ex_put(St->m[i]); }
    static const char *const HN[3] = {"x", "'", ""};
    for (int k3 = 0; St->hn && k3 < 3; k3++) {
      ex_put("\n"); if (k3) ex_put(nm); ex_put(HN[k3]);
      for (int i = 0; i < St->hn; i++) { ex_put(" | "); ex_put(St->H[k3][i]); }
    }
  }
  gs_release(mk); return 1;
}
static void list_update(void)
{
  if (list_tab != ti() || list_n != nrows) { list_build(); list_n = nrows; }
  for (int i = 0; i < nrows; i++) {
    lv_obj_t *r = rowo[i]; int sel_ = on(ROWS[i].id);
    const char *t[4] = {ROWS[i].nom, ROWS[i].v, ROWS[i].f, ROWS[i].calc};
    for (int j = 0; j < 4; j++) { geo_tr(G->tr, sizeof G->tr, t[j]); set_txt(lv_obj_get_child(r, j), G->tr); }
    lv_obj_t *ex = lv_obj_get_child(r, 4);                  /* théorèmes : énoncé et « Pourquoi ? » sous la ligne choisie */
    if (S.t == 'h' && sel_) {
      char *b = G->thb; int h = atoi(ROWS[i].id); snprintf(b, sizeof G->thb, "%s\nPourquoi ? %s", THE[h][0], THE[h][1]);
      set_txt(ex, b); lv_obj_remove_flag(ex, LV_OBJ_FLAG_HIDDEN);
    } else if (strchr("finb", S.t) && sel_ && explain(ROWS[i].id)) {
      lv_obj_set_style_text_font(ex, SMALL, 0); set_txt(ex, G->ex); lv_obj_remove_flag(ex, LV_OBJ_FLAG_HIDDEN);
    } else lv_obj_add_flag(ex, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_opa(r, sel_ ? LV_OPA_COVER : 0, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(r, 0), lv_color_hex(sel_ ? COL[K_RED] : COL[K_INK]), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(r, 1), lv_color_hex(sel_ ? COL[K_RED] : COL[K_BLUE]), 0);
  }
  t_list = HAL_GetTick();
}

/* ---------------------------------------------------------------- dessin complet (draw du HTML) */
static void draw(int refit)
{
  if (!cv || !G) return;
  if (refit) fit();
  uint16_t bg = c565(COL[K_BG]); for (int i = 0; i < W * H; i++) buf[i] = bg;
  if (S.t != 'f' && S.t != 'i' && !pix()) grid();
  pass = 0; dr();
  lv_canvas_init_layer(cv, &layer); pass = 1; ntx = 0;
  nhp = dr();
  for (int i = 0; i < nhp; i++) {                       /* points à glisser, anneau sur le point choisi */
    float x = X(HP[i]), y = Y(HP[i]);
    if (i == sel()) disc_px(x, y, 12, K_BG, 2, K_RED, LV_OPA_TRANSP);
    disc_px(x, y, 7, K_RED, 2, K_BG, LV_OPA_COVER);
  }
  lv_canvas_finish_layer(cv, &layer); pass = -1;
  lv_obj_invalidate(cv);
  set_txt(say, sayb);
  for (int i = 0; i < 5; i++) if (ptb[i]) lv_obj_set_style_bg_color(ptb[i], lv_color_hex(i == sel() ? COL[K_RED] : 0x2A3442), 0);
  if (S.t != 'f' && S.t != 'i') { nrows = rows_tab(ti(), ROWS); if (!drag.on || HAL_GetTick() - t_list > 120) list_update(); }
  else if (!busy() || HAL_GetTick() - t_list > 150) { nrows = rows_tab(ti(), ROWS); list_update(); }
}

/* recadre seulement si la figure sort ou devient trop petite (soft du HTML) */
static void soft(void)
{
  int bad = 0;
  if (S.t == 'f' || pix()) { draw(1); return; }
  for (int i = 0; i < nhp; i++) { float x = X(HP[i]), y = Y(HP[i]); if (x < 30 || x > W - 30 || y < 26 || y > H - 26) bad = 1; }
  if (S.t == 'i') {
    double l, u; iext(S.I.a, S.I.b, &l, &u); icalc(); int c = !gi_ok || GI.bad_;
    bad = bad || fabsf(X(HP[0]) - X(HP[1])) < W * .2f || (!c && (Y(pt(0, u)) < 8 || Y(pt(0, l)) > H - 8 || (u - l) * ky < H * .25));
  }
  if (S.t == 'c') { double m = W < H ? W : H; bad = S.r * k > m / 2 - 14 || S.r * k < m * .2; }
  else if (S.t == 't') {
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < nhp; i++) { float x = X(HP[i]), y = Y(HP[i]); x0 = fminf(x0, x); x1 = fmaxf(x1, x); y0 = fminf(y0, y); y1 = fmaxf(y1, y); }
    bad = bad || (x1 - x0 < W * .35f && y1 - y0 < H * .35f);
  }
  draw(bad);
}

/* ---------------------------------------------------------------- déplacements (move, tmove, nudge) */
static double jround(double v) { return floor(v + .5); }      /* Math.round */
static double tp10(double v)                         /* +v.toPrecision(10) */
{
  if (v == 0 || !isfinite(v)) return v;
  int e = (int)floor(log10(fabs(v))); double sc = pow(10, 9 - e); return jround(v * sc) / sc;
}
static void setX(double v) { double z = gs_nice(52 / k) / 20; S.C.x = tp10(jround(v / z) * z); }
static void setI(int i, double v)
{
  double z = gs_nice(52 / k) / 20; char t[64]; v = tp10(jround(v / z) * z); gs_n4(t, v); t[23] = 0;
  if (i) { S.I.b = v; strcpy(S.I.bs, t); } else { S.I.a = v; strcpy(S.I.as, t); }
}
static void autoY(void) { gs_autoY(CL, nCL, S.C.ox - S.C.hx, S.C.ox + S.C.hx, S.C.hx, W, H, &S.C.oy, &S.C.hy); }
static void tmove(int i, gpt q)
{
  gpt P[3]; memcpy(P, S.P, sizeof P); P[i] = q; gtri T; geo_tri(P, &T);
  double e = dmax(T.a, dmax(T.b, T.c));
  if (T.s >= e * e * .01) memcpy(S.P, P, sizeof P);
}
static void move(int i, gpt p)
{
  if (S.t == 'i') { setI(i, p.x); touch(); return; }
  if (S.t == 'p') { moveP(i, p); touch(); return; }
  if (S.t == 'e') { moveE(i, p); touch(); return; }
  if (S.t == 'n') { moveN(p); touch(); return; }
  if (S.t == 'b') { moveB(p); touch(); return; }
  double ang = atan2(p.y, p.x) * DEG + 360; if (ang >= 360) ang -= 360;
  if (S.t == 'c') {
    if (i == 0) { double z = step / 10; S.r = dmax(z * 2, jround(hypot(p.x, p.y) / z) * z); }
    else { double a = jround(ang); S.al = (int)(a < 1 ? 1 : a > 359 ? 359 : a); }
  } else if (S.t == 'h') {
    int h = thn(); double a[5]; memcpy(a, S.q[h], sizeof a);
    if (h == 6) { a[0] = ang; a[1] = dmax(1.2, dmin(6, hypot(p.x, p.y))); } else a[i] = fmod(jround(ang), 360);
    if (!geo_th_ok(h, a)) return;
    memcpy(S.q[h], a, sizeof a);
  } else if (S.t == 'g') S.th = fmod(jround(ang), 360);
  else { double z = S.snap ? step / 2 : step / 20; tmove(i, pt(jround(p.x / z) * z, jround(p.y / z) * z)); }
  touch();
}
static void anim_stop(void);
static void nudge(int x, int y)
{
  int i = sel(); anim_stop();
  if (S.t == 'f') { setX(S.C.x + x * gs_nice(52 / k) / 20); if (S.C.x < S.C.ox - S.C.hx || S.C.x > S.C.ox + S.C.hx) S.C.ox = S.C.x; touch(); draw(1); return; }
  if (S.t == 'i') { setI(i, HP[i].x + x * gs_nice(52 / k) / 20); touch(); soft(); return; }
  if (S.t == 'p') { nudP(i, x); touch(); draw(0); return; }
  if (S.t == 'e') { nudE(i, x); touch(); draw(0); return; }
  if (S.t == 'n') { nudN(x); touch(); draw(0); return; }
  if (S.t == 'b') { nudB(x); touch(); draw(0); return; }
  if (S.t == 'g') S.th = geo_md(jround(S.th) + x);
  else if (S.t == 'h' && thn() == 6) { move(i, pt(HP[i].x + x * .05, HP[i].y + y * .05)); }
  else if (S.t == 'h') { int h = thn(); double a[5]; memcpy(a, S.q[h], sizeof a); a[i] = geo_md(jround(a[i]) + x); if (geo_th_ok(h, a)) memcpy(S.q[h], a, sizeof a); }
  else if (S.t == 'c') {
    if (i == 0) { double z = step / 10; S.r = dmax(z * 2, jround(S.r / z + x) * z); }
    else { int a = S.al + x; S.al = a < 1 ? 1 : a > 359 ? 359 : a; }
  } else { double z = S.snap ? step / 2 : step / 10; tmove(i, pt(HP[i].x + x * z, HP[i].y + y * z)); }
  touch(); soft();
}

/* ---------------------------------------------------------------- événements */
static void cv_ev(lv_event_t *e)
{
  lv_event_code_t c = lv_event_get_code(e); lv_point_t p; lv_area_t a;
  if (!cv || !G || (c != LV_EVENT_PRESSED && c != LV_EVENT_PRESSING && c != LV_EVENT_RELEASED && c != LV_EVENT_PRESS_LOST && c != LV_EVENT_CLICKED)) return;
  lv_indev_get_point(lv_indev_active(), &p); lv_obj_get_coords(cv, &a);
  int x = p.x - a.x1, y = p.y - a.y1;
  if (S.t == 'f') {                                  /* Courbes : glisser M, glisser le fond, toucher pour placer M */
    if (c == LV_EVENT_PRESSED) {
      if (anim.on) { anim_stop(); draw(1); }
      drag.on = 1; drag.go = 0; drag.x = p.x; drag.y = p.y; drag.gx = S.C.x; drag.gox = ox; drag.goy = oy;
      drag.m = nhp && hypotf(X(HP[0]) - x, Y(HP[0]) - y) < 36;
    } else if (c == LV_EVENT_PRESSING && drag.on) {
      int dx = p.x - drag.x, dy = p.y - drag.y;
      if (!drag.go) { if (dx * dx + dy * dy < 36) return; drag.go = 1; }
      if (drag.m) setX(dmax(ox - W / 2.0 / k, dmin(ox + W / 2.0 / k, drag.gx + dx / k)));
      else { S.C.ox = drag.gox - dx / k; S.C.oy = drag.goy + dy / ky; }
      touch(); draw(1);
    } else if ((c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) && drag.on) {
      drag.on = 0;
      if (c == LV_EVENT_RELEASED && !drag.m && !drag.go) { setX(ox + (drag.x - a.x1 - W / 2.0) / k); touch(); }
      draw(1);
    }
    return;
  }
  if (c == LV_EVENT_PRESSED) {
    int n = -1; float d = 36; anim_stop();
    for (int i = 0; i < nhp; i++) { float q = hypotf(X(HP[i]) - x, Y(HP[i]) - y); if (q < d) { d = q; n = i; } }
    if (n >= 0) *selp() = n;
    int i = sel(); if (i >= nhp) i = *selp() = 0;
    drag.on = 1; drag.i = i; drag.go = 0; drag.v = NAN; drag.x = p.x; drag.y = p.y; drag.hx = X(HP[i]); drag.hy = Y(HP[i]);
    draw(0);
  } else if (c == LV_EVENT_PRESSING && drag.on) {
    int dx = p.x - drag.x, dy = p.y - drag.y;
    if (!drag.go) { if (dx * dx + dy * dy < 16) return; drag.go = 1; }
    float hx = drag.hx + dx, hy = drag.hy + dy;
    hx = fmaxf(12, fminf(W - 12, hx)); hy = fmaxf(12, fminf(H - 12, hy));
    move(drag.i, pt(ox + (hx - W / 2.0) / k, oy - (hy - H / 2.0) / k)); draw(0);
  } else if ((c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) && drag.on) {
    drag.on = 0; soft();
  }
}
static void list_ev(lv_event_t *e)
{
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (i >= nrows) return;
  anim_stop(); strcpy(S.hl[ti()], ROWS[i].id); touch();
  if (S.t == 'h') tools_build();                      /* autre théorème : autres points */
  draw(1);
}
static void pt_ev(lv_event_t *e) { *selp() = (int)(intptr_t)lv_event_get_user_data(e); touch(); draw(0); }
static void nud_ev(lv_event_t *e)
{
  int v = (int)(intptr_t)lv_event_get_user_data(e);          /* 1 : +x, 2 : -x, 3 : +y, 4 : -y */
  nudge(v == 1 ? 1 : v == 2 ? -1 : 0, v == 3 ? 1 : v == 4 ? -1 : 0);
}
static lv_obj_t *mkbtn(lv_obj_t *p, const char *t, int x, int w, lv_event_cb_t cb, intptr_t ud, int rep)
{
  lv_obj_t *b = lv_button_create(p);
  lv_obj_set_pos(b, x, 2); lv_obj_set_size(b, w, BAR - 4);
  lv_obj_set_style_bg_color(b, lv_color_hex(0x2A3442), 0); lv_obj_set_style_radius(b, 6, 0);
  lv_obj_set_style_shadow_width(b, 0, 0); lv_obj_set_style_pad_all(b, 2, 0);
  lv_obj_t *l = lv_label_create(b); lv_label_set_text(l, t); lv_obj_center(l);
  lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
  lv_obj_add_event_cb(b, cb, rep ? LV_EVENT_PRESSED : LV_EVENT_CLICKED, (void *)ud);
  if (rep) lv_obj_add_event_cb(b, cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)ud);
  return b;
}
static void popup(lv_event_t *e);
static void anim_ev(lv_event_t *e);
static void zoom_ev(lv_event_t *e)                   /* zoomF du HTML (au centre) ; 0 : recadrer */
{
  int v = (int)(intptr_t)lv_event_get_user_data(e);
  if (v) { double z = v == 1 ? .7 : 1.43; if (S.C.hx * z < 1e-3 || S.C.hx * z > 1e5 || S.C.hy * z < 1e-6 || S.C.hy * z > 1e8) return; S.C.hx *= z; S.C.hy *= z; }
  else { S.C.ox = 0; S.C.hx = 5; if (fabs(S.C.x) > 5) S.C.x = 1; autoY(); }
  touch(); draw(1);
}
static void tools_build(void)
{
  lv_obj_clean(tools); memset(ptb, 0, sizeof ptb); animb = NULL;
  const char *N = pnames(); int x = 0, n = (int)strlen(N);
  if (S.t == 'h') { animb = mkbtn(tools, anim.on ? "Arreter" : "Animer", x, 70, anim_ev, 0, 0); x += 78; }
  else { mkbtn(tools, "Saisir", x, 62, popup, 0, 0); x += 70; }
  if (S.t == 'n' || S.t == 'b') {                    /* Forces, Probabilités : la valeur réglée par le curseur */
    static const char *const LN[NK_N] = {"h", "m", "a", "mu", "L", "th", "v0", "h0", "d", "m1", "m2", "v", "r", "m", "t"},
                      *const LB[BK_NB] = {"n", "S", "n", "p", "k", "R", "B", "t", "k", "P(A)", "B|A", "B|A'", "mu", "s", "a", "b", "n", "k", "L", "k", "v"};
    int kp[5], np_ = S.t == 'n' ? gn_par(S.N.sc, kp) : gb_par(S.B.sc, kp);
    animb = mkbtn(tools, anim.on ? "Arreter" : "Animer", x - 4, 66, anim_ev, 0, 0); x += 66;
    for (int i = 0; i < np_; i++) { ptb[i] = mkbtn(tools, S.t == 'n' ? LN[kp[i]] : LB[kp[i]], x, 34, pt_ev, i, 0); lv_obj_set_style_text_font(lv_obj_get_child(ptb[i], 0), SMALL, 0); x += 36; }
    x += 3; mkbtn(tools, LV_SYMBOL_MINUS, x, 34, nud_ev, 2, 1); mkbtn(tools, LV_SYMBOL_PLUS, x + 37, 34, nud_ev, 1, 1);
    return;
  }
  if (S.t == 'p') {                                  /* Piston : 4 points, boutons plus étroits */
    animb = mkbtn(tools, anim.on ? "Arreter" : "Animer", x, 70, anim_ev, 0, 0); x += 78;
    for (int i = 0; i < n; i++) { char t[2] = {N[i], 0}; ptb[i] = mkbtn(tools, t, x, 30, pt_ev, i, 0); x += 33; }
    x += 4; mkbtn(tools, LV_SYMBOL_MINUS, x, 36, nud_ev, 2, 1); mkbtn(tools, LV_SYMBOL_PLUS, x + 39, 36, nud_ev, 1, 1);
    return;
  }
  if (S.t == 'f' || S.t == 'i') { animb = mkbtn(tools, anim.on ? "Arreter" : "Animer", x, 70, anim_ev, 0, 0); x += 78; }
  if (S.t == 'f') {
    mkbtn(tools, "+", x, 32, zoom_ev, 1, 0); mkbtn(tools, "-", x + 35, 32, zoom_ev, 2, 0); mkbtn(tools, LV_SYMBOL_HOME, x + 70, 32, zoom_ev, 0, 0);
    x += 111; mkbtn(tools, LV_SYMBOL_LEFT, x, 40, nud_ev, 2, 1); mkbtn(tools, LV_SYMBOL_RIGHT, x + 43, 40, nud_ev, 1, 1);
    return;
  }
  for (int i = 0; i < n; i++) { char t[2] = {N[i], 0}; ptb[i] = mkbtn(tools, t, x, 32, pt_ev, i, 0); x += 35; }
  x += 6;
  if (S.t == 'i') { mkbtn(tools, LV_SYMBOL_LEFT, x, 40, nud_ev, 2, 1); mkbtn(tools, LV_SYMBOL_RIGHT, x + 43, 40, nud_ev, 1, 1); return; }
  if (S.t != 't' && !(S.t == 'h' && thn() == 6)) { mkbtn(tools, LV_SYMBOL_MINUS, x, 40, nud_ev, 2, 1); mkbtn(tools, LV_SYMBOL_PLUS, x + 43, 40, nud_ev, 1, 1); }
  else { static const char *const s[4] = {LV_SYMBOL_LEFT, LV_SYMBOL_RIGHT, LV_SYMBOL_UP, LV_SYMBOL_DOWN}; static const int v[4] = {2, 1, 3, 4};
    for (int i = 0; i < 4; i++) mkbtn(tools, s[i], x + i * 37, 34, nud_ev, v[i], 1); }
}
/* animation des théorèmes (tick du HTML : un degré toutes les 33 ms, demi-tour en butée) */
static void anim_stop(void)
{
  if (!anim.on) return;
  anim.on = 0; NT = -1; if (animb) lv_label_set_text(lv_obj_get_child(animb, 0), "Animer");
  if (aon) { aon = 0; S.C.x = anx; }                /* fin de l'allure : M revient */
  touch();
}
static void anim_ev(lv_event_t *e)
{
  (void)e;
  if (anim.on) { int f = S.t == 'f' || S.t == 'n' || S.t == 'b'; anim_stop(); if (f) draw(1); return; }
  if (S.t == 'n') {
    gphy R; geo_phy_n(&S.N, &R);
    if (S.N.sc == GN_PEN && !R.go) { sayu("Le bloc ne glisse pas : augmentez α ou réduisez μ."); set_txt(say, sayb); return; }
    NT = 0;
  }
  if (S.t == 'b') newB();
  if (S.t == 'f') { anx = S.C.x; ani = S.C.ox - S.C.hx; aon = 1; }
  if (S.t == 'i') { if (!on("trap")) strcpy(S.hl[5], "rect"); S.I.n = 1; draw(1); }
  if (S.t == 'p') { if (S.Y.s >= 1) S.Y.dir = -1; if (S.Y.s <= 0) S.Y.dir = 1; }
  anim.on = 1; anim.t = HAL_GetTick(); lv_label_set_text(lv_obj_get_child(animb, 0), "Arreter");
}
static void anim_step(uint32_t dt)
{
  if (S.t == 'f') {                                  /* allure : M parcourt la fenêtre */
    double l = S.C.ox - S.C.hx, r = S.C.ox + S.C.hx;
    ani += (r - l) / 190 * dmin(3, dt / 33.0);
    if (ani >= r) { anim_stop(); draw(1); return; }
    S.C.x = ani; draw(1); return;
  }
  if (S.t == 'i') { if (S.I.n >= 60) { anim_stop(); draw(0); return; } S.I.n++; draw(0); return; }   /* rectangles */
  if (S.t == 'n' || S.t == 'b') {                    /* tick du HTML pour n et b */
    double d = dmin(.1, dt / 1000.0);
    if (S.t == 'b') { if (!BS.ok) newB(); if (simB(d)) anim_stop(); draw(0); return; }
    gphy R; geo_phy_n(&S.N, &R); int lp = S.N.sc == GN_GRA || S.N.sc == GN_VIR; double T = R.T, w = lp ? 6 : dmax(1.5, dmin(6, T));
    NT += T / w * d; if (!lp && NT > T * (1 + .9 / w)) anim_stop();
    draw(0); return;
  }
  if (S.t == 'p') {                                  /* piston : va-et-vient, plus vite en rentrant (débit / surface) */
    gpis *y = &S.Y; y->s += y->dir * .012 * (y->dir > 0 ? 1 : dmin(3, gp_Ap(y) / gp_Aa(y)));
    if (y->s >= 1 || y->s <= 0) { y->s = dmax(0, dmin(1, y->s)); y->dir = -y->dir; if (on("push") || on("pull")) strcpy(S.hl[ti()], y->dir > 0 ? "push" : "pull"); }
    draw(0); return;
  }
  int h = thn(), j = TH4[h]; double q[5]; memcpy(q, S.q[h], sizeof q);
  q[j] = geo_md(q[j] + anim.dir);
  if (geo_th_ok(h, q)) memcpy(S.q[h], q, sizeof q); else anim.dir = -anim.dir;
  draw(0);
}
static void tab(char t)
{
  anim_stop(); S.t = t; touch();
  if (pop) { lv_obj_delete(pop); pop = NULL; }
  tools_build(); draw(1);
  lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);
}
static void dd_ev(lv_event_t *e) { (void)e; tab(TABS[lv_dropdown_get_selected(dd)]); }

/* ---------------------------------------------------------------- saisie au clavier (fenêtre) */
static struct { lv_obj_t *ta[12], *kb, *err, *sl, *sll, *mode, *snap, *nl, *exd, *sc, *sum, *cb_au, *cb_iea; double raw[12]; char shown[12][32], key[12]; const char *lab[12]; int busy, force, n; } PU;
static double num(const char *t)                     /* num() du HTML : NaN si invalide */
{
  char s[40]; int n = 0;
  for (; *t && n < 39; t++) if (*t != ' ') s[n++] = *t == ',' ? '.' : *t;
  s[n] = 0; if (!n) return NAN;
  char *end; double v = strtod(s, &end); return *end ? NAN : v;
}
static void pu_set(int i, double v)                  /* set() du HTML : n(v) affiché, valeur exacte gardée */
{
  if (!PU.ta[i] || lv_obj_has_state(PU.ta[i], LV_STATE_FOCUSED)) return;
  geo_n(PU.shown[i], v); PU.raw[i] = v;
  PU.busy = 1; lv_textarea_set_text(PU.ta[i], PU.shown[i]); PU.busy = 0;
}
static double pu_get(int i) { const char *t = lv_textarea_get_text(PU.ta[i]); return strcmp(t, PU.shown[i]) ? num(t) : PU.raw[i]; }
static void pu_fill_fi(void);
static void pu_fill(void)
{
  if (S.t == 'f' || S.t == 'i') { pu_fill_fi(); return; }
  if (S.t == 'g') { pu_set(0, S.th); if (PU.sl) lv_slider_set_value(PU.sl, (int32_t)lround(S.th), LV_ANIM_OFF); return; }
  if (S.t == 'c') { pu_set(0, S.r); pu_set(1, 2 * S.r); pu_set(2, 2 * PI * S.r); pu_set(3, PI * S.r * S.r); }
  else {
    gtri T; geo_tri(S.P, &T); static const char *const q[3] = {"abc", "bcA", "cAB"};
    for (int i = 0; i < 3; i++) { char c = q[S.m][i]; pu_set(i, c == 'a' ? T.a : c == 'b' ? T.b : c == 'c' ? T.c : c == 'A' ? T.A : T.B); }
  }
}
static void pu_err(const char *m) { lv_label_set_text(PU.err, m ? m : ""); }
static void pu_input(lv_event_t *e)
{
  if (PU.busy) return;
  lv_obj_t *ta = lv_event_get_target(e); int i = 0; while (i < 5 && PU.ta[i] != ta) i++;
  if (S.t == 'g') {
    double v = num(lv_textarea_get_text(ta));
    if (!(v >= 0 && v <= 360)) { pu_err("Entrez un angle entre 0 et 360\xC2\xB0."); return; }
    S.th = v; pu_err(NULL);
  } else if (S.t == 'c') {
    double v = num(lv_textarea_get_text(ta));
    if (!(v > 0 && v <= 1e6)) { pu_err("Entrez un nombre superieur a 0 (1 000 000 au maximum)."); return; }
    S.r = geo_circle_r(i, v); pu_err(NULL);
  } else {
    static const char *const q[3] = {"abc", "bcA", "cAB"}; double v[5] = {0, 0, 0, 0, 0};
    for (int j = 0; j < 3; j++) { char c = q[S.m][j]; v[c == 'a' ? 0 : c == 'b' ? 1 : c == 'c' ? 2 : c == 'A' ? 3 : 4] = pu_get(j); }
    const char *er = geo_solve(S.m, v, S.P); pu_err(er); if (er) return;
  }
  touch(); draw(1); pu_fill();
}
static void pu_focus(lv_event_t *e)
{
  lv_obj_t *ta = lv_event_get_target(e); lv_keyboard_set_textarea(PU.kb, ta);
  if (PU.sc) { lv_obj_remove_flag(PU.kb, LV_OBJ_FLAG_HIDDEN); lv_obj_set_height(PU.sc, 118 - 34); lv_obj_update_layout(PU.sc); lv_obj_scroll_to_view(ta, LV_ANIM_OFF); }
}
static void pu_close(lv_event_t *e) { (void)e; if (pop) { lv_obj_delete_async(pop); pop = NULL; } soft(); }
static void pu_slider(lv_event_t *e)
{
  if (S.t == 'g') { (void)e; S.th = (double)lv_slider_get_value(PU.sl); touch(); draw(0); pu_set(0, S.th); return; }
  (void)e; S.al = (int)lv_slider_get_value(PU.sl); char t[48]; snprintf(t, sizeof t, "Angle au centre alpha : %d\xC2\xB0", S.al);
  lv_label_set_text(PU.sll, t); touch(); draw(0);
}
static void pu_build(void);
static void pu_rebuild(void *u) { (void)u; if (pop) pu_build(); }
static void pu_mode(lv_event_t *e) { (void)e; S.m = (int)lv_dropdown_get_selected(PU.mode); touch(); lv_async_call(pu_rebuild, NULL); }
static void pu_snap(lv_event_t *e) { (void)e; S.snap = lv_obj_has_state(PU.snap, LV_STATE_CHECKED); touch(); }
static void pu_angle(lv_event_t *e)
{
  S.th = (double)(intptr_t)lv_event_get_user_data(e); pu_err(NULL); touch(); draw(0); pu_fill();
}
static void pu_preset(lv_event_t *e)
{
  static const double PR[4][6] = {{0, 0, 6, 0, 3, 5.196152422706632}, {0, 0, 4, 0, 2, 5}, {0, 0, 4, 0, 0, 3}, {0, 0, 5, 0, -2, 3}};
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  for (int j = 0; j < 3; j++) S.P[j] = pt(PR[i][2 * j], PR[i][2 * j + 1]);
  pu_err(NULL); touch(); draw(1); pu_fill();
}
static lv_obj_t *pu_lbl(const char *t, int x, int y, uint32_t c)
{
  lv_obj_t *l = lv_label_create(pop); lv_label_set_text(l, t); lv_obj_set_pos(l, x, y);
  lv_obj_set_style_text_font(l, FONT, 0); lv_obj_set_style_text_color(l, lv_color_hex(c), 0); return l;
}
static lv_obj_t *pu_btn(const char *t, int x, int y, int w, int h, lv_event_cb_t cb, intptr_t ud, uint32_t col)
{
  lv_obj_t *b = lv_button_create(pop); lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(col), 0); lv_obj_set_style_shadow_width(b, 0, 0); lv_obj_set_style_pad_all(b, 1, 0);
  lv_obj_t *l = lv_label_create(b); lv_label_set_text(l, t); lv_obj_center(l); lv_obj_set_style_text_font(l, FONT, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)ud); return b;
}
/* ---- saisie des courbes (f, g, h, fenêtre en x) et de l'intégrale (f, a, b, n) */
static const char *const QXN = "Parabole et droite\nsin et cos\nCubique\ne^x et ln\nEquation x^2 = x + 6\n2cos(x) = 1\nx^3 - 6x^2 + 11x = 6\nHyperbole\nCercle\nAmorti";
static const char *const QXF[10][3] = {{"x^2 - 3", "x/2 + 1", ""}, {"sin(x)", "cos(x)", ""}, {"x^3 - 3x", "", ""}, {"e^x", "ln(x)", "x"}, {"x^2 = x + 6", "", ""},
  {"2cos(x) = 1", "", ""}, {"x^3 - 6x^2 + 11x = 6", "", ""}, {"1/x", "", ""}, {"sqrt(9 - x^2)", "-sqrt(9 - x^2)", ""}, {"5e^(-x/4) cos(3x)", "5e^(-x/4)", "-5e^(-x/4)"}};
static const double QXH[10] = {5, 6.5, 3, 4, 5, 7, 4, 5, 5, 6};
static const char *const XSN = "x^2 de 0 a 2\nx^3 - 4x de -2 a 2\nsin(x) de 0 a pi\nrac(4 - x^2) de -2 a 2\n1/x de 1 a e\ne^(-x) de 0 a 3\nx cos(x) de 0 a pi\ne^(-x^2) de -2 a 2";
static const char *const XSF[8][3] = {{"x^2", "0", "2"}, {"x^3 - 4x", "-2", "2"}, {"sin(x)", "0", "pi"}, {"sqrt(4 - x^2)", "-2", "2"}, {"1/x", "1", "e"},
  {"e^(-x)", "0", "3"}, {"x cos(x)", "0", "pi"}, {"e^(-x^2)", "-2", "2"}};
static const char *const KEYL[12] = {"x", "x^2", "^", "rac", "sin", "cos", "e^", "ln", "pi", "/", "(", ")"};
static const char *const KEYV[12] = {"x", "^2", "^", "sqrt(", "sin(", "cos(", "e^(", "ln(", "pi", "/", "(", ")"};
static void pu_err_tr(const char *utf8) { char t[200]; geo_tr(t, sizeof t, utf8); pu_err(t); }
static void pu_tset(int i, const char *utf8)
{
  if (!PU.ta[i] || (!PU.force && lv_obj_has_state(PU.ta[i], LV_STATE_FOCUSED))) return;
  char t[80]; geo_tr(t, sizeof t, utf8);
  if (strcmp(lv_textarea_get_text(PU.ta[i]), t)) { PU.busy = 1; lv_textarea_set_text(PU.ta[i], t); PU.busy = 0; }
}
static void pu_fill_fi(void)
{
  char t[64];
  if (S.t == 'f') { for (int i = 0; i < 3; i++) pu_tset(i, S.C.fs[i]); gs_n4(t, S.C.ox - S.C.hx); pu_tset(3, t); gs_n4(t, S.C.ox + S.C.hx); pu_tset(4, t); }
  else {
    pu_tset(0, S.I.f); pu_tset(1, S.I.as); pu_tset(2, S.I.bs);
    if (PU.sl) lv_slider_set_value(PU.sl, S.I.n, LV_ANIM_OFF);
    if (PU.nl) { snprintf(t, sizeof t, "n = %d", S.I.n); lv_label_set_text(PU.nl, t); }
  }
  PU.force = 0;
}
static void pu_in_fi(lv_event_t *e)                  /* oninput des champs q_f, q_g, q_h, q_l, q_r, i_f, i_a, i_b */
{
  if (PU.busy) return;
  lv_obj_t *ta = lv_event_get_target(e); int i = 0; while (i < 5 && PU.ta[i] != ta) i++;
  if (i >= 5) return;
  const char *v = lv_textarea_get_text(ta); double w;
  if (S.t == 'f' && i < 3) {
    if (!blank(v)) { size_t m = gs_mark(); gcur t; int bad = gs_read(&t, v, 'f', i); gs_release(m); if (bad) { pu_err_tr(gs_error()); return; } }
    else { int any = 0; for (int j = 0; j < 3; j++) if (j != i && !blank(S.C.fs[j])) any = 1; if (!any) { pu_err("Gardez au moins une equation."); return; } }
    strcpy(S.C.fs[i], v); sym_build();
    int j = 0; while (j < nCL && CL[j].i != i) j++;
    S.sl[4] = j < nCL ? j : 0; autoY();
  } else if (S.t == 'f') {
    double l = S.C.ox - S.C.hx, r = S.C.ox + S.C.hx; if (gs_const(v, &w)) w = NAN;
    if (i == 3) l = w; else r = w;
    if (!(r - l > 2e-3 && r - l < 2e5 && fabs(l + r) < 2e6)) { pu_err("x minimum doit etre plus petit que x maximum."); return; }
    S.C.ox = (l + r) / 2; S.C.hx = (r - l) / 2; autoY();
  } else if (i == 0) {
    anim_stop(); if (gs_parse_ok(v)) { pu_err_tr(gs_error()); return; }
    strcpy(S.I.f, v); sym_build();
  } else {
    anim_stop();
    if (gs_const(v, &w)) { if (blank(v)) pu_err("Entrez un nombre, par exemple 2 ou pi/2."); else pu_err_tr(gs_error()); return; }
    if (!(fabs(w) <= 1e6)) { pu_err("Entrez un nombre, par exemple 2 ou pi/2."); return; }
    if (i == 1) { S.I.a = w; strcpy(S.I.as, v); } else { S.I.b = w; strcpy(S.I.bs, v); }
  }
  pu_err(NULL); touch(); draw(1); pu_fill_fi();
}
static void pu_n(lv_event_t *e)
{
  (void)e; anim_stop(); S.I.n = (int)lv_slider_get_value(PU.sl);
  if (!on("trap")) strcpy(S.hl[5], "rect");
  touch(); draw(0); pu_fill_fi();
}
static void pu_ex(lv_event_t *e)                     /* exemples (QX, XS du HTML) */
{
  (void)e; int i = (int)lv_dropdown_get_selected(PU.exd);
  if (S.t == 'f') {
    for (int j = 0; j < 3; j++) strcpy(S.C.fs[j], QXF[i][j]);
    S.C.x = 1; S.C.ox = QXF[i][0][0] == '5' && QXF[i][0][1] == 'e' ? 6 : 0; S.C.hx = QXH[i]; S.sl[4] = 0; sym_build(); autoY();
  } else {
    anim_stop(); strcpy(S.I.f, XSF[i][0]); strcpy(S.I.as, XSF[i][1]); strcpy(S.I.bs, XSF[i][2]);
    gs_const(S.I.as, &S.I.a); gs_const(S.I.bs, &S.I.b); sym_build();
  }
  pu_err(NULL); PU.force = 1; touch(); draw(1); pu_fill_fi();
}
static void pu_key(lv_event_t *e)                    /* touches x, x², √… : texte ajouté au champ actif */
{
  lv_obj_t *ta = lv_keyboard_get_textarea(PU.kb);
  if (ta) lv_textarea_add_text(ta, KEYV[(int)(intptr_t)lv_event_get_user_data(e)]);
}
static void tab(char t);
static void pu_go(lv_event_t *e)                     /* q_go : la courbe choisie passe dans l'onglet Intégrale */
{
  (void)e; const gcur *z = cu(); if (!z) return;
  const char *f = z->eq0 && strlen(z->txt) < sizeof S.I.f ? z->txt : z->s;
  if (strlen(f) >= sizeof S.I.f) { pu_err("Equation trop longue pour l'integrale."); return; }
  strcpy(S.I.f, f); strcpy(S.hl[5], "int"); sym_build();
  if (pop) { lv_obj_delete_async(pop); pop = NULL; }
  lv_dropdown_set_selected(dd, 5); tab('i');
}
static void pu_focus(lv_event_t *e);
static lv_obj_t *pu_lbl(const char *t, int x, int y, uint32_t c);
static lv_obj_t *pu_btn(const char *t, int x, int y, int w, int h, lv_event_cb_t cb, intptr_t ud, uint32_t col);
static lv_obj_t *pu_ta(int x, int y, int w, int max)
{
  lv_obj_t *ta = lv_textarea_create(pop); lv_obj_set_pos(ta, x, y); lv_obj_set_size(ta, w, 32);
  lv_textarea_set_one_line(ta, true); lv_textarea_set_max_length(ta, (uint32_t)max);
  lv_obj_set_style_text_font(ta, FONT, 0); lv_obj_set_style_pad_ver(ta, 6, 0); lv_obj_set_style_pad_hor(ta, 4, 0);
  lv_obj_add_event_cb(ta, pu_in_fi, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(ta, pu_focus, LV_EVENT_FOCUSED, NULL);
  return ta;
}
static lv_obj_t *pu_dd(const char *opts, int x, int y, int w)
{
  lv_obj_t *d = lv_dropdown_create(pop); lv_obj_set_pos(d, x, y); lv_obj_set_size(d, w, 32);
  lv_dropdown_set_options(d, opts); lv_dropdown_set_text(d, "Exemples"); lv_obj_set_style_text_font(d, FONT, 0); lv_obj_set_style_pad_ver(d, 7, 0);
  lv_obj_add_event_cb(d, pu_ex, LV_EVENT_VALUE_CHANGED, NULL); return d;
}
static void pu_fi(void)
{
  if (S.t == 'f') {
    int fw = (PW - 70 - 3 * 14) / 3;
    for (int i = 0; i < 3; i++) { char nm[2] = {"fgh"[i], 0}; pu_lbl(nm, 4 + i * (fw + 14), 9, COL[CCOL[i]]); PU.ta[i] = pu_ta(16 + i * (fw + 14), 2, fw, 63); }
    pu_lbl("x de", 4, 45, COL[K_DIM]); PU.ta[3] = pu_ta(38, 36, 64, 23);
    pu_lbl("a", 108, 45, COL[K_DIM]); PU.ta[4] = pu_ta(118, 36, 64, 23);
    PU.exd = pu_dd(QXN, 188, 36, 170);
    pu_btn("Integrer", 364, 36, PW - 368, 32, pu_go, 0, 0x2A3442);
  } else {
    pu_lbl("f(x) =", 4, 9, COL[K_DIM]); PU.ta[0] = pu_ta(50, 2, 200, 63);
    pu_lbl("a", 256, 9, COL[K_DIM]); PU.ta[1] = pu_ta(266, 2, 66, 23);
    pu_lbl("b", 336, 9, COL[K_DIM]); PU.ta[2] = pu_ta(346, 2, 62, 23);
    PU.nl = pu_lbl("", 4, 45, 0xFFFFFF);
    PU.sl = lv_slider_create(pop); lv_obj_set_pos(PU.sl, 70, 46); lv_obj_set_size(PU.sl, 150, 12);
    lv_slider_set_range(PU.sl, 1, 60); lv_obj_add_event_cb(PU.sl, pu_n, LV_EVENT_VALUE_CHANGED, NULL);
    PU.exd = pu_dd(XSN, 236, 36, PW - 240);
  }
  PU.err = pu_lbl("", 4, 71, COL[K_RED]); lv_obj_set_width(PU.err, PW - 8); lv_label_set_long_mode(PU.err, LV_LABEL_LONG_DOT);
  int bw = (PW - 4) / 12;
  for (int i = 0; i < 12; i++) pu_btn(KEYL[i], 2 + i * bw, 88, bw - 3, 24, pu_key, i, 0x2A3442);
  PU.kb = lv_keyboard_create(pop); lv_keyboard_set_mode(PU.kb, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(PU.kb, PW, PH - 114); lv_obj_align(PU.kb, LV_ALIGN_TOP_LEFT, 0, 114);
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_CANCEL, NULL);
  PU.force = 1; pu_fill_fi();
  lv_keyboard_set_textarea(PU.kb, PU.ta[0]); lv_obj_add_state(PU.ta[0], LV_STATE_FOCUSED);
}
/* ---- saisie Piston et Électricité : grille de champs qui défile ; le clavier n'apparaît qu'au toucher d'un champ */
#define FCW 156
static int fx_, fy_;
static void pe_place(int span, int *x, int *y) { if (fx_ + span > 3) { fx_ = 0; fy_ += 50; } *x = 4 + fx_ * FCW; *y = fy_; fx_ += span; }
static void pe_row(void) { if (fx_) { fx_ = 0; fy_ += 50; } }
static lv_obj_t *pe_lbl(const char *utf8, int x, int y, int w, uint32_t c, const lv_font_t *f)
{
  char t[400]; geo_tr(t, sizeof t, utf8);
  lv_obj_t *l = lv_label_create(PU.sc); lv_label_set_text(l, t); lv_obj_set_pos(l, x, y); lv_obj_set_width(l, w);
  if (w < PW / 2) lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);    /* libellé de champ : une ligne */
  lv_obj_set_style_text_font(l, f, 0); lv_obj_set_style_text_color(l, lv_color_hex(c), 0); return l;
}
static void pu_in_pe(lv_event_t *e);
static void pe_num(const char *lab, char key)
{
  int x, y; pe_place(1, &x, &y); pe_lbl(lab, x, y, FCW - 6, COL[K_DIM], SMALL);
  lv_obj_t *ta = lv_textarea_create(PU.sc); lv_obj_set_pos(ta, x, y + 15); lv_obj_set_size(ta, FCW - 8, 32);
  lv_textarea_set_one_line(ta, true); lv_textarea_set_accepted_chars(ta, "0123456789.,- "); lv_textarea_set_max_length(ta, 16);
  lv_obj_set_style_text_font(ta, FONT, 0); lv_obj_set_style_pad_ver(ta, 6, 0);
  lv_obj_add_event_cb(ta, pu_in_pe, LV_EVENT_VALUE_CHANGED, NULL); lv_obj_add_event_cb(ta, pu_focus, LV_EVENT_FOCUSED, NULL);
  PU.ta[PU.n] = ta; PU.key[PU.n] = key; PU.lab[PU.n] = lab; PU.n++;
}
static lv_obj_t *pe_dd2(const char *lab, const char *opts, int sel_, lv_event_cb_t cb, intptr_t ud, int span)
{
  int x, y; pe_place(span, &x, &y); pe_lbl(lab, x, y, span * FCW - 6, COL[K_DIM], SMALL);
  lv_obj_t *d = lv_dropdown_create(PU.sc); lv_obj_set_pos(d, x, y + 15); lv_obj_set_size(d, span * FCW - 8, 32);
  lv_dropdown_set_options(d, opts); lv_dropdown_set_selected(d, (uint32_t)sel_);
  lv_obj_set_style_text_font(d, SMALL, 0); lv_obj_set_style_pad_ver(d, 8, 0); lv_obj_set_style_pad_hor(d, 4, 0);
  lv_obj_t *l = lv_dropdown_get_list(d); if (l) lv_obj_set_style_text_font(l, FONT, 0);
  lv_obj_add_event_cb(d, cb, LV_EVENT_VALUE_CHANGED, (void *)ud); return d;
}
static lv_obj_t *pe_dd(const char *lab, const char *opts, int sel_, lv_event_cb_t cb, intptr_t ud) { return pe_dd2(lab, opts, sel_, cb, ud, 1); }
static lv_obj_t *pe_cbu(const char *txt, int chk, lv_event_cb_t cb, intptr_t ud);
static lv_obj_t *pe_cb(const char *txt, int chk, lv_event_cb_t cb) { return pe_cbu(txt, chk, cb, 0); }
static lv_obj_t *pe_cbu(const char *txt, int chk, lv_event_cb_t cb, intptr_t ud)
{
  pe_row(); lv_obj_t *c = lv_checkbox_create(PU.sc); char t[96]; geo_tr(t, sizeof t, txt); lv_checkbox_set_text(c, t);
  lv_obj_set_pos(c, 4, fy_ + 2); lv_obj_set_style_text_font(c, SMALL, 0); lv_obj_set_style_text_color(c, lv_color_hex(0xFFFFFF), 0);
  if (chk) lv_obj_add_state(c, LV_STATE_CHECKED);
  lv_obj_add_event_cb(c, cb, LV_EVENT_VALUE_CHANGED, (void *)ud); fy_ += 28; return c;
}
static lv_obj_t *pe_btn(const char *t, int x, int y, int w, lv_event_cb_t cb, intptr_t ud, int act)
{
  lv_obj_t *b = lv_button_create(PU.sc); lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, 32);
  lv_obj_set_style_bg_color(b, lv_color_hex(act ? 0x0B4F8A : 0x2A3442), 0); lv_obj_set_style_shadow_width(b, 0, 0); lv_obj_set_style_pad_all(b, 1, 0);
  lv_obj_t *l = lv_label_create(b); lv_label_set_text(l, t); lv_obj_center(l); lv_obj_set_style_text_font(l, SMALL, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)ud); return b;
}
static void pe_text(const char *utf8, uint32_t c) { pe_row(); lv_obj_t *l = pe_lbl(utf8, 4, fy_, PW - 16, c, SMALL); lv_obj_update_layout(l); fy_ += lv_obj_get_height(l) + 8; }

static void nb_fill(void);
static int nb_in(int i, double v);
static double pu_getS(int i);
static void pu_fill_pe(void)
{
  if (S.t == 'n' || S.t == 'b') { nb_fill(); return; }
  if (S.t == 'p') {
    gpis *y = &S.Y;
    for (int i = 0; i < PU.n; i++) { char k = PU.key[i];
      pu_set(i, k == 'P' ? y->P : k == 'D' ? y->D : k == 'd' ? y->d : k == 'c' ? y->c : k == 'r' ? y->r : k == 'q' ? y->q : gp_kgf(y, gp_aAct(y))); }
    return;
  }
  gelec *y = &S.E; gel e; geo_elec(y, &e);
  for (int i = 0; i < PU.n; i++) { char k = PU.key[i];
    pu_set(i, k == 'P' ? y->P : k == 'I' ? e.I : k == 'U' ? y->U : k == 'c' ? y->cos : k == 'e' ? y->eta : k == 'i' ? y->ie : k == 'l' ? y->la :
              k == 'g' ? y->g : k == 'v' ? y->cv : k == 'L' ? y->L : k == 't' ? y->dv : y->T); }
  if (PU.cb_au) { if (y->au) lv_obj_add_state(PU.cb_au, LV_STATE_CHECKED); else lv_obj_remove_state(PU.cb_au, LV_STATE_CHECKED); }
  if (PU.cb_iea) { if (y->iea) lv_obj_add_state(PU.cb_iea, LV_STATE_CHECKED); else lv_obj_remove_state(PU.cb_iea, LV_STATE_CHECKED); }
  if (PU.sum) { char *b = G->ex; geo_e_sum(y, b, sizeof G->ex); geo_tr(G->tr, sizeof G->tr, b); lv_label_set_text(PU.sum, G->tr); }
}
static const struct { char k; double lo, hi; const char *m; } PLIM[6] = {
  {'P', .1, 1500, "La pression doit être entre 0,1 et 1 500 bar."}, {'D', 5, 1000, "Le diamètre du piston doit être entre 5 et 1 000 mm."},
  {'d', 0, 999, "Le diamètre de la tige doit être entre 0 et 999 mm."}, {'c', 1, 1e4, "La course doit être entre 1 et 10 000 mm."},
  {'r', 10, 100, "Le rendement doit être entre 10 et 100 %."}, {'q', .01, 1e4, "Le débit doit être entre 0,01 et 10 000 L/min."}};
static const struct { char k; double lo, hi; } ELIM[11] = {{'P', .01, 1000}, {'U', 12, 1000}, {'e', 10, 100}, {'c', .1, 1}, {'L', 1, 2000}, {'t', .5, 15},
  {'T', 10, 60}, {'g', 0, 20}, {'v', .8, 1}, {'i', .1, 1000}, {'l', 1, 500}};
static void pu_in_pe(lv_event_t *ev)
{
  if (PU.busy) return;
  lv_obj_t *ta = lv_event_get_target(ev); int i = 0; while (i < PU.n && PU.ta[i] != ta) i++;
  if (i >= PU.n) return;
  char k = PU.key[i]; double v = num(lv_textarea_get_text(ta));
  if (S.t == 'n' || S.t == 'b') {
    anim_stop(); if (!nb_in(i, k == 'g' ? v : pu_getS(i))) return;
    pu_err(NULL); touch(); draw(0); pu_fill_pe(); return;
  }
  if (S.t == 'p') {
    gpis *y = &S.Y; anim_stop();
    if (k == 'F') { const char *m = gp_force(y, v); if (m) { pu_err_tr(m); return; } }
    else {
      int j = 0; while (PLIM[j].k != k) j++;
      if (!(v >= PLIM[j].lo && v <= PLIM[j].hi)) { pu_err_tr(PLIM[j].m); return; }
      if ((k == 'D' && v <= y->d) || (k == 'd' && v >= y->D)) { pu_err_tr("La tige doit être plus petite que le piston."); return; }
      if (k == 'P') y->P = v; else if (k == 'D') y->D = v; else if (k == 'd') y->d = v; else if (k == 'c') y->c = v; else if (k == 'r') y->r = v; else y->q = v;
    }
  } else {
    gelec *y = &S.E;
    if (k == 'I') {
      if (!(v > 0 && v <= 2000)) { pu_err_tr("Entrez un courant entre 0 et 2 000 A."); return; }
      double P = geo_e_fromI(y, v); if (P == 0) { pu_err_tr("Puissance hors limites pour ce courant."); return; }
      y->P = P;
    } else {
      int j = 0; while (ELIM[j].k != k) j++;
      if (!(v >= ELIM[j].lo && v <= ELIM[j].hi)) {
        char m[160]; const char *a = gp_n(ELIM[j].lo), *b = gp_n(ELIM[j].hi);
        snprintf(m, sizeof m, "%s : entrez une valeur entre %s et %s.", PU.lab[i], a, b); pu_err_tr(m); return;
      }
      if (k == 'e' || k == 'c') y->au = 0;
      if (k == 'i') y->iea = 0;
      double *d = k == 'P' ? &y->P : k == 'U' ? &y->U : k == 'e' ? &y->eta : k == 'c' ? &y->cos : k == 'L' ? &y->L : k == 't' ? &y->dv :
                  k == 'T' ? &y->T : k == 'g' ? &y->g : k == 'v' ? &y->cv : k == 'i' ? &y->ie : &y->la;
      *d = v;
    }
  }
  pu_err(NULL); touch(); draw(0); pu_fill_pe();
}
static void pe_rebuild(void *u) { (void)u; if (pop) { int32_t sy = PU.sc ? lv_obj_get_scroll_y(PU.sc) : 0; pu_build(); if (PU.sc) lv_obj_scroll_to_y(PU.sc, sy, LV_ANIM_OFF); } }
static void pe_changed(void) { pu_err(NULL); touch(); draw(0); lv_async_call(pe_rebuild, NULL); }
static void pe_dir(lv_event_t *e) { int z = (int)(intptr_t)lv_event_get_user_data(e); anim_stop(); S.Y.dir = z; strcpy(S.hl[ti()], z > 0 ? "push" : "pull"); pe_changed(); }
static void pe_mode(lv_event_t *e) { S.Y.m = (int)lv_dropdown_get_selected(lv_event_get_target(e)); touch(); }
static void pe_ex(lv_event_t *e)
{
  static const double PX[4][5] = {{6, 50, 20, 100, 60}, {160, 63, 36, 400, 20}, {200, 80, 45, 250, 8}, {60, 80, 0, 80, 100}};
  int i = (int)lv_dropdown_get_selected(lv_event_get_target(e)); gpis *y = &S.Y; anim_stop();
  y->P = PX[i][0]; y->D = PX[i][1]; y->d = PX[i][2]; y->c = PX[i][3]; y->q = PX[i][4]; y->dir = 1; y->s = .45; strcpy(S.hl[ti()], "push");
  pu_err(NULL); touch(); draw(1); lv_async_call(pe_rebuild, NULL);
}
static void pe_ph(lv_event_t *e) { int p = (int)(intptr_t)lv_event_get_user_data(e); S.E.ph = p; S.E.U = p == 3 ? 400 : 230; pe_changed(); }
static const int GRV[6] = {1, 2, 3, 4, 6, 9};
static void pe_sel(lv_event_t *e)
{
  int q = (int)(intptr_t)lv_event_get_user_data(e), v = (int)lv_dropdown_get_selected(lv_event_get_target(e)); gelec *y = &S.E;
  switch (q) { case 0: y->ty = v; y->au = 1; break; case 1: y->st = v; break; case 2: y->mat = v; break; case 3: y->iso = v; break;
    case 4: y->po = v; break; case 5: y->gr = GRV[v]; break; default: y->pp = v + 1; }
  pe_changed();
}
static void pe_au(lv_event_t *e) { S.E.au = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED); pe_changed(); }
static void pe_iea(lv_event_t *e) { S.E.iea = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED); pe_changed(); }
static void pe_kbhide(lv_event_t *e)
{
  (void)e; if (!PU.kb) return;
  lv_obj_add_flag(PU.kb, LV_OBJ_FLAG_HIDDEN); lv_obj_set_height(PU.sc, PH - 34);
  for (int i = 0; i < PU.n; i++) lv_obj_remove_state(PU.ta[i], LV_STATE_FOCUSED);
}

/* ---- saisie Forces et Probabilités (n_*, b_* du HTML) */
#define NLAB (G->nlab)
static void pu_seti(int i, double v)                 /* inp() : écriture du champ, valeur exacte gardée */
{
  if (!PU.ta[i] || lv_obj_has_state(PU.ta[i], LV_STATE_FOCUSED)) return;
  strncpy(PU.shown[i], gp_inp(v), 31); PU.shown[i][31] = 0; PU.raw[i] = v;
  PU.busy = 1; lv_textarea_set_text(PU.ta[i], PU.shown[i]); PU.busy = 0;
}
static double pu_getS(int i) { const char *t = lv_textarea_get_text(PU.ta[i]); return strcmp(t, PU.shown[i]) ? gp_numS(t) : PU.raw[i]; }
static void nb_fill(void)
{
  for (int i = 0; i < PU.n; i++) { char k = PU.key[i]; pu_seti(i, k == 'g' ? S.N.g : S.t == 'n' ? S.N.v[k - 'A'] : S.B.v[k - 'A']); }
}
static void nb_set(int k)                            /* paramètre k changé au clavier : il devient le point choisi */
{
  int kp[5], n = S.t == 'n' ? gn_par(S.N.sc, kp) : gb_par(S.B.sc, kp);
  for (int i = 0; i < n; i++) if (kp[i] == k) *selp() = i;
}
static int nb_in(int i, double v)                    /* oninput de n_f, n_g, b_f ; 0 : refusé (message affiché) */
{
  char k = PU.key[i], m[200];
  if (S.t == 'n') {
    if (k == 'g') {
      if (!(v >= .01 && v <= 300)) { pu_err_tr("g doit être entre 0,01 et 300 m/s²."); return 0; }
      S.N.g = v; S.N.pl = 6; for (int j = 0; j < 6; j++) if (GN_PLG[j] == v) { S.N.pl = j; break; }
      return 1;
    }
    const gnp *P = &GN_P[k - 'A'];
    if (!(v >= P->lo && v <= P->hi)) { const char *a = gp_sci(P->lo), *b = gp_sci(P->hi); snprintf(m, sizeof m, "%s : entrez une valeur entre %s et %s %s.", P->nom, a, b, P->u); pu_err_tr(m); return 0; }
    S.N.v[k - 'A'] = v; nb_set(k - 'A'); return 1;
  }
  gprob *y = &S.B; int q = k - 'A'; double a, b, s; gb_bl(y, q, &a, &b, &s);
  if (q == BK_A || q == BK_Z || q == BK_MU || q == BK_SG) { a = GB_P[q].lo; b = GB_P[q].hi; }
  if (!(v >= a && v <= b)) { const char *x = gp_n4(a), *z = gp_n4(b); snprintf(m, sizeof m, "%s : entrez une valeur entre %s et %s.", GB_P[q].nom, x, z); pu_err_tr(m); return 0; }
  if (s == 1 && q != BK_A && q != BK_Z && q != BK_MU && v != floor(v)) { pu_err_tr("Entrez un nombre entier."); return 0; }
  if ((q == BK_A && v > y->v[BK_Z]) || (q == BK_Z && v < y->v[BK_A])) { pu_err_tr("a doit être plus petit que b."); return 0; }
  if ((q == BK_R && v == 0 && y->v[BK_B] == 0) || (q == BK_B && v == 0 && y->v[BK_R] == 0)) { pu_err_tr("L'urne ne peut pas être vide."); return 0; }
  y->v[q] = v; nb_set(q); gb_fix(y); return 1;
}
static void nb_changed(int refit)                    /* scénario, exemple, case : figure et fenêtre refaites */
{
  anim_stop(); pu_err(NULL); touch(); tools_build(); draw(refit); lv_async_call(pe_rebuild, NULL);
}
static void nb_sc(lv_event_t *e)
{
  int v = (int)lv_dropdown_get_selected(lv_event_get_target(e)); *selp() = 0;
  if (S.t == 'n') { S.N.sc = v; strcpy(S.hl[ti()], gn_hl0(v)); } else { S.B.sc = v; strcpy(S.hl[ti()], gb_hl0(v)); }
  nb_changed(1);
}
static void nb_pl(lv_event_t *e) { int v = (int)lv_dropdown_get_selected(lv_event_get_target(e)); S.N.pl = v; if (v < 6) S.N.g = GN_PLG[v]; nb_changed(0); }
static void nb_ev(lv_event_t *e) { S.B.ev = (int)lv_dropdown_get_selected(lv_event_get_target(e)); nb_changed(0); }
static void nb_al(lv_event_t *e) { S.B.al = (int)lv_dropdown_get_selected(lv_event_get_target(e)); gb_fix(&S.B); nb_changed(0); }
static void nb_cb(lv_event_t *e)
{
  int q = (int)(intptr_t)lv_event_get_user_data(e), c = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
  if (q == 0) S.B.re = c; else if (q == 1) S.B.nr = c; else S.B.bk = c;
  gb_fix(&S.B); nb_changed(0);
}
/* exemples XN, XB : valeurs dans l'ordre des paramètres du scénario */
static const struct { uint8_t sc, pl; const char *nm; double v[4]; } XN[] = {
  {0, 0, "Pomme, 2 m", {2, .15}}, {0, 0, "Brique du 4e etage", {12, 2.5}}, {0, 1, "Marteau sur la Lune", {1.6, 1.3}}, {0, 0, "Tour de 300 m", {300, 1}},
  {1, 0, "Caisse en bois", {30, .3, 20, 4}}, {1, 0, "Glace", {10, .03, 70, 20}}, {1, 0, "Bloc qui tient", {20, .5, 10, 5}},
  {2, 0, "Ballon", {40, 20, 0, .43}}, {2, 0, "45\xC2\xB0, portee maximum", {45, 30, 0, 1}}, {2, 0, "Depuis un toit", {20, 12, 15, 1}}, {2, 1, "Golf sur la Lune", {45, 30, 0, .046}},
  {3, 0, "Terre et Lune", {3.844e8, 5.972e24, 7.342e22}}, {3, 0, "Soleil et Terre", {1.496e11, 1.989e30, 5.972e24}}, {3, 0, "Vous sur la Terre", {6.371e6, 5.972e24, 70}},
  {3, 0, "Deux boules de 100 kg", {1, 100, 100}}, {3, 0, "Station spatiale", {6.779e6, 5.972e24, 4.2e5}},
  {4, 0, "Voiture, rond-point", {40, 25, 1200, 3}}, {4, 0, "Autoroute", {110, 600, 1200, 5}}, {4, 0, "Moto en virage", {90, 80, 250, 4}}, {4, 0, "Formule 1", {250, 120, 800, 2}}};
static const struct { int8_t sc, ev, re, al, nr, bk; const char *nm; double v[4]; } XB[] = {
  {0, 0, -1, -1, -1, -1, "Un 6", {1, 6}}, {0, 0, -1, -1, -1, -1, "Somme 7 avec 2 des", {2, 7}}, {0, 1, -1, -1, -1, -1, "Au moins 15 avec 3 des", {3, 15}},
  {1, 0, -1, -1, -1, -1, "5 piles sur 10", {10, .5, 5}}, {1, 1, -1, -1, -1, -1, "QCM : 5 bons sur 10 au hasard", {10, .25, 5}}, {1, 1, -1, -1, -1, -1, "Pieces defectueuses", {12, .05, 1}},
  {2, 0, 0, -1, -1, -1, "2 rouges sur 3", {5, 7, 3, 2}}, {2, 0, 1, -1, -1, -1, "Avec remise", {5, 7, 3, 2}}, {2, 1, 0, -1, -1, -1, "Au moins une rouge", {2, 18, 5, 1}},
  {3, -1, -1, -1, -1, -1, "Test medical, cas rare", {.01, .95, .05}}, {3, -1, -1, -1, -1, -1, "Pieces de 2 machines", {.6, .02, .05}}, {3, -1, -1, -1, -1, -1, "A et B independants", {.4, .3, .3}},
  {4, -1, -1, -1, -1, -1, "Entre -1 et +1 sigma", {0, 1, -1, 1}}, {4, -1, -1, -1, -1, -1, "Taille (170, 8)", {170, 8, 165, 180}}, {4, -1, -1, -1, -1, -1, "Resistances 100 Ohm", {100, 2, 95, 105}},
  {5, -1, -1, -1, -1, -1, "2 parmi 5", {5, 2}}, {5, -1, -1, -1, -1, -1, "3 parmi 8", {8, 3}}, {5, -1, -1, -1, -1, -1, "Equipe de 5 sur 12", {12, 5}},
  {6, -1, -1, 0, 0, 1, "PIN 4 chiffres, 3 essais", {4, 3, .2}}, {6, -1, -1, 0, 0, 1, "PIN 6 chiffres, 3 essais", {6, 3, .2}}, {6, -1, -1, 0, 0, 0, "Cadenas 3 molettes", {3, 100, .5}},
  {6, -1, -1, 2, 0, 1, "Alphanumerique, 6", {6, 5, 1}}, {6, -1, -1, 3, 0, 0, "Mot de passe 8, ordinateur", {8, 1e6, 1e9}}, {6, -1, -1, 0, 1, 1, "4 chiffres differents", {4, 3, .2}}};
static void nb_ex(lv_event_t *e)
{
  int i = (int)lv_dropdown_get_selected(lv_event_get_target(e)), kp[5], j = 0;
  if (S.t == 'n') {
    int n = gn_par(S.N.sc, kp); for (int x = 0; x < (int)(sizeof XN / sizeof XN[0]); x++) if (XN[x].sc == S.N.sc && j++ == i) {
      for (int q = 0; q < n; q++) S.N.v[kp[q]] = XN[x].v[q];
      S.N.pl = XN[x].pl; S.N.g = GN_PLG[XN[x].pl]; break; }
  } else {
    int n = gb_par(S.B.sc, kp); for (int x = 0; x < (int)(sizeof XB / sizeof XB[0]); x++) if (XB[x].sc == S.B.sc && j++ == i) {
      for (int q = 0; q < n; q++) S.B.v[kp[q]] = XB[x].v[q];
      if (XB[x].ev >= 0) S.B.ev = XB[x].ev;
      if (XB[x].re >= 0) S.B.re = XB[x].re;
      if (XB[x].al >= 0) S.B.al = XB[x].al;
      if (XB[x].nr >= 0) S.B.nr = XB[x].nr;
      if (XB[x].bk >= 0) S.B.bk = XB[x].bk;
      gb_fix(&S.B); break; }
  }
  nb_changed(0);
}
static void nb_exdd(int n_)                          /* liste des exemples du scénario */
{
  char o[400] = ""; int sc = S.t == 'n' ? S.N.sc : S.B.sc, nx = S.t == 'n' ? (int)(sizeof XN / sizeof XN[0]) : (int)(sizeof XB / sizeof XB[0]);
  for (int x = 0; x < nx; x++) { int s2 = S.t == 'n' ? XN[x].sc : XB[x].sc; if (s2 == sc) { if (*o) strcat(o, "\n"); strcat(o, S.t == 'n' ? XN[x].nm : XB[x].nm); } }
  lv_obj_t *d = pe_dd2("Exemples", o, 0, nb_ex, 0, n_); lv_dropdown_set_text(d, "Choisir");
}
static void pu_nb(void)
{
  int kp[5];
  if (S.t == 'n') {
    gfor *N = &S.N; int n = gn_par(N->sc, kp);
    pe_dd("Situation", "Poids et chute\nPlan incline\nTir\nAttraction G\nForce G", N->sc, nb_sc, 0);
    for (int i = 0; i < n; i++) { const gnp *P = &GN_P[kp[i]]; if (*P->u) snprintf(NLAB[i], sizeof NLAB[i], "%s (%s)", P->nom, P->u); else snprintf(NLAB[i], sizeof NLAB[i], "%s", P->nom); pe_num(NLAB[i], (char)('A' + kp[i])); }
    if (N->sc != GN_GRA && N->sc != GN_VIR) { pe_dd("Lieu", "Terre\nLune\nMars\nVenus\nJupiter\nSaturne\nAutre", N->pl, nb_pl, 0); pe_num("Pesanteur g (m/s²)", 'g'); }
    nb_exdd(1);
    pe_text("Animer : le mouvement au ralenti ou en accéléré. Glissez le point rouge pour changer la valeur choisie.", COL[K_DIM]);
  } else {
    gprob *B = &S.B; int n = gb_par(B->sc, kp);
    pe_dd("Situation", "Des\nPieces\nUrne\nArbre (si... alors)\nLoi normale\nDenombrement\nCoffre a code", B->sc, nb_sc, 0);
    for (int i = 0; i < n; i++) pe_num(GB_P[kp[i]].nom, (char)('A' + kp[i]));
    if (B->sc <= GB_URN) pe_dd("Événement", "exactement (=)\nau moins (>=)\nau plus (<=)", B->ev, nb_ev, 0);
    if (B->sc == GB_URN) pe_cbu("Avec remise (on remet la boule)", B->re, nb_cb, 0);
    if (B->sc == GB_COF) {
      pe_dd2("Type de code", "Chiffres (0 a 9)\nLettres (A a Z)\nAlphanumerique : chiffres + lettres\nAlphanumerique avec minuscules\nAvec symboles (94 caracteres)", B->al, nb_al, 0, 2);
      pe_cbu("Sans répéter un caractère", B->nr, nb_cb, 1);
      pe_cbu("Le coffre se bloque après k essais", B->bk, nb_cb, 2);
    }
    pe_row(); nb_exdd(2);
    pe_text("Barres claires : calcul. Barres pleines : simulation au hasard (Animer).", COL[K_DIM]);
  }
  for (int i = 0; i < PU.n; i++) lv_textarea_set_accepted_chars(PU.ta[i], "0123456789.,-eE ");
}
/* clavier numérique avec « e » (5,972e24) */
static const char *const KBM[] = {"1", "2", "3", "e", LV_SYMBOL_BACKSPACE, "\n", "4", "5", "6", "-", LV_SYMBOL_LEFT, "\n", "7", "8", "9", ",", LV_SYMBOL_RIGHT, "\n",
                                  "0", ".", LV_SYMBOL_KEYBOARD, LV_SYMBOL_OK, ""};
static const lv_buttonmatrix_ctrl_t KBC[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1};
static void pu_pe(void)
{
  PU.err = pu_lbl("", 4, 4, COL[K_RED]); lv_obj_set_width(PU.err, PW - 78); lv_label_set_long_mode(PU.err, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(PU.err, SMALL, 0);
  PU.sc = lv_obj_create(pop); lv_obj_set_pos(PU.sc, 0, 34); lv_obj_set_size(PU.sc, PW, PH - 34);
  lv_obj_set_style_bg_opa(PU.sc, 0, 0); lv_obj_set_style_border_width(PU.sc, 0, 0); lv_obj_set_style_pad_all(PU.sc, 0, 0);
  lv_obj_set_style_pad_bottom(PU.sc, 8, 0); lv_obj_set_scroll_dir(PU.sc, LV_DIR_VER);
  fx_ = 0; fy_ = 0; int x, y;
  if (S.t == 'n' || S.t == 'b') pu_nb();
  else if (S.t == 'p') {
    gpis *Y = &S.Y;
    pe_place(1, &x, &y); pe_lbl("Sens", x, y, FCW - 6, COL[K_DIM], SMALL);
    pe_btn("Pousser", x, y + 15, 72, pe_dir, 1, Y->dir > 0); pe_btn("Tirer", x + 76, y + 15, 72, pe_dir, -1, Y->dir < 0);
    pe_dd2("Si je tape une force, calculer", "la pression necessaire\nle diametre du piston necessaire", Y->m, pe_mode, 0, 2);
    pe_num("Pression P (bar)", 'P'); pe_num("Force (kg)", 'F'); pe_num("Diamètre piston D (mm)", 'D');
    pe_num("Diamètre tige d (mm)", 'd'); pe_num("Course (mm)", 'c'); pe_num("Débit (L/min)", 'q');
    pe_num("Rendement (%)", 'r');
    { lv_obj_t *d = pe_dd("Exemples", "Air comprime 6 bar\nHydraulique 160 bar\nPresse 200 bar\nPiston moteur 60 bar", 0, pe_ex, 0); lv_dropdown_set_text(d, "Choisir"); }
    pe_text("Résultat théorique, sans les chocs ni l'usure. Ne dépassez jamais la pression marquée sur le vérin, la pompe et les flexibles, "
            "et ne restez pas sous une charge tenue seulement par un vérin.", COL[K_DIM]);
  } else {
    gelec *E = &S.E; gel e; geo_elec(E, &e);
    pe_place(1, &x, &y); pe_lbl("Réseau", x, y, FCW - 6, COL[K_DIM], SMALL);
    pe_btn("Mono 230 V", x, y + 15, 72, pe_ph, 1, E->ph == 1); pe_btn("Tri 400 V", x + 76, y + 15, 72, pe_ph, 3, E->ph == 3);
    pe_dd("Type de charge", "Moteur asynchrone\nMoteur synchrone\nResistance (chauffage, four)", E->ty, pe_sel, 0);
    if (e.mot) pe_dd("Démarrage", "Direct\nEtoile-triangle (tri)\nVariateur", E->st, pe_sel, 1);
    pe_row(); pe_num("Puissance P (kW)", 'P'); pe_num("Courant I (A)", 'I'); pe_num("Tension U (V)", 'U');
    pe_num("cos φ", 'c'); pe_num("Rendement η (%)", 'e');
    PU.cb_au = pe_cb("cos φ et rendement typiques (sinon, plaque)", E->au, pe_au);
    if (e.mot) {
      if (e.vf) { pe_num("Courant d'entrée (A)", 'i'); pe_num("Réseau → variateur (m)", 'l'); PU.cb_iea = pe_cb("Courant d'entrée estimé (sinon, notice)", E->iea, pe_iea); }
      pe_dd("Pôles (50 Hz)", "2 poles, 3 000\n4 poles, 1 500\n6 poles, 1 000\n8 poles, 750", E->pp - 1, pe_sel, 6);
      if (E->ty == GE_AS) pe_num("Glissement (%)", 'g');
      if (!e.vf) pe_num("cos φ voulu", 'v');
    }
    pe_row(); pe_text("Câble", 0xFFFFFF); fy_ -= 4;
    pe_num(e.vf ? "Variateur → moteur (m)" : "Longueur (m)", 'L'); pe_num("Chute maximum (%)", 't'); pe_num("Température (°C)", 'T');
    pe_dd("Métal", "Cuivre\nAluminium", E->mat, pe_sel, 2); pe_dd("Isolant", "PVC (70 \xC2\xB0" "C)\nPRC / XLPE (90 \xC2\xB0" "C)", E->iso, pe_sel, 3);
    pe_dd("Pose", "Sous tube, goulotte\nFixe au mur", E->po, pe_sel, 4);
    { int g = 0; while (g < 5 && GRV[g] != E->gr) g++; pe_dd("Circuits groupés", "1\n2\n3\n4\n6\n9", g, pe_sel, 5); }
    pe_row(); pe_text("Matériel choisi", 0xFFFFFF); fy_ -= 4;
    pe_row(); PU.sum = pe_lbl("", 4, fy_, PW - 16, COL[K_INK], SMALL); lv_label_set_long_mode(PU.sum, LV_LABEL_LONG_WRAP);
    pu_fill_pe(); lv_obj_update_layout(PU.sum); fy_ += lv_obj_get_height(PU.sum) + 8;
    pe_text("Pré-calcul selon les tableaux CEI 60364-5-52. Il ne vérifie ni le court-circuit, ni la protection contre les chocs électriques "
            "(terre, différentiel). Faites valider par un électricien, coupez et vérifiez l'absence de tension avant de toucher. "
            "Un condensateur reste chargé après la coupure : déchargez-le.", COL[K_DIM]);
  }
  PU.kb = lv_keyboard_create(pop); lv_keyboard_set_mode(PU.kb, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(PU.kb, PW, PH - 118); lv_obj_align(PU.kb, LV_ALIGN_TOP_LEFT, 0, 118); lv_obj_add_flag(PU.kb, LV_OBJ_FLAG_HIDDEN);
  lv_keyboard_set_textarea(PU.kb, NULL);
  if (S.t == 'n' || S.t == 'b') { lv_keyboard_set_map(PU.kb, LV_KEYBOARD_MODE_USER_1, KBM, KBC); lv_keyboard_set_mode(PU.kb, LV_KEYBOARD_MODE_USER_1); }
  lv_obj_add_event_cb(PU.kb, pe_kbhide, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(PU.kb, pe_kbhide, LV_EVENT_CANCEL, NULL);
  pu_fill_pe();
}
static void pu_build(void)
{
  if (pop) lv_obj_clean(pop); else {
    int big = PW == AW;                            /* petite zone (élément d'écran) : saisie en plein écran par-dessus */
    pop = lv_obj_create(big ? root : lv_layer_top()); lv_obj_set_pos(pop, 0, big ? 0 : 272 - PH); lv_obj_set_size(pop, PW, PH);
    lv_obj_set_style_bg_color(pop, lv_color_hex(0x12151B), 0); lv_obj_set_style_border_width(pop, 0, 0);
    lv_obj_set_style_radius(pop, 0, 0); lv_obj_set_style_pad_all(pop, 0, 0); lv_obj_remove_flag(pop, LV_OBJ_FLAG_SCROLLABLE);
  }
  memset(&PU, 0, sizeof PU);
  int n, fw, y = 40;
  pu_btn("OK", PW - 66, 2, 62, 28, pu_close, 0, 0x0B4F8A);
  if (S.t == 'f' || S.t == 'i') { pu_fi(); return; }
  if (pix()) { pu_pe(); return; }
  if (S.t == 'g') {
    pu_lbl("Choisir l'angle theta", 6, 8, 0xFFFFFF); pu_lbl("Angle (degres)", 6, y - 18, COL[K_DIM]); n = 1; fw = 110;
    PU.sl = lv_slider_create(pop); lv_obj_set_pos(PU.sl, 140, 50); lv_obj_set_size(PU.sl, PW - 160, 12);
    lv_slider_set_range(PU.sl, 0, 360); lv_obj_add_event_cb(PU.sl, pu_slider, LV_EVENT_VALUE_CHANGED, NULL);
    static const int AG[10] = {0, 30, 45, 60, 90, 120, 135, 150, 180, 270}; int bw = (PW - 8) / 10;
    for (int i = 0; i < 10; i++) { char t[8]; snprintf(t, sizeof t, "%d\xC2\xB0", AG[i]); pu_btn(t, 4 + i * bw, 80, bw - 4, 30, pu_angle, AG[i], 0x2A3442); }
  } else if (S.t == 'c') {
    static const char *const L[4] = {"Rayon (cm)", "Diametre (cm)", "Perimetre (cm)", "Aire (cm2)"};
    pu_lbl("Entrer une valeur", 6, 8, 0xFFFFFF); n = 4; fw = (PW - 12 - 3 * 6) / 4;
    for (int i = 0; i < n; i++) pu_lbl(L[i], 6 + i * (fw + 6), y - 18, COL[K_DIM]);
  } else {
    static const char *const Q[3] = {"abc", "bcA", "cAB"};
    PU.mode = lv_dropdown_create(pop); lv_obj_set_pos(PU.mode, 4, 2); lv_obj_set_size(PU.mode, 216, 30);
    lv_dropdown_set_options(PU.mode, "3 cotes\n2 cotes et l'angle entre eux\n1 cote et ses 2 angles");
    lv_dropdown_set_selected(PU.mode, (uint32_t)S.m); lv_obj_set_style_text_font(PU.mode, FONT, 0);
    lv_obj_set_style_pad_ver(PU.mode, 6, 0);
    lv_obj_add_event_cb(PU.mode, pu_mode, LV_EVENT_VALUE_CHANGED, NULL);
    PU.snap = lv_checkbox_create(pop); lv_checkbox_set_text(PU.snap, "Aimanter a la grille"); lv_obj_set_pos(PU.snap, 228, 8);
    lv_obj_set_style_text_color(PU.snap, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_text_font(PU.snap, FONT, 0);
    if (S.snap) lv_obj_add_state(PU.snap, LV_STATE_CHECKED);
    lv_obj_add_event_cb(PU.snap, pu_snap, LV_EVENT_VALUE_CHANGED, NULL);
    n = 3; fw = 92;
    for (int i = 0; i < n; i++) { char c = Q[S.m][i], t[24]; snprintf(t, sizeof t, c >= 'a' ? "Cote %c (cm)" : "Angle %c (\xC2\xB0)", c); pu_lbl(t, 6 + i * (fw + 6), y - 18, COL[K_DIM]); }
    static const char *const PN[4] = {"Equilateral", "Isocele", "Rect. 3-4-5", "Obtus"};
    for (int i = 0; i < 4; i++) pu_btn(PN[i], 300 + (i % 2) * 90, 36 + (i / 2) * 32, 86, 28, pu_preset, i, 0x2A3442);
  }
  for (int i = 0; i < n; i++) {
    lv_obj_t *ta = lv_textarea_create(pop); PU.ta[i] = ta;
    lv_obj_set_pos(ta, 6 + i * (fw + 6), y); lv_obj_set_size(ta, fw, 34);
    lv_textarea_set_one_line(ta, true); lv_textarea_set_accepted_chars(ta, "0123456789.,- ");
    lv_textarea_set_max_length(ta, 16); lv_obj_set_style_text_font(ta, FONT, 0); lv_obj_set_style_pad_ver(ta, 8, 0);
    lv_obj_add_event_cb(ta, pu_input, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ta, pu_focus, LV_EVENT_FOCUSED, NULL);
  }
  PU.err = pu_lbl("", S.t == 'g' ? 140 : 6, S.t == 'c' ? 100 : S.t == 'g' ? 62 : 80, COL[K_RED]); lv_obj_set_width(PU.err, S.t == 'c' ? PW - 12 : 290);
  lv_label_set_long_mode(PU.err, LV_LABEL_LONG_WRAP);
  if (S.t == 'c') {
    PU.sll = pu_lbl("", 6, 80, 0xFFFFFF);
    PU.sl = lv_slider_create(pop); lv_obj_set_pos(PU.sl, 230, 82); lv_obj_set_size(PU.sl, PW - 250, 12);
    lv_slider_set_range(PU.sl, 1, 359); lv_slider_set_value(PU.sl, S.al, LV_ANIM_OFF);
    lv_obj_add_event_cb(PU.sl, pu_slider, LV_EVENT_VALUE_CHANGED, NULL);
    char t[48]; snprintf(t, sizeof t, "Angle au centre alpha : %d\xC2\xB0", S.al); lv_label_set_text(PU.sll, t);
  }
  PU.kb = lv_keyboard_create(pop); lv_keyboard_set_mode(PU.kb, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(PU.kb, PW, PH - 118); lv_obj_align(PU.kb, LV_ALIGN_TOP_LEFT, 0, 118);   /* créé aligné en bas : on le replace en haut à gauche */
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_CANCEL, NULL);
  pu_fill();
  lv_keyboard_set_textarea(PU.kb, PU.ta[0]); lv_obj_add_state(PU.ta[0], LV_STATE_FOCUSED);
}
static void popup(lv_event_t *e) { (void)e; if (S.t == 'p') anim_stop(); if (S.t == 'n' || S.t == 'b') { anim_stop(); draw(0); } if (S.t == 'f' || S.t == 'i') { int f = aon; anim_stop(); if (f) draw(1); } pu_build(); }

/* ---------------------------------------------------------------- sauvegarde 0:/geo.cfg */
static int cfg_num(const char *v, double *o, double lim)   /* nombre fini, |v| <= lim */
{
  char *e; double x = strtod(v, &e);
  if (e == v || !isfinite(x) || fabs(x) > lim) return 0;
  *o = x; return 1;
}
static int valid_hl(int tab_, const char *id)
{
  grow *R = G->rows; int n = rows_tab(tab_, R);
  for (int i = 0; i < n; i++) if (!strcmp(R[i].id, id)) return 1;
  return 0;
}
/* Piston et Électricité : clés, adresse, bornes (entiers : bornes incluses) */
static const struct { const char *k; double *v; double lo, hi; } CFD[] = {
  {"yP", &S.Y.P, .1, 1500}, {"yD", &S.Y.D, 5, 1000}, {"yd", &S.Y.d, 0, 999}, {"yc", &S.Y.c, 1, 1e4}, {"yr", &S.Y.r, 10, 100}, {"yq", &S.Y.q, .01, 1e4},
  {"ys", &S.Y.s, 0, 1}, {"ypm", &S.Y.pm, 1, 1600}, {"eU", &S.E.U, 12, 1000}, {"eP", &S.E.P, .01, 1000}, {"eeta", &S.E.eta, 10, 100},
  {"ecos", &S.E.cos, .1, 1}, {"eL", &S.E.L, 1, 2000}, {"eT", &S.E.T, 10, 60}, {"edv", &S.E.dv, .5, 15}, {"eg", &S.E.g, 0, 20},
  {"ecv", &S.E.cv, .8, 1}, {"eie", &S.E.ie, .1, 1000}, {"ela", &S.E.la, 1, 500}, {"elm", &S.E.lm, 1, 2000}};
static const struct { const char *k; int *v; int lo, hi; } CFI[] = {
  {"ydir", &S.Y.dir, -1, 1}, {"ym", &S.Y.m, 0, 1}, {"ety", &S.E.ty, 0, 2}, {"eph", &S.E.ph, 1, 3}, {"eau", &S.E.au, 0, 1}, {"emat", &S.E.mat, 0, 1},
  {"eiso", &S.E.iso, 0, 1}, {"epo", &S.E.po, 0, 1}, {"egr", &S.E.gr, 1, 9}, {"est", &S.E.st, 0, 2}, {"epp", &S.E.pp, 1, 4}, {"eiea", &S.E.iea, 0, 1}};
/* Forces et Probabilités : nombres écrits en entier (5.972e+24), bornes vérifiées après lecture */
static const struct { const char *k; int *v; int lo, hi; } CFN[] = {
  {"nsc", &S.N.sc, 0, 4}, {"npl", &S.N.pl, 0, 6}, {"bsc", &S.B.sc, 0, 6}, {"bev", &S.B.ev, 0, 2}, {"bre", &S.B.re, 0, 1}, {"bal", &S.B.al, 0, 4}, {"bnr", &S.B.nr, 0, 1}, {"bbk", &S.B.bk, 0, 1}};
#define NCFN ((int)(sizeof CFN / sizeof CFN[0]))
#define NCFD ((int)(sizeof CFD / sizeof CFD[0]))
#define NCFI ((int)(sizeof CFI / sizeof CFI[0]))
static void cfg_load(void)
{
  static FIL f; char *b = G->io; UINT br = 0;
  defaults();
  if (!fs_ready("0:") || f_open(&f, "0:/geo.cfg", FA_READ) != FR_OK) return;
  f_read(&f, b, sizeof G->io - 1, &br); f_close(&f); b[br] = 0;
  for (char *l = strtok(b, "\r\n"); l; l = strtok(NULL, "\r\n")) {
    char *v = strchr(l, '='); if (!v) continue; *v++ = 0;
    if (!strcmp(l, "t") && *v && strchr(TABS, *v)) S.t = *v;
    else if (!strcmp(l, "r")) { double x = strtod(v, NULL); if (x > 0 && x <= 1e6) S.r = x; }
    else if (!strcmp(l, "al")) { int x = atoi(v); if (x >= 1 && x <= 359) S.al = x; }
    else if (!strcmp(l, "P")) { gpt P[3]; char *q = v; int ok = 1;
      for (int i = 0; i < 6 && ok; i++) { char *e; double x = strtod(q, &e); if (e == q || !isfinite(x)) ok = 0; if (i & 1) P[i / 2].y = x; else P[i / 2].x = x; q = *e == ',' ? e + 1 : e; }
      if (ok) { gtri T; geo_tri(P, &T); double e = dmax(T.a, dmax(T.b, T.c)); if (T.s >= e * e * .01) memcpy(S.P, P, sizeof P); } }
    else if (!strcmp(l, "m")) { int x = atoi(v); if (x >= 0 && x <= 2) S.m = x; }
    else if (!strcmp(l, "snap")) S.snap = atoi(v) != 0;
    else if (!strncmp(l, "hl", 2) && l[2] && !l[3] && strchr(TABS, l[2]) && strlen(v) < 10) strcpy(S.hl[strchr(TABS, l[2]) - TABS], v);
    else if (!strncmp(l, "sl", 2) && l[2] && !l[3] && strchr(TABS, l[2])) { int x = atoi(v); if (x >= 0 && x <= 4) S.sl[strchr(TABS, l[2]) - TABS] = x; }
    else if (!strcmp(l, "th")) { double x = strtod(v, NULL); if (x >= 0 && x <= 360) S.th = x; }
    else if (l[0] == 'f' && l[1] >= '0' && l[1] <= '2' && !l[2] && strlen(v) < sizeof S.C.fs[0]) strcpy(S.C.fs[l[1] - '0'], v);
    else if (!strcmp(l, "cx")) cfg_num(v, &S.C.x, 1e7);
    else if (!strcmp(l, "cox")) cfg_num(v, &S.C.ox, 1e7);
    else if (!strcmp(l, "coy")) cfg_num(v, &S.C.oy, 1e9);
    else if (!strcmp(l, "chx")) { double x; if (cfg_num(v, &x, 1e5) && x >= 1e-3) S.C.hx = x; }
    else if (!strcmp(l, "chy")) { double x; if (cfg_num(v, &x, 1e8) && x >= 1e-6) S.C.hy = x; }
    else if (!strcmp(l, "if") && strlen(v) < sizeof S.I.f) strcpy(S.I.f, v);
    else if (!strcmp(l, "ias") && strlen(v) < sizeof S.I.as) strcpy(S.I.as, v);
    else if (!strcmp(l, "ibs") && strlen(v) < sizeof S.I.bs) strcpy(S.I.bs, v);
    else if (!strcmp(l, "ia")) cfg_num(v, &S.I.a, 1e6);
    else if (!strcmp(l, "ib")) cfg_num(v, &S.I.b, 1e6);
    else if (!strcmp(l, "in")) { int x = atoi(v); if (x >= 1 && x <= 60) S.I.n = x; }
    else if (l[0] == 'q' && l[1] >= '1' && l[1] <= '8' && !l[2]) {
      int h = l[1] - '0'; double a[5] = {0}; char *q = v;
      for (int i = 0; i < geo_th_np(h); i++) { char *e; a[i] = strtod(q, &e); if (e == q || !isfinite(a[i])) { h = 0; break; } q = *e == ',' ? e + 1 : e; }
      if (h && geo_th_ok(h, a)) memcpy(S.q[h], a, sizeof a);
    }
    else if (l[0] == 's' && l[1] == 'h' && l[2] >= '1' && l[2] <= '8' && !l[3]) { int x = atoi(v); if (x >= 0 && x < geo_th_np(l[2] - '0')) S.slh[l[2] - '0'] = x; }
    else if (l[0] == 'y' || l[0] == 'e') {
      for (int i = 0; i < NCFD; i++) if (!strcmp(l, CFD[i].k)) { double x; if (cfg_num(v, &x, 1e6) && x >= CFD[i].lo && x <= CFD[i].hi) *CFD[i].v = x; }
      for (int i = 0; i < NCFI; i++) if (!strcmp(l, CFI[i].k)) { int x = atoi(v); if (x >= CFI[i].lo && x <= CFI[i].hi) *CFI[i].v = x; }
    }
    else if (l[0] == 'n' || l[0] == 'b') {
      double x; int j = atoi(l + 2);
      if (!strcmp(l, "ng")) { if (cfg_num(v, &x, 300) && x >= .01) S.N.g = x; }
      else if (l[1] == 'v' && l[2] >= '0' && l[2] <= '9' && cfg_num(v, &x, 1e33)) {
        if (l[0] == 'n' && j < NK_N && x >= GN_P[j].lo && x <= GN_P[j].hi) S.N.v[j] = x;
        if (l[0] == 'b' && j < BK_NB && x >= GB_P[j].lo && x <= GB_P[j].hi) S.B.v[j] = x;
      }
      else for (int i = 0; i < NCFN; i++) if (!strcmp(l, CFN[i].k)) { int y = atoi(v); if (y >= CFN[i].lo && y <= CFN[i].hi) *CFN[i].v = y; }
    }
  }
  if (S.Y.dir != 1) S.Y.dir = -1;
  if (S.Y.d >= S.Y.D) S.Y.d = 0;
  if (S.E.ph != 1) S.E.ph = 3;
  if (S.E.gr == 5 || S.E.gr == 7 || S.E.gr == 8) S.E.gr = 1;
  if (S.N.pl < 6) S.N.g = GN_PLG[S.N.pl];
  gb_fix(&S.B);
  sym_build();                                       /* équations illisibles : on les vide, ou on reprend celles du départ */
  for (int i = 0; i < 3; i++) { int ok = blank(S.C.fs[i]); for (int j = 0; j < nCL; j++) if (CL[j].i == i) ok = 1; if (!ok) S.C.fs[i][0] = 0; }
  if (!nCL) { strcpy(S.C.fs[0], "x^2 - 3"); strcpy(S.C.fs[1], "x/2 + 1"); S.C.fs[2][0] = 0; }
  if (!gi_ok) { strcpy(S.I.f, "x^2"); strcpy(S.I.as, "0"); strcpy(S.I.bs, "2"); S.I.a = 0; S.I.b = 2; }
  sym_build();
  for (int i = 0; i < NTAB; i++) if (!valid_hl(i, S.hl[i])) strcpy(S.hl[i], HL0[i]);
}
static void cfg_save(void)
{
  static FIL f; char *b = G->io, r[48], p[6][32]; UINT bw; const size_t bsz = sizeof G->io;
  dirty = 0;
  if (!fs_ready("0:") || f_open(&f, "0:/geo.cfg", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
  geo_fix(r, S.r, 6);
  for (int i = 0; i < 3; i++) { geo_fix(p[2 * i], S.P[i].x, 6); geo_fix(p[2 * i + 1], S.P[i].y, 6); }
  int n = snprintf(b, bsz, "t=%c\nr=%s\nal=%d\nP=%s,%s,%s,%s,%s,%s\nm=%d\nsnap=%d\n",
                   fixt ? tcfg : S.t, r, S.al, p[0], p[1], p[2], p[3], p[4], p[5], S.m, S.snap);
  for (int i = 0; i < NTAB; i++) n += snprintf(b + n, bsz - (size_t)n, "hl%c=%s\nsl%c=%d\n", TABS[i], S.hl[i], TABS[i], S.sl[i]);
  geo_fix(r, S.th, 6); n += snprintf(b + n, bsz - (size_t)n, "th=%s\n", r);
  for (int h = 1; h <= 8; h++) {
    n += snprintf(b + n, bsz - (size_t)n, "q%d=", h);
    for (int i = 0; i < geo_th_np(h); i++) { geo_fix(r, S.q[h][i], 6); n += snprintf(b + n, bsz - (size_t)n, "%s%s", i ? "," : "", r); }
    n += snprintf(b + n, bsz - (size_t)n, "\nsh%d=%d\n", h, S.slh[h]);
  }
  for (int i = 0; i < 3; i++) n += snprintf(b + n, bsz - (size_t)n, "f%d=%s\n", i, S.C.fs[i]);
  { static const char *const K[5] = {"cx", "cox", "coy", "chx", "chy"}; const double V[5] = {S.C.x, S.C.ox, S.C.oy, S.C.hx, S.C.hy};
    for (int i = 0; i < 5; i++) { geo_fix(r, V[i], 10); n += snprintf(b + n, bsz - (size_t)n, "%s=%s\n", K[i], r); } }
  n += snprintf(b + n, bsz - (size_t)n, "if=%s\nias=%s\nibs=%s\nin=%d\n", S.I.f, S.I.as, S.I.bs, S.I.n);
  geo_fix(r, S.I.a, 10); n += snprintf(b + n, bsz - (size_t)n, "ia=%s\n", r);
  geo_fix(r, S.I.b, 10); n += snprintf(b + n, bsz - (size_t)n, "ib=%s\n", r);
  for (int i = 0; i < NCFD; i++) { geo_fix(r, *CFD[i].v, 10); n += snprintf(b + n, bsz - (size_t)n, "%s=%s\n", CFD[i].k, r); }
  for (int i = 0; i < NCFI; i++) n += snprintf(b + n, bsz - (size_t)n, "%s=%d\n", CFI[i].k, *CFI[i].v);
  for (int i = 0; i < NCFN; i++) n += snprintf(b + n, bsz - (size_t)n, "%s=%d\n", CFN[i].k, *CFN[i].v);
  n += snprintf(b + n, bsz - (size_t)n, "ng=%s\n", gp_js(S.N.g));
  for (int i = 0; i < NK_N; i++) n += snprintf(b + n, bsz - (size_t)n, "nv%d=%s\n", i, gp_js(S.N.v[i]));
  for (int i = 0; i < BK_NB; i++) n += snprintf(b + n, bsz - (size_t)n, "bv%d=%s\n", i, gp_js(S.B.v[i]));
  f_write(&f, b, (UINT)(n < (int)bsz ? n : (int)bsz - 1), &bw); f_close(&f);
}

/* ---------------------------------------------------------------- applis à un onglet, lecture par les blocs */
void geo_tab(char t) { fixt = (t && strchr(TABS, t)) ? t : 0; }
/* nombre affiché par une ligne (« 1 234,5 cm² », « −2,5 », « 1,98 × 10²⁰ N », « 16,67 % ») ; NAN si aucun */
static double vnum(const char *s)
{
  const unsigned char *p = (const unsigned char *)s; int neg = 0;
  for (; *p; p++) {
    if (*p >= '0' && *p <= '9') break;
    if (*p == '-' || (p[0] == 0xE2 && p[1] == 0x88 && p[2] == 0x92)) { if (*p != '-') p += 2; neg = 1; continue; }
    if (*p != ' ') neg = 0;
  }
  if (!*p) return NAN;
  double v = 0, f = 0; int dec = 0;
  for (;;) {
    if (*p >= '0' && *p <= '9') { if (dec) { f /= 10; v += (*p - '0') * f; } else v = v * 10 + (*p - '0'); p++; }
    else if (*p == ',' && !dec && p[1] >= '0' && p[1] <= '9') { dec = 1; f = 1; p++; }
    else if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0xAF && p[3] >= '0' && p[3] <= '9' && !dec) p += 3;   /* espace des milliers */
    else if (p[0] == 0xC2 && p[1] == 0xA0 && p[2] >= '0' && p[2] <= '9' && !dec) p += 2;
    else break;
  }
  if (!strncmp((const char *)p, " \xC3\x97 10", 6)) {                 /* × 10 puis exposant en exposants Unicode */
    p += 6; int en = 0, e = 0, ok = 0;
    for (;;) {
      if (p[0] == 0xE2 && p[1] == 0x81 && p[2] == 0xBB) { en = 1; p += 3; }
      else if (p[0] == 0xE2 && p[1] == 0x81 && p[2] >= 0xB0 && p[2] <= 0xB9 && p[2] != 0xB1 && p[2] != 0xB2 && p[2] != 0xB3) { e = e * 10 + (p[2] - 0xB0); ok = 1; p += 3; }
      else if (p[0] == 0xC2 && (p[1] == 0xB9 || p[1] == 0xB2 || p[1] == 0xB3)) { e = e * 10 + (p[1] == 0xB9 ? 1 : p[1] - 0xB0); ok = 1; p += 2; }
      else break;
    }
    if (ok) v *= pow(10, en ? -e : e);
  }
  return neg ? -v : v;
}
double geo_value(int n, int *count)
{
  if (count) *count = G ? nrows : 0;
  if (!G || !nrows) return NAN;
  int i = n - 1;
  if (n <= 0) { const char *h = hl(); for (i = 0; i < nrows; i++) if (!strcmp(ROWS[i].id, h)) break; }
  return i >= 0 && i < nrows ? vnum(ROWS[i].v) : NAN;
}

/* ---------------------------------------------------------------- cadre */
void geo_create(lv_obj_t *r, int w, int h, uint16_t *canvas_buf)
{
  root = r; AW = w; AH = h; buf = canvas_buf; pop = NULL; drag.on = 0; dirty = 0; list_tab = -1; nrows = 0; anim.on = 0; anim.dir = 1;
  G = GEO_G; ZA = GEO_ZA;                          /* zones fixes en SDRAM, hors du tas LVGL */
  memset(G, 0, sizeof *G); gp_bufs(G->gpb); aon = 0; cal_ver = -1; list_n = 0; NT = -1; rs ^= HAL_GetTick() * 2654435761u; if (!rs) rs = 1;
  cfg_load();
  tcfg = S.t; if (fixt) S.t = fixt;
  if (AW >= 480 && AH >= 240) { PW = AW; PH = AH; } else { PW = 480; PH = 240; }
  int tx = 0;
  if (!fixt) {                                     /* appli geo complète : menu des onglets */
    dd = lv_dropdown_create(root); lv_obj_set_pos(dd, 2, 2); lv_obj_set_size(dd, 110, BAR - 4);
    lv_dropdown_set_options(dd, TABN);
    lv_dropdown_set_selected(dd, (uint32_t)(strchr(TABS, S.t) - TABS));
    lv_obj_set_style_text_font(dd, FONT, 0); lv_obj_set_style_pad_ver(dd, 6, 0);
    lv_obj_add_event_cb(dd, dd_ev, LV_EVENT_VALUE_CHANGED, NULL);
    tx = 118;
  }
  tools = lv_obj_create(root); lv_obj_set_pos(tools, tx, 0); lv_obj_set_size(tools, AW - tx, BAR);
  lv_obj_set_style_bg_opa(tools, 0, 0); lv_obj_set_style_border_width(tools, 0, 0); lv_obj_set_style_pad_all(tools, 0, 0);
  if (fixt || AW < 480) { lv_obj_set_scroll_dir(tools, LV_DIR_HOR); lv_obj_set_scrollbar_mode(tools, LV_SCROLLBAR_MODE_OFF); }
  else lv_obj_remove_flag(tools, LV_OBJ_FLAG_SCROLLABLE);
  int side = AW >= 300;                            /* zone étroite : la figure seule, sans la liste des formules */
  W = side ? AW * 7 / 12 : AW; H = AH - BAR - SAYH; if (W > 480) W = 480;
  nlist = side && AW - W < 180;
  cv = lv_canvas_create(root); lv_canvas_set_buffer(cv, buf, W, H, LV_COLOR_FORMAT_RGB565); lv_obj_set_pos(cv, 0, BAR);
  lv_obj_add_flag(cv, LV_OBJ_FLAG_CLICKABLE); lv_obj_remove_flag(cv, LV_OBJ_FLAG_SCROLL_CHAIN | LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(cv, cv_ev, LV_EVENT_ALL, NULL);
  say = lv_label_create(root); lv_obj_set_pos(say, 4, AH - SAYH + 1); lv_obj_set_width(say, W - 4);
  lv_label_set_long_mode(say, LV_LABEL_LONG_CLIP); lv_label_set_text(say, "");
  lv_obj_set_style_text_font(say, &lv_font_montserrat_12, 0); lv_obj_set_style_text_color(say, lv_color_hex(COL[K_DIM]), 0);
  list = lv_obj_create(root); lv_obj_set_pos(list, W + 2, BAR); lv_obj_set_size(list, side ? AW - W - 2 : 1, AH - BAR);
  if (!side) lv_obj_add_flag(list, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_color(list, lv_color_hex(0x12151B), 0); lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_radius(list, 0, 0); lv_obj_set_style_pad_all(list, 0, 0); lv_obj_set_style_pad_row(list, 0, 0);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN); lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_t *sep = lv_obj_create(root); lv_obj_set_pos(sep, W, BAR); lv_obj_set_size(sep, 2, AH - BAR);
  if (!side) lv_obj_add_flag(sep, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_color(sep, lv_color_hex(COL[K_BLUE]), 0); lv_obj_set_style_border_width(sep, 0, 0); lv_obj_set_style_radius(sep, 0, 0);
  tools_build(); draw(1);
}
void geo_poll(void)
{
  if (anim.on && cv) { uint32_t now = HAL_GetTick(), dt = now - anim.t; if (dt >= (S.t == 'i' ? 140u : 33u)) { anim.t = now; anim_step(dt); } }
  if (dirty && !drag.on && !anim.on && HAL_GetTick() - t_dirty > 1500) cfg_save();
}
void geo_leave(void)
{
  if (dirty) cfg_save();
  anim.on = 0;
  if (pop && lv_obj_get_parent(pop) == lv_layer_top()) lv_obj_delete(pop);   /* saisie en plein écran d'un élément */
  fixt = 0;
  root = cv = list = say = tools = dd = pop = animb = NULL; memset(ptb, 0, sizeof ptb); nhp = 0; nrows = 0;
  G = NULL; ZA = NULL;
  nCL = 0; gi_ok = 0; aon = 0;
}
