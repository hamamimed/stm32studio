/* radio.c — STM32 Studio : radio Internet (flux MP3 Icecast/Shoutcast en HTTP, pas HTTPS)
 * DNS -> connexion TCP -> requête GET -> en-têtes (redirection 3xx suivie) -> données MP3 dans un
 * tampon circulaire de 512 Ko en SDRAM, lu par le décodeur MP3 de media.c (media_play_net). */
#include "main.h"
#include "lwip/tcp.h"
#include "lwip/dns.h"
#include <string.h>
#include <stdlib.h>

#define RB  ((uint8_t *)0xC0700000u)
#define RBN (512u * 1024u)
static volatile uint32_t rh, rt;
static struct tcp_pcb *pcb;
static int st, redirects, started, closed;      /* st : 0 arrêt, 1 DNS, 2 connexion, 3 en-têtes, 4 données */
static char host[64], path[192], name[48], hdr[768], stat_txt[64];
static uint16_t port;
static int hn;
static ip_addr_t addr;

static void set_status(const char *a, const char *b)
{
  strncpy(stat_txt, a, sizeof stat_txt - 1); stat_txt[sizeof stat_txt - 1] = 0;
  if (b) strncat(stat_txt, b, sizeof stat_txt - 1 - strlen(stat_txt));
  uart_puts("@I RADIO "); uart_puts(stat_txt); uart_puts("\r\n");
}
const char *radio_status(void) { return stat_txt; }
static uint32_t used(void) { return (rh + RBN - rt) % RBN; }

uint32_t radio_read(uint8_t *d, uint32_t max)
{
  uint32_t n = 0;
  while (n < max && rt != rh) { d[n++] = RB[rt]; rt = (rt + 1u) % RBN; }
  return n;
}
int radio_eof(void) { return closed && rt == rh; }

static void cut(void)
{
  if (pcb) { tcp_arg(pcb, NULL); tcp_recv(pcb, NULL); tcp_err(pcb, NULL); if (tcp_close(pcb) != ERR_OK) tcp_abort(pcb); pcb = NULL; }
}
void radio_stop(void) { cut(); st = 0; started = 0; closed = 1; rh = rt = 0; }

static int parse_url(const char *u)
{
  if (!strncmp(u, "https://", 8)) { set_status("HTTPS non pris en charge : utiliser une adresse http://", NULL); return -1; }
  if (!strncmp(u, "http://", 7)) u += 7;
  const char *sl = strchr(u, '/'), *co = strchr(u, ':');
  size_t hl = sl ? (size_t)(sl - u) : strlen(u);
  port = 80;
  if (co && (!sl || co < sl)) { hl = (size_t)(co - u); port = (uint16_t)atoi(co + 1); }
  if (!hl || hl >= sizeof host) return -1;
  memcpy(host, u, hl); host[hl] = 0;
  strncpy(path, sl ? sl : "/", sizeof path - 1); path[sizeof path - 1] = 0;
  return 0;
}

static err_t on_recv(void *arg, struct tcp_pcb *p, struct pbuf *b, err_t e);
static void on_err(void *arg, err_t e) { (void)arg; (void)e; pcb = NULL; closed = 1; if (st && st < 4) set_status("connexion impossible", NULL); else if (st) set_status("flux interrompu", NULL); }

static err_t on_conn(void *arg, struct tcp_pcb *p, err_t e)
{
  (void)arg;
  if (e != ERR_OK) { set_status("connexion refusee", NULL); return ERR_OK; }
  char q[320];
  size_t n = 0;
  n += (size_t)snprintf(q + n, sizeof q - n, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: STM32Studio/3\r\n", path, host);
  n += (size_t)snprintf(q + n, sizeof q - n, "Icy-MetaData: 0\r\nAccept: audio/mpeg, */*\r\nConnection: close\r\n\r\n");
  tcp_write(p, q, (u16_t)n, TCP_WRITE_FLAG_COPY); tcp_output(p);
  st = 3; hn = 0;
  set_status("connecte, attente du flux...", NULL);
  return ERR_OK;
}

static void do_connect(void)
{
  pcb = tcp_new(); if (!pcb) { set_status("plus de memoire reseau", NULL); return; }
  tcp_recv(pcb, on_recv); tcp_err(pcb, on_err);
  st = 2;
  if (tcp_connect(pcb, &addr, port, on_conn) != ERR_OK) { cut(); set_status("connexion impossible", NULL); }
}
static void on_dns(const char *n, const ip_addr_t *a, void *arg)
{
  (void)n; (void)arg;
  if (st != 1) return;
  if (!a) { set_status("serveur introuvable (DNS) : ", host); st = 0; return; }
  addr = *a; do_connect();
}
static void start_host(void)
{
  closed = 0; st = 1;
  set_status("connexion a ", host);
  err_t r = dns_gethostbyname(host, &addr, on_dns, NULL);
  if (r == ERR_OK) do_connect();
  else if (r != ERR_INPROGRESS) { set_status("DNS impossible", NULL); st = 0; }
}

/* fin des en-têtes : statut, redirection, type de contenu */
static int headers_done(void)
{
  hdr[hn] = 0;
  int code = 0; const char *sp = strchr(hdr, ' '); if (sp) code = atoi(sp + 1);
  if (code >= 300 && code < 400) {
    char *loc = strstr(hdr, "\nLocation:"); if (!loc) loc = strstr(hdr, "\nlocation:");
    if (!loc || ++redirects > 3) { set_status("redirection impossible", NULL); return -1; }
    loc += 10; while (*loc == ' ') loc++;
    char u[200]; int k = 0; while (loc[k] && loc[k] != '\r' && loc[k] != '\n' && k < 199) { u[k] = loc[k]; k++; } u[k] = 0;
    cut();
    if (parse_url(u)) return -1;
    start_host();
    return 1;
  }
  if (code != 200) { char t[8]; snprintf(t, sizeof t, "%d", code); set_status("refus du serveur, code ", t); return -1; }
  if (strstr(hdr, "aac") || strstr(hdr, "AAC") || strstr(hdr, "ogg") || strstr(hdr, "mpegurl")) { set_status("format non MP3 (AAC / OGG / liste)", NULL); return -1; }
  st = 4; rh = rt = 0; started = 0;
  set_status("mise en memoire tampon...", NULL);
  return 0;
}

static err_t on_recv(void *arg, struct tcp_pcb *p, struct pbuf *b, err_t e)
{
  (void)arg; (void)e;
  if (!b) { closed = 1; cut(); if (st == 4) set_status("fin du flux", NULL); return ERR_OK; }
  if (st == 4 && RBN - 1u - used() < b->tot_len) return ERR_MEM;          /* tampon plein : LwIP repropose plus tard */
  uint16_t off = 0;
  if (st == 3) {
    for (struct pbuf *q = b; q && st == 3; q = q->next)
      for (u16_t i = 0; i < q->len; i++) {
        off++;
        if (hn < (int)sizeof hdr - 1) hdr[hn++] = ((char *)q->payload)[i];
        if (hn >= 4 && !memcmp(hdr + hn - 4, "\r\n\r\n", 4)) { int r = headers_done(); if (r) { pbuf_free(b); if (r < 0) radio_stop(); return ERR_OK; } break; }
      }
  }
  if (st == 4) {
    uint16_t k = 0;
    for (struct pbuf *q = b; q; q = q->next)
      for (u16_t i = 0; i < q->len; i++, k++) {
        if (k < off) continue;
        RB[rh] = ((uint8_t *)q->payload)[i]; rh = (rh + 1u) % RBN;
      }
    if (!started && used() >= 48u * 1024u) { started = 1; media_play_net(name); set_status("lecture : ", name); }
  }
  tcp_recved(p, b->tot_len);
  pbuf_free(b);
  return ERR_OK;
}

int radio_play(const char *nm, const char *url)
{
  media_stop(); radio_stop();
  strncpy(name, nm, sizeof name - 1); name[sizeof name - 1] = 0;
  redirects = 0;
  if (!net_is_up()) { set_status("pas de reseau (cable Ethernet ?)", NULL); return -1; }
  if (parse_url(url)) return -1;
  start_host();
  return 0;
}
