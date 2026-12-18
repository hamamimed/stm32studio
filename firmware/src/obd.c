/* obd.c — STM32 Studio : lecture OBD-II (EOBD) sur bus CAN, norme ISO 15765-4
 * Matériel : module émetteur-récepteur CAN 3,3 V (SN65HVD230 ou équivalent)
 *   CAN1_RX = PB8 (D15 de l'en-tête Arduino), CAN1_TX = PB9 (D14)
 *   prise OBD du véhicule : broche 6 = CAN-H, 14 = CAN-L, 4/5 = masse.
 * Requêtes « mode 01 » en adresse fonctionnelle 0x7DF (identifiants 11 bits),
 * réponses 0x7E8..0x7EF. Débit cherché automatiquement : 500 puis 250 kbit/s.
 * Les PID demandés par les blocs OBD sont interrogés à tour de rôle. */
#include "main.h"
#include <stdio.h>
#include <string.h>

static CAN_HandleTypeDef hcan;
static uint8_t want[256], have[256];
static float val[256];
static uint32_t when[256];
static int started, connected, rate_i, cur = -1, nwant, reported;
static uint32_t t_send, t_try, ecu;
static const uint32_t PRESC[2] = { 6, 12 };
static int link;                                     /* 0 = CAN direct, 1 = ELM327 WiFi (TCP par l'Ethernet), 2 = ELM327 par ESP8266 (série D0/D1) */
static uint32_t nodata_t[256];
void elm_config(const char *host);
void elm_config_uart(void);
void elm_poll(void);

/* liaison choisie par le premier bloc OBD du programme */
static int link_set;
int obd_uses_uart(void) { return link_set && link >= 2; }
void obd_link(int l, const char *host)
{
  int set = link_set; link_set = 1;
  if (set) return;
  link = (l >= 1 && l <= 4) ? l : 0;
  if (link == 1) elm_config(host); else if (link >= 2) elm_config_uart();
  if (link >= 2) {                                   /* ESP32 coprocesseur : choix du mode (sans effet sur le pont ESP8266) */
    char c[80]; int named = host && host[0] && !strchr(host, '.');   /* nom / adresse de l'adaptateur Bluetooth */
    snprintf(c, sizeof c, "MODE %s%s%s", link == 2 ? "OBDWIFI" : link == 3 ? "OBDBT" : "OBDBLE", named && link > 2 ? " " : "", named && link > 2 ? host : "");
    esp_send(c);
  }
  uart_puts(link == 2 ? (usbser_ready() ? "@I OBD : liaison ELM327 WiFi par l'ESP (cable USB CN13)\r\n"
                                          : "@I OBD : liaison ELM327 WiFi par l'ESP (D0/D1, ou cable USB CN13 des qu'il est branche)\r\n")
          : link == 3 ? "@I OBD : liaison ELM327 Bluetooth par l'ESP32 (cable USB CN13)\r\n"
          : link == 4 ? "@I OBD : liaison OBD Bluetooth basse consommation (BLE) par l'ESP32 (cable USB CN13)\r\n"
          : link == 1 ? "@I OBD : liaison ELM327 WiFi par l'Ethernet\r\n"
          : "@I OBD : liaison CAN directe (D14/D15)\r\n");
}
void obd_store(int pid, const uint8_t *d, int n);
int  obd_next(void);

void HAL_CAN_MspInit(CAN_HandleTypeDef *h)
{
  GPIO_InitTypeDef g = {0};
  if (h->Instance != CAN1) return;
  __HAL_RCC_CAN1_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE();
  g.Pin = GPIO_PIN_8 | GPIO_PIN_9; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_PULLUP;
  g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = GPIO_AF9_CAN1;
  HAL_GPIO_Init(GPIOB, &g);
}

static int can_start(int i)
{
  if (hcan.Instance) { HAL_CAN_Stop(&hcan); HAL_CAN_DeInit(&hcan); }
  memset(&hcan, 0, sizeof hcan);
  hcan.Instance = CAN1;
  hcan.Init.Prescaler = PRESC[i]; hcan.Init.Mode = CAN_MODE_NORMAL;
  hcan.Init.SyncJumpWidth = CAN_SJW_1TQ; hcan.Init.TimeSeg1 = CAN_BS1_15TQ; hcan.Init.TimeSeg2 = CAN_BS2_2TQ;  /* échantillon à 89 % */
  hcan.Init.AutoBusOff = ENABLE; hcan.Init.AutoRetransmission = DISABLE; hcan.Init.AutoWakeUp = ENABLE;
  if (HAL_CAN_Init(&hcan) != HAL_OK) return -1;
  CAN_FilterTypeDef f = {0};                         /* accepte 0x7E8..0x7EF */
  f.FilterBank = 0; f.FilterMode = CAN_FILTERMODE_IDMASK; f.FilterScale = CAN_FILTERSCALE_32BIT;
  f.FilterIdHigh = (uint16_t)(0x7E8u << 5); f.FilterMaskIdHigh = (uint16_t)(0x7F8u << 5);
  f.FilterFIFOAssignment = CAN_RX_FIFO0; f.FilterActivation = ENABLE; f.SlaveStartFilterBank = 14;
  HAL_CAN_ConfigFilter(&hcan, &f);
  return HAL_CAN_Start(&hcan) == HAL_OK ? 0 : -1;
}

void obd_want(int pid) { if (pid >= 0 && pid < 256 && !want[pid]) { want[pid] = 1; nwant++; } }
void obd_reset(void) { memset(want, 0, sizeof want); nwant = 0; link_set = 0; }
void obd_nodata(int pid) { if (pid >= 0 && pid < 256) nodata_t[pid] = HAL_GetTick() | 1u; }   /* PID non fourni : on l'espace */
int obd_connected(void) { return connected; }
uint32_t obd_when(int pid) { return (pid >= 0 && pid < 256 && have[pid]) ? when[pid] : 0; }

float obd_value(int pid, int *ok)
{
  if (pid < 0 || pid > 255) { *ok = 0; return 0; }
  *ok = have[pid] && HAL_GetTick() - when[pid] < 3000u;
  return val[pid];
}

static float decode(int pid, const uint8_t *d, int n)
{
  float A = n > 0 ? d[0] : 0, B = n > 1 ? d[1] : 0, C = n > 2 ? d[2] : 0, D = n > 3 ? d[3] : 0;
  switch (pid) {
    case 0x04: case 0x11: case 0x2F: case 0x45: case 0x47: case 0x4C: return A * 100.0f / 255.0f;
    case 0x05: case 0x0F: case 0x46: case 0x5C: return A - 40.0f;
    case 0x0C: return (256.0f * A + B) / 4.0f;
    case 0x0D: case 0x0B: case 0x33: return A;
    case 0x0E: return A / 2.0f - 64.0f;
    case 0x10: return (256.0f * A + B) / 100.0f;
    case 0x1F: case 0x21: case 0x31: case 0x4D: case 0x4E: return 256.0f * A + B;
    case 0x42: return (256.0f * A + B) / 1000.0f;
    case 0x5E: return (256.0f * A + B) / 20.0f;
    case 0xA6: return (16777216.0f * A + 65536.0f * B + 256.0f * C + D) / 10.0f;
    default: return A;
  }
}

static int next_pid(void)
{
  uint32_t now = HAL_GetTick();
  for (int k = 1; k <= 256; k++) {
    int p = (cur + k) & 255;
    if (!want[p]) continue;
    if (nodata_t[p] && now - nodata_t[p] < 10000u) continue;    /* « NO DATA » : réessayé toutes les 10 s */
    return p;
  }
  return -1;
}
int obd_next(void) { int p = next_pid(); if (p >= 0) cur = p; return p; }
void obd_store(int pid, const uint8_t *d, int n)
{
  if (pid < 0 || pid > 255) return;
  val[pid] = decode(pid, d, n); have[pid] = 1; when[pid] = HAL_GetTick(); nodata_t[pid] = 0;
  connected = 1;
}

void obd_poll(void)
{
  if (!nwant) return;
  if (link) { elm_poll(); return; }
  uint32_t now = HAL_GetTick();
  if (!started) { started = 1; rate_i = 0; can_start(0); t_try = now; uart_puts("@I OBD : recherche du calculateur (CAN 500 kbit/s)\r\n"); }
  /* réponses */
  CAN_RxHeaderTypeDef rh; uint8_t d[8];
  while (HAL_CAN_GetRxFifoFillLevel(&hcan, CAN_RX_FIFO0)) {
    if (HAL_CAN_GetRxMessage(&hcan, CAN_RX_FIFO0, &rh, d) != HAL_OK) break;
    if (rh.IDE != CAN_ID_STD || rh.DLC < 3) continue;
    int len = d[0] & 0x0F;                                  /* trame unique ISO-TP */
    if ((d[0] & 0xF0) || len < 2 || d[1] != 0x41) continue;
    int pid = d[2];
    val[pid] = decode(pid, d + 3, len - 2); have[pid] = 1; when[pid] = now;
    if (!connected) {
      connected = 1; ecu = rh.StdId;
      char t[64] = "@I OBD connecte : CAN "; strcat(t, rate_i ? "250" : "500"); strcat(t, " kbit/s, calculateur 0x7E");
      size_t k = strlen(t); t[k++] = "0123456789ABCDEF"[ecu & 15]; t[k] = 0; strcat(t, "\r\n"); uart_puts(t);
    }
    if (pid == cur) t_send = now - 1000u;                    /* réponse reçue : requête suivante tout de suite */
  }
  /* pas de réponse : autre débit */
  if (!connected && now - t_try > 2500u) {
    rate_i ^= 1; can_start(rate_i); t_try = now;
    if (!reported && rate_i == 0) { reported = 1; uart_puts("@W OBD : aucune reponse en CAN 500/250 kbit/s (contact mis ? module CAN branche ? calculateur en ligne K ?)\r\n"); }
  }
  if (connected && now - t_try > 1000u) {
    int any = 0; for (int p = 0; p < 256; p++) if (have[p] && now - when[p] < 5000u) { any = 1; break; }
    if (!any) { connected = 0; t_try = now; uart_puts("@W OBD : plus de reponse\r\n"); }
    else t_try = now;
  }
  /* requête suivante (50 ms au plus par PID) */
  if (now - t_send >= 50u) {
    int p = next_pid(); if (p < 0) return;
    cur = p; t_send = now;
    CAN_TxHeaderTypeDef th = {0}; uint32_t mb;
    uint8_t q[8] = { 0x02, 0x01, (uint8_t)p, 0x55, 0x55, 0x55, 0x55, 0x55 };
    th.StdId = 0x7DF; th.IDE = CAN_ID_STD; th.RTR = CAN_RTR_DATA; th.DLC = 8;
    if (HAL_CAN_GetTxMailboxesFreeLevel(&hcan)) HAL_CAN_AddTxMessage(&hcan, &th, q, &mb);
  }
}
