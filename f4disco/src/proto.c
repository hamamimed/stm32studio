/* proto.c — F4DISCO : protocole texte avec la F746 (voir ../PROTOCOLE.md)
 * F746 -> F4 : lignes « !COMMANDE arguments » ; F4 -> F746 : lignes « $… ». Les lignes sans « ! » sont ignorées. */
#include "f4.h"
#include "usbd_cdc_if.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>

static char ln[200]; static int ll;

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

static void command(char *l)
{
  char *w[8]; int n = words(l + 1, w, 8);
  if (!n) return;
  for (char *p = w[0]; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
  const char *c = w[0];
  if (!strcmp(c, "HELLO")) { replyf("$HELLO F4DISCO v%d fw=%d acc=%s", F4_PROTO, F4_FW, acc_name()); return; }
  if (!strcmp(c, "PING")) { replyf("$PONG %lu", (unsigned long)HAL_GetTick()); return; }
  if (!strcmp(c, "LED")) {
    if (n < 3) { reply("$ERR LED : !LED n 0|1|T"); return; }
    int k = led_num(w[1]); if (k < 0) { reply("$ERR LED : numero 0 a 3"); return; }
    int v = (w[2][0] == 'T' || w[2][0] == 't') ? !led_get(k) : atoi(w[2]) != 0;
    led_set(k, v); replyf("$LED %d %d", k, v); return;
  }
  if (!strcmp(c, "LEDS")) {
    if (n >= 2) { int m = atoi(w[1]); for (int k = 0; k < 4; k++) led_set(k, (m >> k) & 1); }
    int m = 0; for (int k = 0; k < 4; k++) m |= led_get(k) << k;
    replyf("$LEDS %d", m); return;
  }
  if (!strcmp(c, "BTN")) { replyf("$BTN %d", btn_read()); return; }
  if (!strcmp(c, "STOP")) { reply("$OK STOP"); return; }
  replyf("$ERR commande inconnue %s", c);
}

void proto_poll(void)
{
  int ch;
  /* une réponse fait 200 octets au plus : on n'exécute une commande que si elle a la place d'être envoyée
   * (sinon on laisse les octets dans la file de réception ; l'hôte attend, rien n'est perdu) */
  while (cdc_tx_free() >= 256 && (ch = cdc_getc()) >= 0) {
    if (ch == '\r' || ch == '\n') { ln[ll] = 0; if (ll && ln[0] == '!') command(ln); ll = 0; continue; }
    if (ll < (int)sizeof ln - 1) ln[ll++] = (char)ch;
  }
}
