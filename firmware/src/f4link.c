/* f4link.c — STM32 Studio : coprocesseur STM32F4DISCOVERY branché sur CN13 (USB CDC, 0483:5740)
 * Protocole : voir f4disco/PROTOCOLE.md. Vers la F4 : lignes « !… » ; réponses et événements : lignes « $… ».
 * Une seule carte à la fois sur CN13 : ESP32/ESP8266 (esp.c) ou F4 (ici) ; usbser.c dit laquelle est branchée.
 * F4 absente : les blocs F4_… donnent 0 et la console reçoit « @W F4 absente » (au plus toutes les 30 s). */
#include "main.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static char cur[160]; static int cl;
static int was, present; static char hello[96];
static uint32_t t_hello, t_echo, t_warn, n_lines, n_err;
static int btn;
static uint8_t led_want, led_used, led_known, led_sent;    /* masques des 4 LED (bit n = LED n) */

static void send(const char *l)
{
  char t[200]; int n = snprintf(t, sizeof t, "%s\n", l);
  if (n > 0) usbser_write(t, n < (int)sizeof t ? n : (int)sizeof t - 1);
}

static void line(const char *l)
{
  n_lines++;
  if (t_echo && HAL_GetTick() - t_echo < 1500u) { uart_puts("@I F4 : "); uart_puts(l); uart_puts("\r\n"); }
  if (!strncmp(l, "$HELLO ", 7)) {
    int first = !present;
    present = 1; strncpy(hello, l + 7, sizeof hello - 1); hello[sizeof hello - 1] = 0;
    if (first) { uart_puts("@I F4 : presente ("); uart_puts(hello); uart_puts(")\r\n"); send("!BTN"); }
  }
  else if (!strncmp(l, "$BTN ", 5)) btn = atoi(l + 5) != 0;
  else if (!strncmp(l, "$ERR", 4)) { n_err++; if (!t_echo || HAL_GetTick() - t_echo >= 1500u) { uart_puts("@W F4 : "); uart_puts(l + 1); uart_puts("\r\n"); } }
}

void f4_poll(void)
{
  int rdy = usbser_is_f4(); uint32_t now = HAL_GetTick();
  if (rdy && !was) { present = 0; cl = -1; led_known = 0; t_hello = now - 800u; }
  if (!rdy && was && present) { present = 0; uart_puts("@W F4 : debranchee\r\n"); }
  was = rdy;
  if (!rdy) return;
  if (!present && now - t_hello > 1000u) { t_hello = now; send("!HELLO"); }       /* jusqu'à la réponse */
  int c;
  while ((c = usbser_getc()) >= 0) {
    if (c == '\r' || c == '\n') { if (cl > 0) { cur[cl] = 0; if (cur[0] == '$') line(cur); } cl = 0; continue; }
    if (cl >= 0 && cl < (int)sizeof cur - 1) cur[cl++] = (char)c;
  }
  if (!present) return;
  /* LED commandées par des blocs : seulement celles qui changent */
  uint8_t diff = (uint8_t)((led_want ^ led_sent) | (uint8_t)~led_known) & led_used;
  for (int k = 0; k < 4; k++) if (diff & (1u << k)) {
    char t[16]; snprintf(t, sizeof t, "!LED %d %d", k, (led_want >> k) & 1); send(t);
    led_sent = (uint8_t)((led_sent & ~(1u << k)) | (led_want & (1u << k))); led_known |= (uint8_t)(1u << k);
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
void f4_program_loaded(void) { led_used = 0; led_want = 0; t_warn = 0; }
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
  char t[200];
  if (!usbser_is_f4()) { uart_puts("@I F4 : absente\r\n"); return; }
  snprintf(t, sizeof t, "@I F4 : %s%s%s, bouton %d, LED %d%d%d%d, lignes recues %lu, erreurs %lu\r\n",
           present ? "presente (" : "branchee, sans reponse a !HELLO", present ? hello : "", present ? ")" : "",
           btn, led_sent & 1, (led_sent >> 1) & 1, (led_sent >> 2) & 1, (led_sent >> 3) & 1, (unsigned long)n_lines, (unsigned long)n_err);
  uart_puts(t);
}
