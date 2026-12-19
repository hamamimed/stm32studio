/* apps.c — STM32 Studio : applications intégrées, placées sur l'écran par l'élément « Application »
 *   voiture  : chrono (0-100 / 100-0), conso (consommation et coût), trajets (journal automatique)
 *   médias   : photos (visionneuse JPEG), dicta (dictaphone WAV), radio (radio Internet MP3)
 *   outils   : horloge (horloge, chronomètre, minuteur), dessin (dessin tactile, BMP)
 *   jeux     : snake, morpion, briques
 * Une seule application à la fois. app_poll() est appelée par la boucle de l'interpréteur. */
#include "main.h"
#include "audio.h"
#include "lvgl.h"
#include "ff.h"
#include "tjpgd.h"
#include "geo.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#ifndef CBUF                               /* (redéfinis par les essais sur PC) */
#define CBUF  ((uint16_t *)0xC0620000u)     /* toile 480 × 272 RGB565 (255 Ko) */
#define PLIST ((char (*)[160])0xC0660000u)  /* 240 chemins de photos (38 Ko) */
#define JWORK ((uint8_t *)0xC066C000u)      /* zone de travail TJpgDec (16 Ko) */
#endif
#define JWORK_N 16384u

static lv_obj_t *root, *cv;                 /* conteneur de l'appli, toile éventuelle */
static int AW, AH, PARAM, app = -1;
static lv_color_t ACC; static uint32_t ACC_HEX;
static char ATXT[64];
static uint32_t beep_off;

/* ---------------------------------------------------------------- outils communs */
static uint16_t c565(uint32_t h) { return (uint16_t)(((h >> 19) & 0x1F) << 11 | ((h >> 10) & 0x3F) << 5 | ((h >> 3) & 0x1F)); }
static void beep(float f, uint32_t ms) { audio_voice(3, f, 45, 1); beep_off = HAL_GetTick() + ms; }

static lv_obj_t *lbl(lv_obj_t *p, const char *t, int x, int y, const lv_font_t *f, uint32_t col)
{
  lv_obj_t *l = lv_label_create(p);
  lv_label_set_text(l, t); lv_obj_set_pos(l, x, y);
  lv_obj_set_style_text_font(l, f, 0); lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  return l;
}
static lv_obj_t *big(lv_obj_t *l, int scale256)      /* agrandit un texte en police 28 (×1,5 à ×2) */
{
  lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
  lv_obj_set_style_transform_scale(l, scale256, 0);
  lv_obj_set_style_transform_pivot_x(l, 0, 0); lv_obj_set_style_transform_pivot_y(l, 0, 0);
  return l;
}
static lv_obj_t *btn(lv_obj_t *p, const char *t, int x, int y, int w, int h, lv_event_cb_t cb, intptr_t ud, uint32_t col)
{
  lv_obj_t *b = lv_button_create(p);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(col), 0);
  lv_obj_set_style_radius(b, 8, 0); lv_obj_set_style_shadow_width(b, 0, 0); lv_obj_set_style_pad_all(b, 2, 0);
  lv_obj_t *l = lv_label_create(b); lv_label_set_text(l, t); lv_obj_center(l);
  lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)ud);
  return b;
}
static void btn_text(lv_obj_t *b, const char *t) { lv_label_set_text(lv_obj_get_child(b, 0), t); }
static void fmt_hms(char *t, size_t n, uint32_t s) { if (s >= 3600) snprintf(t, n, "%lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60)); else snprintf(t, n, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60)); }
static int fsready(const char *p) { return fs_ready(p); }
static int mkdirs(const char *d) { FRESULT r = f_mkdir(d); return r == FR_OK || r == FR_EXIST; }
static const char *param_s(const char *key, char *out, size_t n, const char *dflt)   /* « cyl=1.4 prix=2.525 » */
{
  const char *p = strstr(ATXT, key); size_t k = 0;
  if (p) { p += strlen(key); if (*p == '=') p++; while (*p && *p != ' ' && *p != ';' && k < n - 1) out[k++] = *p++; }
  out[k] = 0; if (!k) { strncpy(out, dflt, n - 1); out[n - 1] = 0; }
  return out;
}

/* toile RGB565 de la taille de l'appli */
static lv_obj_t *mk_canvas(int x, int y, int w, int h, uint32_t bg)
{
  cv = lv_canvas_create(root);
  lv_canvas_set_buffer(cv, CBUF, w, h, LV_COLOR_FORMAT_RGB565);
  lv_obj_set_pos(cv, x, y);
  uint16_t c = c565(bg); for (int i = 0; i < w * h; i++) CBUF[i] = c;
  return cv;
}
static int CW, CH;
static void fill(int x, int y, int w, int h, uint16_t c)
{
  if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
  if (x + w > CW) w = CW - x; if (y + h > CH) h = CH - y;
  for (int j = 0; j < h; j++) { uint16_t *p = CBUF + (y + j) * CW + x; for (int i = 0; i < w; i++) p[i] = c; }
}
static void disc(int cx, int cy, int r, uint16_t c)
{
  for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++)
    if (i * i + j * j <= r * r) { int x = cx + i, y = cy + j; if (x >= 0 && y >= 0 && x < CW && y < CH) CBUF[y * CW + x] = c; }
}

/* ================================================================ VOITURE */
static int obd_ok(int pid, float *v) { int ok; *v = obd_value(pid, &ok); return ok; }
static void car_link(void) { obd_link(PARAM, "192.168.0.10:35000"); }

/* ---------- trajets : suivi en tâche de fond tant que l'OBD répond ---------- */
static struct { int on; uint32_t t_start_ms, epoch0, last_ms, t_save, moving_ms; float km, vmax, tmax; } TR;
static void trip_line(char *t, size_t n)
{
  char d[24] = "?;?";
  if (TR.epoch0) {                                           /* date et heure de départ */
    clock_tm_t tm; clock_local(&tm);
    uint32_t ago = (HAL_GetTick() - TR.t_start_ms) / 1000u;
    int m = tm.hour * 60 + tm.min - (int)(ago / 60u); while (m < 0) m += 1440;
    snprintf(d, sizeof d, "%04d-%02d-%02d;%02d:%02d", tm.year, tm.mon, tm.day, m / 60, m % 60);
  }
  float mins = (float)(TR.last_ms - TR.t_start_ms) / 60000.0f;
  float moy = TR.moving_ms ? TR.km / ((float)TR.moving_ms / 3600000.0f) : 0;
  snprintf(t, n, "%s;%.0f;%.1f;%.0f;%.0f;%.0f\n", d, mins, TR.km, moy, TR.vmax, TR.tmax);
}
static void trip_save(void)
{
  static FIL f; UINT bw; char t[96];
  if (!fsready("0:")) return;
  trip_line(t, sizeof t);
  if (f_open(&f, "0:/trajet_encours.txt", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
  f_write(&f, t, (UINT)strlen(t), &bw); f_close(&f);
}
/* au démarrage : le trajet interrompu par la coupure du contact rejoint l'historique */
void app_boot(void)
{
  static FIL f; UINT br, bw; char t[128] = {0};
  if (!fsready("0:") || f_open(&f, "0:/trajet_encours.txt", FA_READ) != FR_OK) return;
  f_read(&f, t, sizeof t - 1, &br); f_close(&f);
  FILINFO fi; int isnew = f_stat("0:/trajets.csv", &fi) != FR_OK;
  if (br > 5 && f_open(&f, "0:/trajets.csv", FA_WRITE | FA_OPEN_APPEND) == FR_OK) {
    if (isnew) { const char *h = "date;heure;duree_min;km;moyenne_kmh;max_kmh;eau_max_C\n"; f_write(&f, h, (UINT)strlen(h), &bw); }
    f_write(&f, t, br, &bw); f_close(&f);
    uart_puts("@I trajet precedent ajoute a 0:/trajets.csv\r\n");
  }
  f_unlink("0:/trajet_encours.txt");
}
static void trip_poll(void)
{
  float v, rpm, te; uint32_t now = HAL_GetTick();
  int okv = obd_ok(0x0D, &v), okr = obd_ok(0x0C, &rpm);
  if (!okv && !okr) return;
  if (!TR.on) {
    if ((okr && rpm > 300) || (okv && v > 1)) { memset(&TR, 0, sizeof TR); TR.on = 1; TR.t_start_ms = TR.last_ms = TR.t_save = now; TR.epoch0 = clock_epoch(); }
    else return;
  }
  uint32_t dt = now - TR.last_ms; TR.last_ms = now;
  if (okv) { TR.km += v * (float)dt / 3600000.0f; if (v > TR.vmax) TR.vmax = v; if (v > 1) TR.moving_ms += dt; }
  if (obd_ok(0x05, &te) && te > TR.tmax) TR.tmax = te;
  if (now - TR.t_save > 30000u) { TR.t_save = now; trip_save(); }
}

/* ---------- chrono 0-100 / 100-0 ---------- */
static struct { lv_obj_t *t, *v, *st, *best, *bm; int mode, state; uint32_t lastw; float lastv, ts, dist, split50, split80; float best_acc, best_brk, best_dist; uint32_t lastms; } CH_;
static void ch_load(void)
{
  static FIL f; UINT br; char t[64] = {0};
  CH_.best_acc = CH_.best_brk = CH_.best_dist = 0;
  if (!fsready("0:") || f_open(&f, "0:/chrono.txt", FA_READ) != FR_OK) return;
  f_read(&f, t, sizeof t - 1, &br); f_close(&f);
  sscanf(t, "%f %f %f", &CH_.best_acc, &CH_.best_brk, &CH_.best_dist);
}
static void ch_save(void)
{
  static FIL f; UINT bw; char t[64];
  if (!fsready("0:") || f_open(&f, "0:/chrono.txt", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
  snprintf(t, sizeof t, "%.2f %.2f %.1f\n", CH_.best_acc, CH_.best_brk, CH_.best_dist); f_write(&f, t, (UINT)strlen(t), &bw); f_close(&f);
}
static void ch_show_best(void)
{
  char t[96];
  snprintf(t, sizeof t, "Records : 0-100 %s s   |   100-0 %s s  %s m",
           CH_.best_acc > 0 ? "" : "-", CH_.best_brk > 0 ? "" : "-", CH_.best_dist > 0 ? "" : "-");
  if (CH_.best_acc > 0 || CH_.best_brk > 0)
    snprintf(t, sizeof t, "Records : 0-100 %.2f s   |   100-0 %.2f s  %.1f m", CH_.best_acc, CH_.best_brk, CH_.best_dist);
  lv_label_set_text(CH_.best, t);
}
static void ch_arm(void)
{
  CH_.state = 0; lv_label_set_text(CH_.t, "0.00");
  lv_label_set_text(CH_.st, CH_.mode ? "Roulez a plus de 100 km/h puis freinez" : "Arretez-vous pour armer le chrono");
}
static void ch_ev_mode(lv_event_t *e) { CH_.mode = (int)(intptr_t)lv_event_get_user_data(e); btn_text(CH_.bm, CH_.mode ? "Mode : 100-0 km/h" : "Mode : 0-100 km/h"); ch_arm(); }
static void ch_ev_tog(lv_event_t *e) { (void)e; CH_.mode ^= 1; btn_text(CH_.bm, CH_.mode ? "Mode : 100-0 km/h" : "Mode : 0-100 km/h"); ch_arm(); }
static void ch_ev_arm(lv_event_t *e) { (void)e; ch_arm(); }
static void chrono_create(void)
{
  car_link(); obd_want(0x0D); obd_want(0x0C); obd_want(0x05);
  memset(&CH_, 0, sizeof CH_);
  CH_.bm = btn(root, "Mode : 0-100 km/h", 6, 4, 200, 40, ch_ev_tog, 0, 0x37474F);
  btn(root, "Rearmer", AW - 126, 4, 120, 40, ch_ev_arm, 0, 0x455A64);
  CH_.t = big(lbl(root, "0.00", 20, 56, &lv_font_montserrat_28, 0xFFFFFF), 448);
  lbl(root, "s", 210, 76, &lv_font_montserrat_28, 0x9AA0AE);
  CH_.v = lbl(root, "-- km/h", AW - 200, 66, &lv_font_montserrat_28, ACC_HEX);
  CH_.st = lbl(root, "", 20, 130, &lv_font_montserrat_20, 0xFFD54F);
  lv_obj_set_width(CH_.st, AW - 40);
  CH_.best = lbl(root, "", 20, AH - 30, &lv_font_montserrat_14, 0x9AA0AE);
  (void)ch_ev_mode;
  ch_load(); ch_show_best(); ch_arm();
}
static void chrono_poll(void)
{
  float v; char t[48]; uint32_t now = HAL_GetTick();
  if (!obd_ok(0x0D, &v)) { if (now - CH_.lastms > 1000) { CH_.lastms = now; lv_label_set_text(CH_.v, "-- km/h"); lv_label_set_text(CH_.st, "Attente de l'OBD (adaptateur, contact)..."); } return; }
  uint32_t w = obd_when(0x0D);
  if (CH_.state == 2 && now - CH_.lastms > 50) { CH_.lastms = now; snprintf(t, sizeof t, "%.1f", (float)(now - (uint32_t)CH_.ts) / 1000.0f); lv_label_set_text(CH_.t, t); }
  if (w == CH_.lastw) return;                                /* pas de nouvelle mesure */
  float pv = CH_.lastv; uint32_t pw = CH_.lastw; CH_.lastv = v; CH_.lastw = w;
  snprintf(t, sizeof t, "%.0f km/h", v); lv_label_set_text(CH_.v, t);
  if (!pw) return;
  float dt = (float)(w - pw) / 1000.0f;
  if (CH_.state == 2) CH_.dist += (pv + v) / 2.0f / 3.6f * dt;
  #define CROSS(th) ((float)pw + (float)(w - pw) * ((th) - pv) / ((v - pv) != 0 ? (v - pv) : 1))
  if (!CH_.mode) {                                            /* 0-100 */
    if (CH_.state == 0 && v < 1) { CH_.state = 1; lv_label_set_text(CH_.st, "Pret : accelerez a fond !"); beep(880, 120); }
    else if (CH_.state == 1 && v >= 1) { CH_.state = 2; CH_.ts = CROSS(1.0f); CH_.dist = 0; CH_.split50 = CH_.split80 = 0; lv_label_set_text(CH_.st, "Chrono en cours..."); }
    else if (CH_.state == 2) {
      if (!CH_.split50 && v >= 50) CH_.split50 = (CROSS(50.0f) - CH_.ts) / 1000.0f;
      if (!CH_.split80 && v >= 80) CH_.split80 = (CROSS(80.0f) - CH_.ts) / 1000.0f;
      if (v >= 100) {
        float r = (CROSS(100.0f) - CH_.ts) / 1000.0f;
        CH_.state = 3; snprintf(t, sizeof t, "%.2f", r); lv_label_set_text(CH_.t, t);
        char s2[96]; snprintf(s2, sizeof s2, "0-50 : %.1f s   0-80 : %.1f s   %.0f m%s", CH_.split50, CH_.split80, CH_.dist, (!CH_.best_acc || r < CH_.best_acc) ? "   NOUVEAU RECORD" : "");
        lv_label_set_text(CH_.st, s2);
        if (!CH_.best_acc || r < CH_.best_acc) { CH_.best_acc = r; ch_save(); ch_show_best(); }
        beep(1320, 300);
      } else if (v < 1) { CH_.state = 1; lv_label_set_text(CH_.st, "Interrompu : pret, accelerez !"); }
    }
  } else {                                                    /* 100-0 */
    if (CH_.state == 0 && v >= 100) { CH_.state = 1; lv_label_set_text(CH_.st, "Pret : freinez !"); beep(880, 120); }
    else if (CH_.state == 1 && v < 100) { CH_.state = 2; CH_.ts = CROSS(100.0f); CH_.dist = 0; lv_label_set_text(CH_.st, "Freinage..."); }
    else if (CH_.state == 2) {
      if (v >= 100) { CH_.state = 1; lv_label_set_text(CH_.st, "Pret : freinez !"); }
      else if (v < 1) {
        float r = (CROSS(0.5f) - CH_.ts) / 1000.0f;
        CH_.state = 3; snprintf(t, sizeof t, "%.2f", r); lv_label_set_text(CH_.t, t);
        char s2[64]; snprintf(s2, sizeof s2, "Distance de freinage : %.1f m", CH_.dist); lv_label_set_text(CH_.st, s2);
        if (!CH_.best_dist || CH_.dist < CH_.best_dist) { CH_.best_brk = r; CH_.best_dist = CH_.dist; ch_save(); ch_show_best(); }
        beep(1320, 300);
      }
    }
  }
}

/* ---------- consommation ---------- */
static struct { lv_obj_t *big, *unit, *lh, *avg, *km, *lit, *cost, *src, *bar; float cyl, prix, liters, km_, ve; uint32_t last; int maf_seen; uint32_t t_start; } CO;
static void co_reset(lv_event_t *e) { (void)e; CO.liters = 0; CO.km_ = 0; CO.t_start = HAL_GetTick(); }
static void conso_create(void)
{
  char b[16];
  car_link(); obd_want(0x0D); obd_want(0x10); obd_want(0x0B); obd_want(0x0C); obd_want(0x0F);
  memset(&CO, 0, sizeof CO);
  CO.cyl = (float)atof(param_s("cyl", b, sizeof b, "1.4")); CO.prix = (float)atof(param_s("prix", b, sizeof b, "2.525")); CO.ve = 0.85f;
  lbl(root, "Instantane", 14, 4, &lv_font_montserrat_14, 0x9AA0AE);
  CO.big = big(lbl(root, "--", 14, 22, &lv_font_montserrat_28, 0xFFFFFF), 448);
  CO.unit = lbl(root, "L/100 km", 14, 82, &lv_font_montserrat_20, ACC_HEX);
  CO.bar = lv_bar_create(root); lv_obj_set_pos(CO.bar, 14, 112); lv_obj_set_size(CO.bar, AW / 2 - 30, 12);
  lv_bar_set_range(CO.bar, 0, 300); lv_obj_set_style_bg_color(CO.bar, ACC, LV_PART_INDICATOR);
  CO.lh = lbl(root, "-- L/h", 14, 132, &lv_font_montserrat_20, 0xFFFFFF);
  CO.src = lbl(root, "", 14, AH - 22, &lv_font_montserrat_14, 0x9AA0AE);
  int x = AW / 2 + 6;
  lbl(root, "Trajet", x, 4, &lv_font_montserrat_14, 0x9AA0AE);
  CO.avg = lbl(root, "-- L/100", x, 22, &lv_font_montserrat_28, 0xFFFFFF);
  CO.km = lbl(root, "0.0 km", x, 62, &lv_font_montserrat_20, 0xFFFFFF);
  CO.lit = lbl(root, "0.00 L", x, 92, &lv_font_montserrat_20, 0xFFFFFF);
  CO.cost = lbl(root, "0.000 DT", x, 122, &lv_font_montserrat_28, 0x9CCC65);
  btn(root, "Remise a zero", x, AH - 52, 170, 44, co_reset, 0, 0x455A64);
  char t[48]; snprintf(t, sizeof t, "cyl. %.1f L  -  %.3f DT/L", CO.cyl, CO.prix); lbl(root, t, x, 162, &lv_font_montserrat_14, 0x9AA0AE);
  CO.last = HAL_GetTick(); CO.t_start = CO.last;
}
static void conso_poll(void)
{
  uint32_t now = HAL_GetTick(); if (now - CO.last < 250) return;
  float dt = (float)(now - CO.last) / 1000.0f; CO.last = now;
  float v = 0, maf = 0, map, rpm, iat; int okv = obd_ok(0x0D, &v), src = 0;
  if (obd_ok(0x10, &maf)) { src = 1; CO.maf_seen = 1; }
  else if (obd_ok(0x0B, &map) && obd_ok(0x0C, &rpm)) {
    if (!obd_ok(0x0F, &iat)) iat = 25;
    maf = rpm * map / (iat + 273.15f) / 2.0f / 60.0f * CO.ve * CO.cyl * 28.97f / 8.314f;   /* méthode « speed-density » */
    src = 2;
  }
  if (!src) { lv_label_set_text(CO.src, "Attente de l'OBD (debit d'air ou pression + regime)"); return; }
  float lh = maf * 3600.0f / (14.7f * 745.0f);                 /* essence : 14,7 g d'air par g, 745 g/L */
  CO.liters += lh * dt / 3600.0f; if (okv) CO.km_ += v * dt / 3600.0f;
  char t[40];
  if (okv && v > 5) { snprintf(t, sizeof t, "%.1f", lh / v * 100.0f); lv_label_set_text(CO.unit, "L/100 km"); lv_bar_set_value(CO.bar, (int32_t)(lh / v * 1000.0f), LV_ANIM_OFF); }
  else { snprintf(t, sizeof t, "%.2f", lh); lv_label_set_text(CO.unit, "L/h (a l'arret)"); lv_bar_set_value(CO.bar, 0, LV_ANIM_OFF); }
  lv_label_set_text(CO.big, t);
  snprintf(t, sizeof t, "%.2f L/h", lh); lv_label_set_text(CO.lh, t);
  if (CO.km_ > 0.2f) { snprintf(t, sizeof t, "%.1f L/100", CO.liters / CO.km_ * 100.0f); lv_label_set_text(CO.avg, t); }
  snprintf(t, sizeof t, "%.1f km", CO.km_); lv_label_set_text(CO.km, t);
  snprintf(t, sizeof t, "%.2f L", CO.liters); lv_label_set_text(CO.lit, t);
  snprintf(t, sizeof t, "%.3f DT", CO.liters * CO.prix); lv_label_set_text(CO.cost, t);
  lv_label_set_text(CO.src, src == 1 ? "Debitmetre d'air (PID 10)" : "Pression + regime (0B/0C)");
}

/* ---------- journal des trajets ---------- */
static struct { lv_obj_t *cur, *list; uint32_t last; } TJ;
static void tj_fill(void)
{
  static FIL f; char line[96]; char rows[8][96]; int n = 0;
  lv_obj_clean(TJ.list);
  if (fsready("0:") && f_open(&f, "0:/trajets.csv", FA_READ) == FR_OK) {
    while (f_gets(line, sizeof line, &f)) { if (!strncmp(line, "date", 4)) continue; strcpy(rows[n % 8], line); n++; }
    f_close(&f);
  }
  if (!n) { lv_list_add_text(TJ.list, "Aucun trajet enregistre (0:/trajets.csv)"); return; }
  for (int k = 0; k < 8 && k < n; k++) {
    char *r = rows[(n - 1 - k) % 8], d[12] = "", h[8] = ""; float mi = 0, km = 0, mo = 0, mx = 0, te = 0;
    char *p = r; char *fld[7]; int c = 0; fld[c++] = p;
    while (*p && c < 7) { if (*p == ';') { *p = 0; fld[c++] = p + 1; } p++; }
    if (c < 7) continue;
    strncpy(d, fld[0], 11); strncpy(h, fld[1], 7); mi = (float)atof(fld[2]); km = (float)atof(fld[3]); mo = (float)atof(fld[4]); mx = (float)atof(fld[5]); te = (float)atof(fld[6]);
    char t[96]; snprintf(t, sizeof t, "%s %s   %.0f min   %.1f km   moy %.0f   max %.0f km/h   eau %.0f C", d, h, mi, km, mo, mx, te);
    lv_obj_t *b = lv_list_add_button(TJ.list, NULL, t); lv_obj_set_style_text_font(b, &lv_font_montserrat_14, 0);
  }
}
static void tj_ev(lv_event_t *e) { (void)e; tj_fill(); }
static void trajets_create(void)
{
  car_link(); obd_want(0x0D); obd_want(0x0C); obd_want(0x05);
  TJ.cur = lbl(root, "", 8, 4, &lv_font_montserrat_20, 0xFFFFFF); lv_obj_set_width(TJ.cur, AW - 140);
  btn(root, "Actualiser", AW - 124, 4, 118, 36, tj_ev, 0, 0x455A64);
  TJ.list = lv_list_create(root); lv_obj_set_pos(TJ.list, 4, 66); lv_obj_set_size(TJ.list, AW - 8, AH - 70);
  lv_obj_set_style_bg_color(TJ.list, lv_color_hex(0x1B1F27), 0); lv_obj_set_style_border_width(TJ.list, 0, 0);
  tj_fill(); TJ.last = 0;
}
static void trajets_poll(void)
{
  uint32_t now = HAL_GetTick(); if (now - TJ.last < 1000) return; TJ.last = now;
  char t[120];
  if (!TR.on) snprintf(t, sizeof t, "Pas de trajet en cours (moteur arrete ou OBD absent)");
  else { char d[16]; fmt_hms(d, sizeof d, (now - TR.t_start_ms) / 1000u);
    snprintf(t, sizeof t, "En cours : %s  %.1f km  max %.0f km/h  eau %.0f C", d, TR.km, TR.vmax, TR.tmax); }
  lv_label_set_text(TJ.cur, t);
}

/* ================================================================ MÉDIAS */
/* ---------- photos ---------- */
static struct { int n, i, slide; uint32_t t_slide; lv_obj_t *name, *bplay; int need; } PH;
static int jpg_ext(const char *s) { size_t k = strlen(s); return (k > 4 && !strcasecmp(s + k - 4, ".jpg")) || (k > 5 && !strcasecmp(s + k - 5, ".jpeg")); }
static void ph_scan(const char *dir, int depth)
{
  DIR d; FILINFO fi; char p[160];
  if (f_opendir(&d, dir) != FR_OK) return;
  while (PH.n < 240 && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
    if (fi.fname[0] == '.' || (fi.fattrib & (AM_HID | AM_SYS))) continue;
    snprintf(p, sizeof p, "%s%s%s", dir, dir[strlen(dir) - 1] == '/' ? "" : "/", fi.fname);
    if (fi.fattrib & AM_DIR) { if (depth < 3 && strcasecmp(fi.fname, "www")) ph_scan(p, depth + 1); }
    else if (jpg_ext(fi.fname)) strcpy(PLIST[PH.n++], p);
    wdg_kick();
  }
  f_closedir(&d);
}
typedef struct { FIL *f; int ox, oy, k; } jdev_t;
static size_t ph_in(JDEC *jd, uint8_t *b, size_t n) { jdev_t *d = (jdev_t *)jd->device; UINT br = 0; if (b) f_read(d->f, b, (UINT)n, &br); else { f_lseek(d->f, f_tell(d->f) + n); br = (UINT)n; } return br; }
static int ph_out(JDEC *jd, void *bm, JRECT *r)
{
  jdev_t *d = (jdev_t *)jd->device; const uint16_t *s = (const uint16_t *)bm;
  int w = r->right - r->left + 1, k = d->k;
  for (int y = r->top; y <= r->bottom; y++) {
    if ((y % k)) { s += w; continue; }
    int yy = d->oy + y / k; if (yy < 0 || yy >= CH) { s += w; continue; }
    for (int x = 0; x < w; x++) {
      int ax = r->left + x; if (ax % k) continue;
      int xx = d->ox + ax / k; uint16_t c = s[x];            /* le décodeur sort B en poids fort */
      if (xx >= 0 && xx < CW) CBUF[yy * CW + xx] = (uint16_t)((c >> 11) | (c & 0x07E0) | (c << 11));
    }
    s += w;
  }
  return 1;
}
static void ph_show(void)
{
  static FIL f; JDEC jd; jdev_t dv; char t[96];
  if (!PH.n) { lv_label_set_text(PH.name, "Aucune photo .jpg sur la microSD ou la cle USB"); return; }
  fill(0, 0, CW, CH, 0);
  const char *p = PLIST[PH.i], *nm = strrchr(p, '/');
  snprintf(t, sizeof t, "%d / %d   %s   (chargement...)", PH.i + 1, PH.n, nm ? nm + 1 : p); lv_label_set_text(PH.name, t);
  lv_obj_invalidate(cv); lv_refr_now(NULL);
  if (f_open(&f, p, FA_READ) != FR_OK) { lv_label_set_text(PH.name, "fichier illisible"); return; }
  dv.f = &f;
  JRESULT r = jd_prepare(&jd, ph_in, JWORK, JWORK_N, &dv);
  if (r == JDR_OK) {
    int s = 0, k = 1, bw = -1;                               /* réduction du décodeur (1, 1/2, 1/4) × saut de pixels : la plus grande image qui tient */
    for (int ts = 0; ts <= 2; ts++) {
      int tw = (int)(jd.width >> ts), th = (int)(jd.height >> ts), tk = 1;
      while (tw / tk > CW || th / tk > CH) tk++;
      if (tw / tk >= bw) { bw = tw / tk; s = ts; k = tk; }
    }
    int w = (int)(jd.width >> s), h = (int)(jd.height >> s);
    dv.k = k; dv.ox = (CW - w / k) / 2; dv.oy = (CH - h / k) / 2;
    r = jd_decomp(&jd, ph_out, (uint8_t)s);
    snprintf(t, sizeof t, "%d / %d   %s   %ux%u", PH.i + 1, PH.n, nm ? nm + 1 : p, jd.width, jd.height);
  } else snprintf(t, sizeof t, "%d / %d   %s : format non lu (JPEG progressif ?)", PH.i + 1, PH.n, nm ? nm + 1 : p);
  f_close(&f);
  lv_label_set_text(PH.name, t);
  lv_obj_invalidate(cv);
  PH.t_slide = HAL_GetTick();
}
static void ph_prev(lv_event_t *e) { (void)e; if (PH.n) { PH.i = (PH.i + PH.n - 1) % PH.n; PH.need = 1; } }
static void ph_next(lv_event_t *e) { (void)e; if (PH.n) { PH.i = (PH.i + 1) % PH.n; PH.need = 1; } }
static void ph_play(lv_event_t *e) { (void)e; PH.slide ^= 1; btn_text(PH.bplay, PH.slide ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY); PH.t_slide = HAL_GetTick(); }
static void ph_tap(lv_event_t *e) { lv_point_t pt; lv_indev_get_point(lv_indev_active(), &pt); lv_area_t a; lv_obj_get_coords((lv_obj_t *)lv_event_get_target(e), &a); if (pt.x < (a.x1 + a.x2) / 2) ph_prev(e); else ph_next(e); }
static void photos_create(void)
{
  memset(&PH, 0, sizeof PH);
  CW = AW; CH = AH - 40; mk_canvas(0, 0, CW, CH, 0);
  lv_obj_add_flag(cv, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(cv, ph_tap, LV_EVENT_CLICKED, NULL);
  btn(root, LV_SYMBOL_PREV, 4, AH - 38, 56, 36, ph_prev, 0, 0x37474F);
  PH.bplay = btn(root, LV_SYMBOL_PLAY, 64, AH - 38, 56, 36, ph_play, 0, ACC_HEX);
  btn(root, LV_SYMBOL_NEXT, 124, AH - 38, 56, 36, ph_next, 0, 0x37474F);
  PH.name = lbl(root, "Recherche des photos...", 190, AH - 30, &lv_font_montserrat_14, 0xFFFFFF); lv_obj_set_width(PH.name, AW - 194);
  lv_label_set_long_mode(PH.name, LV_LABEL_LONG_DOT);
  lv_refr_now(NULL);
  if (fsready("0:")) ph_scan("0:/", 0);
  if (fsready("2:")) ph_scan("2:/", 0);
  PH.need = 1;
}
static void photos_poll(void)
{
  if (PH.slide && PH.n && HAL_GetTick() - PH.t_slide > 5000u) { PH.i = (PH.i + 1) % PH.n; PH.need = 1; }
  if (PH.need) { PH.need = 0; ph_show(); }
}

/* ---------- dictaphone ---------- */
static struct { lv_obj_t *brec, *time, *bar, *list, *info; int rec; FIL f; uint32_t samples, t0; int16_t buf[2048]; } DI;
static void wav_header(uint8_t *h, uint32_t bytes)
{
  memcpy(h, "RIFF", 4); uint32_t v = bytes + 36; memcpy(h + 4, &v, 4); memcpy(h + 8, "WAVEfmt ", 8);
  v = 16; memcpy(h + 16, &v, 4); uint16_t s = 1; memcpy(h + 20, &s, 2); memcpy(h + 22, &s, 2);
  v = 8000; memcpy(h + 24, &v, 4); v = 16000; memcpy(h + 28, &v, 4); s = 2; memcpy(h + 32, &s, 2); s = 16; memcpy(h + 34, &s, 2);
  memcpy(h + 36, "data", 4); memcpy(h + 40, &bytes, 4);
}
static void di_play(lv_event_t *e)
{
  char p[64]; snprintf(p, sizeof p, "0:/Dictaphone/%s", lv_list_get_button_text(DI.list, (lv_obj_t *)lv_event_get_target(e)));
  if (!DI.rec) { media_play_mp3(p, 0); media_volume(90); }
}
static void di_fill(void)
{
  DIR d; FILINFO fi; int n = 0;
  lv_obj_clean(DI.list);
  if (fsready("0:") && f_opendir(&d, "0:/Dictaphone") == FR_OK) {
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
      size_t k = strlen(fi.fname); if (k < 5 || strcasecmp(fi.fname + k - 4, ".wav")) continue;
      lv_obj_t *b = lv_list_add_button(DI.list, LV_SYMBOL_AUDIO, fi.fname); lv_obj_add_event_cb(b, di_play, LV_EVENT_CLICKED, NULL); n++;
    }
    f_closedir(&d);
  }
  if (!n) lv_list_add_text(DI.list, "Aucun enregistrement");
}
static void di_do_toggle(void);
static void di_toggle(lv_event_t *e) { (void)e; di_do_toggle(); }
static void di_do_toggle(void)
{
  UINT bw; uint8_t h[44];
  if (!DI.rec) {
    if (!fsready("0:")) { lv_label_set_text(DI.info, "Pas de carte microSD"); return; }
    media_stop(); mkdirs("0:/Dictaphone");
    char p[48]; FILINFO fi;
    for (int i = 1; i < 1000; i++) { snprintf(p, sizeof p, "0:/Dictaphone/REC_%03d.wav", i); if (f_stat(p, &fi) != FR_OK) break; }
    if (f_open(&DI.f, p, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { lv_label_set_text(DI.info, "Ecriture impossible"); return; }
    wav_header(h, 0); f_write(&DI.f, h, 44, &bw);
    DI.samples = 0; DI.t0 = HAL_GetTick(); DI.rec = 1; audio_rec(1);
    btn_text(DI.brec, LV_SYMBOL_STOP " Arreter"); lv_label_set_text(DI.info, strrchr(p, '/') + 1);
  } else {
    audio_rec(0);
    uint32_t n; while ((n = audio_rec_read(DI.buf, 2048)) > 0) { f_write(&DI.f, DI.buf, n * 2u, &bw); DI.samples += n; }
    wav_header(h, DI.samples * 2u); f_lseek(&DI.f, 0); f_write(&DI.f, h, 44, &bw); f_close(&DI.f);
    DI.rec = 0; btn_text(DI.brec, LV_SYMBOL_DUMMY "Enregistrer"); lv_label_set_text(DI.info, "Enregistre."); di_fill();
  }
}
static void di_stop(lv_event_t *e) { (void)e; media_stop(); }
static void dicta_create(void)
{
  memset(&DI, 0, sizeof DI);
  DI.brec = btn(root, "Enregistrer", 6, 6, 190, 56, di_toggle, 0, 0xC62828);
  btn(root, LV_SYMBOL_STOP, 202, 6, 60, 56, di_stop, 0, 0x455A64);
  DI.time = lbl(root, "0:00", 276, 10, &lv_font_montserrat_28, 0xFFFFFF);
  DI.bar = lv_bar_create(root); lv_obj_set_pos(DI.bar, 276, 48); lv_obj_set_size(DI.bar, AW - 284, 10); lv_bar_set_range(DI.bar, 0, 90);
  lv_obj_set_style_bg_color(DI.bar, lv_color_hex(0x66BB6A), LV_PART_INDICATOR);
  DI.info = lbl(root, "Micros de la carte -> 0:/Dictaphone (WAV 8 kHz)", 6, 68, &lv_font_montserrat_14, 0x9AA0AE);
  DI.list = lv_list_create(root); lv_obj_set_pos(DI.list, 4, 90); lv_obj_set_size(DI.list, AW - 8, AH - 94);
  lv_obj_set_style_bg_color(DI.list, lv_color_hex(0x1B1F27), 0); lv_obj_set_style_border_width(DI.list, 0, 0);
  di_fill();
}
static void dicta_poll(void)
{
  static uint32_t tl; UINT bw; uint32_t now = HAL_GetTick();
  if (DI.rec) { uint32_t n; while ((n = audio_rec_read(DI.buf, 2048)) > 0) { f_write(&DI.f, DI.buf, n * 2u, &bw); DI.samples += n; } }
  if (now - tl < 150) return; tl = now;
  lv_bar_set_value(DI.bar, (int32_t)audio_mic_db(), LV_ANIM_OFF);
  char t[16]; fmt_hms(t, sizeof t, DI.rec ? (now - DI.t0) / 1000u : (uint32_t)media_time()); lv_label_set_text(DI.time, t);
}

/* ---------- radio Internet ---------- */
static struct { lv_obj_t *list, *st, *vol; char names[16][40], urls[16][160]; int n; uint32_t last; } RA;
static const char *const RDEF =
  "# Radios : une par ligne, Nom|adresse http (flux MP3, pas https)\n"
  "FIP|http://icecast.radiofrance.fr/fip-midfi.mp3\n"
  "France Inter|http://icecast.radiofrance.fr/franceinter-midfi.mp3\n"
  "France Info|http://icecast.radiofrance.fr/franceinfo-midfi.mp3\n"
  "Radio Swiss Jazz|http://stream.srg-ssr.ch/m/rsj/mp3_128\n"
  "Radio Swiss Classic|http://stream.srg-ssr.ch/m/rsc_de/mp3_128\n"
  "Radio Swiss Pop|http://stream.srg-ssr.ch/m/rsp/mp3_128\n";
static void ra_add(const char *l)
{
  const char *bar = strchr(l, '|'); if (!bar || l[0] == '#' || RA.n >= 16) return;
  size_t a = (size_t)(bar - l); if (a > 39) a = 39;
  memcpy(RA.names[RA.n], l, a); RA.names[RA.n][a] = 0;
  strncpy(RA.urls[RA.n], bar + 1, 159); RA.urls[RA.n][159] = 0;
  char *e = RA.urls[RA.n] + strlen(RA.urls[RA.n]); while (e > RA.urls[RA.n] && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
  RA.n++;
}
static void ra_ev(lv_event_t *e) { int i = (int)(intptr_t)lv_event_get_user_data(e); radio_play(RA.names[i], RA.urls[i]); media_volume((float)lv_slider_get_value(RA.vol)); }
static void ra_stop(lv_event_t *e) { (void)e; media_stop(); radio_stop(); }
static void ra_vol(lv_event_t *e) { media_volume((float)lv_slider_get_value((lv_obj_t *)lv_event_get_target(e))); }
static void radio_create(void)
{
  static FIL f; UINT bw; char line[220];
  memset(&RA, 0, sizeof RA);
  if (fsready("0:")) {
    FILINFO fi;
    if (f_stat("0:/radios.txt", &fi) != FR_OK && f_open(&f, "0:/radios.txt", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) { f_write(&f, RDEF, (UINT)strlen(RDEF), &bw); f_close(&f); }
    if (f_open(&f, "0:/radios.txt", FA_READ) == FR_OK) { while (f_gets(line, sizeof line, &f)) ra_add(line); f_close(&f); }
  }
  if (!RA.n) { const char *p = RDEF; while (*p) { const char *nl = strchr(p, '\n'); size_t k = nl ? (size_t)(nl - p) : strlen(p); if (k < sizeof line) { memcpy(line, p, k); line[k] = 0; ra_add(line); } p += k + (nl ? 1 : 0); } }
  RA.list = lv_list_create(root); lv_obj_set_pos(RA.list, 4, 4); lv_obj_set_size(RA.list, AW - 8, AH - 72);
  lv_obj_set_style_bg_color(RA.list, lv_color_hex(0x1B1F27), 0); lv_obj_set_style_border_width(RA.list, 0, 0);
  for (int i = 0; i < RA.n; i++) { lv_obj_t *b = lv_list_add_button(RA.list, LV_SYMBOL_AUDIO, RA.names[i]); lv_obj_add_event_cb(b, ra_ev, LV_EVENT_CLICKED, (void *)(intptr_t)i); }
  RA.st = lbl(root, "Choisis une radio (liste : 0:/radios.txt)", 6, AH - 64, &lv_font_montserrat_14, 0xFFD54F); lv_obj_set_width(RA.st, AW - 12);
  lv_label_set_long_mode(RA.st, LV_LABEL_LONG_DOT);
  btn(root, LV_SYMBOL_STOP " Stop", 4, AH - 42, 110, 38, ra_stop, 0, 0xB71C1C);
  lbl(root, LV_SYMBOL_VOLUME_MAX, 124, AH - 32, &lv_font_montserrat_20, 0x9AA0AE);
  RA.vol = lv_slider_create(root); lv_obj_set_pos(RA.vol, 156, AH - 28); lv_obj_set_size(RA.vol, AW - 176, 10);
  lv_slider_set_range(RA.vol, 0, 100); lv_slider_set_value(RA.vol, 70, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(RA.vol, ACC, LV_PART_INDICATOR); lv_obj_add_event_cb(RA.vol, ra_vol, LV_EVENT_VALUE_CHANGED, NULL);
}
static void radio_poll(void)
{
  uint32_t now = HAL_GetTick(); if (now - RA.last < 300) return; RA.last = now;
  const char *s = radio_status(); if (s[0] && strcmp(lv_label_get_text(RA.st), s)) lv_label_set_text(RA.st, s);
}

/* ================================================================ OUTILS */
/* ---------- horloge, chronomètre, minuteur ---------- */
static struct { lv_obj_t *pg[3], *tab[3], *hm, *ss, *date, *cr, *crb, *laps, *mn, *mnb; int page; uint32_t cr_t0, cr_acc, mn_left_ms, mn_t0; int cr_run, mn_run, ring; } CL;
static const char *const JOURS[] = {"dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi"};
static const char *const MOIS[] = {"", "janvier", "fevrier", "mars", "avril", "mai", "juin", "juillet", "aout", "septembre", "octobre", "novembre", "decembre"};
static void cl_page(int p)
{
  CL.page = p;
  for (int i = 0; i < 3; i++) { if (i == p) lv_obj_remove_flag(CL.pg[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(CL.pg[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(CL.tab[i], lv_color_hex(i == p ? ACC_HEX : 0x37474F), 0); }
}
static void cl_tab(lv_event_t *e) { cl_page((int)(intptr_t)lv_event_get_user_data(e)); }
static uint32_t cr_ms(void) { return CL.cr_acc + (CL.cr_run ? HAL_GetTick() - CL.cr_t0 : 0); }
static void cr_go(lv_event_t *e) { (void)e; if (CL.cr_run) { CL.cr_acc = cr_ms(); CL.cr_run = 0; btn_text(CL.crb, "Demarrer"); } else { CL.cr_t0 = HAL_GetTick(); CL.cr_run = 1; btn_text(CL.crb, "Arreter"); } }
static void cr_lap(lv_event_t *e)
{
  (void)e; char t[24]; uint32_t m = cr_ms(); snprintf(t, sizeof t, "%lu:%02lu.%lu", (unsigned long)(m / 60000), (unsigned long)(m / 1000 % 60), (unsigned long)(m / 100 % 10));
  const char *old = lv_label_get_text(CL.laps); char nt[200]; snprintf(nt, sizeof nt, "%s%s%s", t, old[0] ? "\n" : "", old);
  nt[160] = 0; lv_label_set_text(CL.laps, nt);
}
static void cr_raz(lv_event_t *e) { (void)e; CL.cr_run = 0; CL.cr_acc = 0; btn_text(CL.crb, "Demarrer"); lv_label_set_text(CL.laps, ""); }
static void mn_add(lv_event_t *e) { int d = (int)(intptr_t)lv_event_get_user_data(e); int32_t v = (int32_t)CL.mn_left_ms + d * 1000; if (v < 0) v = 0; if (v > 5940000) v = 5940000; CL.mn_left_ms = (uint32_t)v; CL.mn_t0 = HAL_GetTick(); }
static void mn_go(lv_event_t *e) { (void)e; CL.ring = 0; if (CL.mn_run) { CL.mn_run = 0; btn_text(CL.mnb, "Demarrer"); } else if (CL.mn_left_ms) { CL.mn_run = 1; CL.mn_t0 = HAL_GetTick(); btn_text(CL.mnb, "Pause"); } }
static void horloge_create(void)
{
  memset(&CL, 0, sizeof CL);
  static const char *const T[3] = {"Horloge", "Chrono", "Minuteur"};
  for (int i = 0; i < 3; i++) {
    CL.tab[i] = btn(root, T[i], 6 + i * 122, 4, 116, 36, cl_tab, i, 0x37474F);
    CL.pg[i] = lv_obj_create(root); lv_obj_set_pos(CL.pg[i], 0, 44); lv_obj_set_size(CL.pg[i], AW, AH - 44);
    lv_obj_set_style_bg_opa(CL.pg[i], 0, 0); lv_obj_set_style_border_width(CL.pg[i], 0, 0); lv_obj_set_style_pad_all(CL.pg[i], 0, 0);
    lv_obj_remove_flag(CL.pg[i], LV_OBJ_FLAG_SCROLLABLE);
  }
  CL.hm = big(lbl(CL.pg[0], "--:--", 40, 20, &lv_font_montserrat_28, 0xFFFFFF), 448);
  big(CL.hm, 640);
  CL.ss = lbl(CL.pg[0], "", 226, 76, &lv_font_montserrat_28, ACC_HEX);
  CL.date = lbl(CL.pg[0], "", 40, 120, &lv_font_montserrat_20, 0xCFD8DC); lv_obj_set_width(CL.date, AW - 60);
  CL.cr = big(lbl(CL.pg[1], "0:00.0", 20, 6, &lv_font_montserrat_28, 0xFFFFFF), 448);
  CL.crb = btn(CL.pg[1], "Demarrer", 20, 76, 130, 48, cr_go, 0, ACC_HEX);
  btn(CL.pg[1], "Tour", 158, 76, 90, 48, cr_lap, 0, 0x455A64);
  btn(CL.pg[1], "RAZ", 256, 76, 80, 48, cr_raz, 0, 0x455A64);
  CL.laps = lbl(CL.pg[1], "", 350, 6, &lv_font_montserrat_14, 0x9AA0AE);
  CL.mn = big(lbl(CL.pg[2], "0:00", 20, 6, &lv_font_montserrat_28, 0xFFFFFF), 448);
  static const int D[5] = {600, 60, 10, -10, -60}; static const char *const DT[5] = {"+10 min", "+1 min", "+10 s", "-10 s", "-1 min"};
  for (int i = 0; i < 5; i++) btn(CL.pg[2], DT[i], 20 + i * 90, 76, 84, 40, mn_add, D[i], 0x455A64);
  CL.mnb = btn(CL.pg[2], "Demarrer", 20, 124, 160, 48, mn_go, 0, ACC_HEX);
  cl_page(0);
}
static void horloge_poll(void)
{
  static uint32_t tl, tr; uint32_t now = HAL_GetTick(); char t[64];
  if (CL.mn_run) {
    uint32_t el = now - CL.mn_t0; CL.mn_t0 = now;
    if (el >= CL.mn_left_ms) { CL.mn_left_ms = 0; CL.mn_run = 0; CL.ring = 12; btn_text(CL.mnb, "Demarrer"); cl_page(2); } else CL.mn_left_ms -= el;
  }
  if (CL.ring && now - tr > 500) { tr = now; beep(CL.ring & 1 ? 880 : 1175, 250); CL.ring--; }
  if (now - tl < 100) return; tl = now;
  if (clock_valid()) {
    clock_tm_t c; clock_local(&c);
    snprintf(t, sizeof t, "%02d:%02d", c.hour, c.min); lv_label_set_text(CL.hm, t);
    snprintf(t, sizeof t, "%02d", c.sec); lv_label_set_text(CL.ss, t);
    snprintf(t, sizeof t, "%s %d %s %d", JOURS[c.wday], c.day, MOIS[c.mon], c.year); lv_label_set_text(CL.date, t);
  } else lv_label_set_text(CL.date, "Heure inconnue : brancher l'Ethernet (heure Internet) ou connecter le studio");
  uint32_t m = cr_ms(); snprintf(t, sizeof t, "%lu:%02lu.%lu", (unsigned long)(m / 60000), (unsigned long)(m / 1000 % 60), (unsigned long)(m / 100 % 10)); lv_label_set_text(CL.cr, t);
  uint32_t s = (CL.mn_left_ms + 999) / 1000; snprintf(t, sizeof t, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60)); lv_label_set_text(CL.mn, t);
}

/* ---------- dessin ---------- */
static struct { uint16_t col; int size, lx, ly, down; lv_obj_t *info; } DE;
static const uint32_t PAL[8] = {0x000000, 0xFFFFFF, 0xE53935, 0xFB8C00, 0xFDD835, 0x43A047, 0x1E88E5, 0x8E24AA};
static void de_line(int x0, int y0, int x1, int y1)
{
  int dx = abs(x1 - x0), dy = abs(y1 - y0), n = dx > dy ? dx : dy; if (!n) n = 1;
  for (int i = 0; i <= n; i++) disc(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, DE.size, DE.col);
}
static void de_ev(lv_event_t *e)
{
  lv_event_code_t c = lv_event_get_code(e); lv_point_t p; lv_area_t a;
  lv_indev_get_point(lv_indev_active(), &p); lv_obj_get_coords(cv, &a);
  int x = p.x - a.x1, y = p.y - a.y1;
  if (c == LV_EVENT_PRESSED) { DE.down = 1; DE.lx = x; DE.ly = y; disc(x, y, DE.size, DE.col); }
  else if (c == LV_EVENT_PRESSING && DE.down) { de_line(DE.lx, DE.ly, x, y); DE.lx = x; DE.ly = y; }
  else if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) DE.down = 0;
  if (c == LV_EVENT_PRESSED || c == LV_EVENT_PRESSING) lv_obj_invalidate(cv);
}
static void de_col(lv_event_t *e) { DE.col = c565(PAL[(int)(intptr_t)lv_event_get_user_data(e)]); }
static void de_size(lv_event_t *e) { DE.size = DE.size == 2 ? 5 : DE.size == 5 ? 10 : 2; char t[12]; snprintf(t, sizeof t, "Taille %d", DE.size); btn_text((lv_obj_t *)lv_event_get_target(e), t); }
static void de_clear(lv_event_t *e) { (void)e; fill(0, 0, CW, CH, 0xFFFF); lv_obj_invalidate(cv); }
static void de_save(lv_event_t *e)
{
  (void)e; static FIL f; UINT bw; char p[48]; FILINFO fi;
  if (!fsready("0:")) { lv_label_set_text(DE.info, "Pas de microSD"); return; }
  mkdirs("0:/Dessins");
  for (int i = 1; i < 1000; i++) { snprintf(p, sizeof p, "0:/Dessins/DESS_%03d.bmp", i); if (f_stat(p, &fi) != FR_OK) break; }
  if (f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { lv_label_set_text(DE.info, "Ecriture impossible"); return; }
  uint32_t row = ((uint32_t)CW * 3u + 3u) & ~3u, sz = 54u + row * (uint32_t)CH; uint8_t h[54] = {'B', 'M'};
  memcpy(h + 2, &sz, 4); uint32_t v = 54; memcpy(h + 10, &v, 4); v = 40; memcpy(h + 14, &v, 4);
  int32_t w = CW, hh = CH; memcpy(h + 18, &w, 4); memcpy(h + 22, &hh, 4); h[26] = 1; h[28] = 24;
  f_write(&f, h, 54, &bw);
  static uint8_t line[480 * 3 + 4];
  for (int y = CH - 1; y >= 0; y--) {
    for (int x = 0; x < CW; x++) { uint16_t c = CBUF[y * CW + x]; line[x * 3] = (uint8_t)((c & 31) << 3); line[x * 3 + 1] = (uint8_t)(((c >> 5) & 63) << 2); line[x * 3 + 2] = (uint8_t)((c >> 11) << 3); }
    memset(line + CW * 3, 0, row - (uint32_t)CW * 3u); f_write(&f, line, row, &bw);
  }
  f_close(&f); lv_label_set_text(DE.info, strrchr(p, '/') + 1);
}
static void dessin_create(void)
{
  memset(&DE, 0, sizeof DE); DE.col = 0; DE.size = 5;
  CW = AW; CH = AH - 44; mk_canvas(0, 0, CW, CH, 0xFFFFFF);
  lv_obj_add_flag(cv, LV_OBJ_FLAG_CLICKABLE); lv_obj_remove_flag(cv, LV_OBJ_FLAG_SCROLL_CHAIN | LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(cv, de_ev, LV_EVENT_ALL, NULL);
  for (int i = 0; i < 8; i++) { lv_obj_t *b = btn(root, "", 2 + i * 30, AH - 40, 26, 36, de_col, i, PAL[i]); lv_obj_set_style_border_width(b, 1, 0); lv_obj_set_style_border_color(b, lv_color_hex(0x888888), 0); }
  btn(root, "Taille 5", 246, AH - 40, 76, 36, de_size, 0, 0x455A64);
  btn(root, "Effacer", 326, AH - 40, 70, 36, de_clear, 0, 0x455A64);
  btn(root, LV_SYMBOL_SAVE, 400, AH - 40, 44, 36, de_save, 0, ACC_HEX);
  DE.info = lbl(root, "", 6, 4, &lv_font_montserrat_14, 0x546E7A);
}

/* ================================================================ JEUX */
/* ---------- snake ---------- */
#define SN_C 16
static struct { int gw, gh, len, dir, ndir, fx, fy, score, best, over; uint8_t x[600], y[600]; uint32_t t, step; int px, py; lv_obj_t *sc; } SN;
static void sn_food(void) { do { SN.fx = rand() % SN.gw; SN.fy = rand() % SN.gh; int ok = 1; for (int i = 0; i < SN.len; i++) if (SN.x[i] == SN.fx && SN.y[i] == SN.fy) ok = 0; if (ok) break; } while (1); }
static void sn_new(void) { SN.len = 4; SN.dir = SN.ndir = 0; SN.score = 0; SN.over = 0; SN.step = 160; for (int i = 0; i < 4; i++) { SN.x[i] = (uint8_t)(SN.gw / 2 - i); SN.y[i] = (uint8_t)(SN.gh / 2); } sn_food(); }
static void sn_draw(void)
{
  fill(0, 0, CW, CH, c565(0x0E1A10));
  fill(SN.fx * SN_C + 3, SN.fy * SN_C + 3, SN_C - 6, SN_C - 6, c565(0xFF5252));
  for (int i = SN.len - 1; i >= 0; i--) fill(SN.x[i] * SN_C + 1, SN.y[i] * SN_C + 1, SN_C - 2, SN_C - 2, c565(i ? 0x66BB6A : 0xC6FF00));
  lv_obj_invalidate(cv);
  char t[64]; snprintf(t, sizeof t, SN.over ? "Perdu ! Score %d  (record %d)  -  touche pour rejouer" : "Score %d   record %d   -   glisser le doigt pour tourner", SN.score, SN.best); lv_label_set_text(SN.sc, t);
}
static void sn_ev(lv_event_t *e)
{
  lv_event_code_t c = lv_event_get_code(e); lv_point_t p; lv_indev_get_point(lv_indev_active(), &p);
  if (c == LV_EVENT_PRESSED) { SN.px = p.x; SN.py = p.y; if (SN.over) { sn_new(); sn_draw(); } }
  else if (c == LV_EVENT_PRESSING || c == LV_EVENT_RELEASED) {
    int dx = p.x - SN.px, dy = p.y - SN.py;
    if (abs(dx) > 20 || abs(dy) > 20) {
      int d = abs(dx) > abs(dy) ? (dx > 0 ? 0 : 2) : (dy > 0 ? 1 : 3);
      if ((d + 2) % 4 != SN.dir) SN.ndir = d;
      SN.px = p.x; SN.py = p.y;
    }
  }
}
static void snake_create(void)
{
  memset(&SN, 0, sizeof SN);
  CW = AW; CH = AH - 24; CH -= CH % SN_C; SN.gw = CW / SN_C; SN.gh = CH / SN_C;
  mk_canvas(0, 0, CW, CH, 0); lv_obj_add_flag(cv, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(cv, sn_ev, LV_EVENT_ALL, NULL);
  SN.sc = lbl(root, "", 6, CH + 4, &lv_font_montserrat_14, 0xFFFFFF);
  srand(HAL_GetTick()); sn_new(); sn_draw();
}
static void snake_poll(void)
{
  uint32_t now = HAL_GetTick(); if (SN.over || now - SN.t < SN.step) return; SN.t = now;
  SN.dir = SN.ndir;
  int nx = SN.x[0] + (SN.dir == 0) - (SN.dir == 2), ny = SN.y[0] + (SN.dir == 1) - (SN.dir == 3);
  int dead = nx < 0 || ny < 0 || nx >= SN.gw || ny >= SN.gh;
  for (int i = 0; i < SN.len - 1 && !dead; i++) if (SN.x[i] == nx && SN.y[i] == ny) dead = 1;
  if (dead) { SN.over = 1; if (SN.score > SN.best) SN.best = SN.score; beep(220, 400); sn_draw(); return; }
  int eat = nx == SN.fx && ny == SN.fy;
  if (eat && SN.len < 599) SN.len++;
  for (int i = SN.len - 1; i > 0; i--) { SN.x[i] = SN.x[i - 1]; SN.y[i] = SN.y[i - 1]; }
  SN.x[0] = (uint8_t)nx; SN.y[0] = (uint8_t)ny;
  if (eat) { SN.score += 10; if (SN.step > 70) SN.step -= 5; beep(1046, 60); sn_food(); }
  sn_draw();
}

/* ---------- morpion ---------- */
static struct { int b[9], turn, over, sx, so, sd; lv_obj_t *c[9], *st; } MO;
static const int LINES[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};
static int mo_win(const int *b) { for (int i = 0; i < 8; i++) { int a = b[LINES[i][0]]; if (a && a == b[LINES[i][1]] && a == b[LINES[i][2]]) return a; } for (int i = 0; i < 9; i++) if (!b[i]) return 0; return 3; }
static int mo_mm(int *b, int pl, int depth)
{
  int w = mo_win(b); if (w == 2) return 10 - depth; if (w == 1) return depth - 10; if (w == 3) return 0;
  int best = pl == 2 ? -100 : 100;
  for (int i = 0; i < 9; i++) if (!b[i]) { b[i] = pl; int s = mo_mm(b, 3 - pl, depth + 1); b[i] = 0; if (pl == 2 ? s > best : s < best) best = s; }
  return best;
}
static void mo_show(void)
{
  for (int i = 0; i < 9; i++) btn_text(MO.c[i], MO.b[i] == 1 ? "X" : MO.b[i] == 2 ? "O" : "");
  int w = mo_win(MO.b); char t[96];
  if (w) { MO.over = 1; if (w == 1) MO.sx++; else if (w == 2) MO.so++; else MO.sd++; }
  snprintf(t, sizeof t, "%s\n\nVous (X) %d\nCarte (O) %d\nNuls %d", w == 1 ? "Gagne !" : w == 2 ? "La carte gagne" : w == 3 ? "Match nul" : "A vous de jouer", MO.sx, MO.so, MO.sd);
  lv_label_set_text(MO.st, t);
}
static void mo_cpu(void)
{
  int best = -100, mv = -1, opt[9], no = 0;
  for (int i = 0; i < 9; i++) if (!MO.b[i]) { opt[no++] = i; MO.b[i] = 2; int s = mo_mm(MO.b, 1, 1); MO.b[i] = 0; if (s > best) { best = s; mv = i; } }
  if (no && (rand() % 100) < 20) mv = opt[rand() % no];          /* 20 % d'erreurs : la carte reste battable */
  if (mv >= 0) MO.b[mv] = 2;
}
static void mo_ev(lv_event_t *e)
{
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (MO.over || MO.b[i]) return;
  MO.b[i] = 1; beep(660, 50);
  if (!mo_win(MO.b)) mo_cpu();
  mo_show();
}
static void mo_new(lv_event_t *e) { (void)e; memset(MO.b, 0, sizeof MO.b); MO.over = 0; MO.turn ^= 1; if (MO.turn) MO.b[4 + 0 * (rand() % 2)] = 2; mo_show(); }
static void morpion_create(void)
{
  memset(&MO, 0, sizeof MO);
  int s = (AH - 8) / 3;
  for (int i = 0; i < 9; i++) { MO.c[i] = btn(root, "", 6 + (i % 3) * s, 4 + (i / 3) * s, s - 6, s - 6, mo_ev, i, 0x263238); lv_obj_set_style_text_font(lv_obj_get_child(MO.c[i], 0), &lv_font_montserrat_28, 0); }
  MO.st = lbl(root, "", 3 * s + 20, 10, &lv_font_montserrat_20, 0xFFFFFF);
  btn(root, "Nouvelle partie", 3 * s + 20, AH - 52, AW - 3 * s - 30, 44, mo_new, 0, ACC_HEX);
  srand(HAL_GetTick()); mo_show();
}

/* ---------- casse-briques ---------- */
#define BR_C 8
#define BR_R 5
static struct { float bx, by, vx, vy; int px, pw, lives, score, alive, run; uint8_t br[BR_R][BR_C]; uint32_t t; lv_obj_t *sc; } BR;
static void br_reset_ball(void) { BR.bx = (float)CW / 2; BR.by = (float)CH - 40; BR.vx = 2.2f; BR.vy = -2.6f; BR.run = 0; }
static void br_new(void) { memset(BR.br, 1, sizeof BR.br); BR.alive = BR_R * BR_C; BR.lives = 3; BR.score = 0; BR.pw = 70; BR.px = CW / 2 - 35; br_reset_ball(); }
static void br_draw(void)
{
  static const uint32_t RC[BR_R] = {0xEF5350, 0xFFA726, 0xFFEE58, 0x66BB6A, 0x42A5F5};
  int bw = CW / BR_C;
  fill(0, 0, CW, CH, c565(0x0B0F1A));
  for (int r = 0; r < BR_R; r++) for (int c = 0; c < BR_C; c++) if (BR.br[r][c]) fill(c * bw + 2, 30 + r * 16, bw - 4, 12, c565(RC[r]));
  fill(BR.px, CH - 14, BR.pw, 8, c565(0xECEFF1));
  disc((int)BR.bx, (int)BR.by, 5, c565(0xFFFFFF));
  lv_obj_invalidate(cv);
}
static void br_ev(lv_event_t *e)
{
  lv_point_t p; lv_area_t a; lv_indev_get_point(lv_indev_active(), &p); lv_obj_get_coords(cv, &a);
  BR.px = p.x - a.x1 - BR.pw / 2; if (BR.px < 0) BR.px = 0; if (BR.px > CW - BR.pw) BR.px = CW - BR.pw;
  if (lv_event_get_code(e) == LV_EVENT_PRESSED) { if (BR.lives <= 0 || !BR.alive) br_new(); BR.run = 1; }
}
static void briques_create(void)
{
  memset(&BR, 0, sizeof BR);
  CW = AW; CH = AH - 22; mk_canvas(0, 0, CW, CH, 0);
  lv_obj_add_flag(cv, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(cv, br_ev, LV_EVENT_PRESSED, NULL); lv_obj_add_event_cb(cv, br_ev, LV_EVENT_PRESSING, NULL);
  BR.sc = lbl(root, "", 6, CH + 3, &lv_font_montserrat_14, 0xFFFFFF);
  br_new(); br_draw();
}
static void briques_poll(void)
{
  uint32_t now = HAL_GetTick(); if (now - BR.t < 16) return; BR.t = now;
  char t[80];
  snprintf(t, sizeof t, BR.lives <= 0 ? "Perdu - score %d - touche pour rejouer" : !BR.alive ? "Gagne ! score %d - touche pour rejouer" : "Score %d   vies %d   -   deplacer la raquette au doigt", BR.score, BR.lives);
  if (strcmp(lv_label_get_text(BR.sc), t)) lv_label_set_text(BR.sc, t);
  if (!BR.run || BR.lives <= 0 || !BR.alive) { br_draw(); return; }
  for (int k = 0; k < 2; k++) {
    BR.bx += BR.vx; BR.by += BR.vy;
    if (BR.bx < 5) { BR.bx = 5; BR.vx = -BR.vx; } if (BR.bx > CW - 6) { BR.bx = (float)CW - 6; BR.vx = -BR.vx; }
    if (BR.by < 5) { BR.by = 5; BR.vy = -BR.vy; }
    if (BR.vy > 0 && BR.by >= CH - 19 && BR.by <= CH - 8 && BR.bx >= BR.px - 4 && BR.bx <= BR.px + BR.pw + 4) {
      float h = (BR.bx - (BR.px + BR.pw / 2.0f)) / (BR.pw / 2.0f);
      BR.vx = 3.2f * h; BR.vy = -fabsf(BR.vy); if (BR.vy > -2.4f) BR.vy = -2.4f; beep(523, 30);
    }
    if (BR.by > CH) { BR.lives--; beep(196, 300); br_reset_ball(); break; }
    int bw = CW / BR_C, c = (int)BR.bx / bw, r = ((int)BR.by - 30) / 16;
    if (r >= 0 && r < BR_R && c >= 0 && c < BR_C && BR.br[r][c]) { BR.br[r][c] = 0; BR.alive--; BR.score += 10 * (BR_R - r); BR.vy = -BR.vy; beep(880 + 110 * (BR_R - r), 40); if (!BR.alive) beep(1568, 400); }
  }
  br_draw();
}

/* ================================================================ COPROCESSEUR ESP32 */
/* choix du mode de l'ESP32 (OBD WiFi / Bluetooth / BLE, Internet) et recherches WiFi / Bluetooth */
static struct { lv_obj_t *st, *list; int gen; uint32_t last; } EP;
static const char *const EP_CMD[] = {"MODE OBDWIFI", "MODE OBDBT", "MODE OBDBLE", "MODE NET", "MODE OFF", "SCAN WIFI", "SCAN BT", "SCAN BLE", "SAVE", "STATUS"};
static void ep_ev(lv_event_t *e)
{
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  esp_send(EP_CMD[i]);
  if (i >= 5 && i <= 7) { lv_obj_clean(EP.list); lv_list_add_text(EP.list, i == 5 ? "Recherche des reseaux WiFi..." : "Recherche Bluetooth (8 s)..."); }
}
static void ep_fill(void)
{
  lv_obj_clean(EP.list);
  int n = esp_count(), shown = 0, from = 0;
  for (int i = n - 1; i >= 0; i--) if (!strncmp(esp_hist(i), "SCAN ", 5) && strncmp(esp_hist(i), "SCAN  ", 6) && strncmp(esp_hist(i), "SCAN FIN", 8)) { from = i; break; }
  for (int i = from; i < n && shown < 40; i++) {
    const char *l = esp_hist(i);
    lv_obj_t *b = lv_list_add_button(EP.list, !strncmp(l, "SCAN  ", 6) ? (strstr(l, "<- OBD") ? LV_SYMBOL_OK : LV_SYMBOL_WIFI) : LV_SYMBOL_RIGHT, !strncmp(l, "SCAN  ", 6) ? l + 6 : l);
    lv_obj_set_style_text_font(b, &lv_font_montserrat_14, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x1B1F27), 0); lv_obj_set_style_text_color(b, lv_color_hex(strstr(l, "<- OBD") ? 0x9CCC65 : 0xE0E0E0), 0);
    lv_obj_set_style_pad_ver(b, 4, 0);
    shown++;
  }
  if (!shown) lv_list_add_text(EP.list, "Rien recu de l'ESP32 (programme esp32_coproc, cable USB sur CN13)");
  /* dernière ligne visible : mise en page d'abord, puis défilement jusqu'à elle (pas de coordonnée « infinie ») */
  lv_obj_update_layout(EP.list);
  uint32_t nc = lv_obj_get_child_count(EP.list);
  if (nc) lv_obj_scroll_to_view(lv_obj_get_child(EP.list, (int32_t)nc - 1), LV_ANIM_OFF);
}
static void esp32_create(void)
{
  char b[64];
  memset(&EP, 0, sizeof EP); EP.gen = -1;
  static const char *const T[] = {"OBD WiFi", "OBD BT", "OBD BLE", "Internet", "Arret", "Scan WiFi", "Scan BT", "Scan BLE", "Garder", "Etat"};
  for (int i = 0; i < 5; i++) btn(root, T[i], 4 + i * 95, 4, 91, 38, ep_ev, i, i == 4 ? 0x455A64 : ACC_HEX);
  for (int i = 5; i < 10; i++) btn(root, T[i], 4 + (i - 5) * 95, 46, 91, 34, ep_ev, i, i == 8 ? 0x2E7D32 : 0x37474F);
  EP.st = lbl(root, "", 6, 84, &lv_font_montserrat_14, 0xFFD54F); lv_obj_set_width(EP.st, AW - 12);
  lv_label_set_long_mode(EP.st, LV_LABEL_LONG_DOT);
  EP.list = lv_list_create(root); lv_obj_set_pos(EP.list, 4, 104); lv_obj_set_size(EP.list, AW - 8, AH - 108);
  lv_obj_set_style_bg_color(EP.list, lv_color_hex(0x1B1F27), 0); lv_obj_set_style_border_width(EP.list, 0, 0);
  if (param_s("net", b, sizeof b, "")[0]) { char c[80]; snprintf(c, sizeof c, "NET %s", b); esp_send(c); }   /* « esp32 net=MaBox|motdepasse » */
  esp_send("STATUS");
}
static void esp32_poll(void)
{
  uint32_t now = HAL_GetTick(); if (now - EP.last < 1000) return; EP.last = now;   /* liste reconstruite au plus 1 fois/s */
  if (EP.gen != esp_gen()) {
    EP.gen = esp_gen(); ep_fill();
    int n = esp_count(); const char *l = n ? esp_hist(n - 1) : "";
    char t[120]; snprintf(t, sizeof t, "Mode : %s   %s", esp_mode(), !strncmp(l, "SCAN", 4) ? "" : l); lv_label_set_text(EP.st, t);
  }
}

/* ================================================================ GEO (Cercle et triangles, geo.c) */
static void geo_app_create(void) { geo_tab(0); geo_create(root, AW, AH, CBUF); }
/* un onglet seul, sans menu des onglets (n'importe quelle taille : élément d'écran « Application ») */
#define GEO1(n, t) static void n(void) { geo_tab(t); geo_create(root, AW, AH, CBUF); }
GEO1(geo_c, 'c') GEO1(geo_t, 't') GEO1(geo_g, 'g') GEO1(geo_h, 'h') GEO1(geo_f, 'f')
GEO1(geo_i, 'i') GEO1(geo_p, 'p') GEO1(geo_e, 'e') GEO1(geo_n, 'n') GEO1(geo_b, 'b')

/* ================================================================ cadre */
typedef struct { const char *name; void (*create)(void); void (*poll)(void); } app_t;
static const app_t APPS[] = {
  {"chrono", chrono_create, chrono_poll}, {"conso", conso_create, conso_poll}, {"trajets", trajets_create, trajets_poll},
  {"photos", photos_create, photos_poll}, {"dicta", dicta_create, dicta_poll}, {"radio", radio_create, radio_poll},
  {"horloge", horloge_create, horloge_poll}, {"dessin", dessin_create, NULL},
  {"snake", snake_create, snake_poll}, {"morpion", morpion_create, NULL}, {"briques", briques_create, briques_poll},
  {"esp32", esp32_create, esp32_poll}, {"geo", geo_app_create, geo_poll},
  {"cercle", geo_c, geo_poll}, {"triangle", geo_t, geo_poll}, {"trigo", geo_g, geo_poll}, {"theoremes", geo_h, geo_poll},
  {"courbes", geo_f, geo_poll}, {"integrale", geo_i, geo_poll}, {"piston", geo_p, geo_poll}, {"elec", geo_e, geo_poll},
  {"forces", geo_n, geo_poll}, {"probas", geo_b, geo_poll},
};

lv_obj_t *app_create(lv_obj_t *scr, int x, int y, int w, int h, const char *name, uint32_t col, int param)
{
  app_reset();
  char nm[16] = {0}; size_t k = 0; while (name[k] && name[k] != ' ' && name[k] != ';' && k < 15) { nm[k] = (char)(name[k] | 32); k++; }
  strncpy(ATXT, name, sizeof ATXT - 1); ATXT[sizeof ATXT - 1] = 0;
  root = lv_obj_create(scr);
  lv_obj_set_pos(root, x, y); lv_obj_set_size(root, w, h);
  lv_obj_set_style_bg_color(root, lv_color_hex(0x12151B), 0); lv_obj_set_style_border_width(root, 0, 0);
  lv_obj_set_style_radius(root, 0, 0); lv_obj_set_style_pad_all(root, 0, 0);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
  AW = w; AH = h; PARAM = param; ACC_HEX = col; ACC = lv_color_hex(col);
  for (unsigned i = 0; i < sizeof APPS / sizeof APPS[0]; i++)
    if (!strcmp(nm, APPS[i].name)) { app = (int)i; APPS[i].create(); return root; }
  char t[64]; snprintf(t, sizeof t, "Application inconnue : %s", nm); lbl(root, t, 10, 10, &lv_font_montserrat_20, 0xFF7043);
  return root;
}

void app_reset(void)
{
  if (app == 4 && DI.rec) di_do_toggle();                    /* dictaphone : termine le fichier */
  if (app >= 0 && APPS[app].poll == geo_poll) geo_leave();   /* geo : sauvegarde 0:/geo.cfg */
  app = -1; root = cv = NULL;
}

void app_poll(void)
{
  if (beep_off && (int32_t)(HAL_GetTick() - beep_off) >= 0) { beep_off = 0; audio_voice(3, 440, 0, 0); }
  trip_poll();
  if (app >= 0 && APPS[app].poll) APPS[app].poll();
}
