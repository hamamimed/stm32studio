/* esp.c — STM32 Studio : dialogue avec le coprocesseur ESP32 (programme esp32_coproc) branché sur CN13
 * Commandes vers l'ESP32 : lignes « ~… » ; réponses : lignes « #… ».
 * Quand l'OBD n'utilise pas la liaison, c'est ce module qui lit l'ESP (appli « esp32 », heure Internet…).
 * Quand l'OBD l'utilise, elm.c lui passe les lignes « # » qu'il reçoit (esp_line). */
#include "main.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define HN 48
#define hist ((char (*)[96])0xC0780000u)              /* dernières lignes « # » (appli esp32), en SDRAM (4,5 Ko) */
static int hn, hgen;
static char cur[100]; static int cl = -1;              /* ligne « # » en cours */
static char prev = '\n';
static char mode_now[24] = "?";
static char want[80];                                  /* dernier mode demandé (renvoyé si l'ESP arrive après) */
static uint32_t t_heard, t_ping; static int was_ready;
static int phone; static uint32_t log_sent;           /* téléphone connecté à la page de l'ESP32 */

const char *esp_mode(void) { return mode_now; }
int esp_gen(void) { return hgen; }
int esp_count(void) { return hn < HN ? hn : HN; }
const char *esp_hist(int i)                            /* 0 = la plus ancienne gardée */
{
  int n = esp_count(); if (i < 0 || i >= n) return "";
  return hist[(hn - n + i) % HN];
}

void esp_line(const char *l)
{
  t_heard = HAL_GetTick() | 1u;
  /* seulement des caractères affichables (des octets parasites au démarrage de l'ESP ne doivent pas atteindre l'écran) */
  static char clean[100]; int k = 0;
  for (const char *p = l; *p && k < (int)sizeof clean - 1; p++) clean[k++] = ((unsigned char)*p >= 32 && (unsigned char)*p < 127) ? *p : '?';
  clean[k] = 0; l = clean;
  strncpy(hist[hn % HN], l, sizeof hist[0] - 1); hist[hn % HN][sizeof hist[0] - 1] = 0; hn++; hgen++;
  if (!strncmp(l, "TIME ", 5)) {                         /* heure Internet donnée par l'ESP32 */
    uint32_t t = (uint32_t)strtoul(l + 5, NULL, 10);
    if (t > 1700000000u && !clock_valid()) { clock_set_epoch(t); uart_puts("@I heure reglee (ESP32)\r\n"); }
  }
  if (!strncmp(l, "MODE ", 5)) { strncpy(mode_now, l + 5, sizeof mode_now - 1); mode_now[sizeof mode_now - 1] = 0; char *s = strchr(mode_now, ' '); if (s) *s = 0; }
  if (!strncmp(l, "ESP32 coproc", 12)) {
    strcpy(mode_now, "?");
    /* redémarrages en boucle : presque toujours l'alimentation (pointes de courant du WiFi sur le 5 V de CN13) */
    static uint32_t t_first, t_warn; static int boots; uint32_t now = HAL_GetTick();
    if (!t_first || now - t_first > 60000u) { t_first = now; boots = 0; }
    if (++boots >= 3 && (!t_warn || now - t_warn > 60000u)) {
      t_warn = now | 1u;
      uart_puts("@W ESP : l'ESP32 redemarre en boucle : alimentation 5 V trop faible (carte alimentee par le PC ?). "
                "Programme esp32_coproc_v2, alimentation 5 V 2 A, ou condensateur 470 uF sur le 5 V de l'ESP32\r\n");
    }
  }
  if (!strncmp(l, "SCAN  ", 6)) return;                  /* résultats de recherche : seulement dans l'appli */
  if (!strncmp(l, "PHONE ", 6)) {                         /* téléphone sur la page http://192.168.4.1 de l'ESP32 */
    int on = l[6] == '1';
    if (on && !phone) { uint32_t c = log_count(); log_sent = c > 16 ? c - 16 : 0; }   /* il reçoit les 16 dernières lignes */
    phone = on;
    uart_puts(on ? "@I telephone connecte (page de l'ESP32)\r\n" : "@I telephone deconnecte\r\n");
    return;
  }
  if (!strncmp(l, "CMD ", 4)) {                           /* commande envoyée depuis le téléphone */
    uart_puts("@I telephone : "); uart_puts(l + 4); uart_puts("\r\n");
    interp_command(l + 4);
    return;
  }
  uart_puts("@I ESP : "); uart_puts(l); uart_puts("\r\n");
}

uint32_t esp_heard_ms(void) { return t_heard ? HAL_GetTick() - t_heard : 0xFFFFFFFFu; }
void esp_send(const char *cmd)
{
  if (!strncmp(cmd, "MODE ", 5)) { strncpy(want, cmd, sizeof want - 1); want[sizeof want - 1] = 0; }
  char t[140]; int n = snprintf(t, sizeof t, "\r~%s\n", cmd);
  if (n > 0) uart6_write(t, n);
}

/* lecture quand l'OBD ne se sert pas de la liaison */
void esp_poll(void)
{
  uint32_t now = HAL_GetTick();
  if (espflash_busy()) return;
  /* ESP branché après le démarrage du programme : on lui redonne le mode voulu ;
   * ESP muet depuis 8 s : on lui demande son état (l'ESP32 répond tout de suite par « #ETAT … ») */
  int rdy = usbser_ready() && !usbser_is_f4();             /* F4DISCOVERY sur CN13 : f4link.c s'en occupe */
  static uint32_t t_conn; static int rst_done;
  if (rdy && !was_ready) { t_ping = now - 7500u; t_heard = 0; t_conn = now; rst_done = 0; }
  was_ready = rdy;
  /* À l'allumage, l'ESP32 démarre en même temps que la carte, sur un 5 V qui monte encore : il peut rester bloqué
   * (chargeur ROM, chute de tension). 1,5 s après sa connexion, on le redémarre proprement par EN (ligne RTS),
   * comme l'appui sur son bouton EN / RESET — sauf s'il a déjà parlé. */
  if (rdy && !rst_done && now - t_conn > 1500u) {
    rst_done = 1;
    if (!t_heard) {
      usbser_lines(0, 1); HAL_Delay(100); usbser_lines(0, 0);
      uart_puts("@I ESP : redemarrage de l'ESP (EN) apres sa connexion\r\n");
      t_ping = now;                                       /* laisse-lui 8 s pour démarrer avant de le questionner */
    }
  }
  static uint32_t rxc, t_rx;                            /* rien reçu du tout depuis 8 s (pas même des réponses OBD) */
  if (usbser_rx_count() != rxc) { rxc = usbser_rx_count(); t_rx = now; }
  if (rdy && now - t_ping > 8000u && now - t_rx > 8000u && esp_heard_ms() > 8000u) {
    t_ping = now;
    if (want[0] && !t_heard) esp_send(want);
    esp_send("STATUS");
  }
  /* journal de la carte vers le téléphone (si la liaison a de la place) */
  if (phone && rdy) {
    uint32_t c = log_count();
    for (int k = 0; k < 8 && log_sent < c; k++) {
      if (usbser_tx_free() < 160) break;
      const char *l = log_line(c - 1 - log_sent);
      log_sent++;
      if (!l) continue;
      char t[130]; snprintf(t, sizeof t, "LOG %s", l); esp_send(t);
    }
  }
  if (obd_uses_uart()) return;
  int c;
  while ((c = uart6_getc()) >= 0) {
    char pv = prev; prev = (char)c;
    if (cl >= 0) {
      if (c == '\n' || c == '\r') { cur[cl] = 0; cl = -1; if (cur[0]) esp_line(cur); }
      else if (cl < (int)sizeof cur - 1) cur[cl++] = (char)c;
      continue;
    }
    if (c == '#' && (pv == '\n' || pv == '\r')) cl = 0;
  }
}
