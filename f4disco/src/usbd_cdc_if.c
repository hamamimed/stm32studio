/* usbd_cdc_if.c — F4DISCO : port COM virtuel (CDC) avec files d'attente en réception et en émission */
#include "usbd_cdc_if.h"

#define RXN 1024u
#define TXN 2048u
USBD_HandleTypeDef hUsb;
static uint8_t rxpkt[CDC_DATA_FS_MAX_PACKET_SIZE];
static uint8_t txpkt[256];
static uint8_t rb[RXN]; static volatile uint16_t rh, rt; static volatile uint8_t rx_paused;
static uint8_t tb[TXN]; static volatile uint16_t th, tt;
static uint32_t dropped;
static uint8_t line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08 };   /* 115200 8N1 (sans effet sur l'USB) */

static int8_t if_init(void)
{
  USBD_CDC_SetTxBuffer(&hUsb, txpkt, 0);
  USBD_CDC_SetRxBuffer(&hUsb, rxpkt);
  rx_paused = 0;
  return USBD_OK;
}
static int8_t if_deinit(void) { return USBD_OK; }
static int8_t if_control(uint8_t cmd, uint8_t *p, uint16_t len)
{
  if (cmd == CDC_SET_LINE_CODING && len >= 7) memcpy(line_coding, p, 7);
  else if (cmd == CDC_GET_LINE_CODING && len >= 7) memcpy(p, line_coding, 7);
  return USBD_OK;
}
static uint16_t rx_free(void) { return (uint16_t)((rt + RXN - rh - 1u) % RXN); }
/* sous interruption USB : un paquet reçu */
static int8_t if_receive(uint8_t *buf, uint32_t *len)
{
  for (uint32_t i = 0; i < *len; i++) { uint16_t nx = (uint16_t)((rh + 1u) % RXN); if (nx == rt) break; rb[rh] = buf[i]; rh = nx; }
  if (rx_free() >= CDC_DATA_FS_MAX_PACKET_SIZE) USBD_CDC_ReceivePacket(&hUsb);   /* paquet suivant */
  else rx_paused = 1;                                                              /* l'hôte attend (NAK) qu'on ait lu */
  return USBD_OK;
}
static int8_t if_txcplt(uint8_t *buf, uint32_t *len, uint8_t ep) { (void)buf; (void)len; (void)ep; return USBD_OK; }
USBD_CDC_ItfTypeDef CDC_fops = { if_init, if_deinit, if_control, if_receive, if_txcplt };

int cdc_connected(void) { return hUsb.dev_state == USBD_STATE_CONFIGURED; }
uint32_t cdc_dropped(void) { return dropped; }
int cdc_tx_free(void) { return (int)((tt + TXN - th - 1u) % TXN); }
int cdc_getc(void)
{
  if (rt == rh) {
    if (rx_paused && cdc_connected()) { rx_paused = 0; USBD_CDC_ReceivePacket(&hUsb); }
    return -1;
  }
  int c = rb[rt]; rt = (uint16_t)((rt + 1u) % RXN);
  if (rx_paused && rx_free() >= CDC_DATA_FS_MAX_PACKET_SIZE) {
    __disable_irq(); if (rx_paused) { rx_paused = 0; USBD_CDC_ReceivePacket(&hUsb); } __enable_irq();
  }
  return c;
}
int cdc_write(const char *s, int n)
{
  if (!cdc_connected()) return 0;
  int k = 0;
  for (; k < n; k++) { uint16_t nx = (uint16_t)((th + 1u) % TXN); if (nx == tt) { dropped += (uint32_t)(n - k); break; } tb[th] = (uint8_t)s[k]; th = nx; }
  return k;
}
void cdc_poll(void)
{
  if (!cdc_connected()) { tt = th; return; }
  USBD_CDC_HandleTypeDef *h = (USBD_CDC_HandleTypeDef *)hUsb.pClassData;
  if (!h || h->TxState || tt == th) return;
  uint32_t n = 0;
  while (tt != th && n < sizeof txpkt) { txpkt[n++] = tb[tt]; tt = (uint16_t)((tt + 1u) % TXN); }
  USBD_CDC_SetTxBuffer(&hUsb, txpkt, n);
  USBD_CDC_TransmitPacket(&hUsb);
}
