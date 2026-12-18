/* net.c — STM32 Studio : Ethernet (RMII + PHY LAN8742) + LwIP sans RTOS + DHCP
 * Adapté de ethernetif.c de ST (STM32CubeF7, LwIP_HTTP_Server_Netconn_RTOS) :
 * réception zero-copy, tout est traité dans la boucle principale (net_poll). */
#include "main.h"
#include "lvgl.h"
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/netif.h"
#include "lwip/dhcp.h"
#include "lwip/pbuf.h"
#include "lwip/memp.h"
#include "netif/ethernet.h"
#include "netif/etharp.h"
#include "lan8742.h"
#include <string.h>
#include <stddef.h>

#define ETH_RX_BUFFER_CNT 12u

typedef struct {
  struct pbuf_custom pbuf_custom;
  uint8_t buff[(ETH_RX_BUF_SIZE + 31) & ~31];
} RxBuff_t;

/* D-Cache désactivé : descripteurs et tampons en RAM ordinaire */
static ETH_DMADescTypeDef DMARxDscrTab[ETH_RX_DESC_CNT];
static ETH_DMADescTypeDef DMATxDscrTab[ETH_TX_DESC_CNT];
LWIP_MEMPOOL_DECLARE(RX_POOL, ETH_RX_BUFFER_CNT, sizeof(RxBuff_t), "RX zero-copy");

ETH_HandleTypeDef EthHandle;
static ETH_TxPacketConfig TxConfig;
static lan8742_Object_t LAN8742;
static struct netif gnetif;
static uint8_t rx_alloc_err;
static volatile uint8_t tx_done;
static uint8_t mac[6];
static lv_obj_t *ip_label;
static uint32_t last_ip;
static int link_shown = -1;

/* ---------------- PHY ---------------- */
static int32_t phy_init(void) { HAL_ETH_SetMDIOClockRange(&EthHandle); return 0; }
static int32_t phy_deinit(void) { return 0; }
static int32_t phy_rd(uint32_t a, uint32_t r, uint32_t *v) { return HAL_ETH_ReadPHYRegister(&EthHandle, a, r, v) == HAL_OK ? 0 : -1; }
static int32_t phy_wr(uint32_t a, uint32_t r, uint32_t v) { return HAL_ETH_WritePHYRegister(&EthHandle, a, r, v) == HAL_OK ? 0 : -1; }
static int32_t phy_tick(void) { return (int32_t)HAL_GetTick(); }
static lan8742_IOCtx_t PHY_IO = { phy_init, phy_deinit, phy_wr, phy_rd, phy_tick };

/* ---------------- matériel ---------------- */
void HAL_ETH_MspInit(ETH_HandleTypeDef *heth)
{
  GPIO_InitTypeDef g = {0};
  (void)heth;
  __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE(); __HAL_RCC_GPIOG_CLK_ENABLE();
  /* RMII : PA1 REF_CLK, PA2 MDIO, PA7 CRS_DV, PC1 MDC, PC4/PC5 RXD0/1, PG2 RXER, PG11 TX_EN, PG13/PG14 TXD0/1 */
  g.Speed = GPIO_SPEED_HIGH; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_NOPULL; g.Alternate = GPIO_AF11_ETH;
  g.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7;                 HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;                 HAL_GPIO_Init(GPIOC, &g);
  g.Pin = GPIO_PIN_2 | GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14; HAL_GPIO_Init(GPIOG, &g);
  HAL_NVIC_SetPriority(ETH_IRQn, 7, 0);
  HAL_NVIC_EnableIRQ(ETH_IRQn);
  __HAL_RCC_ETH_CLK_ENABLE();
}
void ETH_IRQHandler(void) { HAL_ETH_IRQHandler(&EthHandle); }
void HAL_ETH_TxCpltCallback(ETH_HandleTypeDef *h) { (void)h; tx_done = 1; }
void HAL_ETH_RxCpltCallback(ETH_HandleTypeDef *h) { (void)h; }
void HAL_ETH_ErrorCallback(ETH_HandleTypeDef *h) { (void)h; }

static void pbuf_free_custom(struct pbuf *p)
{
  LWIP_MEMPOOL_FREE(RX_POOL, (struct pbuf_custom *)p);
  rx_alloc_err = 0;
}
void HAL_ETH_RxAllocateCallback(uint8_t **buff)
{
  struct pbuf_custom *p = LWIP_MEMPOOL_ALLOC(RX_POOL);
  if (p) {
    *buff = (uint8_t *)p + offsetof(RxBuff_t, buff);
    p->custom_free_function = pbuf_free_custom;
    pbuf_alloced_custom(PBUF_RAW, 0, PBUF_REF, p, *buff, ETH_RX_BUF_SIZE);
  } else {
    rx_alloc_err = 1;
    *buff = NULL;
  }
}
void HAL_ETH_RxLinkCallback(void **pStart, void **pEnd, uint8_t *buff, uint16_t Length)
{
  struct pbuf **ps = (struct pbuf **)pStart, **pe = (struct pbuf **)pEnd;
  struct pbuf *p = (struct pbuf *)(buff - offsetof(RxBuff_t, buff));
  p->next = NULL; p->tot_len = 0; p->len = Length;
  if (!*ps) *ps = p; else (*pe)->next = p;
  *pe = p;
  for (p = *ps; p; p = p->next) p->tot_len += Length;
}
void HAL_ETH_TxFreeCallback(uint32_t *buff) { pbuf_free((struct pbuf *)buff); }

static err_t low_output(struct netif *nif, struct pbuf *p)
{
  ETH_BufferTypeDef tb[ETH_TX_DESC_CNT];
  uint32_t i = 0;
  (void)nif;
  memset(tb, 0, sizeof tb);
  for (struct pbuf *q = p; q; q = q->next) {
    if (i >= ETH_TX_DESC_CNT) return ERR_IF;
    tb[i].buffer = q->payload; tb[i].len = q->len;
    if (i) tb[i - 1].next = &tb[i];
    i++;
  }
  TxConfig.Length = p->tot_len; TxConfig.TxBuffer = tb; TxConfig.pData = p;
  pbuf_ref(p);
  uint32_t t0 = HAL_GetTick();
  for (;;) {
    if (HAL_ETH_Transmit_IT(&EthHandle, &TxConfig) == HAL_OK) return ERR_OK;
    if (!(HAL_ETH_GetError(&EthHandle) & HAL_ETH_ERROR_BUSY) || HAL_GetTick() - t0 > 100u) { pbuf_free(p); return ERR_IF; }
    HAL_ETH_ReleaseTxPacket(&EthHandle);           /* descripteurs pleins : libère ceux déjà envoyés */
  }
}

static void apply_link(int st)
{
  ETH_MACConfigTypeDef mc = {0};
  uint32_t dup = ETH_FULLDUPLEX_MODE, spd = ETH_SPEED_100M;
  if (st == LAN8742_STATUS_100MBITS_HALFDUPLEX) dup = ETH_HALFDUPLEX_MODE;
  else if (st == LAN8742_STATUS_10MBITS_FULLDUPLEX) spd = ETH_SPEED_10M;
  else if (st == LAN8742_STATUS_10MBITS_HALFDUPLEX) { dup = ETH_HALFDUPLEX_MODE; spd = ETH_SPEED_10M; }
  HAL_ETH_GetMACConfig(&EthHandle, &mc);
  mc.DuplexMode = dup; mc.Speed = spd;
  HAL_ETH_SetMACConfig(&EthHandle, &mc);
  HAL_ETH_Start_IT(&EthHandle);
}

static err_t eth_netif_init(struct netif *nif)
{
  nif->hostname = "stm32studio";
  nif->name[0] = 's'; nif->name[1] = 't';
  nif->output = etharp_output;
  nif->linkoutput = low_output;
  nif->hwaddr_len = ETH_HWADDR_LEN;
  memcpy(nif->hwaddr, mac, 6);
  nif->mtu = ETH_MAX_PAYLOAD;
  nif->flags |= NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;

  EthHandle.Instance = ETH;
  EthHandle.Init.MACAddr = mac;
  EthHandle.Init.MediaInterface = HAL_ETH_RMII_MODE;
  EthHandle.Init.RxDesc = DMARxDscrTab;
  EthHandle.Init.TxDesc = DMATxDscrTab;
  EthHandle.Init.RxBuffLen = ETH_RX_BUF_SIZE;
  if (HAL_ETH_Init(&EthHandle) != HAL_OK) return ERR_IF;

  LWIP_MEMPOOL_INIT(RX_POOL);
  memset(&TxConfig, 0, sizeof TxConfig);
  TxConfig.Attributes = ETH_TX_PACKETS_FEATURES_CSUM | ETH_TX_PACKETS_FEATURES_CRCPAD;
  TxConfig.ChecksumCtrl = ETH_CHECKSUM_IPHDR_PAYLOAD_INSERT_PHDR_CALC;
  TxConfig.CRCPadCtrl = ETH_CRC_PAD_INSERT;

  LAN8742_RegisterBusIO(&LAN8742, &PHY_IO);
  if (LAN8742_Init(&LAN8742) != LAN8742_STATUS_OK) return ERR_OK;   /* lien testé plus tard */
  return ERR_OK;
}

/* ---------------- affichage / rapport ---------------- */
static void ip_text(uint32_t ip, char *t)
{
  char *p = t;
  for (int i = 0; i < 4; i++) {
    uint8_t b = (uint8_t)(ip >> (8 * i));
    if (b >= 100) *p++ = (char)('0' + b / 100);
    if (b >= 10) *p++ = (char)('0' + b / 10 % 10);
    *p++ = (char)('0' + b % 10);
    if (i < 3) *p++ = '.';
  }
  *p = 0;
}

void clock_start_ntp(void);
int net_is_up(void) { return netif_is_link_up(&gnetif) && !ip4_addr_isany_val(*netif_ip4_addr(&gnetif)); }

void net_report(void)
{
  char t[20];
  uint32_t ip = netif_ip4_addr(&gnetif)->addr;
  if (!netif_is_link_up(&gnetif)) uart_puts("@NET - cable debranche\r\n");
  else if (!ip) uart_puts("@NET - attente DHCP\r\n");
  else { ip_text(ip, t); uart_puts("@NET "); uart_puts(t); uart_puts("\r\n"); }
}

static void show_status(void)
{
  char t[32];
  uint32_t ip = netif_ip4_addr(&gnetif)->addr;
  int link = netif_is_link_up(&gnetif) ? 1 : 0;
  if (ip == last_ip && link == link_shown) return;
  last_ip = ip; link_shown = link;
  if (!link) strcpy(t, "Ethernet : -");
  else if (!ip) strcpy(t, "DHCP...");
  else { strcpy(t, "IP "); ip_text(ip, t + 3); }
  if (!ui_ok) { fw2_screen_ip(t); net_report(); return; }     /* pas de LVGL : écran simple */
  if (!ip_label) {
    ip_label = lv_label_create(lv_layer_top());
    lv_obj_set_style_text_font(ip_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(ip_label, lv_color_hex(0x80DEEA), 0);
    lv_obj_set_style_bg_color(ip_label, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(ip_label, LV_OPA_60, 0);
    lv_obj_set_style_pad_hor(ip_label, 4, 0);
    lv_obj_align(ip_label, LV_ALIGN_TOP_RIGHT, -2, 2);
  }
  if (!link) strcpy(t, "Ethernet : -");
  else if (!ip) strcpy(t, "DHCP...");
  else { strcpy(t, "IP "); ip_text(ip, t + 3); }
  lv_label_set_text(ip_label, t);
  net_report();
}

/* ---------------- API ---------------- */
void net_init(void)
{
  /* adresse MAC locale dérivée de l'identifiant unique du STM32 */
  uint32_t uid = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2();
  mac[0] = 0x02; mac[1] = 0x80; mac[2] = 0xE1;
  mac[3] = (uint8_t)(uid >> 16); mac[4] = (uint8_t)(uid >> 8); mac[5] = (uint8_t)uid;

  lwip_init();
  ip4_addr_t z; ip4_addr_set_zero(&z);
  if (!netif_add(&gnetif, &z, &z, &z, NULL, eth_netif_init, ethernet_input)) { uart_puts("@W Ethernet: init impossible\r\n"); return; }
  netif_set_default(&gnetif);
  netif_set_up(&gnetif);
  httpd_init();
}

void net_set_static(uint32_t ip, uint32_t mask, uint32_t gw)
{
  ip4_addr_t a, m, g;
  a.addr = ip; m.addr = mask; g.addr = gw;
  dhcp_stop(&gnetif);
  netif_set_addr(&gnetif, &a, &m, &g);
}

void net_poll(void)
{
  static uint32_t t_link;
  struct pbuf *p;

  if (net_is_up()) clock_start_ntp();          /* heure par Internet dès qu'une adresse est obtenue */

  /* trames reçues */
  if (netif_is_link_up(&gnetif)) {
    while (!rx_alloc_err) {
      p = NULL;
      HAL_ETH_ReadData(&EthHandle, (void **)&p);
      if (!p) break;
      if (gnetif.input(p, &gnetif) != ERR_OK) pbuf_free(p);
    }
    if (tx_done) { tx_done = 0; HAL_ETH_ReleaseTxPacket(&EthHandle); }
  }
  sys_check_timeouts();

  /* état du câble toutes les 500 ms */
  if (HAL_GetTick() - t_link > 500u) {
    t_link = HAL_GetTick();
    int st = LAN8742_GetLinkState(&LAN8742);
    if (netif_is_link_up(&gnetif) && st <= LAN8742_STATUS_LINK_DOWN) {
      HAL_ETH_Stop_IT(&EthHandle);
      netif_set_link_down(&gnetif);
      dhcp_stop(&gnetif);
      netif_set_addr(&gnetif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4);
    } else if (!netif_is_link_up(&gnetif) && st > LAN8742_STATUS_LINK_DOWN) {
      apply_link(st);
      netif_set_link_up(&gnetif);
      dhcp_start(&gnetif);
    }
    show_status();
  }
}

u32_t sys_now(void) { return HAL_GetTick(); }
