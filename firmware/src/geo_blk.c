/* geo_blk.c — STM32 Studio : blocs « Formules »
 * Mêmes formules, constantes et tableaux que la page « Cercle et triangles » (et l'appli geo du firmware).
 * Fichier autonome : l'export C du studio en contient une copie (GEOBLK_C), à garder identique. */
#include "geo_blk.h"
#include <math.h>

#define PI_ 3.14159265358979323846
#define RD (PI_ / 180)

static double rnd(double x) { return floor(x + .5); }                 /* Math.round (valeurs positives) */
static double clamp1(double x) { return x < -1 ? -1 : x > 1 ? 1 : x; }
static double ang(double x, double y, double z) { return acos(clamp1((y * y + z * z - x * x) / (2 * y * z))) * (180 / PI_); }

/* Électricité : moteur asynchrone, démarrage direct, câble cuivre PVC sous tube (B2), 30 °C, seul, chute <= 5 % */
static const double SEC[15] = { 1.5, 2.5, 4, 6, 10, 16, 25, 35, 50, 70, 95, 120, 150, 185, 240 };
static const double IZ[2][15] = {
  { 16.5, 23, 30, 38, 52, 69, 90, 111, 133, 168, 201, 232, 258, 294, 344 },   /* 2 conducteurs chargés */
  { 15, 20, 27, 34, 46, 62, 80, 99, 118, 149, 179, 206, 225, 255, 297 } };    /* 3 conducteurs chargés */
static const short CAL[22] = { 1, 2, 4, 6, 10, 16, 20, 25, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630 };
static const double TYP[15][3] = { {.12,60,.63},{.37,73,.70},{.75,82.5,.75},{1.5,85.3,.79},{2.2,86.7,.81},{4,88.6,.82},
  {7.5,90.4,.84},{11,91.4,.85},{15,92.1,.86},{22,93,.86},{37,93.9,.87},{75,95,.87},{132,95.6,.88},{200,96,.88},{400,96,.88} };

static void typ(double P, int ph, double *eta, double *cs)
{
  if (ph == 1) { *eta = P < .5 ? 62 : 72; *cs = .92; return; }
  int i = 0; while (i < 15 && TYP[i][0] < P) i++;
  if (i >= 15) i = 14;
  int j = i > 0 ? i - 1 : 0;
  double a0 = TYP[j][0], b0 = TYP[i][0], t = i == j ? 0 : log(P / a0) / log(b0 / a0);
  if (t < 0) t = 0;                                         /* max(0, t) ; NaN reste NaN comme en JS */
  *eta = rnd((TYP[j][1] + (TYP[i][1] - TYP[j][1]) * t) * 10) / 10;
  *cs = rnd((TYP[j][2] + (TYP[i][2] - TYP[j][2]) * t) * 100) / 100;
}
static double moteur(double P, double U, int ph, double *cs)
{
  double eta; typ(P, ph, &eta, cs);
  return P / (eta / 100) * 1e3 / ((ph == 3 ? sqrt(3) : 1) * U * *cs);
}
static double calibre(double I) { for (int i = 0; i < 22; i++) if (CAL[i] >= I - 1e-9) return CAL[i]; return 0; }

static double CB(int n, int k)
{
  if (k < 0 || k > n) return 0;
  if (n - k < k) k = n - k;
  double r = 1; for (int i = 1; i <= k; i++) r = r * (n - k + i) / i;
  return rnd(r);
}
static double phi(double z)
{
  if (fabs(z) > 8) return z > 0 ? 1 : 0;
  const int M = 400; double h = z / M, s = 1 + exp(-z * z / 2);
  for (int i = 1; i < M; i++) s += (i % 2 ? 4 : 2) * exp(-(i * h) * (i * h) / 2);
  return .5 + s * h / 3 / sqrt(2 * PI_);
}

double geo_blk(int code, double a, double b, double c, double *o2)
{
  double r = NAN, r2 = NAN;
  switch (code) {
    case GB_CERCLE: r = PI_ * a * a; r2 = 2 * PI_ * a; break;
    case GB_ARC: { double t = b * RD; r = a * t; r2 = 2 * a * sin(t / 2); break; }
    case GB_PYTHA: r = sqrt(a * a + b * b); r2 = a * b / 2; break;
    case GB_HERON: { double p = (a + b + c) / 2; r = sqrt(p * (p - a) * (p - b) * (p - c)); r2 = a + b + c; break; }
    case GB_KASHI: r = ang(c, a, b); r2 = ang(a, b, c); break;          /* côtés a, b, c -> angle C, angle A */
    case GB_SINUS: { double C = 180 - b - c; r = a * sin(c * RD) / sin(b * RD); r2 = a * sin(C * RD) / sin(b * RD); break; }
    case GB_TRIGO: r = b * sin(a * RD); r2 = b * cos(a * RD); break;
    case GB_VERIN: { double A = PI_ * b * b / 400, N = a * 10 * A * c / 100; r = N / 9.80665; r2 = N; break; }
    case GB_COURANT: { double cs; int ph = c >= 2 ? 3 : 1; r = moteur(a, b, ph, &cs); r2 = calibre(r); break; }
    case GB_SECTION: {
      int ph = c >= 2 ? 3 : 1; double U = ph == 3 ? 400 : 230, cs, I = moteur(a, U, ph, &cs), In = calibre(I), sn = sqrt(fmax(0, 1 - cs * cs));
      double cal = In > 0 ? In : 1e9, L = b;
      r = 0; r2 = 0;
      for (int j = 0; j < 15; j++) {
        double s = SEC[j], du = (ph == 3 ? sqrt(3) : 2) * (.0225 * L / s * cs + 8e-5 * L * sn) * I / U * 100;
        if (IZ[ph == 3][j] >= cal && du <= 5) { r = s; r2 = du; break; }
      }
      break;
    }
    case GB_CHUTE: r = sqrt(2 * a / b); r2 = b * r; break;
    case GB_PORTEE: {
      double t = b * RD, g = 9.81, vx = a * cos(t), vy = a * sin(t);
      r2 = (vy + sqrt(vy * vy + 2 * g * c)) / g; r = vx * r2; break;
    }
    case GB_BINOM: {
      double nd = rnd(a), k = floor(c + .5);
      if (!(nd >= 0 && nd <= 1000)) break;
      int n = (int)nd; double s = 0; r = 0;
      for (int i = 0; i <= n && i <= k; i++) { double q = CB(n, i) * pow(b, i) * pow(1 - b, n - i); s += q; if (i == k) r = q; }
      r2 = k < 0 ? 0 : s; break;
    }
    case GB_NORMALE: r2 = (c - a) / b; r = phi(r2); break;
    default: break;
  }
  if (o2) *o2 = r2;
  return r;
}
