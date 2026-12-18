/* elm.c — STM32 Studio : lecture OBD-II via un adaptateur ELM327 WiFi (client TCP)
 * L'adaptateur crée son propre réseau WiFi (souvent « WiFi_OBDII », 192.168.0.10, port 35000).
 * La carte n'a pas de WiFi : elle le rejoint par sa prise Ethernet à travers un pont WiFi
 * (mini-routeur en mode client / « WISP »). L'ELM327 choisit seul le protocole du véhicule
 * (CAN, ligne K KWP2000, ISO 9141…), ce qui convient à toutes les voitures OBD-II / EOBD.
 * Dialogue : commandes texte terminées par CR, réponse terminée par l'invite '>'.
 * Deux transports : TCP par l'Ethernet (pont WiFi = mini-routeur) ou port série USART6 vers un ESP8266
 * qui rejoint lui-même le WiFi de l'adaptateur (ses messages d'état commencent par '#'). */
#include "main.h"
#include "lwip/tcp.h"
#include <string.h>
#include <stdlib.h>

void obd_store(int pid, const uint8_t *d, int n);
int  obd_next(void);
void obd_nodata(int pid);
void uart6_init(void); int uart6_getc(void); void uart6_write(const char *s, int n);
static int via_uart;
static char hline[120]; static int hl = -1;     /* ligne d'état « # … » de l'ESP8266 */
static int esp_heard;
#define PFX  (via_uart ? "@I OBD ESP : " : "@I OBD WiFi : ")
#define PFXW (via_uart ? "@W OBD ESP : " : "@W OBD WiFi : ")

enum { E_IDLE, E_CONN, E_INIT, E_RUN };
static const char *const INIT[] = { "ATZ", "ATE0", "ATL0", "ATS0", "ATH0", "ATAT1", "ATSP0", NULL };
static struct tcp_pcb *pcb;
static int st, step, waiting, fails, first_ok, dpn_asked, cur_pid = -1, said_unable;
static uint32_t ip_be, t_cmd, t_retry, t_tmo;
static uint16_t port = 35000;
static char rx[256]; static int rxn;
static char cmd_sent[12];

static void elog(const char *a, const char *b) { uart_puts(a); if (b) uart_puts(b); uart_puts("\r\n"); }
static void elog3(const char *p, const char *a, const char *b) { uart_puts(p); elog(a, b); }

void elm_config_uart(void) { via_uart = 1; uart6_init(); }

void elm_config(const char *host)                /* "192.168.0.10:35000" */
{
  via_uart = 0;
  uint32_t v[4] = {192, 168, 0, 10}; const char *s = host; int k = 0;
  if (s && *s) {
    for (k = 0; k < 4 && *s; k++) { v[k] = (uint32_t)strtoul(s, (char **)&s, 10) & 255u; if (*s == '.') s++; else break; }
    if (*s == ':') port = (uint16_t)atoi(s + 1);
  }
  ip_be = v[0] | v[1] << 8 | v[2] << 16 | v[3] << 24;    /* ordre LwIP */
}

static void drop(const char *why)
{
  if (pcb) { tcp_arg(pcb, NULL); tcp_recv(pcb, NULL); tcp_err(pcb, NULL); if (tcp_close(pcb) != ERR_OK) tcp_abort(pcb); pcb = NULL; }
  if (why && st != E_IDLE) elog(via_uart ? "@W OBD ESP : " : "@W OBD WiFi : ", why);
  st = E_IDLE; waiting = 0; t_retry = HAL_GetTick();
}

static void send_cmd(const char *c, uint32_t tmo)
{
  char b[16]; size_t n = strlen(c);
  if ((!pcb && !via_uart) || n > 12) return;
  memcpy(b, c, n); b[n++] = '\r';
  strncpy(cmd_sent, c, sizeof cmd_sent - 1); cmd_sent[sizeof cmd_sent - 1] = 0;
  rxn = 0; waiting = 1; t_cmd = HAL_GetTick(); t_tmo = tmo;
  if (via_uart) uart6_write(b, (int)n);
  else if (tcp_write(pcb, b, (u16_t)n, TCP_WRITE_FLAG_COPY) == ERR_OK) tcp_output(pcb);
}

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

static const char *proto_name(char c)
{
  switch (c) {
    case '1': return "SAE J1850 PWM"; case '2': return "SAE J1850 VPW";
    case '3': return "ISO 9141-2 (ligne K)"; case '4': return "ISO 14230-4 KWP2000, init lente (ligne K)";
    case '5': return "ISO 14230-4 KWP2000, init rapide (ligne K)";
    case '6': return "ISO 15765-4 CAN 11 bits 500 kbit/s"; case '7': return "ISO 15765-4 CAN 29 bits 500 kbit/s";
    case '8': return "ISO 15765-4 CAN 11 bits 250 kbit/s"; case '9': return "ISO 15765-4 CAN 29 bits 250 kbit/s";
    default: return "inconnu";
  }
}

/* réponse complète (jusqu'à '>') */
static void answer(void)
{
  /* texte compacté : sans espaces ni retours, en majuscules */
  char t[256]; int n = 0;
  for (int i = 0; i < rxn && n < 255; i++) { char c = rx[i]; if (c == ' ' || c == '\r' || c == '\n' || c == '>' || c == 0) continue; if (c >= 'a' && c <= 'z') c -= 32; t[n++] = c; }
  t[n] = 0;
  waiting = 0;
  if (st == E_INIT) {
    if (step == 0) {                               /* ATZ : version de l'adaptateur */
      char *e = strstr(t, "ELM327"); char v[24] = "ELM327";
      if (e) { strncpy(v, e, sizeof v - 1); v[sizeof v - 1] = 0; }
      elog3(PFX, "adaptateur ", v);
    }
    step++;
    if (INIT[step]) send_cmd(INIT[step], 3000);
    else { st = E_RUN; elog3(PFX, "pret, recherche du protocole du vehicule...", NULL); }
    return;
  }
  if (!strcmp(cmd_sent, "ATDPN")) {
    const char *p = t; if (*p == 'A') p++;
    elog("@I OBD protocole du vehicule : ", proto_name(*p));
    return;
  }
  /* réponse à « 01 PID » : chercher 41 PID puis les octets */
  if (strstr(t, "UNABLETOCONNECT")) {
    if (!said_unable) { said_unable = 1; elog3(PFXW, "l'ELM327 ne trouve pas le calculateur (contact mis ? prise bien enfoncee ?)", NULL); }
    return;
  }
  if (strstr(t, "NODATA")) { if (cur_pid >= 0) obd_nodata(cur_pid); return; }
  char key[5] = "41"; key[2] = "0123456789ABCDEF"[(cur_pid >> 4) & 15]; key[3] = "0123456789ABCDEF"[cur_pid & 15]; key[4] = 0;
  char *k = strstr(t, key);
  if (!k || cur_pid < 0) return;
  uint8_t d[6]; int m = 0;
  for (char *p = k + 4; m < 6 && hexv(p[0]) >= 0 && hexv(p[1]) >= 0; p += 2) d[m++] = (uint8_t)(hexv(p[0]) << 4 | hexv(p[1]));
  obd_store(cur_pid, d, m);
  fails = 0; said_unable = 0;
  if (!first_ok) { first_ok = 1; elog3(PFX, "le vehicule repond", NULL); }
}

static void feed(char c)
{
  if (hl >= 0) {                                   /* ligne d'état de l'ESP8266 */
    if (c == '\n' || c == '\r') { hline[hl] = 0; hl = -1; esp_heard = 1; esp_line(hline); }
    else if (hl < (int)sizeof hline - 1) hline[hl++] = c;
    return;
  }
  static char prev = '\n';
  char pv = prev; prev = c;
  if (c == '#' && via_uart && (pv == '\n' || pv == '\r' || rxn == 0)) { hl = 0; return; }
  if (rxn < (int)sizeof rx - 1) rx[rxn++] = c;
  if (c == '>' && waiting) { rx[rxn] = 0; answer(); rxn = 0; }
}

static err_t on_recv(void *arg, struct tcp_pcb *p, struct pbuf *b, err_t e)
{
  (void)arg; (void)e;
  if (!b) { drop("connexion fermee par l'adaptateur"); return ERR_OK; }
  for (struct pbuf *q = b; q; q = q->next) {
    const char *s = (const char *)q->payload;
    for (u16_t i = 0; i < q->len; i++) feed(s[i]);
  }
  tcp_recved(p, b->tot_len);
  pbuf_free(b);
  return ERR_OK;
}
static void on_err(void *arg, err_t e) { (void)arg; (void)e; pcb = NULL; drop("adaptateur injoignable (reseau WiFi de l'OBD rejoint ?)"); }
static err_t on_conn(void *arg, struct tcp_pcb *p, err_t e)
{
  (void)arg; (void)p;
  if (e != ERR_OK) { drop("connexion refusee"); return ERR_OK; }
  st = E_INIT; step = 0; first_ok = 0; dpn_asked = 0; fails = 0;
  elog3(PFX, "connecte a l'adaptateur ELM327", NULL);
  send_cmd(INIT[0], 5000);
  return ERR_OK;
}

void elm_poll(void)
{
  uint32_t now = HAL_GetTick();
  if (via_uart) { int c; while ((c = uart6_getc()) >= 0) feed((char)c); }
  if (st == E_IDLE && via_uart) {                  /* série : pas de connexion à ouvrir */
    if (now - t_retry < 3000u) return;
    st = E_INIT; step = 0; first_ok = 0; dpn_asked = 0; fails = 0; rxn = 0;
    send_cmd(INIT[0], 5000);
    return;
  }
  if (st == E_IDLE) {
    static uint32_t t_said;
    if (!net_is_up()) {                            /* dans la voiture sans routeur : le dire au lieu d'attendre en silence */
      if (!t_said || now - t_said > 20000u) { t_said = now | 1u; elog("@W OBD WiFi : pas de reseau Ethernet (mini-routeur branche et allume ?)", NULL); }
      return;
    }
    if (now - t_retry < 3000u) return;
    pcb = tcp_new();
    if (!pcb) return;
    ip_addr_t a; ip_addr_set_ip4_u32(&a, ip_be);
    tcp_arg(pcb, NULL); tcp_recv(pcb, on_recv); tcp_err(pcb, on_err);
    st = E_CONN; t_cmd = now;
    if (tcp_connect(pcb, &a, port, on_conn) != ERR_OK) { drop(NULL); return; }
    return;
  }
  if (st == E_CONN) { if (now - t_cmd > 6000u) drop("pas de reponse de l'adaptateur (IP / port ?)"); return; }
  if (waiting) {
    if (now - t_cmd > t_tmo) {
      waiting = 0;
      if (++fails >= 4) {
        if (via_uart && !esp_heard && usbser_ready()) usbser_report();         /* diagnostic : ce que l'USB a vraiment reçu */
        drop(via_uart ? (esp_heard ? "pas de reponse de l'ELM327 (adaptateur rejoint par l'ESP ? contact mis ?)" : "rien recu de l'ESP (cable USB sur CN13 ? programme esp32_coproc ou pont ESP8266 v3 ?)") : "l'adaptateur ne repond plus");
        return;
      }
      if (st == E_INIT) send_cmd(INIT[step], 3000);
    }
    return;
  }
  if (st != E_RUN) return;
  if (first_ok && !dpn_asked) { dpn_asked = 1; send_cmd("ATDPN", 2000); return; }
  int p = obd_next(); if (p < 0) return;
  char c[6] = "01"; c[2] = "0123456789ABCDEF"[(p >> 4) & 15]; c[3] = "0123456789ABCDEF"[p & 15]; c[4] = 0;
  cur_pid = p;
  send_cmd(c, first_ok ? 2500u : 9000u);          /* 1re requête : l'ELM327 cherche le protocole (plusieurs s) */
}
