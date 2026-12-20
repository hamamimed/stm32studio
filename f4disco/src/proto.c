/* proto.c — F4DISCO : protocole texte avec la F746 (voir ../PROTOCOLE.md)
 * F746 -> F4 : lignes « !COMMANDE arguments » ; F4 -> F746 : lignes « $… ». Les lignes sans « ! » sont ignorées. */
#include "f4.h"
#include "usbd_cdc_if.h"
#include "expr.h"                           /* communs avec le firmware F746 (../firmware/src) */
#include "geo_blk.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>

static char ln[200]; static int ll;
static uint32_t bin_left;                    /* octets binaires attendus après « !PCMD n » */

void reply(const char *s) { cdc_write(s, (int)strlen(s)); cdc_write("\r\n", 2); }
void replyf(const char *fmt, ...)
{
  char t[200]; va_list a; va_start(a, fmt); int n = vsnprintf(t, sizeof t - 2, fmt, a); va_end(a);
  if (n < 0) return;
  if (n > (int)sizeof t - 3) n = (int)sizeof t - 3;
  t[n++] = '\r'; t[n++] = '\n'; cdc_write(t, n);
}

/* découpe en mots (séparés par des espaces) ; renvoie le nombre de mots */
static int words(char *s, char **w, int max)
{
  int n = 0;
  while (*s && n < max) {
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) break;
    w[n++] = s;
    while (*s && *s != ' ' && *s != '\t') s++;
    if (*s) *s++ = 0;
  }
  return n;
}
/* numéro de LED : 0..3 ou initiale de la couleur (V/G vert, O orange, R rouge, B bleu) */
static int led_num(const char *s)
{
  if (s[0] >= '0' && s[0] <= '3' && !s[1]) return s[0] - '0';
  switch (s[0] & ~0x20) { case 'V': case 'G': return 0; case 'O': return 1; case 'R': return 2; case 'B': return 3; }
  return -1;
}

/* !CALC id [x=.. a=.. b=..] expression -> $CALC id valeur */
static void calc(char *rest)
{
  char *p = rest; while (*p == ' ') p++;
  char *id = p; while (*p && *p != ' ') p++;
  if (*p) *p++ = 0;
  float v[3] = {0, 0, 0};
  for (;;) {
    while (*p == ' ') p++;
    if ((p[0] == 'x' || p[0] == 'a' || p[0] == 'b') && p[1] == '=') {
      int k = p[0] == 'x' ? 0 : p[0] == 'a' ? 1 : 2; char *e; v[k] = strtof(p + 2, &e); p = e; continue;
    }
    break;
  }
  if (!*id || !*p) { reply("$ERR CALC : !CALC id [x=1 a=2 b=3] expression"); return; }
  static expr_t e; int r = expr_compile(&e, p);
  if (r) { replyf("$ERR CALC %s formule invalide (position %d)", id, r); return; }
  float y = expr_eval(&e, v[0], v[1], v[2]);
  if (y != y) replyf("$CALC %s nan", id); else replyf("$CALC %s %.7g", id, (double)y);
}
/* !GEO id n a b c -> $GEO id sortie1 sortie2 (blocs « Formules » de l'appli geo, geo_blk.c) */
static void geo(char **w, int n)
{
  if (n < 4) { reply("$ERR GEO : !GEO id n a [b] [c]"); return; }
  int code = atoi(w[2]);
  if (code < 0 || code >= GB_COUNT) { replyf("$ERR GEO formule 0 a %d", GB_COUNT - 1); return; }
  double o2 = 0, o1 = geo_blk(code, strtod(w[3], NULL), n > 4 ? strtod(w[4], NULL) : 0, n > 5 ? strtod(w[5], NULL) : 0, &o2);
  replyf("$GEO %s %.7g %.7g", w[1], o1, o2);
}

static void command(char *l)
{
  if (!strncmp(l, "!CALC ", 6) || !strncmp(l, "!calc ", 6)) { calc(l + 6); return; }
  if (!strncmp(l, "!LCD", 4) || !strncmp(l, "!lcd", 4)) {
#ifdef BOARD_F429
    lcd_cmd(l + 4);
#else
    reply("$ERR LCD : pas d'ecran sur cette carte");
#endif
    return;
  }
  char *w[8]; int n = words(l + 1, w, 8);
  if (!n) return;
  for (char *p = w[0]; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
  const char *c = w[0];
  if (!strcmp(c, "HELLO")) { 
#ifdef BOARD_F429
    replyf("$HELLO F4DISCO v%d fw=%d " F4_CARTE "acc=%s audio=%s ecran=%s gyro=%s", F4_PROTO, F4_FW, acc_name(), audio_name(), lcd_name(), gyro_name());
#else
    replyf("$HELLO F4DISCO v%d fw=%d " F4_CARTE "acc=%s audio=%s", F4_PROTO, F4_FW, acc_name(), audio_name());
#endif
    return;
  }
  if (!strcmp(c, "PING")) { replyf("$PONG %lu", (unsigned long)HAL_GetTick()); return; }
  if (!strcmp(c, "LED")) {
    if (n < 3) { reply("$ERR LED : !LED n 0|1|T"); return; }
    int k = led_num(w[1]); if (k < 0) { reply("$ERR LED : numero 0 a 3"); return; }
    if (!led_exists(k)) { replyf("$ERR LED %d absente sur cette carte (" F4_LEDS ")", k); return; }
    int v = (w[2][0] == 'T' || w[2][0] == 't') ? !led_get(k) : atoi(w[2]) != 0;
    led_set(k, v); replyf("$LED %d %d", k, v); return;
  }
  if (!strcmp(c, "LEDS")) {
    if (n >= 2) { int m = atoi(w[1]); for (int k = 0; k < 4; k++) led_set(k, (m >> k) & 1); }
    int m = 0; for (int k = 0; k < 4; k++) m |= led_get(k) << k;
    replyf("$LEDS %d", m); return;
  }
  if (!strcmp(c, "BTN")) { replyf("$BTN %d", btn_read()); return; }
  if (!strcmp(c, "DOUT")) { io_dout(n > 1 ? w[1] : NULL, n > 2 ? w[2] : NULL); return; }
  if (!strcmp(c, "DIN")) { io_din(n > 1 ? w[1] : NULL, n > 2 ? w[2] : NULL); return; }
  if (!strcmp(c, "ADC")) { io_adc(n > 1 ? w[1] : NULL, n > 2 ? w[2] : NULL); return; }
  if (!strcmp(c, "PWM")) { io_pwm(n > 1 ? w[1] : NULL, n > 2 ? w[2] : NULL, n > 3 ? w[3] : NULL); return; }
  if (!strcmp(c, "SERVO")) { io_servo(n > 1 ? w[1] : NULL, n > 2 ? w[2] : NULL); return; }
  if (!strcmp(c, "ACC")) { acc_cmd(n > 1 ? w[1] : NULL); return; }
#ifdef BOARD_F429
  if (!strcmp(c, "GYRO")) { gyro_cmd(n > 1 ? w[1] : NULL); return; }
#else
  if (!strcmp(c, "GYRO")) { reply("$ERR GYRO : pas de gyroscope sur cette carte"); return; }
#endif
  if (!strcmp(c, "MIC")) { mic_cmd(n > 1 ? w[1] : NULL); return; }
  if (!strcmp(c, "GEO")) { geo(w, n); return; }
  if (!strcmp(c, "MICRAW")) { mic_raw(); return; }
  if (!strcmp(c, "TONE")) { audio_tone(n > 1 ? w[1] : NULL, n > 2 ? w[2] : NULL, n > 3 ? w[3] : NULL); return; }
  if (!strcmp(c, "VOL")) { audio_volume(n > 1 ? w[1] : NULL); return; }
  if (!strcmp(c, "PCM")) { audio_pcm(n > 1 ? w[1] : NULL, n > 2 ? w[2] : NULL); return; }
  if (!strcmp(c, "PCMD")) {                  /* suivent n octets binaires (PCM 16 bits mono) */
    long k = n > 1 ? atol(w[1]) : 0;
    if (k == 0) { replyf("$PCMD %lu", (unsigned long)audio_pcm_free()); return; }   /* !PCMD 0 : place libre, sans données */
    if (k < 0 || k > 4096) { reply("$ERR PCMD : 0 a 4096 octets"); return; }
    bin_left = (uint32_t)k; return;           /* réponse « $PCMD place » à la fin du bloc */
  }
  if (!strcmp(c, "STOP")) {
    io_stop_streams(); acc_stop(); mic_stop(); audio_stop();
#ifdef BOARD_F429
    gyro_stop();
#endif
    reply("$OK STOP"); return;
  }
  replyf("$ERR commande inconnue %s", c);
}

void proto_poll(void)
{
  int ch;
  /* une réponse fait 200 octets au plus : on n'exécute une commande que si elle a la place d'être envoyée
   * (sinon on laisse les octets dans la file de réception ; l'hôte attend, rien n'est perdu) */
  while (cdc_tx_free() >= 256 && (ch = cdc_getc()) >= 0) {
    if (bin_left) { audio_pcm_byte((uint8_t)ch); if (--bin_left == 0) replyf("$PCMD %lu", (unsigned long)audio_pcm_free()); continue; }
    if (ch == '\r' || ch == '\n') { ln[ll] = 0; if (ll && ln[0] == '!') command(ln); ll = 0; continue; }
    if (ll < (int)sizeof ln - 1) ln[ll++] = (char)ch;
  }
}
