/* f4link.c — STM32 Studio : coprocesseur STM32F4DISCOVERY branché sur CN13 (USB CDC, 0483:5740)
 * Protocole : voir f4disco/PROTOCOLE.md. Vers la F4 : lignes « !… » ; réponses et événements : lignes « $… ».
 * Une seule carte à la fois sur CN13 : ESP32/ESP8266 (esp.c) ou F4 (ici) ; usbser.c dit laquelle est branchée.
 * Les blocs F4_… s'inscrivent au chargement du programme (entrées, mesures périodiques) ; f4link envoie les
 * abonnements dès que la F4 répond (et de nouveau si elle est rebranchée), puis seulement les valeurs qui changent.
 * F4 absente : les blocs donnent 0 et la console reçoit « @W F4 absente » (au plus toutes les 30 s). */
#include "main.h"
#include "ff.h"
#include "audio.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static char cur[160]; static int cl;
static int was, present, need_setup; static char hello[96];
static uint32_t t_hello, t_echo, t_warn, n_lines, n_err;
static int btn;
static uint8_t led_want, led_used, led_known, led_sent;    /* masques des 4 LED (bit n = LED n) */
static float acc[3], mic; static uint16_t acc_per, mic_per;
static float gyr[3], ang[3]; static uint16_t gyr_per; static uint32_t gyr_t;   /* gyroscope de la F429 : °/s et angles intégrés ici */

/* écran de la F4 (32F429IDISCOVERY, protocole v4) : blocs F4_LCD… ; dessin redemandé (dirty) après chaque !LCD CLR */
enum { L_TXT, L_BAR, L_BTN };
#define NLCD 24
typedef struct {
  uint8_t kind, dirty, len, down; int16_t x, y, w, h; uint8_t sz, dec;
  float val, sent, lo, hi; uint32_t t; const char *txt; char fg[12], bg[12];
} lcd_t;
#define lc ((lcd_t *)0xC0787000u)                         /* en SDRAM (1,5 Ko, zone libre 0xC0787000..0xC0787FFF) */
static int nlcd, lcd_used, lcd_rot, lcd_clear; static char lcd_bg[12] = "000000";
static int t_down, t_x, t_y;                              /* $TOUCH : doigt posé, position (coordonnées de l'écran F4) */

/* entrées / sorties des blocs : une case par broche (ou par bloc de calcul) */
enum { K_DOUT, K_DIN, K_ADC, K_PWM, K_SERVO, K_CALC };
#define NIO 32
static struct {
  uint8_t kind, pi, ni, known, pending; uint16_t par;      /* par : résistance (DIN), période (ADC), Hz (PWM) */
  float val, sent, in[3]; uint32_t t; const char *expr;
} io[NIO];
static int nio;
static const char PN[] = "ABCDEFGHIJK";

static void send(const char *l)
{
  char t[220]; int n = snprintf(t, sizeof t, "%s\n", l);
  if (n >= (int)sizeof t) n = (int)sizeof t - 1;
  if (n > 0 && usbser_tx_free() >= n) usbser_write(t, n);      /* ligne entière ou rien : une ligne coupée casserait le flux PCM */
}
/* nombre -> texte court (7 chiffres significatifs), sans printf flottant */
static char *fnum(char *b, float v)
{
  if (v != v) { strcpy(b, "0"); return b; }
  char *p = b; if (v < 0) { *p++ = '-'; v = -v; }
  if (v >= 1e9f || (v > 0 && v < 1e-4f)) {
    int ex = 0; while (v >= 10.f) { v /= 10.f; ex++; } while (v < 1.f) { v *= 10.f; ex--; }
    long m = (long)(v * 1e6f + .5f); sprintf(p, "%ld.%06lde%d", m / 1000000, m % 1000000, ex); return b;
  }
  long ip = (long)v; long fr = (long)((v - (float)ip) * 1e6f + .5f); if (fr >= 1000000) { ip++; fr -= 1000000; }
  int k = sprintf(p, "%ld.%06ld", ip, fr); char *e = p + k - 1; while (*e == '0') *e-- = 0; if (*e == '.') *e = 0;
  return b;
}
static int find(int kind, int pi, int ni) { for (int k = 0; k < nio; k++) if (io[k].kind == kind && io[k].pi == pi && io[k].ni == ni) return k; return -1; }
static int pin_of(const char *s, int *pi, int *ni)
{
  if (s[0] != 'P' || s[1] < 'A' || s[1] > 'K') return 0;
  *pi = s[1] - 'A'; *ni = atoi(s + 2); return 1;
}

/* ---------- flux PCM vers la sortie casque de la F4 : fichier WAV (W.on = 1) ou son du lecteur MP3 (W.on = 2) ---------- */
static struct { int on, stereo, ended; uint32_t left, rate, inflight; int32_t credit; uint32_t t_end, sent, t_ask;
                uint16_t q[64]; uint8_t qh, qt; uint32_t t_open, ch; int32_t cap, fill; } W;   /* ch : voies envoyées ; cap : réserve de la F4 */   /* q : tailles des blocs envoyés dont la F4 n'a pas encore répondu */
/* tampon de lecture (2 Ko) et fichier en SDRAM, dans la zone libre 0xC0786000..0xC0787FFF (avant l'appli geo) */
#define WBUF ((uint8_t *)0xC0786000u)
#define WF   ((FIL *)0xC0786800u)
_Static_assert(sizeof(FIL) <= 0x1800, "FIL depasse la zone SDRAM de f4link");
static void pcm_open(uint32_t rate);
static int no_audio;                                     /* $HELLO … audio=aucun (F4 sur 32F429IDISCOVERY) : le son reste sur la F746 */
static int proto;                                        /* version du protocole de la F4 ($HELLO … v3) : stéréo dès la v3 */
static void wav_stop(const char *why)
{
  if (W.on == 1) { f_close(WF); W.on = 0; send("!PCM 0"); if (why) { uart_puts("@I F4 PCM : "); uart_puts(why); uart_puts("\r\n"); } }
}
void f4_pcm_file(const char *path)
{
  while (*path == ' ') path++;
  if (W.on == 1) wav_stop("arrete");
  if (!*path) return;
  if (W.on == 2) { W.on = 0; send("!PCM 0"); audio_stream_route(0); }      /* le WAV passe avant le son du lecteur */
  if (!f4_present()) { uart_puts("@W F4 absente : pas de flux PCM\r\n"); return; }
  if (no_audio) { uart_puts("@ERR F4 PCM : cette F4 n'a pas de sortie son (audio=aucun)\r\n"); return; }
  char fn[100]; strncpy(fn, path, sizeof fn - 1); fn[sizeof fn - 1] = 0; fs_from_utf8(fn);
  if (!fs_ready(fn) || f_open(WF, fn, FA_READ) != FR_OK) { uart_puts("@ERR F4 PCM : fichier introuvable\r\n"); return; }
  uint8_t h[12]; UINT br; uint32_t rate = 0; int ch = 0, bits = 0, fmt = 0;
  if (f_read(WF, h, 12, &br) != FR_OK || br != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) { f_close(WF); uart_puts("@ERR F4 PCM : pas un fichier WAV\r\n"); return; }
  for (;;) {                                               /* morceaux « fmt » puis « data » */
    uint8_t c[8]; if (f_read(WF, c, 8, &br) != FR_OK || br != 8) { f_close(WF); uart_puts("@ERR F4 PCM : morceau data introuvable\r\n"); return; }
    uint32_t n = (uint32_t)c[4] | (uint32_t)c[5] << 8 | (uint32_t)c[6] << 16 | (uint32_t)c[7] << 24;
    if (!memcmp(c, "fmt ", 4)) {
      uint8_t q[16]; f_read(WF, q, 16, &br);
      fmt = q[0] | q[1] << 8; ch = q[2] | q[3] << 8; rate = (uint32_t)q[4] | (uint32_t)q[5] << 8 | (uint32_t)q[6] << 16; bits = q[14] | q[15] << 8;
      f_lseek(WF, f_tell(WF) + n - 16 + (n & 1u));
    } else if (!memcmp(c, "data", 4)) { W.left = n; break; }
    else f_lseek(WF, f_tell(WF) + n + (n & 1u));
  }
  if (fmt != 1 || bits != 16 || ch < 1 || ch > 2 || rate < 8000 || rate > 48000) {
    f_close(WF); uart_puts("@ERR F4 PCM : WAV 16 bits mono ou stereo, 8000 a 48000 Hz seulement\r\n"); return;
  }
  W.on = 1; W.ended = 0; W.stereo = ch == 2; W.rate = rate; W.sent = 0; W.ch = (W.stereo && proto >= 3) ? 2u : 1u; pcm_open(rate);
  char t[24]; snprintf(t, sizeof t, "%lu Hz", (unsigned long)rate);
  uart_puts("@OK F4 PCM : lecture de "); uart_puts(path); uart_puts(", "); uart_puts(t); uart_puts(W.ch == 2 ? " stereo\r\n" : W.stereo ? " stereo -> mono\r\n" : " mono\r\n");
}
/* peut-on envoyer un bloc ? sinon, quand rien n'est en route, redemande la place libre de la F4 (!PCMD 0) ;
 * sans réponse depuis 0,5 s (réponse perdue), on repart de zéro */
static int pcm_can(uint32_t now, int32_t credit)
{
  if (W.qh != W.qt && now - W.t_ask > 500u) { W.qt = W.qh; W.inflight = 0; }
  if ((uint8_t)(W.qh - W.qt) >= 60u || usbser_tx_free() < 2048 + 32) return 0;   /* un bloc entier + son en-tête */
  if (credit < 256) {
    if (W.credit >= 0 && W.qh == W.qt && now - W.t_ask >= 20u) { send("!PCMD 0"); W.q[W.qh++ & 63u] = 0; W.t_ask = now; }
    return 0;
  }
  return 1;
}
static void pcm_open(uint32_t rate)
{
  char t[32]; W.credit = -1; W.inflight = 0; W.qh = W.qt = 0; W.t_ask = W.t_open = HAL_GetTick();
  if (W.ch == 2) snprintf(t, sizeof t, "!PCM %lu 2", (unsigned long)rate); else snprintf(t, sizeof t, "!PCM %lu", (unsigned long)rate);
  send(t);
}

/* son du lecteur (MP3, radio, vidéo, WAV du lecteur) vers la F4 : stéréo à la fréquence du codec (F4 protocole v3),
 * sinon mono 24 kHz ; la F4 garde ~1/4 s d'avance (W.fill), pas toute sa réserve, pour limiter le retard */
static uint8_t r_want;
static void route_stop(void) { if (W.on == 2) { W.on = 0; send("!PCM 0"); } audio_stream_route(0); }
static void route_poll(uint32_t now)
{
  if (W.on == 1) return;                                  /* un WAV (@F4PCM) passe avant */
  if (!r_want || !f4_present() || no_audio) { route_stop(); return; }   /* sinon : prise casque de la F746 */
  int act = audio_stream_active();
  if (W.on == 0) {
    if (!act) return;
    W.on = 2; W.ended = 0; W.sent = 0;
    if (proto >= 3) { W.ch = 2; W.rate = (uint32_t)audio_rate(); } else { W.ch = 1; W.rate = (uint32_t)audio_stream_route_rate(); }
    pcm_open(W.rate); audio_stream_route(1); return;
  }
  if (!act) {                                             /* fin du morceau : la F4 vide sa réserve, puis on ferme */
    if (!W.ended) { W.ended = 1; W.t_end = now + 600u; } else if ((int32_t)(now - W.t_end) >= 0) route_stop();
    return;
  }
  W.ended = 0;
  static int16_t rb[1024]; static char hdr[16];
  if (W.credit < 0) return;                               /* en attente de la réponse à !PCM */
  for (int blocks = 0; blocks < 6; blocks++) {
    int32_t eff = W.credit - (W.cap - W.fill);
    if (!pcm_can(now, eff)) return;
    uint32_t fb = 2u * W.ch, max = (eff >= 2048 ? 2048u : (uint32_t)eff) / fb;      /* trames */
    uint32_t n = W.ch == 2 ? audio_stream_pull2(rb, max) : audio_stream_pull(rb, max);
    if (!n) return;
    uint32_t nb = n * fb;
    int hn = snprintf(hdr, sizeof hdr, "!PCMD %lu\n", (unsigned long)nb);
    usbser_write(hdr, hn); usbser_write((const char *)rb, (int)nb);
    W.credit -= (int32_t)nb; W.inflight += nb; W.sent += nb; W.q[W.qh++ & 63u] = (uint16_t)nb; W.t_ask = now;
  }
}
void f4_audio_set(int on)
{
  r_want = (uint8_t)(on != 0);
  uart_puts(r_want ? "@OK son du lecteur -> F4 (casque de la F4 si elle est branchee)\r\n" : "@OK son du lecteur -> F746 (prise casque CN10)\r\n");
  if (r_want && f4_present() && no_audio) uart_puts("@W F4 sans sortie son (audio=aucun) : le son reste sur la F746\r\n");
}
int f4_audio_want(void) { return r_want; }

static void wav_poll(uint32_t now)
{
  if (W.on != 1) return;
  if (!usbser_is_f4()) { f_close(WF); W.on = 0; return; }
  if (W.ended) { if ((int32_t)(now - W.t_end) >= 0) wav_stop("fin du fichier"); return; }
  uint8_t *in = WBUF; static char hdr[16];
  for (int blocks = 0; blocks < 4; blocks++) {
    if (!pcm_can(now, W.credit)) return;
    if (!W.left) {                                         /* fin : on laisse la F4 vider sa réserve */
      W.ended = 1; W.t_end = now + (uint32_t)((W.cap - W.credit) / (int32_t)(2u * W.ch)) * 1000u / W.rate + 300u; return;
    }
    uint32_t blk = W.ch == 2 ? (W.credit >= 2048 ? 2048u : (uint32_t)W.credit & ~3u)    /* octets à envoyer */
                             : (W.credit >= 1024 ? 1024u : (uint32_t)W.credit & ~1u);
    uint32_t want = (W.stereo && W.ch == 1) ? 2u * blk : blk; if (want > W.left) want = W.left;
    UINT br; if (f_read(WF, in, want, &br) != FR_OK || !br) { W.left = 0; continue; }
    W.left -= br;
    uint32_t n = br;
    if (W.stereo && W.ch == 1) {                            /* F4 ancienne : (G + D) / 2 */
      n = br / 2u; n &= ~1u;
      for (uint32_t i = 0; i < n / 2u; i++) {
        int16_t l = (int16_t)(in[4 * i] | in[4 * i + 1] << 8), r = (int16_t)(in[4 * i + 2] | in[4 * i + 3] << 8);
        int16_t m = (int16_t)(((int32_t)l + r) / 2); in[2 * i] = (uint8_t)m; in[2 * i + 1] = (uint8_t)((uint16_t)m >> 8);
      }
    }
    n &= W.ch == 2 ? ~3u : ~1u; if (!n) continue;
    int hn = snprintf(hdr, sizeof hdr, "!PCMD %lu\n", (unsigned long)n);
    usbser_write(hdr, hn); usbser_write((const char *)in, (int)n);
    W.credit -= (int32_t)n; W.inflight += n; W.sent += n; W.q[W.qh++ & 63u] = (uint16_t)n; W.t_ask = now;
  }
}

static void line(const char *l)
{
  n_lines++;
  int echo = t_echo && HAL_GetTick() - t_echo < 1500u;
  if (echo && strncmp(l, "$PCMD ", 6)) { uart_puts("@I F4 : "); uart_puts(l); uart_puts("\r\n"); }
  int pi, ni, k;
  if (!strncmp(l, "$HELLO ", 7)) {
    int first = !present;
    present = 1; strncpy(hello, l + 7, sizeof hello - 1); hello[sizeof hello - 1] = 0;
    { const char *v = strstr(hello, "F4DISCO v"); proto = v ? atoi(v + 9) : 1; }
    no_audio = strstr(hello, "audio=aucun") != NULL;
    if (first) {
      btn = 0; memset(acc, 0, sizeof acc); mic = 0; memset(gyr, 0, sizeof gyr); memset(ang, 0, sizeof ang); gyr_t = 0; led_sent = 0; led_known = 0; t_down = 0;   /* rien de l'ancienne carte */
      uart_puts("@I F4 : presente ("); uart_puts(hello); uart_puts(")\r\n"); need_setup = 1;
    }
  }
  else if (!strncmp(l, "$BTN ", 5)) btn = atoi(l + 5) != 0;
  else if (!strncmp(l, "$TOUCH ", 7)) { char *e; t_x = (int)strtol(l + 7, &e, 10); t_y = (int)strtol(e, NULL, 10); t_down = t_x >= 0; }
  else if (!strncmp(l, "$ACC ", 5)) { char *e; acc[0] = strtof(l + 5, &e); acc[1] = strtof(e, &e); acc[2] = strtof(e, NULL); }
  else if (!strncmp(l, "$MIC ", 5)) mic = strtof(l + 5, NULL);
  else if (!strncmp(l, "$GYRO ", 6)) {
    char *e; uint32_t now = HAL_GetTick();
    gyr[0] = strtof(l + 6, &e); gyr[1] = strtof(e, &e); gyr[2] = strtof(e, NULL);
    if (gyr_t && now - gyr_t < 1000u) for (int i = 0; i < 3; i++) ang[i] += gyr[i] * (float)(now - gyr_t) * 0.001f;
    gyr_t = now;
  }
  else if ((!strncmp(l, "$DIN ", 5) || !strncmp(l, "$ADC ", 5)) && pin_of(l + 5, &pi, &ni)) {
    if ((k = find(l[1] == 'D' ? K_DIN : K_ADC, pi, ni)) >= 0) { const char *v = strchr(l + 5, ' '); if (v) io[k].val = strtof(v, NULL); }
  }
  else if (!strncmp(l, "$CALC ", 6)) {
    char *e; k = (int)strtol(l + 6, &e, 10);
    if (k >= 0 && k < nio && io[k].kind == K_CALC) { io[k].pending = 0; io[k].val = strtof(e, NULL); io[k].known = strncmp(e, " nan", 4) != 0; }
  }
  else if (W.on && (!strncmp(l, "$PCM 0 ", 7) || !strncmp(l, "$OK STOP", 8))) {
    /* flux coupé côté F4 (!STOP, !PCM 0 tapés à la main, F4 redémarrée) : on le rouvre, sinon la F4 jetterait les données */
    if (HAL_GetTick() - W.t_open > 300u) pcm_open(W.rate);
  }
  else if (!strncmp(l, "$PCM ", 5) && W.on) {               /* $PCM débit place [voies] : réserve vide de la F4 */
    const char *sp = strchr(l + 5, ' ');
    W.credit = W.cap = (int32_t)strtoul(sp ? sp : "0", NULL, 10);
    int32_t q = (int32_t)(W.rate * 2u * W.ch / 4u);                   /* 1/4 s d'avance */
    W.fill = q < W.cap * 3 / 4 ? q : W.cap * 3 / 4;
  }
  else if (!strncmp(l, "$PCMD ", 6) && W.on) {               /* réponse au plus ancien bloc envoyé : place libre de la F4 */
    uint32_t fr = strtoul(l + 6, NULL, 10);
    if (W.qh != W.qt) { uint16_t n = W.q[W.qt++ & 63u]; W.inflight = W.inflight >= n ? W.inflight - n : 0; }
    W.credit = (int32_t)fr - (int32_t)W.inflight;
  }
  else if (!strncmp(l, "$ERR", 4)) {
    n_err++;
    if (!strncmp(l, "$ERR CALC ", 10)) { k = atoi(l + 10); if (k >= 0 && k < nio && io[k].kind == K_CALC) { io[k].pending = 0; io[k].known = 0; } }
    if (!echo) { uart_puts("@W F4 : "); uart_puts(l + 1); uart_puts("\r\n"); }
  }
}

/* abonnements : envoyés quand la F4 se présente et après chaque chargement de programme */
static void setup(void)
{
  char t[48];
  send("!STOP");
  for (int k = 0; k < nio; k++) {
    io[k].known = 0; io[k].pending = 0; if (io[k].kind == K_CALC) io[k].par = 0;
    if (io[k].kind == K_DIN) { snprintf(t, sizeof t, "!DIN P%c%d %s", PN[io[k].pi], io[k].ni, io[k].par == 1 ? "UP" : io[k].par == 2 ? "DOWN" : "NONE"); send(t); }
    if (io[k].kind == K_ADC) { snprintf(t, sizeof t, "!ADC P%c%d %u", PN[io[k].pi], io[k].ni, io[k].par ? io[k].par : 100u); send(t); }
  }
  if (acc_per) { snprintf(t, sizeof t, "!ACC %u", acc_per); send(t); }
  if (mic_per) { snprintf(t, sizeof t, "!MIC %u", mic_per); send(t); }
  if (gyr_per) {                                              /* nouveau zéro (le capteur dérive en chauffant), puis le flux */
    send("!GYRO Z"); snprintf(t, sizeof t, "!GYRO %u", gyr_per); send(t);
    gyr_t = 0; memset(ang, 0, sizeof ang);
  }
  if (W.on) pcm_open(W.rate);                                 /* !STOP a coupé le flux PCM : on le rouvre */
  led_known = 0;
  if (lcd_used) lcd_clear = 1;                                /* l'écran de la F4 est effacé puis tout est redessiné */
}

/* ---------- écran de la F4 ---------- */
static int has_screen(void) { return strstr(hello, "ecran=") && !strstr(hello, "ecran=aucun"); }
static int lcd_out(const char *l)                           /* une ligne entière, ou rien (on réessaie au tour suivant) */
{
  int n = (int)strlen(l) + 1;
  if (usbser_tx_free() < n + 600) return 0;
  send(l); return 1;
}
/* texte du bloc : « {} » est remplacé par la valeur (dec décimales) ; sans « {} », texte fixe */
static int lcd_fmt(char *t, int n, int k)
{
  char v[24]; int d = lc[k].dec > 6 ? 6 : lc[k].dec; float a = lc[k].val;
  if (a != a) strcpy(v, "--");
  else { long m = 1; for (int i = 0; i < d; i++) m *= 10; long q = lrintf(fabsf(a) * (float)m);
         if (d) snprintf(v, sizeof v, "%s%ld,%0*ld", a < 0 && q ? "-" : "", q / m, d, q % m); else snprintf(v, sizeof v, "%s%ld", a < 0 && q ? "-" : "", q); }
  const char *s = lc[k].txt ? lc[k].txt : "", *p = strstr(s, "{}");
  if (p) return snprintf(t, (size_t)n, "%.*s%s%s", (int)(p - s), s, v, p + 2);
  return snprintf(t, (size_t)n, "%s", s);
}
static int lcd_chars(const char *s) { int n = 0; for (; *s; s++) if ((*s & 0xC0) != 0x80) n++; return n; }
static const int FW[6] = { 0, 5, 7, 11, 14, 17 };          /* largeur des lettres, tailles 1..5 (polices de la F746) */
static const int FH[6] = { 0, 8, 12, 16, 20, 24 };
static void lcd_poll(uint32_t now)
{
  char t[200], u[96];
  if (lcd_clear) {
    snprintf(t, sizeof t, "!LCD ROT %d", lcd_rot); if (!lcd_out(t)) return;
    snprintf(t, sizeof t, "!LCD CLR %s", lcd_bg); if (!lcd_out(t)) return;
    lcd_clear = 0; for (int k = 0; k < nlcd; k++) { lc[k].dirty = 1; lc[k].len = 0; }
  }
  for (int k = 0; k < nlcd; k++) {
    if (!lc[k].dirty && (lc[k].val == lc[k].sent || now - lc[k].t < 100u)) continue;   /* 10 mises à jour par seconde au plus */
    switch (lc[k].kind) {
      case L_TXT: {
        lcd_fmt(u, sizeof u - 24, k); int n = (int)strlen(u), c = lcd_chars(u);
        while (c < lc[k].len && n < (int)sizeof u - 1) { u[n++] = ' '; u[n] = 0; c++; }    /* efface la fin de l'ancien texte */
        snprintf(t, sizeof t, "!LCD TXT %d %d %d %s %s %s", lc[k].x, lc[k].y, lc[k].sz, lc[k].fg, lc[k].bg[0] ? lc[k].bg : lcd_bg, u);
        if (!lcd_out(t)) return;
        lc[k].len = (uint8_t)(c > 255 ? 255 : c); break; }
      case L_BAR: {
        float r = lc[k].hi - lc[k].lo, pc = r != 0 ? (lc[k].val - lc[k].lo) * 100.f / r : 0;
        snprintf(t, sizeof t, "!LCD BAR %d %d %d %d %d %s %s", lc[k].x, lc[k].y, lc[k].w, lc[k].h, (int)lrintf(pc < 0 ? 0 : pc > 100 ? 100 : pc), lc[k].fg, lc[k].bg[0] ? lc[k].bg : "263238");
        if (!lcd_out(t)) return;
        break; }
      case L_BTN: {                                          /* bouton : plein (appuyé) ou cadre, texte centré */
        int down = lc[k].val != 0, sz = 3; const char *s = lc[k].txt ? lc[k].txt : "";
        while (sz > 1 && (lcd_chars(s) * FW[sz] > lc[k].w - 4 || FH[sz] > lc[k].h - 4)) sz--;
        int tx = lc[k].x + (lc[k].w - lcd_chars(s) * FW[sz]) / 2, ty = lc[k].y + (lc[k].h - FH[sz]) / 2;
        if (usbser_tx_free() < 3 * 120 + 600) return;
        snprintf(t, sizeof t, "!LCD RECT %d %d %d %d %s", lc[k].x, lc[k].y, lc[k].w, lc[k].h, down ? lc[k].fg : lcd_bg); lcd_out(t);
        snprintf(t, sizeof t, "!LCD CADRE %d %d %d %d %s", lc[k].x, lc[k].y, lc[k].w, lc[k].h, lc[k].fg); lcd_out(t);
        snprintf(t, sizeof t, "!LCD TXT %d %d %d %s - %s", tx, ty, sz, down ? lcd_bg : lc[k].fg, s); lcd_out(t);
        break; }
    }
    lc[k].dirty = 0; lc[k].sent = lc[k].val; lc[k].t = now;
  }
}
/* couleur du studio (#rrggbb) -> texte pour la F4 (rrggbb) ; vide si absente */
static void col(char *d, const char *s, const char *dflt)
{
  while (*s == ' ') s++;
  if (*s == '#') s++;
  int n = 0; while (n < 6 && ((s[n] >= '0' && s[n] <= '9') || ((s[n] | 0x20) >= 'a' && (s[n] | 0x20) <= 'f'))) n++;
  if (n == 6) { memcpy(d, s, 6); d[6] = 0; } else strcpy(d, dflt);
}
/* inscription : n = x y l h (ou x y taille décimales pour le texte) ; s1 = texte (« {} » = valeur) ou « min max » (barre) ;
 * s2 = « couleur[,fond] » ; renvoie la case (-1 : plus de place) */
int f4_lcd_reg(int kind, const float *n, const char *s1, const char *s2)
{
  if (nlcd >= NLCD) { uart_puts("@W F4 : trop de blocs d'ecran F4 (24 au plus)\r\n"); return -1; }
  int k = nlcd++; memset(&lc[k], 0, sizeof lc[k]);
  lc[k].kind = (uint8_t)kind; lc[k].x = (int16_t)n[0]; lc[k].y = (int16_t)n[1]; lc[k].dirty = 1;
  if (kind == L_TXT) { lc[k].sz = (uint8_t)(n[2] < 1 ? 1 : n[2] > 5 ? 5 : n[2]); lc[k].dec = (uint8_t)(n[3] < 0 ? 0 : n[3]); lc[k].txt = s1; }
  else { lc[k].w = (int16_t)n[2]; lc[k].h = (int16_t)n[3]; }
  if (kind == L_BAR) { char *e; lc[k].lo = strtof(s1, &e); lc[k].hi = strtof(e, NULL); if (lc[k].hi == lc[k].lo) { lc[k].lo = 0; lc[k].hi = 100; } }
  if (kind == L_BTN) lc[k].txt = s1;
  const char *c2 = strchr(s2, ',');
  col(lc[k].fg, s2, kind == L_BAR ? "00c000" : kind == L_BTN ? "1e88e5" : "ffffff");
  if (c2) col(lc[k].bg, c2 + 1, ""); 
  lcd_used = 1; lc[k].val = kind == L_TXT ? 0 : 0;
  if (f4_present()) lcd_clear = 1;
  return k;
}
void f4_lcd_screen(int rot, const char *bg) { lcd_rot = rot & 3; col(lcd_bg, bg, "000000"); lcd_used = 1; if (f4_present()) lcd_clear = 1; }
void f4_lcd_redraw(void) { if (lcd_used) lcd_clear = 1; }
void f4_lcd_val(int k, float v) { if (k >= 0 && k < nlcd) lc[k].val = v; }
/* bouton tactile : 1 tant que le doigt est dans le rectangle */
int f4_lcd_btn(int k)
{
  if (k < 0 || k >= nlcd || !f4_present()) return 0;
  int in = t_down && t_x >= lc[k].x && t_x < lc[k].x + lc[k].w && t_y >= lc[k].y && t_y < lc[k].y + lc[k].h;
  lc[k].val = (float)in; return in;
}
void f4_touch(float *o) { int p = f4_present(); o[0] = p ? (float)t_down : 0; o[1] = p && t_down ? (float)t_x : 0; o[2] = p && t_down ? (float)t_y : 0; }

void f4_poll(void)
{
  int rdy = usbser_is_f4(); uint32_t now = HAL_GetTick();
  if (rdy && !was) { present = 0; cl = 0; t_hello = now - 800u; }
  if (!rdy && was && present) { present = 0; uart_puts("@W F4 : debranchee\r\n"); }
  was = rdy;
  if ((!rdy || !present) && W.on == 2) { W.on = 0; audio_stream_route(0); }   /* F4 partie : le son revient sur la F746 */
  if (!rdy) return;
  if (!present && now - t_hello > 1000u) { t_hello = now; send("!HELLO"); }       /* jusqu'à la réponse */
  int c;
  while ((c = usbser_getc()) >= 0) {
    if (c == '\r' || c == '\n') { if (cl > 0) { cur[cl] = 0; if (cur[0] == '$') line(cur); } cl = 0; continue; }
    if (cl < (int)sizeof cur - 1) cur[cl++] = (char)c;
  }
  if (!present) return;
  if (need_setup) { need_setup = 0; setup(); }
  wav_poll(now);
  route_poll(now);
  if (usbser_tx_free() < 600) return;                        /* le flux PCM passe d'abord */
  if (lcd_used && has_screen()) lcd_poll(now);
  /* LED commandées par des blocs : seulement celles qui changent */
  uint8_t diff = (uint8_t)((led_want ^ led_sent) | (uint8_t)~led_known) & led_used;
  for (int k = 0; k < 4; k++) if (diff & (1u << k)) {
    char t[16]; snprintf(t, sizeof t, "!LED %d %d", k, (led_want >> k) & 1); send(t);
    led_sent = (uint8_t)((led_sent & ~(1u << k)) | (led_want & (1u << k))); led_known |= (uint8_t)(1u << k);
  }
  /* sorties et calculs : seulement ce qui a changé, 50 envois par seconde au plus par bloc */
  for (int k = 0; k < nio; k++) {
    char t[160], a[20], b[20], d[20]; int sent = 0;
    if (now - io[k].t < 20u) continue;
    switch (io[k].kind) {
      case K_DOUT:
        if (io[k].known && (io[k].val != 0) == (io[k].sent != 0)) break;
        snprintf(t, sizeof t, "!DOUT P%c%d %d", PN[io[k].pi], io[k].ni, io[k].val != 0); send(t); sent = 1; break;
      case K_PWM:
        if (io[k].known && fabsf(io[k].val - io[k].sent) < 0.1f) break;
        snprintf(t, sizeof t, "!PWM P%c%d %u %s", PN[io[k].pi], io[k].ni, io[k].par ? io[k].par : 1000u, fnum(a, io[k].val)); send(t); sent = 1; break;
      case K_SERVO:
        if (io[k].known && fabsf(io[k].val - io[k].sent) < 0.5f) break;
        snprintf(t, sizeof t, "!SERVO P%c%d %s", PN[io[k].pi], io[k].ni, fnum(a, io[k].val)); send(t); sent = 1; break;
      case K_CALC:
        if (io[k].pending && now - io[k].t < 500u) break;
        if (io[k].par == 1) break;                       /* déjà demandé pour ces valeurs de x a b */
        if (!io[k].expr || !io[k].expr[0]) break;
        snprintf(t, sizeof t, "!CALC %d x=%s a=%s b=%s %s", k, fnum(a, io[k].in[0]), fnum(b, io[k].in[1]), fnum(d, io[k].in[2]), io[k].expr);
        send(t); io[k].pending = 1; io[k].par = 1; io[k].t = now;
        continue;
      default: continue;
    }
    if (sent) { io[k].sent = io[k].val; io[k].known = 1; io[k].t = now; }
  }
}

int f4_present(void) { return usbser_is_f4() && present; }
/* blocs : avertit (au plus toutes les 30 s) quand la F4 n'est pas là */
static int need(void)
{
  if (f4_present()) return 1;
  uint32_t now = HAL_GetTick();
  if (!t_warn || now - t_warn > 30000u) { t_warn = now | 1u; uart_puts("@W F4 absente (STM32F4DISCOVERY sur CN13) : les blocs F4 donnent 0\r\n"); }
  return 0;
}
void f4_program_loaded(void)
{
  led_used = 0; led_want = 0; t_warn = 0; nio = 0; acc_per = mic_per = 0; gyr_per = 0;
  memset(gyr, 0, sizeof gyr); memset(ang, 0, sizeof ang); gyr_t = 0;
  nlcd = 0; lcd_used = 0; lcd_rot = 0; strcpy(lcd_bg, "000000"); lcd_clear = 0;
  memset(acc, 0, sizeof acc); mic = 0;
  if (f4_present()) need_setup = 1;                           /* après la lecture de tous les blocs */
}
/* inscription d'un bloc ; renvoie sa case (-1 : plus de place) */
int f4_reg(int kind, int pi, int ni, int par, const char *expr)
{
  int k = kind == K_CALC ? -1 : find(kind, pi, ni);
  if (k < 0) {
    if (nio >= NIO) { uart_puts("@W F4 : trop de blocs F4 (32 au plus)\r\n"); return -1; }
    k = nio++; memset(&io[k], 0, sizeof io[k]);
    io[k].kind = (uint8_t)kind; io[k].pi = (uint8_t)pi; io[k].ni = (uint8_t)ni;
  }
  io[k].par = (uint16_t)par; io[k].expr = expr;
  if (kind == K_CALC) io[k].par = 0;
  if (f4_present()) need_setup = 1;
  return k;
}
void f4_reg_stream(int acc_ms, int mic_ms)
{
  if (acc_ms > 0 && (!acc_per || acc_ms < acc_per)) acc_per = (uint16_t)(acc_ms < 10 ? 10 : acc_ms);
  if (mic_ms > 0 && (!mic_per || mic_ms < mic_per)) mic_per = (uint16_t)(mic_ms < 20 ? 20 : mic_ms);
  if (f4_present()) need_setup = 1;
}
void f4_reg_gyro(int ms)
{
  if (ms > 0 && (!gyr_per || ms < gyr_per)) gyr_per = (uint16_t)(ms < 10 ? 10 : ms);
  if (f4_present()) need_setup = 1;
}
/* angle = 0 : vitesses en °/s ; 1 : angles (intégrés depuis le début ou le dernier zéro) ; zero : nouveau zéro du capteur */
void f4_gyro(int angle, int zero, float *o)
{
  int p = need();
  if (zero) { memset(ang, 0, sizeof ang); if (p) send("!GYRO Z"); }
  for (int i = 0; i < 3; i++) o[i] = p ? (angle ? ang[i] : gyr[i]) : 0;
}
void f4_out(int k, float v) { if (k >= 0 && k < nio) io[k].val = v; need(); }
float f4_in(int k) { return (need() && k >= 0 && k < nio) ? io[k].val : 0; }
void f4_accel(float *o) { int p = need(); for (int i = 0; i < 3; i++) o[i] = p ? acc[i] : 0; }
float f4_mic(void) { return need() ? mic : 0; }
void f4_tone(float hz, float ms, float vol)
{
  if (!need()) return;
  char t[64], a[20]; snprintf(t, sizeof t, "!TONE %s %d %d", fnum(a, hz), (int)ms, (int)vol); send(t);
}
/* calcul sur la F4 : renvoie le dernier résultat (o[0]) et s'il est valable (o[1]) ; nouveau calcul si x a b changent */
void f4_calc(int k, float x, float a, float b, float *o)
{
  if (!need() || k < 0 || k >= nio) { o[0] = 0; o[1] = 0; return; }
  if (x != io[k].in[0] || a != io[k].in[1] || b != io[k].in[2]) { io[k].in[0] = x; io[k].in[1] = a; io[k].in[2] = b; io[k].par = 0; }
  o[0] = io[k].known ? io[k].val : 0; o[1] = (float)io[k].known;
}
void f4_led(int n, int on)
{
  if (n < 0 || n > 3) return;
  led_used |= (uint8_t)(1u << n);
  if (on) led_want |= (uint8_t)(1u << n); else led_want &= (uint8_t)~(1u << n);
  need();
}
int f4_btn(void) { return need() ? btn : 0; }

/* @F4 <ligne> : envoie une ligne brute et affiche les réponses pendant 1,5 s */
void f4_console(const char *l)
{
  while (*l == ' ') l++;
  if (!usbser_is_f4()) { uart_puts("@W F4 absente : rien sur CN13, ou ce n'est pas une STM32F4DISCOVERY (voir @USB)\r\n"); return; }
  t_echo = HAL_GetTick() | 1u;
  send(l);
  uart_puts("@OK F4 envoye : "); uart_puts(l); uart_puts("\r\n");
}
void f4_report(void)
{
  char t[240], a[20], b[20], c[20];
  if (!usbser_is_f4()) { uart_puts("@I F4 : absente\r\n"); return; }
  snprintf(t, sizeof t, "@I F4 : %s%s%s, bouton %d, LED %d%d%d%d, lignes recues %lu, erreurs %lu\r\n",
           present ? "presente (" : "branchee, sans reponse a !HELLO", present ? hello : "", present ? ")" : "",
           btn, led_sent & 1, (led_sent >> 1) & 1, (led_sent >> 2) & 1, (led_sent >> 3) & 1, (unsigned long)n_lines, (unsigned long)n_err);
  uart_puts(t);
  snprintf(t, sizeof t, "@I F4 : blocs %d, acc %s %s %s mg (%u ms), micro %d dB (%u ms)%s\r\n", nio,
           fnum(a, acc[0]), fnum(b, acc[1]), fnum(c, acc[2]), acc_per, (int)mic, mic_per, W.on ? ", flux PCM en cours" : "");
  uart_puts(t);
  snprintf(t, sizeof t, "@I F4 : son du lecteur vers %s\r\n", r_want ? (W.on == 2 ? "la F4 (en cours)" : "la F4") : "la F746");
  uart_puts(t);
  if (W.on) {
    snprintf(t, sizeof t, "@I F4 PCM : envoye %lu, reste %lu, credit %ld, en route %lu, place USB %d%s\r\n", (unsigned long)W.sent, (unsigned long)W.left,
             (long)W.credit, (unsigned long)W.inflight, usbser_tx_free(), W.ended ? ", fin" : "");
    uart_puts(t);
  }
}
