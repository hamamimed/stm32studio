/* usbser.c — STM32 Studio : adaptateur USB-série sur le port USB OTG FS (CN13)
 * Sert à brancher directement une carte ESP8266 (NodeMCU, Wemos D1 mini) par son câble USB, à la place
 * des fils D0/D1 : sa puce USB-série est vue comme un port série à 115200 bauds 8N1.
 *   - CH340 / CH341 (WCH, 1A86:7523, 1A86:5523) : le plus courant sur NodeMCU v3 et Wemos D1 mini
 *   - CP2102 / CP2104 (Silicon Labs, 10C4:EA60)  : NodeMCU v1.0 « Amica », beaucoup de cartes ESP32
 *   - CDC-ACM standard (CH9102 / CH343 1A86:55D4…, et autres) : cartes ESP32 récentes
 * DTR et RTS restent inactifs : le circuit de réinitialisation automatique des NodeMCU laisse alors l'ESP8266
 * démarrer normalement (pas de mode programmation).
 * Classe « constructeur » (0xFF) de la pile hôte ST ; une clé USB (classe 0x08) reste gérée par MSC. */
#include "main.h"
#include "usbh_core.h"
#include "usbh_ctlreq.h"
#include "usbh_ioreq.h"
#include "usbh_pipes.h"
#include <string.h>
#include <stdio.h>

#define RXN 2048u
#define TXN 8192u                            /* une trame du programmateur ESP8266 fait jusqu'à 2 Ko ; son stéréo vers la F4 : 192 Ko/s */
#define TB ((uint8_t *)0xC0782000u)                /* tampon d'émission en SDRAM (8 Ko, jusqu'à 0xC0784000) */
static struct {
  int chip;                                  /* 0 aucun, 1 CH340, 2 CP210x */
  uint8_t in_ep, out_ep, in_pipe, out_pipe; uint16_t in_mps, out_mps;
  int req, ready, raw; volatile int tx_hold, rx_busy, rx_retry, tx_busy, tx_retry; USBH_HandleTypeDef *ph; uint16_t tx_len; uint32_t t_rx, t_used;
  uint32_t n_rx, n_tx, n_retry, n_err, n_reqfail; uint8_t first[16]; int nfirst;   /* diagnostic (@USB) */
  uint8_t rxbuf[64], txbuf[64], data4[4];
  uint8_t rb[RXN]; volatile uint16_t rh, rt;
  volatile uint16_t th, tt;
} S;

static const char *const CHIP[] = {"", "CH340", "CP2102", "CDC (CH9102)", "F4DISCOVERY"};   /* 4 : coprocesseur STM32F4DISCOVERY (f4link.c) */
static uint8_t cdc_itf;                       /* interface de commande CDC (requêtes de ligne) */
static uint8_t lc[7];                         /* SET_LINE_CODING : débit, 1 stop, sans parité, 8 bits */

static USBH_StatusTypeDef vreq(USBH_HandleTypeDef *p, uint8_t type, uint8_t req, uint16_t val, uint16_t idx, uint8_t *buf, uint16_t len)
{
  p->Control.setup.b.bmRequestType = type;
  p->Control.setup.b.bRequest = req;
  p->Control.setup.b.wValue.w = val;
  p->Control.setup.b.wIndex.w = idx;
  p->Control.setup.b.wLength.w = len;
  return USBH_CtlReq(p, buf, len);
}

static USBH_StatusTypeDef ser_init(USBH_HandleTypeDef *p)
{
  uint16_t vid = p->device.DevDesc.idVendor, pid = p->device.DevDesc.idProduct;
  memset(&S, 0, sizeof S);
  uint8_t itf;
  if (p->device.CfgDesc.Itf_Desc[0].bInterfaceClass == 0x02) {          /* CDC-ACM : interface de données 0x0A */
    S.chip = (vid == 0x0483 && pid == 0x5740) ? 4 : 3; cdc_itf = p->device.CfgDesc.Itf_Desc[0].bInterfaceNumber;
    itf = USBH_FindInterface(p, 0x0A, 0xFF, 0xFF);
  } else {
    if (vid == 0x1A86 && (pid == 0x7523 || pid == 0x5523 || pid == 0x7522)) S.chip = 1;
    else if (vid == 0x10C4 && (pid == 0xEA60 || pid == 0xEA70)) S.chip = 2;
    else { char t[96]; snprintf(t, sizeof t, "@W USB : appareil non reconnu %04X:%04X (ni cle USB, ni CH340, ni CP2102, ni CDC)\r\n", vid, pid); uart_puts(t); return USBH_FAIL; }
    itf = USBH_FindInterface(p, 0xFF, 0xFF, 0xFF);
  }
  if (itf == 0xFF || itf >= USBH_MAX_NUM_INTERFACES || USBH_SelectInterface(p, itf) != USBH_OK) return USBH_FAIL;
  USBH_InterfaceDescTypeDef *d = &p->device.CfgDesc.Itf_Desc[itf];
  for (int i = 0; i < d->bNumEndpoints && i < USBH_MAX_NUM_ENDPOINTS; i++) {
    USBH_EpDescTypeDef *e = &d->Ep_Desc[i];
    if ((e->bmAttributes & 3u) != USB_EP_TYPE_BULK) continue;              /* le CH340 a aussi une sortie « interruption » */
    if (e->bEndpointAddress & 0x80u) { S.in_ep = e->bEndpointAddress; S.in_mps = e->wMaxPacketSize; }
    else { S.out_ep = e->bEndpointAddress; S.out_mps = e->wMaxPacketSize; }
  }
  if (!S.in_ep || !S.out_ep) return USBH_FAIL;
  if (S.in_mps > 64) S.in_mps = 64;
  if (S.out_mps > 64) S.out_mps = 64;
  S.in_pipe = USBH_AllocPipe(p, S.in_ep); S.out_pipe = USBH_AllocPipe(p, S.out_ep);
  USBH_OpenPipe(p, S.in_pipe, S.in_ep, p->device.address, p->device.speed, USB_EP_TYPE_BULK, S.in_mps);
  USBH_OpenPipe(p, S.out_pipe, S.out_ep, p->device.address, p->device.speed, USB_EP_TYPE_BULK, S.out_mps);
  USBH_LL_SetToggle(p, S.in_pipe, 0); USBH_LL_SetToggle(p, S.out_pipe, 0);
  p->pActiveClassData = &S; S.ph = p;
  return USBH_OK;
}

static USBH_StatusTypeDef ser_deinit(USBH_HandleTypeDef *p)
{
  if (S.in_pipe)  { USBH_ClosePipe(p, S.in_pipe);  USBH_FreePipe(p, S.in_pipe); }
  if (S.out_pipe) { USBH_ClosePipe(p, S.out_pipe); USBH_FreePipe(p, S.out_pipe); }
  if (S.chip) uart_puts(S.chip == 4 ? "@I USB : F4DISCOVERY debranchee\r\n" : "@I USB : ESP debranche\r\n");
  S.ready = 0; S.in_pipe = S.out_pipe = 0; S.chip = 0;
  p->pActiveClassData = NULL;
  return USBH_OK;
}

/* réglage de la puce : une requête de contrôle à la fois (la pile rappelle tant que c'est « occupé ») */
#define H2D_VENDOR_DEV 0x40u
#define H2D_VENDOR_ITF 0x41u
static USBH_StatusTypeDef ser_requests(USBH_HandleTypeDef *p)
{
  USBH_StatusTypeDef r = USBH_OK;
  if (S.chip == 1) {                                     /* CH340 (pilote Linux ch341.c) */
    switch (S.req) {
      case 0: r = vreq(p, H2D_VENDOR_DEV, 0xA1, 0, 0, NULL, 0); break;              /* init. du port série */
      case 1: r = vreq(p, H2D_VENDOR_DEV, 0x9A, 0x1312, 0xCC83, NULL, 0); break;    /* diviseur : 115200 bauds */
      case 2: r = vreq(p, H2D_VENDOR_DEV, 0x9A, 0x2518, 0x00C3, NULL, 0); break;    /* 8N1, émission + réception */
      case 3: r = vreq(p, H2D_VENDOR_DEV, 0xA4, 0x00FF, 0, NULL, 0); break;         /* DTR et RTS inactifs */
      default: goto done;
    }
  } else if (S.chip >= 3) {                              /* CDC-ACM (norme USB) */
    switch (S.req) {
      case 0: if (S.chip == 4) break;   /* F4DISCOVERY : USB natif, pas de débit à régler ; elle ne suit pas une phase de
                                         * données envoyée aussitôt après la requête (elle resterait bloquée) */
              lc[0] = 0x00; lc[1] = 0xC2; lc[2] = 0x01; lc[3] = 0; lc[4] = 0; lc[5] = 0; lc[6] = 8;
              r = vreq(p, 0x21, 0x20, 0, cdc_itf, lc, 7); break;                  /* SET_LINE_CODING 115200 8N1 */
      case 1: r = vreq(p, 0x21, 0x22, 0, cdc_itf, NULL, 0); break;              /* SET_CONTROL_LINE_STATE : DTR = RTS = 0 */
      default: goto done;
    }
  } else {                                               /* CP210x (pilote Linux cp210x.c) */
    switch (S.req) {
      case 0: r = vreq(p, H2D_VENDOR_ITF, 0x00, 0x0001, 0, NULL, 0); break;         /* IFC_ENABLE */
      case 1: S.data4[0] = 0x00; S.data4[1] = 0xC2; S.data4[2] = 0x01; S.data4[3] = 0x00;   /* 115200 */
              r = vreq(p, H2D_VENDOR_ITF, 0x1E, 0, 0, S.data4, 4); break;          /* SET_BAUDRATE */
      case 2: r = vreq(p, H2D_VENDOR_ITF, 0x03, 0x0800, 0, NULL, 0); break;         /* SET_LINE_CTL : 8N1 */
      case 3: r = vreq(p, H2D_VENDOR_ITF, 0x07, 0x0300, 0, NULL, 0); break;         /* SET_MHS : DTR = RTS = 0 */
      default: goto done;
    }
  }
  if (r == USBH_BUSY) return USBH_BUSY;
  if (r != USBH_OK) S.n_reqfail++;
  S.req++;                                               /* une requête refusée ne bloque pas les suivantes */
  return USBH_BUSY;
done:
  S.ready = 1;
  if (S.chip == 4) uart_puts("@I USB : F4DISCOVERY branchee (coprocesseur, USB CDC)\r\n");
  else { char t[64]; snprintf(t, sizeof t, "@I USB : ESP branche (%s, 115200 bauds)\r\n", CHIP[S.chip]); uart_puts(t); }
  return USBH_OK;
}

/* échanges en tâche de fond (appelée par USBH_Process dans la boucle principale) */
static USBH_StatusTypeDef ser_process(USBH_HandleTypeDef *p)
{
  (void)p;
  /* réception et émission se font sous interruption : usbser_sof_irq / usbser_urb_irq */
  return USBH_OK;
}
static USBH_StatusTypeDef ser_sof(USBH_HandleTypeDef *p) { (void)p; return USBH_OK; }

/* Réception entièrement sous interruption (USB OTG) : la puce USB-série n'a qu'un petit tampon et perd des
 * octets si on ne la questionne pas assez souvent ; la boucle principale peut être occupée 100 ms et plus
 * (chargement d'un programme, dessin de l'écran). Une demande au plus par milliseconde (début de trame). */
void usbser_sof_irq(USBH_HandleTypeDef *p)
{
  if (!S.ready) return;
  /* émission : un paquet par trame au plus */
  if (S.tx_busy && S.tx_retry) { S.tx_retry = 0; USBH_BulkSendData(p, S.txbuf, S.tx_len, S.out_pipe, 0); }
  else if (!S.tx_busy && !S.tx_hold && S.th != S.tt) {
    uint16_t n = 0;
    while (S.tt != S.th && n < S.out_mps) { S.txbuf[n++] = TB[S.tt]; S.tt = (uint16_t)((S.tt + 1u) % TXN); }
    S.tx_len = n; S.n_tx += n; S.tx_busy = 1; S.tx_retry = 0;
    USBH_BulkSendData(p, S.txbuf, n, S.out_pipe, 0);
  }
  if (HAL_GetTick() - S.t_used > 3000u) return;              /* personne ne lit : on laisse l'adaptateur tranquille */
  if (!S.rx_busy || S.rx_retry) {
    S.rx_busy = 1; S.rx_retry = 0; S.n_retry++;
    USBH_BulkReceiveData(p, S.rxbuf, S.in_mps, S.in_pipe);
  }
}
void usbser_urb_irq(USBH_HandleTypeDef *p, uint8_t ch, int st)
{
  if (!S.ready) return;
  if (ch == S.out_pipe && S.tx_busy) {
    if (st == USBH_URB_DONE || st == USBH_URB_ERROR || st == USBH_URB_STALL) {
      S.tx_busy = 0;
      if (!S.tx_hold && S.th != S.tt) {                      /* paquet suivant tout de suite : plusieurs par trame */
        uint16_t n = 0;
        while (S.tt != S.th && n < S.out_mps) { S.txbuf[n++] = TB[S.tt]; S.tt = (uint16_t)((S.tt + 1u) % TXN); }
        S.tx_len = n; S.n_tx += n; S.tx_busy = 1; S.tx_retry = 0;
        USBH_BulkSendData(p, S.txbuf, n, S.out_pipe, 0);
      }
    }
    else if (st == USBH_URB_NOTREADY) S.tx_retry = 1;        /* NAK : renvoi à la trame suivante */
    return;
  }
  if (!S.rx_busy || ch != S.in_pipe) return;
  if (st == USBH_URB_DONE) {
    uint32_t n = USBH_LL_GetLastXferSize(p, ch);
    S.n_rx += n;
    for (uint32_t i = 0; i < n && i < sizeof S.rxbuf; i++) {
      if (S.nfirst < 16) S.first[S.nfirst++] = S.rxbuf[i];
      uint16_t nx = (uint16_t)((S.rh + 1u) % RXN);
      if (nx != S.rt) { S.rb[S.rh] = S.rxbuf[i]; S.rh = nx; }
    }
    S.rx_busy = 0;
    if (n == S.in_mps) { S.rx_busy = 1; S.n_retry++; USBH_BulkReceiveData(p, S.rxbuf, S.in_mps, S.in_pipe); }   /* paquet plein : la suite tout de suite */
  } else if (st == USBH_URB_NAK_WAIT) S.rx_retry = 1;       /* rien à lire : nouvelle demande à la trame suivante */
  else if (st == USBH_URB_ERROR || st == USBH_URB_STALL) { S.rx_busy = 0; S.n_err++; }
}

USBH_ClassTypeDef USBH_SERIAL_CLASS = { "USB-serie", 0xFF, ser_init, ser_deinit, ser_requests, ser_process, ser_sof, NULL };
USBH_ClassTypeDef USBH_SERIAL_CDC   = { "USB-serie CDC", 0x02, ser_init, ser_deinit, ser_requests, ser_process, ser_sof, NULL };

int usbser_ready(void) { return S.ready; }
int usbser_tx_free(void) { return S.ready ? (int)((S.tt + TXN - S.th - 1u) % TXN) : 0; }
/* réservation par le programmateur ESP8266 : l'OBD (uart6.c) ne lit ni n'écrit plus l'USB */
void usbser_raw(int on) { S.raw = on; }
int  usbser_is_raw(void) { return S.raw; }
/* lignes DTR / RTS (1 = active) : réinitialisation de l'ESP8266, comme esptool ; requête de contrôle bloquante (< 0,5 s) */
int usbser_lines(int dtr, int rts)
{
  if (!S.ready || !S.ph) return -1;
  USBH_StatusTypeDef r; uint32_t t0 = HAL_GetTick();
  S.tx_hold = 1;                                           /* pas d'envoi en bloc pendant la requête de contrôle (même FIFO) */
  while (S.tx_busy && HAL_GetTick() - t0 < 100u) {}
  do {
    if (S.chip == 1) r = vreq(S.ph, H2D_VENDOR_DEV, 0xA4, (uint16_t)~((dtr ? 0x20u : 0u) | (rts ? 0x40u : 0u)), 0, NULL, 0);
    else if (S.chip >= 3) r = vreq(S.ph, 0x21, 0x22, (uint16_t)((dtr ? 1u : 0u) | (rts ? 2u : 0u)), cdc_itf, NULL, 0);
    else r = vreq(S.ph, H2D_VENDOR_ITF, 0x07, (uint16_t)(0x0300u | (dtr ? 1u : 0u) | (rts ? 2u : 0u)), 0, NULL, 0);
  } while (r == USBH_BUSY && HAL_GetTick() - t0 < 500u);
  S.tx_hold = 0;
  return r == USBH_OK ? 0 : -1;
}
/* diviseur CH340 pour un débit (algorithme du pilote Linux ch341.c) */
static uint16_t ch341_div(uint32_t speed)
{
  const uint32_t CLK = 48000000u;
  int ps; uint32_t fact = 1, div, clk_div;
  for (ps = 3; ps > 0; ps--) if (speed >= CLK / ((1u << (12 - 3 * ps - 1)) * 512u)) break;
  clk_div = 1u << (12 - 3 * ps - (int)fact);
  div = CLK / (clk_div * speed);
  if (div < 9 || div > 255) { div /= 2; clk_div *= 2; fact = 0; }
  if (16u * CLK / (clk_div * div) - 16u * speed >= 16u * speed - 16u * CLK / (clk_div * (div + 1))) div++;
  if (fact == 1 && div % 2 == 0) { div /= 2; fact = 0; }
  return (uint16_t)(((0x100u - div) << 8) | (fact << 2) | (uint32_t)ps | 0x80u);
}
/* change le débit de la liaison (programmation rapide de l'ESP) ; requête bloquante (< 0,5 s) */
int usbser_baud(uint32_t baud)
{
  if (!S.ready || !S.ph) return -1;
  USBH_StatusTypeDef r; uint32_t t0 = HAL_GetTick();
  S.tx_hold = 1;
  while (S.tx_busy && HAL_GetTick() - t0 < 100u) {}
  lc[0] = (uint8_t)baud; lc[1] = (uint8_t)(baud >> 8); lc[2] = (uint8_t)(baud >> 16); lc[3] = (uint8_t)(baud >> 24);
  do {
    if (S.chip == 1) r = vreq(S.ph, H2D_VENDOR_DEV, 0x9A, 0x1312, ch341_div(baud), NULL, 0);
    else if (S.chip >= 3) { lc[4] = 0; lc[5] = 0; lc[6] = 8; r = vreq(S.ph, 0x21, 0x20, 0, cdc_itf, lc, 7); }
    else r = vreq(S.ph, H2D_VENDOR_ITF, 0x1E, 0, 0, lc, 4);
  } while (r == USBH_BUSY && HAL_GetTick() - t0 < 500u);
  S.tx_hold = 0;
  return r == USBH_OK ? 0 : -1;
}
uint32_t usbser_rx_count(void) { return S.n_rx; }
/* @USB : état de la liaison USB-série, pour le diagnostic */
void usbser_report(void)
{
  char t[200]; int k;
  if (!S.chip) { uart_puts("@I USB : pas d'adaptateur USB-serie (CH340/CP2102) branche\r\n"); return; }
  k = snprintf(t, sizeof t, "@I USB : %s %s, recu %lu octets, envoye %lu, relances %lu, erreurs %lu, reglages refuses %lu, debut :",
               CHIP[S.chip], S.ready ? "pret" : "en reglage", (unsigned long)S.n_rx, (unsigned long)S.n_tx, (unsigned long)S.n_retry, (unsigned long)S.n_err, (unsigned long)S.n_reqfail);
  for (int i = 0; i < S.nfirst && k < (int)sizeof t - 6; i++) k += snprintf(t + k, sizeof t - (size_t)k, " %02X", S.first[i]);
  snprintf(t + k, sizeof t - (size_t)k, "\r\n"); uart_puts(t);
}
const char *usbser_chip(void) { return CHIP[S.ready ? S.chip : 0]; }
int usbser_is_f4(void) { return S.ready && S.chip == 4; }
int usbser_getc(void)
{
  S.t_used = HAL_GetTick();
  if (S.rt == S.rh) return -1;
  int c = S.rb[S.rt]; S.rt = (uint16_t)((S.rt + 1u) % RXN);
  return c;
}
void usbser_write(const char *s, int n)
{
  if (!S.ready) return;
  for (int i = 0; i < n; i++) {
    uint16_t nx = (uint16_t)((S.th + 1u) % TXN);
    if (nx == S.tt) return;                              /* tampon plein */
    TB[S.th] = (uint8_t)s[i]; S.th = nx;
  }
}
