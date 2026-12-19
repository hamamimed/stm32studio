/* STM32 Studio — appli « geo » : Cercle et triangles (portage de Cercle_et_triangles.html)
 * Onglets Cercle, Triangle, Trigo, Théorèmes, Courbes et Intégrale (calcul symbolique : geo_sym.c).
 * Figure à gauche (toile LVGL), formules à droite ; toucher une formule la colore en rouge
 * sur la figure ; les points rouges se glissent au doigt (glissement relatif, comme le HTML).
 * Formules et nombres : geo_calc.c. État sauvegardé dans 0:/geo.cfg. */
#include "main.h"
#include "lvgl.h"
#include "ff.h"
#include "geo.h"
#include "geo_calc.h"
#include "geo_sym.h"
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
#define TABS "ctghfi"
#define NTAB 6
static const char *const TABN = "Cercle\nTriangle\nTrigo\nTheoremes\nCourbes\nIntegrale";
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
} S;
static const char *const HL0[NTAB] = {"secteur", "aire", "sin", "1", "val", "int"};
static int ti(void) { return (int)(strchr(TABS, S.t) - TABS); }
static const char *hl(void) { return S.hl[ti()]; }
static int thn(void) { int h = atoi(S.hl[3]); return h >= 1 && h <= 8 ? h : 1; }     /* théorème affiché */
static const char *const THP[9] = {"", "ABC", "AC", "ABCDE", "ABCD", "T", "P", "ABC", "AB"};  /* noms des points */
static const int TH4[9] = {0, 2, 1, 3, 2, 0, 0, 2, 1};      /* point animé et choisi au départ (TH[h][4]) */
static const char *pnames(void) { return S.t == 'c' ? "AB" : S.t == 't' ? "ABC" : S.t == 'g' || S.t == 'f' ? "M" : S.t == 'i' ? "ab" : THP[thn()]; }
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
}

/* ---------------------------------------------------------------- objets */
static lv_obj_t *root, *cv, *list, *say, *tools, *dd, *pop, *animb;
static struct { int on, dir; uint32_t t; } anim;
static uint16_t *buf;
static int AW, AH, W, H;
static double k = 30, ky = 30, ox, oy, step = 1;           /* ky : échelle verticale (Courbes, Intégrale) */
static gpt HP[5]; static int nhp;
static struct { int on, i, go, m; lv_coord_t x, y; float hx, hy; double gx, gox, goy; } drag;
static int dirty; static uint32_t t_dirty, t_list;
/* gros tableaux dans le tas LVGL (SDRAM) : la RAM interne est pleine à 96 % */
static struct gw { grow rows[GEO_ROWS]; char txb[80][40]; float px[320], py[320], xs[320]; gpt rg[310]; char io[2048], thb[400], ex[4096], tr[640]; } *G;
#define ROWS (G->rows)
static int nrows, list_tab = -1, list_n;

/* ---------------------------------------------------------------- Courbes et Intégrale : expressions lues
 * zone de calcul de geo_sym (256 Ko de SDRAM) : en bas les courbes et l'intégrale lues, au-dessus les calculs */
#define ARENA (256 * 1024)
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

static int dr(void) { return S.t == 'c' ? dr_c() : S.t == 't' ? dr_t() : S.t == 'g' ? dr_g() : S.t == 'f' ? dr_f() : S.t == 'i' ? dr_i() : dr_h(); }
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
      lv_obj_t *l = lv_label_create(r); lv_obj_set_style_text_font(l, FONT, 0);
      lv_obj_set_style_text_color(l, lv_color_hex(cc[j]), 0); lv_label_set_text(l, "");
      if (j == 0) lv_obj_set_flex_grow(l, 1); else if (j > 1) lv_obj_set_width(l, LV_PCT(100));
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
static int busy(void) { return drag.on || (anim.on && (S.t == 'f' || S.t == 'i')); }
/* Courbes : démarche (Solutions et démarche du HTML) sous Zéros, Dérivée, Primitive, Extremums ;
 * tableau de valeurs sous Valeur. Intégrale : le résumé du calcul. */
static int explain(const char *id)
{
  if (busy()) return G->ex[0] != 0;                   /* pendant un geste : on garde le texte */
  ex_k = 0; G->ex[0] = 0;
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
    } else if ((S.t == 'f' || S.t == 'i') && sel_ && explain(ROWS[i].id)) {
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
  if (S.t != 'f' && S.t != 'i') grid();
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
  if (S.t == 'f') { draw(1); return; }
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
    drag.on = 1; drag.i = i; drag.go = 0; drag.x = p.x; drag.y = p.y; drag.hx = X(HP[i]); drag.hy = Y(HP[i]);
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
  anim.on = 0; if (animb) lv_label_set_text(lv_obj_get_child(animb, 0), "Animer");
  if (aon) { aon = 0; S.C.x = anx; }                /* fin de l'allure : M revient */
  touch();
}
static void anim_ev(lv_event_t *e)
{
  (void)e;
  if (anim.on) { int f = S.t == 'f'; anim_stop(); if (f) draw(1); return; }
  if (S.t == 'f') { anx = S.C.x; ani = S.C.ox - S.C.hx; aon = 1; }
  if (S.t == 'i') { if (!on("trap")) strcpy(S.hl[5], "rect"); S.I.n = 1; draw(1); }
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
static struct { lv_obj_t *ta[5], *kb, *err, *sl, *sll, *mode, *snap, *nl, *exd; double raw[5]; char shown[5][32]; int busy, force; } PU;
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
static void pu_focus(lv_event_t *e) { lv_keyboard_set_textarea(PU.kb, lv_event_get_target(e)); }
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
    int fw = (AW - 70 - 3 * 14) / 3;
    for (int i = 0; i < 3; i++) { char nm[2] = {"fgh"[i], 0}; pu_lbl(nm, 4 + i * (fw + 14), 9, COL[CCOL[i]]); PU.ta[i] = pu_ta(16 + i * (fw + 14), 2, fw, 63); }
    pu_lbl("x de", 4, 45, COL[K_DIM]); PU.ta[3] = pu_ta(38, 36, 64, 23);
    pu_lbl("a", 108, 45, COL[K_DIM]); PU.ta[4] = pu_ta(118, 36, 64, 23);
    PU.exd = pu_dd(QXN, 188, 36, 170);
    pu_btn("Integrer", 364, 36, AW - 368, 32, pu_go, 0, 0x2A3442);
  } else {
    pu_lbl("f(x) =", 4, 9, COL[K_DIM]); PU.ta[0] = pu_ta(50, 2, 200, 63);
    pu_lbl("a", 256, 9, COL[K_DIM]); PU.ta[1] = pu_ta(266, 2, 66, 23);
    pu_lbl("b", 336, 9, COL[K_DIM]); PU.ta[2] = pu_ta(346, 2, 62, 23);
    PU.nl = pu_lbl("", 4, 45, 0xFFFFFF);
    PU.sl = lv_slider_create(pop); lv_obj_set_pos(PU.sl, 70, 46); lv_obj_set_size(PU.sl, 150, 12);
    lv_slider_set_range(PU.sl, 1, 60); lv_obj_add_event_cb(PU.sl, pu_n, LV_EVENT_VALUE_CHANGED, NULL);
    PU.exd = pu_dd(XSN, 236, 36, AW - 240);
  }
  PU.err = pu_lbl("", 4, 71, COL[K_RED]); lv_obj_set_width(PU.err, AW - 8); lv_label_set_long_mode(PU.err, LV_LABEL_LONG_DOT);
  int bw = (AW - 4) / 12;
  for (int i = 0; i < 12; i++) pu_btn(KEYL[i], 2 + i * bw, 88, bw - 3, 24, pu_key, i, 0x2A3442);
  PU.kb = lv_keyboard_create(pop); lv_keyboard_set_mode(PU.kb, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(PU.kb, AW, AH - 114); lv_obj_align(PU.kb, LV_ALIGN_TOP_LEFT, 0, 114);
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_CANCEL, NULL);
  PU.force = 1; pu_fill_fi();
  lv_keyboard_set_textarea(PU.kb, PU.ta[0]); lv_obj_add_state(PU.ta[0], LV_STATE_FOCUSED);
}
static void pu_build(void)
{
  if (pop) lv_obj_clean(pop); else {
    pop = lv_obj_create(root); lv_obj_set_pos(pop, 0, 0); lv_obj_set_size(pop, AW, AH);
    lv_obj_set_style_bg_color(pop, lv_color_hex(0x12151B), 0); lv_obj_set_style_border_width(pop, 0, 0);
    lv_obj_set_style_radius(pop, 0, 0); lv_obj_set_style_pad_all(pop, 0, 0); lv_obj_remove_flag(pop, LV_OBJ_FLAG_SCROLLABLE);
  }
  memset(&PU, 0, sizeof PU);
  int n, fw, y = 40;
  pu_btn("OK", AW - 66, 2, 62, 28, pu_close, 0, 0x0B4F8A);
  if (S.t == 'f' || S.t == 'i') { pu_fi(); return; }
  if (S.t == 'g') {
    pu_lbl("Choisir l'angle theta", 6, 8, 0xFFFFFF); pu_lbl("Angle (degres)", 6, y - 18, COL[K_DIM]); n = 1; fw = 110;
    PU.sl = lv_slider_create(pop); lv_obj_set_pos(PU.sl, 140, 50); lv_obj_set_size(PU.sl, AW - 160, 12);
    lv_slider_set_range(PU.sl, 0, 360); lv_obj_add_event_cb(PU.sl, pu_slider, LV_EVENT_VALUE_CHANGED, NULL);
    static const int AG[10] = {0, 30, 45, 60, 90, 120, 135, 150, 180, 270}; int bw = (AW - 8) / 10;
    for (int i = 0; i < 10; i++) { char t[8]; snprintf(t, sizeof t, "%d\xC2\xB0", AG[i]); pu_btn(t, 4 + i * bw, 80, bw - 4, 30, pu_angle, AG[i], 0x2A3442); }
  } else if (S.t == 'c') {
    static const char *const L[4] = {"Rayon (cm)", "Diametre (cm)", "Perimetre (cm)", "Aire (cm2)"};
    pu_lbl("Entrer une valeur", 6, 8, 0xFFFFFF); n = 4; fw = (AW - 12 - 3 * 6) / 4;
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
  PU.err = pu_lbl("", S.t == 'g' ? 140 : 6, S.t == 'c' ? 100 : S.t == 'g' ? 62 : 80, COL[K_RED]); lv_obj_set_width(PU.err, S.t == 'c' ? AW - 12 : 290);
  lv_label_set_long_mode(PU.err, LV_LABEL_LONG_WRAP);
  if (S.t == 'c') {
    PU.sll = pu_lbl("", 6, 80, 0xFFFFFF);
    PU.sl = lv_slider_create(pop); lv_obj_set_pos(PU.sl, 230, 82); lv_obj_set_size(PU.sl, AW - 250, 12);
    lv_slider_set_range(PU.sl, 1, 359); lv_slider_set_value(PU.sl, S.al, LV_ANIM_OFF);
    lv_obj_add_event_cb(PU.sl, pu_slider, LV_EVENT_VALUE_CHANGED, NULL);
    char t[48]; snprintf(t, sizeof t, "Angle au centre alpha : %d\xC2\xB0", S.al); lv_label_set_text(PU.sll, t);
  }
  PU.kb = lv_keyboard_create(pop); lv_keyboard_set_mode(PU.kb, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(PU.kb, AW, AH - 118); lv_obj_align(PU.kb, LV_ALIGN_TOP_LEFT, 0, 118);   /* créé aligné en bas : on le replace en haut à gauche */
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(PU.kb, pu_close, LV_EVENT_CANCEL, NULL);
  pu_fill();
  lv_keyboard_set_textarea(PU.kb, PU.ta[0]); lv_obj_add_state(PU.ta[0], LV_STATE_FOCUSED);
}
static void popup(lv_event_t *e) { (void)e; if (S.t == 'f' || S.t == 'i') { int f = aon; anim_stop(); if (f) draw(1); } pu_build(); }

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
  }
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
                   S.t, r, S.al, p[0], p[1], p[2], p[3], p[4], p[5], S.m, S.snap);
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
  f_write(&f, b, (UINT)(n < (int)bsz ? n : (int)bsz - 1), &bw); f_close(&f);
}

/* ---------------------------------------------------------------- cadre */
void geo_create(lv_obj_t *r, int w, int h, uint16_t *canvas_buf)
{
  root = r; AW = w; AH = h; buf = canvas_buf; pop = NULL; drag.on = 0; dirty = 0; list_tab = -1; nrows = 0; anim.on = 0; anim.dir = 1;
  G = lv_malloc(sizeof *G); ZA = lv_malloc(ARENA);
  if (!G || !ZA) {
    if (G) { lv_free(G); G = NULL; }
    if (ZA) { lv_free(ZA); ZA = NULL; }
    lv_obj_t *l = lv_label_create(root); lv_label_set_text(l, "geo : memoire insuffisante"); return;
  }
  memset(G, 0, sizeof *G); aon = 0; cal_ver = -1; list_n = 0;
  cfg_load();
  dd = lv_dropdown_create(root); lv_obj_set_pos(dd, 2, 2); lv_obj_set_size(dd, 110, BAR - 4);
  lv_dropdown_set_options(dd, TABN);
  lv_dropdown_set_selected(dd, (uint32_t)(strchr(TABS, S.t) - TABS));
  lv_obj_set_style_text_font(dd, FONT, 0); lv_obj_set_style_pad_ver(dd, 6, 0);
  lv_obj_add_event_cb(dd, dd_ev, LV_EVENT_VALUE_CHANGED, NULL);
  tools = lv_obj_create(root); lv_obj_set_pos(tools, 118, 0); lv_obj_set_size(tools, AW - 118, BAR);
  lv_obj_set_style_bg_opa(tools, 0, 0); lv_obj_set_style_border_width(tools, 0, 0); lv_obj_set_style_pad_all(tools, 0, 0);
  lv_obj_remove_flag(tools, LV_OBJ_FLAG_SCROLLABLE);
  W = AW * 7 / 12; H = AH - BAR - SAYH; if (W > 480) W = 480;
  cv = lv_canvas_create(root); lv_canvas_set_buffer(cv, buf, W, H, LV_COLOR_FORMAT_RGB565); lv_obj_set_pos(cv, 0, BAR);
  lv_obj_add_flag(cv, LV_OBJ_FLAG_CLICKABLE); lv_obj_remove_flag(cv, LV_OBJ_FLAG_SCROLL_CHAIN | LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(cv, cv_ev, LV_EVENT_ALL, NULL);
  say = lv_label_create(root); lv_obj_set_pos(say, 4, AH - SAYH + 1); lv_obj_set_width(say, W - 4);
  lv_label_set_long_mode(say, LV_LABEL_LONG_CLIP); lv_label_set_text(say, "");
  lv_obj_set_style_text_font(say, &lv_font_montserrat_12, 0); lv_obj_set_style_text_color(say, lv_color_hex(COL[K_DIM]), 0);
  list = lv_obj_create(root); lv_obj_set_pos(list, W + 2, BAR); lv_obj_set_size(list, AW - W - 2, AH - BAR);
  lv_obj_set_style_bg_color(list, lv_color_hex(0x12151B), 0); lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_radius(list, 0, 0); lv_obj_set_style_pad_all(list, 0, 0); lv_obj_set_style_pad_row(list, 0, 0);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN); lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_t *sep = lv_obj_create(root); lv_obj_set_pos(sep, W, BAR); lv_obj_set_size(sep, 2, AH - BAR);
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
  root = cv = list = say = tools = dd = pop = animb = NULL; memset(ptb, 0, sizeof ptb); nhp = 0; nrows = 0;
  if (G) { lv_free(G); G = NULL; }
  if (ZA) { lv_free(ZA); ZA = NULL; }
  nCL = 0; gi_ok = 0; aon = 0;
}
