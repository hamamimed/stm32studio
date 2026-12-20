/* interp.c — STM32 Studio : réception, stockage et exécution des programmes du studio
 *
 * Protocole (texte, lignes terminées par \n) — PC -> carte :
 *   @P BEGIN                 début d'un programme
 *   C|cycle_ms|couleur_fond
 *   W|idx|type|x|y|w|h|couleur|police|min|max|valeur|coche|texte
 *   B|id|TYPE|src0,src1,..|n0|n1|n2|n3|s1|s2      (src = "id.k" ou "=valeur", ordre déjà trié)
 *   @P END somme             somme = somme des octets des lignes (avec \n) modulo 65536
 *   @S id valeur             modifie une constante en direct
 *   @R / @X                  marche / arrêt de la logique
 *   @E                       efface le programme en flash
 *   @?                       informations (+ ligne @NET avec l'adresse IP)
 *   @IP a.b.c.d [masque] [gw] adresse IP fixe (sinon DHCP)
 *   @AC 1|0 [gain]           capture micros vers le studio (trames binaires 'A')
 *   @MP3 chemin / @VID chemin / @STOP   lecture d'un MP3 ou d'une vidéo .svid
 *   @LOAD chemin             charge et lance un programme enregistré (.stp) sans toucher à la flash interne
 *   @SHOT                    capture de l'écran affiché -> 0:/shot.bmp (480x272, 16 bits)
 *   @TAP x y [ms] / @DRAG x0 y0 x1 y1 [ms]   toucher simulé (essais)
 *   @PROG                    affiche le programme enregistré
 *   @F...                    explorateur microSD (voir sdfs.c)
 *   @F4 <ligne>              ligne brute vers le coprocesseur STM32F4DISCOVERY (CN13), réponses « @I F4 : … »
 *   @F4PCM [fichier.wav]     joue un WAV 16 bits (mono/stéréo, 8 à 48 kHz) sur le casque de la F4 ; sans fichier : arrêt
 *   @F4AUDIO [1|0]           son du lecteur (MP3, radio, vidéo) sur le casque de la F4 (1) ou de la F746 (0)
 * Carte -> PC :
 *   @I ...  info   @OK ...  @ERR ...  @W ... avertissement
 *   @D id.k=v id.k=v ...     valeurs des sorties (debug live)
 *   tout autre texte : blocs "Écrire série" */
#include "main.h"
#include "lvgl.h"
#include "expr.h"
#include "geo_blk.h"
#include "geo.h"
#include "ff.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

#define PROG_MAX     65000u      /* texte du programme (prog/work : 64 Ko chacun en SDRAM) */
#define MAXB         400
#define MAXW         128
#define FLASH_PROG   0x080C0000u
#define PROG_MAGIC   0x31505453u   /* "STP1" */
#define DEBUG_MS     100u
#define DEBUG_PER    28

/* ---------------- types de blocs ---------------- */
#define TYPES(X) \
  X(CONST,0,1) X(USER_BTN,0,1) X(DIN,0,1) X(ADC,0,1) X(HMI_BTN,0,1) X(HMI_SLIDER,0,1) X(HMI_SWITCH,0,1) \
  X(AND,2,1) X(OR,2,1) X(XOR,2,1) X(NOT,1,1) X(SR,2,1) X(RTRIG,1,1) X(FTRIG,1,1) \
  X(TON,1,2) X(TOF,1,2) X(TP,1,2) X(CLOCK,1,1) X(CTU,2,2) X(CTD,2,2) \
  X(GT,2,1) X(LT,2,1) X(GE,2,1) X(EQ,2,1) X(ADD,2,1) X(SUB,2,1) X(MUL,2,1) X(DIV,2,1) \
  X(SCALE,1,1) X(LIMIT,1,1) X(SEL,3,1) \
  X(LD1,1,0) X(DOUT,1,0) X(HMI_LABEL,1,0) X(HMI_BAR,1,0) X(HMI_LED,1,0) \
  X(PRINT,2,0) X(SD_LOG,2,0) X(UDP_SEND,2,0) \
  X(MIC,0,2) X(TONE,2,0) X(BEEP,1,0) X(HMI_COLOR,1,0) \
  X(FORMULA,3,1) X(EVAL,2,1) X(PLOT,3,1) X(CHART_ADD,2,0) X(GEOF,3,2) X(GEO_READ,1,2) \
  X(MP3_PLAY,3,2) X(VIDEO_PLAY,2,2) \
  X(OBD,0,2) X(ODOMETER,1,2) X(GOTO_APP,1,0) \
  X(F4_LED,1,0) X(F4_BTN,0,1) X(F4_DOUT,1,0) X(F4_DIN,0,1) X(F4_ADC,0,1) X(F4_PWM,1,0) X(F4_SERVO,1,0) \
  X(F4_ACCEL,0,3) X(F4_MIC,0,1) X(F4_TONE,2,0) X(F4_CALC,3,2) X(F4_AUDIO,1,1) \
  X(F4_LCD,1,0) X(F4_LCD_TXT,1,0) X(F4_LCD_BAR,1,0) X(F4_LCD_BTN,0,1) X(F4_TOUCH,0,3) X(F4_GYRO,1,3)
#define X_ENUM(n,i,o) T_##n,
#define X_NAME(n,i,o) #n,
#define X_IN(n,i,o)   i,
#define X_OUT(n,i,o)  o,
enum { TYPES(X_ENUM) T_COUNT };
static const char *const TNAME[] = { TYPES(X_NAME) };
static const uint8_t TIN[] = { TYPES(X_IN) };
static const uint8_t TOUT[] = { TYPES(X_OUT) };

enum { W_LABEL, W_BUTTON, W_SLIDER, W_SWITCH, W_BAR, W_LED, W_RECT, W_CIRCLE, W_LINE, W_CHART, W_INPUT, W_MP3, W_GAUGE, W_LOG, W_APP, W_COUNT };
static const char *const WNAME[] = { "label", "button", "slider", "switch", "bar", "led", "rect", "circle", "line", "chart", "input", "mp3player", "gauge", "log", "app" };

typedef struct {
  uint16_t id;
  uint8_t type, voice;
  int16_t src[3]; uint8_t sp[3]; float cst[3];
  float n[4];
  char s1[64], s2[24];
  int8_t ex;                    /* formule compilée (pool), -1 = aucune */
  uint32_t t; int32_t cv; uint8_t a, p;
  float last;
  float out[3];                 /* 3 : accéléromètre de la F4 (x y z) */
} blk_t;

typedef struct {
  lv_obj_t *o; uint8_t type; float val; lv_point_precise_t pts[2];
  lv_chart_series_t *ser; lv_obj_t *l_top, *l_bot, *l_x; uint16_t npts; float ymin, ymax;   /* graphique */
  char unit[12];                                                                          /* jauge */
} wid_t;

static blk_t B[MAXB];  static int nb;
static wid_t Wd[MAXW]; static int nw;
static uint32_t cycle_ms = 10;
static int running;
/* gros tampons en SDRAM (après les 2 framebuffers), initialisée par port_init() */
#define prog ((char *)0xC0100000u)
#define work ((char *)0xC0110000u)
static uint32_t prog_len;
 static uint32_t up_len; static uint16_t up_sum;
static int uploading, up_overflow;
static char line[600]; static uint32_t ll;
static int adc_ready;
#define EXPR_POOL 16
static expr_t epool[EXPR_POOL]; static int nexpr;
static int player_active, app_active;
static void log_widgets(void);
static char load_path[64];                     /* programme à charger après le cycle en cours */

/* compteur kilométrique : mètres totaux dans un petit fichier texte (sauvé à chaque km) */
static void odo_save(const blk_t *b)
{
  static FIL f; UINT bw; char t[16]; int n = 0; int32_t v = b->cv; char r[12]; int k = 0;
  do { r[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 11);
  while (k) t[n++] = r[--k];
  t[n++] = '\n';
  char fn[64]; strcpy(fn, b->s1); fs_from_utf8(fn);
  if (!fs_ready(fn) || f_open(&f, fn, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
  f_write(&f, t, (UINT)n, &bw); f_close(&f);
}
static int32_t odo_load(const char *path, int32_t dflt)
{
  static FIL f; UINT br; char t[16] = {0}; char fn[64];
  strncpy(fn, path, sizeof fn - 1); fn[sizeof fn - 1] = 0; fs_from_utf8(fn);
  if (!path[0] || !fs_ready(fn) || f_open(&f, fn, FA_READ) != FR_OK) return dflt;
  f_read(&f, t, sizeof t - 1, &br); f_close(&f);
  return br ? (int32_t)atol(t) : dflt;
}
static lv_obj_t *kb;            /* clavier scientifique partagé par les champs de saisie */
static ADC_HandleTypeDef hadc3;

/* ---------------- utilitaires ---------------- */
static int s_fmt(char *b, float v, int dec)
{
  static const long p10[7] = {1, 10, 100, 1000, 10000, 100000, 1000000};
  int n = 0, k = 0; char t[12];
  if (dec < 0) dec = 0;
  if (dec > 6) dec = 6;
  if (v != v) { strcpy(b, "Erreur"); return 6; }
  if (isinf(v)) { strcpy(b, v > 0 ? "inf" : "-inf"); return (int)strlen(b); }
  if (v < 0) { b[n++] = '-'; v = -v; }
  if (v >= 1e9f) {                              /* notation scientifique d.ddde+NN */
    int ex = 0; while (v >= 10.0f) { v /= 10.0f; ex++; }
    n += s_fmt(b + n, v, 3); b[n++] = 'e'; b[n++] = '+';
    b[n++] = (char)('0' + ex / 10); b[n++] = (char)('0' + ex % 10); b[n] = 0; return n;
  }
  while (dec > 0 && v > 2000000000.0f / (float)p10[dec]) dec--;
  long m = (long)(v * (float)p10[dec] + 0.5f), ip = m / p10[dec], fp = m % p10[dec];
  do { t[k++] = (char)('0' + ip % 10); ip /= 10; } while (ip && k < 11);
  while (k) b[n++] = t[--k];
  if (dec) { b[n++] = '.'; for (int i = dec - 1; i >= 0; i--) { b[n + i] = (char)('0' + fp % 10); fp /= 10; } n += dec; }
  b[n] = 0;
  return n;
}
static void say(const char *a, const char *b)
{
  uart_puts(a); if (b) uart_puts(b); uart_puts("\r\n");
}
static void say_n(const char *a, int v, const char *b)
{
  char t[16]; s_fmt(t, (float)v, 0); uart_puts(a); uart_puts(t); if (b) uart_puts(b); uart_puts("\r\n");
}
static void copy_s(char *d, const char *s, size_t n) { strncpy(d, s ? s : "", n - 1); d[n - 1] = 0; }
static uint32_t hexcol(const char *s) { if (!s) return 0xFFFFFF; if (*s == '#') s++; return (uint32_t)strtoul(s, NULL, 16); }
static const lv_font_t *font_of(int f)
{
  if (f >= 28) return &lv_font_montserrat_28;
  if (f >= 20) return &lv_font_montserrat_20;
  return &lv_font_montserrat_14;
}

/* ---------------- GPIO / ADC ---------------- */
static GPIO_TypeDef *gport(int i) { return (GPIO_TypeDef *)(GPIOA_BASE + (uint32_t)i * 0x400u); }
static int pin_ok(int port, int pin) { return port >= 0 && port <= 10 && pin >= 0 && pin <= 15; }
static void gpio_cfg(int port, int pin, uint32_t mode, uint32_t pull)
{
  if (!pin_ok(port, pin)) return;
  GPIO_InitTypeDef g = {0};
  RCC->AHB1ENR |= (1u << port); (void)RCC->AHB1ENR;
  g.Pin = 1u << pin; g.Mode = mode; g.Pull = pull; g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(gport(port), &g);
}
static int gpio_rd(int port, int pin) { return pin_ok(port, pin) ? ((gport(port)->IDR >> pin) & 1u) : 0; }
static void gpio_wr(int port, int pin, int v) { if (pin_ok(port, pin)) gport(port)->BSRR = v ? (1u << pin) : (1u << (pin + 16)); }

static void adc_init(void)
{
  if (adc_ready) return;
  __HAL_RCC_ADC3_CLK_ENABLE();
  hadc3.Instance = ADC3;
  hadc3.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc3.Init.Resolution = ADC_RESOLUTION_12B;
  hadc3.Init.ScanConvMode = DISABLE;
  hadc3.Init.ContinuousConvMode = DISABLE;
  hadc3.Init.DiscontinuousConvMode = DISABLE;
  hadc3.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc3.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc3.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc3.Init.NbrOfConversion = 1;
  hadc3.Init.DMAContinuousRequests = DISABLE;
  hadc3.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  if (HAL_ADC_Init(&hadc3) == HAL_OK) adc_ready = 1;
}
static float adc_read(uint32_t ch)
{
  ADC_ChannelConfTypeDef c = {0}; float v = 0;
  if (!adc_ready) return 0;
  c.Channel = ch; c.Rank = ADC_REGULAR_RANK_1; c.SamplingTime = ADC_SAMPLETIME_56CYCLES;
  HAL_ADC_ConfigChannel(&hadc3, &c);
  HAL_ADC_Start(&hadc3);
  if (HAL_ADC_PollForConversion(&hadc3, 5) == HAL_OK) v = (float)HAL_ADC_GetValue(&hadc3);
  HAL_ADC_Stop(&hadc3);
  return v;
}

/* ---------------- écran ---------------- */
static void ev_button(lv_event_t *e)
{
  lv_event_code_t c = lv_event_get_code(e); float *d = (float *)lv_event_get_user_data(e);
  if (c == LV_EVENT_PRESSED) *d = 1; else if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) *d = 0;
}
static void ev_slider(lv_event_t *e)
{
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED)
    *(float *)lv_event_get_user_data(e) = (float)lv_slider_get_value((lv_obj_t *)lv_event_get_target(e));
}
static void ev_switch(lv_event_t *e)
{
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED)
    *(float *)lv_event_get_user_data(e) = lv_obj_has_state((lv_obj_t *)lv_event_get_target(e), LV_STATE_CHECKED) ? 1.0f : 0.0f;
}

/* ---- clavier scientifique ---- */
static const char *const KBMAP[] = {
  "sin(", "cos(", "tan(", "sqrt(", "ln(", "log(", LV_SYMBOL_BACKSPACE, "\n",
  "7", "8", "9", "/", "(", ")", "pi", "\n",
  "4", "5", "6", "*", "x", "^", "e", "\n",
  "1", "2", "3", "-", "exp(", "abs(", "asin(", "\n",
  "0", ".", "+", LV_SYMBOL_LEFT, LV_SYMBOL_RIGHT, "acos(", LV_SYMBOL_OK, ""
};
static const lv_buttonmatrix_ctrl_t KBCTRL[] = {
  1, 1, 1, 1, 1, 1, 1,  1, 1, 1, 1, 1, 1, 1,  1, 1, 1, 1, 1, 1, 1,  1, 1, 1, 1, 1, 1, 1,  1, 1, 1, 1, 1, 1, 1
};
static void kb_hide(void)
{
  if (!kb) return;
  lv_obj_t *ta = lv_keyboard_get_textarea(kb);
  if (ta) lv_obj_remove_state(ta, LV_STATE_FOCUSED);
  lv_keyboard_set_textarea(kb, NULL);
  lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
}
static void ev_kb(lv_event_t *e)
{
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_READY || c == LV_EVENT_CANCEL) kb_hide();
}
static void ev_input(lv_event_t *e)
{
  lv_event_code_t c = lv_event_get_code(e);
  lv_obj_t *ta = (lv_obj_t *)lv_event_get_target(e);
  if (c == LV_EVENT_FOCUSED || c == LV_EVENT_CLICKED) {
    if (!kb) {
      kb = lv_keyboard_create(lv_layer_top());
      lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_USER_1, KBMAP, KBCTRL);
      lv_obj_set_size(kb, LV_PCT(100), 150);
      lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
      lv_obj_add_event_cb(kb, ev_kb, LV_EVENT_ALL, NULL);
    }
    {   /* clavier choisi dans le studio pour ce champ */
      int m = (int)(intptr_t)lv_event_get_user_data(e);
      lv_keyboard_set_mode(kb, m == 1 ? LV_KEYBOARD_MODE_TEXT_LOWER : m == 2 ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_USER_1);
    }
    lv_keyboard_set_textarea(kb, ta);
    lv_obj_remove_flag(kb, LV_OBJ_FLAG_HIDDEN);
  } else if (c == LV_EVENT_READY) {
    kb_hide();
  }
}

static void make_widget(char **f, int nf)
{
  if (nf < 14) return;
  if (nw >= MAXW) { say_n("@W trop d'elements d'ecran, maximum ", MAXW, NULL); return; }
  int t = -1;
  for (int i = 0; i < W_COUNT; i++) if (!strcmp(f[2], WNAME[i])) t = i;
  if (t < 0) return;
  lv_obj_t *scr = lv_screen_active(), *o = NULL;
  wid_t *w = &Wd[nw++];
  int x = atoi(f[3]), y = atoi(f[4]), ww = atoi(f[5]), hh = atoi(f[6]), font = atoi(f[8]);
  int mn = atoi(f[9]), mx = atoi(f[10]), val = atoi(f[11]), chk = atoi(f[12]);
  lv_color_t col = lv_color_hex(hexcol(f[7]));
  switch (t) {
    case W_LABEL:  o = lv_label_create(scr); lv_label_set_text(o, f[13]);
                   lv_obj_set_style_text_color(o, col, 0); lv_obj_set_style_text_font(o, font_of(font), 0); break;
    case W_BUTTON: { o = lv_button_create(scr); lv_obj_set_style_bg_color(o, col, 0);
                   lv_obj_t *l = lv_label_create(o); lv_label_set_text(l, f[13]);
                   lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_text_font(l, font_of(font), 0);
                   lv_obj_center(l); lv_obj_add_event_cb(o, ev_button, LV_EVENT_ALL, &w->val); break; }
    case W_SLIDER: o = lv_slider_create(scr); lv_slider_set_range(o, mn, mx); lv_slider_set_value(o, val, LV_ANIM_OFF);
                   lv_obj_set_style_bg_color(o, col, LV_PART_INDICATOR); lv_obj_set_style_bg_color(o, col, LV_PART_KNOB);
                   lv_obj_add_event_cb(o, ev_slider, LV_EVENT_VALUE_CHANGED, &w->val); w->val = (float)val; break;
    case W_SWITCH: o = lv_switch_create(scr); lv_obj_set_style_bg_color(o, col, LV_PART_INDICATOR | LV_STATE_CHECKED);
                   if (chk) lv_obj_add_state(o, LV_STATE_CHECKED);
                   lv_obj_add_event_cb(o, ev_switch, LV_EVENT_VALUE_CHANGED, &w->val); w->val = chk ? 1.0f : 0.0f; break;
    case W_BAR:    o = lv_bar_create(scr); lv_bar_set_range(o, mn, mx); lv_bar_set_value(o, mn, LV_ANIM_OFF);
                   lv_obj_set_style_bg_color(o, col, LV_PART_INDICATOR); break;
    case W_LED:    o = lv_led_create(scr); lv_led_set_color(o, col); lv_led_off(o); break;
    case W_APP:
      /* application intégrée (apps.c) : texte = nom + réglages, valeur = liaison OBD des applis voiture */
      if (app_active) { say("@W une seule application par ecran", NULL);
        o = lv_label_create(scr); lv_label_set_text(o, "(2e application ignoree)"); t = W_LABEL; break; }
      app_active = 1;
      o = app_create(scr, x, y, ww, hh, f[13], hexcol(f[7]), val);
      w->o = o; w->type = (uint8_t)t;
      return;
    case W_LOG:
      /* journal : dernières lignes des messages de la carte contenant le texte du filtre (vide = toutes) */
      o = lv_label_create(scr);
      lv_label_set_long_mode(o, LV_LABEL_LONG_CLIP);
      lv_obj_set_style_text_color(o, col, 0);
      lv_obj_set_style_text_font(o, font_of(font), 0);
      lv_obj_set_style_bg_color(o, lv_color_hex(0x0B0E13), 0); lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
      lv_obj_set_style_pad_all(o, 3, 0); lv_obj_set_style_radius(o, 4, 0);
      lv_label_set_text(o, "");
      copy_s(w->unit, f[13], sizeof w->unit);
      w->npts = 0xFFFF;                                  /* force le premier affichage */
      break;
    case W_GAUGE: {
      /* jauge (arc de 270°) : min/max = plage, texte = unité, valeur au centre */
      o = lv_arc_create(scr);
      lv_arc_set_bg_angles(o, 135, 45);
      lv_arc_set_range(o, mn, mx); lv_arc_set_value(o, mn);
      lv_obj_remove_style(o, NULL, LV_PART_KNOB);
      lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
      int aw = (ww < hh ? ww : hh) / 9; if (aw < 6) aw = 6;
      lv_obj_set_style_arc_width(o, aw, LV_PART_MAIN); lv_obj_set_style_arc_width(o, aw, LV_PART_INDICATOR);
      lv_obj_set_style_arc_color(o, lv_color_hex(0x2A2F3A), LV_PART_MAIN);
      lv_obj_set_style_arc_color(o, col, LV_PART_INDICATOR);
      w->l_top = lv_label_create(o);
      lv_obj_set_style_text_font(w->l_top, font_of(font), 0);
      lv_obj_set_style_text_color(w->l_top, lv_color_hex(0xFFFFFF), 0);
      lv_obj_set_style_text_align(w->l_top, LV_TEXT_ALIGN_CENTER, 0);
      lv_label_set_text(w->l_top, "-");
      lv_obj_center(w->l_top);
      copy_s(w->unit, f[13], sizeof w->unit);
      w->ymin = (float)mn; w->ymax = (float)mx;
      break; }
    case W_RECT: case W_CIRCLE:
      /* forme : min = rayon (rectangle), max = épaisseur du bord, texte = couleur du bord */
      o = lv_obj_create(scr);
      lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
      lv_obj_set_style_pad_all(o, 0, 0);
      lv_obj_set_style_bg_color(o, col, 0);
      lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
      lv_obj_set_style_radius(o, t == W_CIRCLE ? LV_RADIUS_CIRCLE : mn, 0);
      lv_obj_set_style_border_width(o, mx, 0);
      lv_obj_set_style_border_color(o, lv_color_hex(hexcol(f[13])), 0);
      lv_obj_set_style_shadow_width(o, 0, 0);
      break;
    case W_CHART: {
      /* graphique : min/max = plage Y du tracé temps réel, valeur = nombre de points */
      o = lv_chart_create(scr);
      lv_chart_set_type(o, LV_CHART_TYPE_LINE);
      w->npts = (uint16_t)(val >= 10 && val <= 400 ? val : 100);
      lv_chart_set_point_count(o, w->npts);
      lv_chart_set_div_line_count(o, 5, 7);
      w->ymin = (float)mn; w->ymax = (float)(mx > mn ? mx : mn + 1);
      lv_chart_set_range(o, LV_CHART_AXIS_PRIMARY_Y, (int32_t)(w->ymin * 1000), (int32_t)(w->ymax * 1000));
      lv_obj_set_style_size(o, 0, 0, LV_PART_INDICATOR);            /* pas de points, juste la courbe */
      lv_obj_set_style_line_width(o, 2, LV_PART_ITEMS);
      lv_obj_set_style_bg_color(o, lv_color_hex(0x10151C), 0);
      lv_obj_set_style_border_color(o, lv_color_hex(0x3A4254), 0);
      lv_obj_set_style_line_color(o, lv_color_hex(0x2A3140), LV_PART_MAIN);
      lv_obj_set_style_pad_all(o, 4, 0);
      w->ser = lv_chart_add_series(o, col, LV_CHART_AXIS_PRIMARY_Y);
      lv_chart_set_all_value(o, w->ser, LV_CHART_POINT_NONE);
      w->l_top = lv_label_create(o); w->l_bot = lv_label_create(o); w->l_x = lv_label_create(o);
      lv_obj_t *ls[3] = { w->l_top, w->l_bot, w->l_x };
      for (int i = 0; i < 3; i++) { lv_obj_set_style_text_color(ls[i], lv_color_hex(0x8A91A5), 0); lv_obj_set_style_text_font(ls[i], &lv_font_montserrat_14, 0); lv_label_set_text(ls[i], ""); }
      lv_obj_align(w->l_top, LV_ALIGN_TOP_LEFT, 2, 0);
      lv_obj_align(w->l_bot, LV_ALIGN_BOTTOM_LEFT, 2, 0);
      lv_obj_align(w->l_x, LV_ALIGN_BOTTOM_RIGHT, -2, 0);
      break; }
    case W_INPUT:
      /* champ de saisie : texte = contenu initial ; min = clavier (0 scientifique, 1 texte, 2 numérique) */
      o = lv_textarea_create(scr);
      lv_textarea_set_one_line(o, true);
      lv_textarea_set_text(o, f[13]);
      lv_obj_set_style_text_font(o, font_of(font), 0);
      lv_obj_set_style_border_color(o, col, LV_STATE_FOCUSED);
      lv_obj_add_event_cb(o, ev_input, LV_EVENT_ALL, (void *)(intptr_t)atoi(f[9]));
      break;
    case W_MP3:
      /* lecteur MP3 : valeur = volume, coché = enchaîner les morceaux, texte = dossier de recherche (vide = tout) */
      if (player_active) { say("@W un seul lecteur MP3 par ecran", NULL); nw--; return; }
      player_active = 1;
      o = player_create(scr, x, y, ww, hh, hexcol(f[7]), font, val, chk, f[13]);
      w->o = o; w->type = (uint8_t)t;
      return;
    case W_LINE:
      /* ligne de (x,y) à (x+w, y+h), max = épaisseur */
      o = lv_line_create(scr);
      w->pts[0].x = 0; w->pts[0].y = 0; w->pts[1].x = ww; w->pts[1].y = hh;
      lv_line_set_points(o, w->pts, 2);
      lv_obj_set_style_line_width(o, mx > 0 ? mx : 2, 0);
      lv_obj_set_style_line_color(o, col, 0);
      lv_obj_set_style_line_rounded(o, true, 0);
      lv_obj_set_pos(o, x, y);
      w->o = o; w->type = (uint8_t)t;
      return;
  }
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, ww, hh);
  w->o = o; w->type = (uint8_t)t;
}
static wid_t *wid(float idx, int type)
{
  int i = (int)idx;
  return (i >= 0 && i < nw && Wd[i].type == type) ? &Wd[i] : NULL;
}

/* ---------------- analyse du programme ---------------- */
static int find_slot(int id) { for (int i = 0; i < nb; i++) if (B[i].id == id) return i; return -1; }

static void make_block(char **f, int nf, int *voices)
{
  if (nf < 4) return;
  if (nb >= MAXB) { say_n("@W trop de blocs, maximum ", MAXB, NULL); return; }
  int t = -1;
  for (int i = 0; i < T_COUNT; i++) if (!strcmp(f[2], TNAME[i])) t = i;
  if (t < 0) { say("@W bloc inconnu ", f[2]); return; }
  blk_t *b = &B[nb];
  memset(b, 0, sizeof *b);
  b->id = (uint16_t)atoi(f[1]); b->type = (uint8_t)t; b->last = -1e30f; b->voice = 255; b->ex = -1;
  /* sources */
  char *s = f[3];
  for (int k = 0; k < TIN[t]; k++) {
    b->src[k] = -1; b->cst[k] = 0;
    if (!s || !*s) continue;
    char *nx = strchr(s, ',');
    if (nx) *nx++ = 0;
    if (*s == '=') b->cst[k] = strtof(s + 1, NULL);
    else { char *d = strchr(s, '.'); int sid = atoi(s); b->src[k] = (int16_t)find_slot(sid); b->sp[k] = d ? (uint8_t)atoi(d + 1) : 0; }
    s = nx;
  }
  for (int k = 0; k < 4; k++) b->n[k] = (nf > 4 + k) ? strtof(f[4 + k], NULL) : 0;
  copy_s(b->s1, nf > 8 ? f[8] : "", sizeof b->s1);
  copy_s(b->s2, nf > 9 ? f[9] : "", sizeof b->s2);
  /* initialisations matérielles */
  int port = (int)b->n[0], pin = (int)b->n[1];
  switch (t) {
    case T_USER_BTN: gpio_cfg(8, 11, GPIO_MODE_INPUT, GPIO_NOPULL); break;
    case T_DIN: gpio_cfg(port, pin, GPIO_MODE_INPUT, b->n[2] == 1 ? GPIO_PULLUP : b->n[2] == 2 ? GPIO_PULLDOWN : GPIO_NOPULL); break;
    case T_ADC: adc_init(); gpio_cfg((int)b->n[1], (int)b->n[2], GPIO_MODE_ANALOG, GPIO_NOPULL); break;
    case T_LD1: gpio_cfg(8, 1, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL); break;
    case T_OBD: obd_link((int)b->n[1], b->s1); obd_want((int)b->n[0]); break;
    case T_ODOMETER:                           /* n0 = km au départ (si pas de fichier), s1 = fichier */
      b->cv = odo_load(b->s1, (int32_t)(b->n[0] * 1000.0f));
      b->n[2] = (float)(b->cv / 1000); b->n[3] = (float)b->cv; b->last = 0; b->t = 0;
      break;
    case T_DOUT: gpio_cfg(port, pin, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL); break;
    case T_CTD: b->cv = (int32_t)b->n[0]; break;
    /* coprocesseur F4DISCOVERY (f4link.c) : n0 = port (A = 0), n1 = broche ; b->cv = case dans f4link */
    case T_F4_DOUT:  b->cv = f4_reg(0, port, pin, 0, NULL); break;
    case T_F4_DIN:   b->cv = f4_reg(1, port, pin, (int)b->n[2], NULL); break;          /* n2 : 0 sans, 1 haut, 2 bas */
    case T_F4_ADC:   b->cv = f4_reg(2, port, pin, (int)b->n[2], NULL); break;          /* n2 : période (ms) */
    case T_F4_PWM:   b->cv = f4_reg(3, port, pin, (int)b->n[2], NULL); break;          /* n2 : fréquence (Hz) */
    case T_F4_SERVO: b->cv = f4_reg(4, port, pin, 0, NULL); break;
    case T_F4_CALC:  b->cv = f4_reg(5, 0, 0, 0, b->s1); break;                         /* s1 : formule */
    case T_F4_ACCEL: f4_reg_stream((int)b->n[0], 0); break;
    case T_F4_GYRO:  f4_reg_gyro((int)b->n[0]); break;                                    /* n0 : période (ms), n1 : 1 = angles */                            /* n0 : période (ms) */
    case T_F4_MIC:   f4_reg_stream(0, (int)b->n[0]); break;
    /* écran de la F4 (32F429IDISCOVERY) : n = x y taille déc. (texte) ou x y l h ; s1 texte / « min max » ; s2 couleurs */
    case T_F4_LCD:     f4_lcd_screen((int)b->n[0], b->s2); break;                    /* n0 : rotation, s2 : fond */
    case T_F4_LCD_TXT: b->cv = f4_lcd_reg(0, b->n, b->s1, b->s2); break;
    case T_F4_LCD_BAR: b->cv = f4_lcd_reg(1, b->n, b->s1, b->s2); break;
    case T_F4_LCD_BTN: b->cv = f4_lcd_reg(2, b->n, b->s1, b->s2); break;
    case T_FORMULA: case T_PLOT:
      if (b->s1[0] && nexpr < EXPR_POOL) {
        int r = expr_compile(&epool[nexpr], b->s1);
        if (r) say_n("@W formule invalide, bloc #", b->id, NULL);
        else b->ex = (int8_t)nexpr++;
      }
      break;
    case T_TONE: case T_BEEP:
      if (*voices < AUDIO_VOICES) b->voice = (uint8_t)(*voices)++;
      else say_n("@W trop de blocs audio (max 4), bloc #", b->id, " muet");
      break;
    case T_UDP_SEND: say_n("@W bloc #", b->id, " (UDP) pas encore gere par le firmware"); break;
    default: break;
  }
  nb++;
}

static void all_voices_off(void) { for (int v = 0; v < AUDIO_VOICES; v++) audio_voice(v, 440, 0, 0); }

static void parse(void)
{
  int voices = 0;
  running = 0;
  all_voices_off();
  nb = 0; nw = 0; nexpr = 0; f4_program_loaded();
  obd_reset();
  kb_hide();
  player_reset(); player_active = 0;
  app_reset(); app_active = 0;
  lv_obj_t *scr = lv_screen_active();
  lv_obj_clean(scr);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  memcpy(work, prog, prog_len); work[prog_len] = 0;
  char *save = NULL;
  for (char *l = strtok_r(work, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
    char *f[16]; int nf = 0;
    size_t len = strlen(l);
    if (len && l[len - 1] == '\r') l[len - 1] = 0;
    f[nf++] = l;
    for (char *p = l; *p && nf < 16; p++) if (*p == '|') { *p = 0; f[nf++] = p + 1; }
    if (l[0] == 'C' && nf >= 3) {
      cycle_ms = (uint32_t)atoi(f[1]); if (cycle_ms < 1) cycle_ms = 1; if (cycle_ms > 1000) cycle_ms = 1000;
      lv_obj_set_style_bg_color(scr, lv_color_hex(hexcol(f[2])), 0);
    } else if (l[0] == 'W') make_widget(f, nf);
    else if (l[0] == 'B') make_block(f, nf, &voices);
  }
  running = 1;
  /* écran entièrement neuf dans les DEUX tampons d'affichage : pas de reste de l'ancien programme */
  lv_obj_invalidate(scr);
  lv_refr_now(NULL);
  lv_obj_invalidate(scr);
}

/* charge un programme enregistré par le studio (même texte que l'envoi @P) et le lance.
 * La flash interne n'est pas réécrite : au redémarrage, la carte reprend le programme envoyé par le studio. */
int interp_load_file(const char *path)
{
  static FIL f; UINT br; char fn[96];
  strncpy(fn, path, sizeof fn - 1); fn[sizeof fn - 1] = 0; fs_from_utf8(fn);
  if (!ui_ok) return -1;
  if (!fs_ready(fn) || f_open(&f, fn, FA_READ) != FR_OK) { say("@ERR programme introuvable : ", path); return -1; }
  if (f_size(&f) >= PROG_MAX) { f_close(&f); say("@ERR programme trop grand : ", path); return -1; }
  if (f_read(&f, prog, PROG_MAX - 1, &br) != FR_OK) { f_close(&f); return -1; }
  f_close(&f);
  prog_len = br; prog[prog_len] = 0;
  crash_prog_set(path);
  parse();
  say("@OK programme charge : ", path);
  return 0;
}

/* widgets « Journal » : lignes récentes filtrées, sans le préfixe @I / @W / @OBD… */
static void log_widgets(void)
{
  static uint32_t seen = 0xFFFFFFFFu, t_last;
  uint32_t n = log_count(), now = HAL_GetTick();
  if (n == seen || now - t_last < 200u) return;
  int any = 0;
  for (int i = 0; i < nw; i++) if (Wd[i].type == W_LOG) any = 1;
  if (!any) { seen = n; return; }
  seen = n; t_last = now;
  for (int i = 0; i < nw; i++) {
    wid_t *w = &Wd[i];
    if (w->type != W_LOG) continue;
    int lh = lv_font_get_line_height(lv_obj_get_style_text_font(w->o, 0));
    int maxl = (lv_obj_get_height(w->o) - 6) / (lh > 0 ? lh : 16); if (maxl < 1) maxl = 1; if (maxl > 12) maxl = 12;
    const char *sel[12]; int k = 0;
    for (uint32_t j = 0; k < maxl; j++) {
      const char *l = log_line(j); if (!l) break;
      if (w->unit[0] && !strstr(l, w->unit)) continue;
      sel[k++] = l;
    }
    char t[12 * 74]; size_t p = 0;
    for (int j = k - 1; j >= 0; j--) {                  /* plus ancienne en haut */
      const char *l = sel[j];
      if (l[0] == '@') { const char *sp = strchr(l, ' '); if (sp) l = sp + 1; }   /* « @I », « @W »… */
      if (w->unit[0] && !strncmp(l, w->unit, strlen(w->unit))) { l += strlen(w->unit); while (*l == ' ' || *l == ':') l++; }
      if (!strncmp(l, "ESP8266 : ", 10)) l += 10;            /* place comptée sur le petit écran */
      size_t m = strlen(l); if (p + m + 2 >= sizeof t) break;
      memcpy(t + p, l, m); p += m; if (j) t[p++] = '\n';
    }
    t[p] = 0;
    lv_label_set_text(w->o, t);
  }
}

/* ---------------- flash ---------------- */
static int flash_save(void)
{
  FLASH_EraseInitTypeDef e = {0}; uint32_t err = 0; int ok = 1;
  HAL_FLASH_Unlock();
  e.TypeErase = FLASH_TYPEERASE_SECTORS; e.Sector = FLASH_SECTOR_7; e.NbSectors = 1; e.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  if (HAL_FLASHEx_Erase(&e, &err) != HAL_OK) ok = 0;
  if (ok && HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, FLASH_PROG, PROG_MAGIC) != HAL_OK) ok = 0;
  if (ok && HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, FLASH_PROG + 4, prog_len) != HAL_OK) ok = 0;
  for (uint32_t i = 0; ok && i < prog_len; i += 4) {
    uint32_t w = 0; memcpy(&w, prog + i, (prog_len - i) >= 4 ? 4 : prog_len - i);
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, FLASH_PROG + 8 + i, w) != HAL_OK) ok = 0;
  }
  HAL_FLASH_Lock();
  if (SCB->CCR & SCB_CCR_DC_Msk) SCB_CleanInvalidateDCache();   /* seulement si le D-cache est actif */
  return ok;
}
static void flash_erase(void)
{
  FLASH_EraseInitTypeDef e = {0}; uint32_t err = 0;
  HAL_FLASH_Unlock();
  e.TypeErase = FLASH_TYPEERASE_SECTORS; e.Sector = FLASH_SECTOR_7; e.NbSectors = 1; e.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  HAL_FLASHEx_Erase(&e, &err);
  HAL_FLASH_Lock();
  if (SCB->CCR & SCB_CCR_DC_Msk) SCB_CleanInvalidateDCache();
}

/* ---------------- exécution ---------------- */
static float in_v(const blk_t *b, int k) { return b->src[k] >= 0 ? B[b->src[k]].out[b->sp[k]] : b->cst[k]; }

static void step(uint32_t now)
{
  for (int i = 0; i < nb; i++) {
    blk_t *b = &B[i];
    float a = TIN[b->type] > 0 ? in_v(b, 0) : 0, c = TIN[b->type] > 1 ? in_v(b, 1) : 0;
    float *o = b->out;
    wid_t *w;
    switch (b->type) {
      case T_CONST: o[0] = b->n[0]; break;
      case T_USER_BTN: o[0] = (float)gpio_rd(8, 11); break;
      case T_DIN: o[0] = (float)(gpio_rd((int)b->n[0], (int)b->n[1]) ^ (b->n[3] != 0)); break;
      case T_ADC: o[0] = adc_read((uint32_t)b->n[0]); break;
      case T_HMI_BTN: w = wid(b->n[0], W_BUTTON); o[0] = w ? w->val : 0; break;
      case T_HMI_SLIDER: w = wid(b->n[0], W_SLIDER); o[0] = w ? w->val : 0; break;
      case T_HMI_SWITCH: w = wid(b->n[0], W_SWITCH); o[0] = w ? w->val : 0; break;
      case T_AND: o[0] = (a != 0 && c != 0); break;
      case T_OR:  o[0] = (a != 0 || c != 0); break;
      case T_XOR: o[0] = ((a != 0) != (c != 0)); break;
      case T_NOT: o[0] = (a == 0); break;
      case T_SR:  if (a != 0) b->a = 1; else if (c != 0) b->a = 0; o[0] = b->a; break;
      case T_RTRIG: o[0] = (a != 0 && !b->p); b->p = (a != 0); break;
      case T_FTRIG: o[0] = (a == 0 && b->p); b->p = (a != 0); break;
      case T_TON: {
        uint32_t pt = (uint32_t)b->n[0];
        if (a != 0) { if (!b->a) { b->a = 1; b->t = now; } uint32_t e = now - b->t; if (e > pt) e = pt; o[0] = (e >= pt); o[1] = (float)e; }
        else { b->a = 0; o[0] = 0; o[1] = 0; }
        break; }
      case T_TOF: {
        uint32_t pt = (uint32_t)b->n[0];
        if (a != 0) { b->a = 1; b->t = now; o[0] = 1; o[1] = 0; }
        else if (b->a) { uint32_t e = now - b->t; if (e >= pt) { b->a = 0; o[0] = 0; o[1] = 0; } else { o[0] = 1; o[1] = (float)e; } }
        else { o[0] = 0; o[1] = 0; }
        break; }
      case T_TP: {
        uint8_t x = (a != 0); uint32_t pt = (uint32_t)b->n[0];
        if (x && !b->p && !b->a) { b->a = 1; b->t = now; }
        b->p = x; o[1] = 0;
        if (b->a) { uint32_t e = now - b->t; if (e >= pt) b->a = 0; else o[1] = (float)e; }
        o[0] = b->a; break; }
      case T_CLOCK: { uint32_t h = (uint32_t)b->n[0]; if (!h) h = 1; o[0] = (a != 0) ? (float)((now / h) & 1u) : 0; break; }
      case T_CTU: { uint8_t x = (a != 0); if (c != 0) b->cv = 0; else if (x && !b->p) b->cv++; b->p = x; o[0] = (b->cv >= (int32_t)b->n[0]); o[1] = (float)b->cv; break; }
      case T_CTD: { uint8_t x = (a != 0); if (c != 0) b->cv = (int32_t)b->n[0]; else if (x && !b->p) b->cv--; b->p = x; o[0] = (b->cv <= 0); o[1] = (float)b->cv; break; }
      case T_GT: o[0] = (a > c); break;
      case T_LT: o[0] = (a < c); break;
      case T_GE: o[0] = (a >= c); break;
      case T_EQ: o[0] = (a == c); break;
      case T_ADD: o[0] = a + c; break;
      case T_SUB: o[0] = a - c; break;
      case T_MUL: o[0] = a * c; break;
      case T_DIV: o[0] = (c != 0) ? a / c : 0; break;
      case T_SCALE: o[0] = b->n[0] + (a - b->n[2]) * b->n[1]; break;
      case T_LIMIT: o[0] = a < b->n[0] ? b->n[0] : a > b->n[1] ? b->n[1] : a; break;
      case T_SEL: o[0] = (a != 0) ? in_v(b, 2) : c; break;
      case T_LD1: gpio_wr(8, 1, a != 0); break;
      case T_F4_LED: f4_led((int)b->n[0], a != 0); break;          /* coprocesseur F4DISCOVERY (f4link.c) */
      case T_F4_BTN: o[0] = (float)f4_btn(); break;
      case T_F4_DOUT: f4_out((int)b->cv, a != 0); break;
      case T_F4_PWM: case T_F4_SERVO: f4_out((int)b->cv, a); break;
      case T_F4_DIN: case T_F4_ADC: o[0] = f4_in((int)b->cv); break;
      case T_F4_ACCEL: f4_accel(o); break;
      case T_F4_MIC: o[0] = f4_mic(); break;
      case T_F4_TONE:                            /* front montant de GO ; Hz : entrée (si non nulle) ou n0 */
        if (a != 0 && !b->p) f4_tone(c != 0 ? c : b->n[0], b->n[1], b->n[2]);
        b->p = (a != 0); break;
      case T_F4_CALC: f4_calc((int)b->cv, a, c, in_v(b, 2), o); break;
      case T_F4_LCD:                             /* front montant : l'écran de la F4 est effacé et redessiné */
        if (a != 0 && !b->p) f4_lcd_redraw();
        b->p = (a != 0); break;
      case T_F4_LCD_TXT: case T_F4_LCD_BAR: f4_lcd_val((int)b->cv, a); break;
      case T_F4_LCD_BTN: o[0] = (float)f4_lcd_btn((int)b->cv); break;
      case T_F4_TOUCH: f4_touch(o); break;
      case T_F4_GYRO:                            /* front montant sur ZÉRO : nouveau zéro, angles remis à 0 */
        f4_gyro(b->n[1] != 0, a != 0 && !b->p, o);
        b->p = (a != 0); break;
      case T_F4_AUDIO:                           /* front montant : son du lecteur F746 <-> F4 (réglage gardé d'une appli à l'autre) */
        if (a != 0 && !b->p) f4_audio_set(!f4_audio_want());
        b->p = (a != 0); o[0] = (float)f4_audio_want(); break;
      case T_DOUT: gpio_wr((int)b->n[0], (int)b->n[1], (a != 0) ^ (b->n[2] != 0)); break;
      case T_HMI_LABEL:
        if ((w = wid(b->n[0], W_LABEL)) && a != b->last) {
          char t[96]; size_t n = strlen(b->s1);
          b->last = a; memcpy(t, b->s1, n);
          n += (size_t)s_fmt(t + n, a, (int)b->n[1]);
          copy_s(t + n, b->s2, sizeof t - n);
          lv_label_set_text(w->o, t);
        }
        break;
      case T_HMI_BAR:
        if ((w = wid(b->n[0], W_BAR)) && a != b->last) { b->last = a; lv_bar_set_value(w->o, (int32_t)a, LV_ANIM_OFF); }
        else if ((w = wid(b->n[0], W_GAUGE)) && a != b->last) {      /* jauge : arc + valeur et unité */
          b->last = a;
          float v = a < w->ymin ? w->ymin : a > w->ymax ? w->ymax : a;
          lv_arc_set_value(w->o, (int32_t)lrintf(v));
          char t[32]; int n = s_fmt(t, a, w->ymax - w->ymin > 50 ? 0 : 1); t[n] = 0;
          if (w->unit[0]) { strcat(t, "\n"); strncat(t, w->unit, sizeof t - strlen(t) - 1); }
          lv_label_set_text(w->l_top, t);
        }
        break;
      case T_HMI_LED: if ((w = wid(b->n[0], W_LED)) && (a != 0) != (b->last == 1)) { b->last = (a != 0); if (a != 0) lv_led_on(w->o); else lv_led_off(w->o); } break;
      case T_PRINT: {
        uint8_t x = (a != 0);
        if (x && !b->p) { char t[80]; size_t n = strlen(b->s1); memcpy(t, b->s1, n); n += (size_t)s_fmt(t + n, c, 2); t[n] = 0; say(t, NULL); }
        b->p = x; break; }
      case T_MIC: o[0] = audio_mic_db(); o[1] = audio_mic_peak(); break;
      case T_SD_LOG: {
        uint8_t x = (a != 0);
        if (x && !b->p) {
          char t[48]; int n = s_fmt(t, (float)now, 0); t[n++] = ';';
          n += s_fmt(t + n, c, 3); t[n++] = '\r'; t[n++] = '\n'; t[n] = 0;
          if (sd_append(b->s1, t) != 0 && !b->a) { b->a = 1; say_n("@W bloc #", b->id, " : ecriture microSD impossible"); }
        }
        b->p = x; break; }
      case T_HMI_COLOR: {
        int wi = (int)b->n[0]; uint8_t x = (a != 0);
        if (wi >= 0 && wi < nw && (Wd[wi].type == W_RECT || Wd[wi].type == W_CIRCLE || Wd[wi].type == W_LINE) && (float)x != b->last) {
          lv_color_t col = lv_color_hex(hexcol(x ? b->s1 : b->s2));
          b->last = x;
          if (Wd[wi].type == W_LINE) lv_obj_set_style_line_color(Wd[wi].o, col, 0);
          else lv_obj_set_style_bg_color(Wd[wi].o, col, 0);
        }
        break; }
      case T_TONE: if (b->voice != 255) audio_voice(b->voice, c, b->n[0], a != 0); break;
      case T_BEEP: {
        uint8_t x = (a != 0);
        if (x && !b->p) { b->a = 1; b->t = now; }
        b->p = x;
        if (b->a && now - b->t >= (uint32_t)b->n[1]) b->a = 0;
        if (b->voice != 255) audio_voice(b->voice, b->n[0], b->n[2], b->a);
        break; }
      case T_FORMULA: o[0] = b->ex >= 0 ? expr_eval(&epool[b->ex], a, c, in_v(b, 2)) : NAN; break;
      case T_GEO_READ: {                   /* nombre affiché par une formule de l'appli geo / cercle / triangle… à l'écran */
        int nr; double v = geo_value((int)a, &nr); o[0] = (float)v; o[1] = (float)nr; break; }
      case T_GEOF: {                       /* blocs « Formules » (geo_blk.c) : n0 = n° de formule */
        double o2; o[0] = (float)geo_blk((int)b->n[0], a, c, in_v(b, 2), &o2); o[1] = (float)o2; break; }
      case T_EVAL: {                       /* calcule la formule tapée dans un champ de saisie, au front montant */
        uint8_t x = (a != 0);
        if (x && !b->p) {
          w = wid(b->n[0], W_INPUT);
          expr_t ex;
          o[0] = (w && !expr_compile(&ex, lv_textarea_get_text(w->o))) ? expr_eval(&ex, c, 0, 0) : NAN;
        }
        b->p = x; break; }
      case T_PLOT: {                       /* trace y = f(x) sur [XMIN ; XMAX] au front montant */
        uint8_t x = (a != 0);
        if (x && !b->p) {
          wid_t *ch = wid(b->n[0], W_CHART), *in = wid(b->n[1], W_INPUT);
          expr_t tmp; const expr_t *ex = NULL;
          if (in) { if (!expr_compile(&tmp, lv_textarea_get_text(in->o))) ex = &tmp; }
          else if (b->ex >= 0) ex = &epool[b->ex];
          o[0] = 0;
          if (ch && ex) {
            float x0 = c, x1 = in_v(b, 2), lo = 1e30f, hi = -1e30f;
            int np = ch->npts; static float ys[400];
            if (x1 == x0) x1 = x0 + 1;
            for (int i = 0; i < np; i++) {
              float y = expr_eval(ex, x0 + (x1 - x0) * (float)i / (float)(np - 1), 0, 0);
              ys[i] = y;
              if (isfinite(y)) { if (y < lo) lo = y; if (y > hi) hi = y; }
            }
            if (lo > hi) { lo = -1; hi = 1; }
            if (hi - lo < 1e-6f) { hi += 0.5f; lo -= 0.5f; }
            float m = (hi - lo) * 0.05f; lo -= m; hi += m;
            float k = 1e6f / (fabsf(hi) > fabsf(lo) ? fabsf(hi) : fabsf(lo));   /* échelle entière pour lv_chart */
            lv_chart_set_range(ch->o, LV_CHART_AXIS_PRIMARY_Y, (int32_t)(lo * k), (int32_t)(hi * k));
            for (int i = 0; i < np; i++)
              lv_chart_set_value_by_id(ch->o, ch->ser, (uint32_t)i, isfinite(ys[i]) ? (int32_t)(ys[i] * k) : LV_CHART_POINT_NONE);
            lv_chart_refresh(ch->o);
            char t[48]; int n;
            s_fmt(t, hi, 2); lv_label_set_text(ch->l_top, t);
            s_fmt(t, lo, 2); lv_label_set_text(ch->l_bot, t);
            n = s_fmt(t, x0, 2); t[n++] = ' '; t[n++] = '.'; t[n++] = '.'; t[n++] = ' '; s_fmt(t + n, x1, 2); lv_label_set_text(ch->l_x, t);
            o[0] = 1;
          }
        }
        b->p = x; break; }
      case T_CHART_ADD: {                  /* courbe défilante : une valeur toutes les n[1] ms */
        wid_t *ch = wid(b->n[0], W_CHART);
        if (ch && c != 0 && now - b->t >= (uint32_t)b->n[1]) {
          b->t = now;
          if (!b->a) { b->a = 1; lv_chart_set_range(ch->o, LV_CHART_AXIS_PRIMARY_Y, (int32_t)(ch->ymin * 1000), (int32_t)(ch->ymax * 1000));
            char t[24]; s_fmt(t, ch->ymax, 1); lv_label_set_text(ch->l_top, t); s_fmt(t, ch->ymin, 1); lv_label_set_text(ch->l_bot, t); }
          lv_chart_set_next_value(ch->o, ch->ser, (int32_t)(a * 1000));
        }
        break; }
      case T_MP3_PLAY: case T_VIDEO_PLAY: {     /* PLAY (front), STOP (front), VOL (MP3) */
        int kind = b->type == T_MP3_PLAY ? 1 : 2;
        uint8_t x = (a != 0), st = (c != 0);
        if (x && !b->p) {
          wid_t *in = wid(b->n[0], W_INPUT);
          const char *path = in ? lv_textarea_get_text(in->o) : b->s1;
          if (kind == 1) media_play_mp3(path, b->n[1] != 0); else media_play_video(path, b->n[1] != 0);
        }
        if (st && !b->a && media_playing(kind)) media_stop();
        b->p = x; b->a = st;
        if (kind == 1 && media_playing(1)) media_volume(in_v(b, 2));
        wid_t *sl = kind == 1 ? wid(b->n[2], W_SLIDER) : NULL;
        if (sl) {                                /* curseur de position : suit la lecture, glisser = sauter */
          int32_t mn = lv_slider_get_min_value(sl->o), mx = lv_slider_get_max_value(sl->o);
          float d = media_duration();
          if (lv_obj_has_state(sl->o, LV_STATE_PRESSED)) b->cv = 1;
          else if (b->cv) { b->cv = 0; if (media_playing(1) && d > 0 && mx > mn) media_seek(d * (float)(lv_slider_get_value(sl->o) - mn) / (float)(mx - mn)); }
          else {
            int32_t v = (media_playing(1) && d > 0) ? mn + (int32_t)((float)(mx - mn) * media_time() / d) : mn;
            if (v > mx) v = mx;
            if (v != lv_slider_get_value(sl->o)) lv_slider_set_value(sl->o, v, LV_ANIM_OFF);
          }
        }
        o[0] = (float)media_playing(kind);
        o[1] = media_playing(kind) ? media_time() : 0;
        break; }
      case T_OBD: { int ok; o[0] = obd_value((int)b->n[0], &ok); o[1] = (float)ok; break; }
      case T_ODOMETER: {                       /* vitesse km/h intégrée : cv = mètres totaux, last = fraction */
        uint32_t now = HAL_GetTick();
        if (b->t) {
          float dm = (a > 0 ? a : 0) * (float)(now - b->t) / 3600.0f;    /* km/h × ms -> m */
          b->last += dm;
          if (b->last >= 1.0f) { int32_t m = (int32_t)b->last; b->cv += m; b->last -= (float)m; }
          if (b->cv / 1000 != (int32_t)b->n[2] && b->s1[0]) { b->n[2] = (float)(b->cv / 1000); odo_save(b); }
        }
        b->t = now;
        o[0] = (float)b->cv / 1000.0f;
        o[1] = (float)(b->cv - (int32_t)b->n[3]) / 1000.0f;
        break; }
      case T_GOTO_APP: {
        uint8_t x = (a != 0);
        /* au relâchement (front descendant) : le doigt a quitté l'écran avant que le nouveau programme apparaisse */
        if (!x && b->p && b->s1[0]) { strncpy(load_path, b->s1, sizeof load_path - 1); load_path[sizeof load_path - 1] = 0; }
        b->p = x; break; }
      default: break;   /* UDP_SEND : pas encore géré */
    }
  }
}

static void debug_out(void)
{
  static int pos;
  int total = 0;
  for (int i = 0; i < nb; i++) total += TOUT[B[i].type];
  if (!total) return;
  char t[600]; int n = 3, sent = 0, idx = 0;
  memcpy(t, "@D ", 3);
  if (pos >= total) pos = 0;
  for (int i = 0; i < nb && sent < DEBUG_PER; i++)
    for (int k = 0; k < TOUT[B[i].type] && sent < DEBUG_PER; k++, idx++) {
      if (idx < pos) continue;
      n += s_fmt(t + n, (float)B[i].id, 0); t[n++] = '.'; t[n++] = (char)('0' + k); t[n++] = '=';
      n += s_fmt(t + n, B[i].out[k], 3); t[n++] = ' ';
      sent++;
    }
  pos += sent;
  t[n++] = '\r'; t[n++] = '\n'; t[n] = 0;
  if (uart_tx_free() < (uint32_t)n + 64u) { pos -= sent; return; }   /* liaison saturée : on saute ce tour plutôt que d'attendre */
  uart_puts(t);
}

/* ---------------- commandes ---------------- */
static void info(void)
{
  if (!ui_ok) { uart_puts("@I " FW_NAME " " FW_VERSION " sans interface : "); uart_puts(fw2_status); uart_puts("\r\n"); return; }
  uart_puts("@I " FW_NAME " " FW_VERSION " blocs=");
  char t[12]; s_fmt(t, (float)nb, 0); uart_puts(t);
  uart_puts(" widgets="); s_fmt(t, (float)nw, 0); uart_puts(t);
  uart_puts(running ? " marche\r\n" : " arret\r\n");
}

static char fw2_path[100]; static uint32_t fw2_t0;

/* @SHOT : copie l'image affichée (adresse lue dans le LTDC) dans 0:/shot.bmp */
static int shot(void)
{
  static FIL f; UINT bw;
  static const uint8_t hd[66] = { 'B', 'M', 0x42, 0xFC, 0x03, 0, 0, 0, 0, 0, 66, 0, 0, 0,      /* 66 + 480*272*2 octets */
    40, 0, 0, 0, 0xE0, 0x01, 0, 0, 0xF0, 0xFE, 0xFF, 0xFF, 1, 0, 16, 0, 3, 0, 0, 0,             /* 480 x -272 (de haut en bas), 16 bits, champs de bits */
    0, 0xFC, 0x03, 0, 0x13, 0x0B, 0, 0, 0x13, 0x0B, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0xF8, 0, 0, 0xE0, 0x07, 0, 0, 0x1F, 0, 0, 0 };                                         /* masques RGB565 */
  const uint8_t *fb = (const uint8_t *)LTDC_Layer1->CFBAR;
  if (!fs_ready("0:") || f_open(&f, "0:/shot.bmp", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { say("@ERR capture : microSD", NULL); return 0; }
  int ok = f_write(&f, hd, sizeof hd, &bw) == FR_OK && bw == sizeof hd && f_write(&f, fb, 480u * 272u * 2u, &bw) == FR_OK && bw == 480u * 272u * 2u;
  ok = f_close(&f) == FR_OK && ok;
  say(ok ? "@OK capture 0:/shot.bmp" : "@ERR capture : ecriture", NULL);
  return ok;
}
int interp_shot(void) { return shot(); }   /* bouton Capture du studio par le réseau (GET /api/shot) */

static void command(char *l)
{
  if (uploading) {
    if (!strncmp(l, "@P END", 6)) {
      uploading = 0;
      long sum = strtol(l + 6, NULL, 10);
      if (up_overflow) { say("@ERR programme trop grand", NULL); return; }
      if ((uint16_t)sum != up_sum) { say_n("@ERR somme de controle, recu ", up_sum, NULL); return; }
      memcpy(prog, work, up_len); prog_len = up_len;
      parse();
      int ok = flash_save();
      uart_puts(ok ? "@OK programme charge et enregistre : " : "@ERR ecriture flash, programme charge en RAM : ");
      say_n("", nb, " blocs");
      return;
    }
    if (!strncmp(l, "@P ABORT", 8)) { uploading = 0; say("@OK abandon", NULL); return; }
    size_t n = strlen(l);
    if (up_len + n + 1 > PROG_MAX) { up_overflow = 1; return; }
    memcpy(work + up_len, l, n); work[up_len + n] = '\n'; up_len += (uint32_t)n + 1;
    for (size_t i = 0; i < n; i++) up_sum = (uint16_t)(up_sum + (uint8_t)l[i]);
    up_sum = (uint16_t)(up_sum + '\n');
    return;
  }
  if (l[0] != '@') return;
  if (!strncmp(l, "@FW2", 4)) {                 /* @FW2 [fichier] : installe la partie QSPI du firmware */
    const char *p = l + 4; while (*p == ' ') p++;
    strncpy(fw2_path, *p ? p : "0:/stm32studio-qspi.bin", sizeof fw2_path - 1);   /* exécuté par interp_poll, */
    fw2_t0 = HAL_GetTick();                                                       /* après la réponse HTTP */
    say("@OK FW2 installation dans un instant", NULL);
    return;
  }
  if (!strncmp(l, "@F4PCM", 6)) { f4_pcm_file(l + 6); return; }               /* @F4PCM fichier.wav : son vers la F4 */
  if (!strncmp(l, "@F4AUDIO", 8)) {                                             /* @F4AUDIO 1|0 : son du lecteur vers la F4 */
    const char *v = l + 8; while (*v == ' ') v++;
    if (*v) f4_audio_set(*v == '1' || *v == 'F' || *v == 'f'); else f4_audio_set(f4_audio_want());
    return;
  }
  if (!strncmp(l, "@F4", 3) && (l[3] == ' ' || !l[3])) { f4_console(l + 3); return; }   /* ligne brute vers la F4DISCOVERY */
  if (l[1] == 'F') { sdfs_command(l); return; }
  if (!ui_ok && (!strncmp(l, "@P", 2) || !strncmp(l, "@S", 2) || !strncmp(l, "@R", 2) || !strncmp(l, "@E", 2) ||
                 !strncmp(l, "@MP3", 4) || !strncmp(l, "@VID", 4) || !strncmp(l, "@STOP", 5))) {
    say(FW_SPLIT ? "@ERR partie QSPI du firmware absente : installer stm32studio-qspi.bin (@FW2 <fichier>)" : "@ERR interface en mode sans echec (voir @?)", NULL);
    return;
  }
  if (l[1] == 'A' && l[2] == 'C') {
    char *e; long on = strtol(l + 3, &e, 10); long g = strtol(e, NULL, 10);
    audio_capture((int)on, g > 0 ? (int)g : 4);
    uart_puts(on ? "@OK AC 1\r\n" : "@OK AC 0\r\n");
    return;
  }
  if (!strncmp(l, "@P BEGIN", 8)) { running = 0; all_voices_off(); uploading = 1; up_overflow = 0; up_len = 0; up_sum = 0; say("@OK BEGIN", NULL); }
  else if (!strncmp(l, "@SHOT", 5)) shot();
  else if (!strncmp(l, "@TAP ", 5) || !strncmp(l, "@DRAG ", 6)) {
    long v[5] = {0, 0, 0, 0, 0}; char *s = l + (l[1] == 'T' ? 5 : 6); int n = 0, drag_ = l[1] == 'D';
    while (n < 5) { char *e; long x = strtol(s, &e, 10); if (e == s) break; v[n++] = x; s = e; }
    if (drag_ && n >= 4) port_touch_inject((int)v[0], (int)v[1], (int)v[2], (int)v[3], n > 4 ? (uint32_t)v[4] : 400u);
    else if (!drag_ && n >= 2) port_touch_inject((int)v[0], (int)v[1], (int)v[0], (int)v[1], n > 2 ? (uint32_t)v[2] : 80u);
    say("@OK toucher", NULL);
  }
  else if (!strncmp(l, "@PROG", 5)) {
    uart_puts("@I programme enregistre :\r\n");
    for (uint32_t i = 0; i < prog_len; i++) { char c[2] = {prog[i], 0}; if (c[0] == '\n') uart_puts("\r\n"); else uart_puts(c); }
    uart_puts("@I fin du programme\r\n");
  }
  else if (!strncmp(l, "@STOP", 5)) { if (media_playing(0)) media_stop(); else say("@OK rien a arreter", NULL); }
  else if (!strncmp(l, "@S", 2)) {                         /* après @STOP, qui commence aussi par @S */
    char *e; int id = (int)strtol(l + 2, &e, 10); float v = strtof(e, NULL);
    int s = find_slot(id);
    if (s >= 0 && B[s].type == T_CONST) { B[s].n[0] = v; say_n("@OK S ", id, NULL); } else say_n("@ERR pas de constante #", id, NULL);
  }
  else if (!strncmp(l, "@R", 2)) { running = 1; say("@OK marche", NULL); }
  else if (!strncmp(l, "@X", 2)) { running = 0; all_voices_off(); say("@OK arret", NULL); }
  else if (!strncmp(l, "@E", 2)) { flash_erase(); prog_len = 0; parse(); running = 0; say("@OK programme efface", NULL); }
  else if (!strncmp(l, "@?", 2)) { info(); net_report(); }
  else if (!strncmp(l, "@USB", 4)) { usbser_report(); f4_report(); }
  else if (!strncmp(l, "@ESP ", 5)) esp_send(l + 5);
  else if (!strncmp(l, "@VOL ", 5)) { media_volume((float)atof(l + 5)); say("@OK volume", NULL); }                 /* commande directe au coprocesseur ESP32 */
  else if (!strncmp(l, "@ESPFLASH ", 10)) espflash_start(l + 10);
  else if (!strncmp(l, "@T ", 3)) { void clock_set_epoch(unsigned long); clock_set_epoch(strtoul(l + 3, NULL, 10)); }
  else if (!strncmp(l, "@LOAD ", 6)) { strncpy(load_path, l + 6, sizeof load_path - 1); load_path[sizeof load_path - 1] = 0; }
  else if (!strncmp(l, "@MP3 ", 5)) media_play_mp3(l + 5, 0);
  else if (!strncmp(l, "@VID ", 5)) media_play_video(l + 5, 0);
  else if (!strncmp(l, "@IP", 3)) {             /* @IP a.b.c.d [masque] [passerelle] : adresse fixe */
    uint32_t v[3] = {0, 0x00FFFFFFu, 0}; char *s = l + 3;
    for (int k = 0; k < 3; k++) {
      while (*s == ' ') s++;
      if (!*s) break;
      uint32_t a = 0;
      for (int o = 0; o < 4; o++) { a |= (uint32_t)(strtoul(s, &s, 10) & 255u) << (8 * o); if (*s == '.') s++; }
      v[k] = a;
    }
    if (v[0]) { if (!v[2]) v[2] = (v[0] & 0x00FFFFFFu) | 0x01000000u; net_set_static(v[0], v[1], v[2]); say("@OK IP", NULL); }
    else say("@ERR syntaxe : @IP 192.168.1.50 [255.255.255.0] [192.168.1.1]", NULL);
  }
}
/* commande venue d'ailleurs (téléphone par l'ESP32) : même traitement qu'une ligne de la liaison série */
void interp_command(const char *l)
{
  static char b[200];
  strncpy(b, l, sizeof b - 1); b[sizeof b - 1] = 0;
  command(b);
}

void interp_init(void)
{
  if (!ui_ok) { say("@I " FW_NAME " " FW_VERSION " sans ecran graphique", NULL); return; }
  const uint32_t *h = (const uint32_t *)FLASH_PROG;
  if (skip_start) {                                  /* le programme de démarrage a fait planter la carte */
    lv_obj_t *l = lv_label_create(lv_screen_active());
    lv_label_set_text_fmt(l, "La carte a plante pendant :\n%s\n\nProgramme de demarrage non relance.\nLancer une appli depuis le studio ou le telephone.",
                          crash_prog.magic == CRASH_MAGIC && crash_prog.name[0] ? crash_prog.name : "?");
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xFFD54F), 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_center(l);
    say("@W programme de demarrage non relance (il a fait planter la carte)", NULL);
    crash_prog_set("(aucun programme)");
    return;
  }
  if (h[0] == PROG_MAGIC && h[1] > 0 && h[1] <= PROG_MAX) {
    crash_prog_set("programme de demarrage (flash)");
    prog_len = h[1];
    memcpy(prog, (const void *)(FLASH_PROG + 8), prog_len);
    parse();
    info();
  } else {
    lv_obj_t *l = lv_label_create(lv_screen_active());
    lv_label_set_text(l, "STM32 Studio\nEn attente d'un programme\n(port COM du ST-Link, 115200)");
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_center(l);
    say("@I " FW_NAME " " FW_VERSION " aucun programme", NULL);
  }
}

/* commandes reçues par le réseau (POST /api/rx) : même traitement que la liaison série */
void interp_feed(const char *d, uint32_t n)
{
  static char nl[600]; static uint32_t nn;
  for (uint32_t i = 0; i < n; i++) {
    char c = d[i];
    if (c == '\n' || c == '\r') { if (nn) { nl[nn] = 0; command(nl); nn = 0; } }
    else if (nn < sizeof nl - 1) nl[nn++] = c;
  }
}

void interp_poll(void)
{
  static uint32_t t_cyc, t_dbg;
  int c;
  while ((c = uart_getc()) >= 0) {
    if (c == '\n' || c == '\r') { if (ll) { line[ll] = 0; command(line); ll = 0; } }
    else if (ll < sizeof line - 1) line[ll++] = (char)c;
  }
  uint32_t now = HAL_GetTick();
  if (running && now - t_cyc >= cycle_ms) { t_cyc = now; step(now); }
  if (running && now - t_dbg >= DEBUG_MS && !audio_capture_on() && !sdfs_busy() && uart_tx_free() > 2000u) { t_dbg = now; debug_out(); }
  sdfs_poll();
  audio_capture_poll();
  if (ui_ok) { player_poll(); log_widgets(); app_poll(); }
  espflash_poll(); esp_poll(); f4_poll();
  obd_poll();
  if (load_path[0]) { char p[64]; strcpy(p, load_path); load_path[0] = 0; interp_load_file(p); }
  if (fw2_path[0] && now - fw2_t0 > 300u) { char p[100]; strcpy(p, fw2_path); fw2_path[0] = 0; fw2_install(p); }
}
