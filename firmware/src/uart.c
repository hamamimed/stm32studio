/* USART1 115200 8N1 sur PA9 (TX) / PB7 (RX) = port COM virtuel du ST-Link
 * Réception et émission par interruption avec tampons circulaires (jamais bloquant
 * tant que le tampon d'émission n'est pas plein). */
#include "main.h"
#include <string.h>

UART_HandleTypeDef huart1;

#define RXN 8192u
#define TXN 8192u
static uint8_t rxb[RXN], txb[TXN];
static volatile uint32_t rh, rt, th, tt;

void uart_init(void)
{
  GPIO_InitTypeDef g = {0};
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_USART1_CLK_ENABLE();

  g.Pin = GPIO_PIN_9; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_PULLUP;
  g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = GPIO_AF7_USART1;
  HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_7;
  HAL_GPIO_Init(GPIOB, &g);

  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK) Error_Handler();

  USART1->CR1 |= USART_CR1_RXNEIE;
  HAL_NVIC_SetPriority(USART1_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(USART1_IRQn);
}

void USART1_IRQHandler(void)
{
  uint32_t isr = USART1->ISR;
  if (isr & USART_ISR_RXNE) {
    uint8_t c = (uint8_t)USART1->RDR;
    uint32_t n = (rh + 1u) % RXN;
    if (n != rt) { rxb[rh] = c; rh = n; }
  }
  if (isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE))
    USART1->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NCF;
  if ((isr & USART_ISR_TXE) && (USART1->CR1 & USART_CR1_TXEIE)) {
    if (tt != th) { USART1->TDR = txb[tt]; tt = (tt + 1u) % TXN; }
    else USART1->CR1 &= ~USART_CR1_TXEIE;
  }
}

int uart_getc(void)
{
  if (rt == rh) return -1;
  uint8_t c = rxb[rt];
  rt = (rt + 1u) % RXN;
  return c;
}

uint32_t uart_tx_free(void) { return (tt + TXN - th - 1u) % TXN; }

void uart_write(const void *data, uint32_t n)
{
  const uint8_t *p = (const uint8_t *)data;
  while (n--) {
    uint32_t nx = (th + 1u) % TXN;
    while (nx == tt) {                 /* tampon plein : on laisse l'interruption vider */
      __disable_irq(); USART1->CR1 |= USART_CR1_TXEIE; __enable_irq();
    }
    txb[th] = *p++;
    th = nx;
  }
  __disable_irq(); USART1->CR1 |= USART_CR1_TXEIE; __enable_irq();
}

/* ---- copies pour le studio servi par la carte (lues par HTTP) ---- */
#define NLOG_N 16384u
#define NAUD_N 16384u
#define nlog ((uint8_t *)0xC0130000u)     /* en SDRAM */
#define naud ((uint8_t *)0xC0134000u)
static volatile uint32_t nlog_pos, naud_pos;     /* nombre total d'octets écrits */

static void ring_put(uint8_t *r, uint32_t cap, volatile uint32_t *pos, const uint8_t *d, uint32_t n)
{
  uint32_t p = *pos;
  for (uint32_t i = 0; i < n; i++) r[(p + i) % cap] = d[i];
  *pos = p + n;
}
/* copie dans out[] les octets depuis 'since' (ou les plus anciens encore disponibles) ; renvoie la nouvelle position */
static uint32_t ring_get(const uint8_t *r, uint32_t cap, uint32_t pos, uint32_t since, uint8_t *out, uint32_t max, uint32_t *len)
{
  if (since > pos) since = pos;                       /* synchronisation : rien, juste la position */
  else if (pos - since > cap) since = pos - cap;
  uint32_t n = pos - since; if (n > max) n = max;
  for (uint32_t i = 0; i < n; i++) out[i] = r[(since + i) % cap];
  *len = n;
  return since + n;
}
uint32_t netlog_get(uint32_t since, uint8_t *out, uint32_t max, uint32_t *len) { return ring_get(nlog, NLOG_N, nlog_pos, since, out, max, len); }
uint32_t netaudio_get(uint32_t since, uint8_t *out, uint32_t max, uint32_t *len) { return ring_get(naud, NAUD_N, naud_pos, since, out, max, len); }
uint32_t netaudio_pos(void) { return naud_pos; }
static int net_ready;
void uart_net_ready(void) { net_ready = 1; }    /* la SDRAM est initialisée */

void uart_flush(uint32_t ms)      /* attend la fin d'émission (avant un redémarrage) */
{
  uint32_t t0 = HAL_GetTick();
  while (tt != th && HAL_GetTick() - t0 < ms) {}
}

/* ---- historique des dernières lignes de messages (affichées par le widget « Journal » de l'écran) ---- */
#define HLINES 16
#define HLEN   72
static char hist[HLINES][HLEN];
static char hcur[HLEN]; static int hcn;
static uint32_t hcount;                         /* nombre total de lignes terminées */
static void hist_feed(const char *s)
{
  for (; *s; s++) {
    char c = *s;
    if (c == '\r') continue;
    if (c == '\n') {
      hcur[hcn] = 0;
      /* les lignes « @D » (valeurs du Debug live, plusieurs par seconde) ne vont pas dans l'historique :
       * elles chasseraient les vrais messages du widget Journal */
      if (hcn && !(hcur[0] == '@' && hcur[1] == 'D' && hcur[2] == ' ')) { strcpy(hist[hcount % HLINES], hcur); hcount++; }
      hcn = 0; continue;
    }
    if (hcn < HLEN - 1 && (uint8_t)c >= 32) hcur[hcn++] = c;
  }
}
uint32_t log_count(void) { return hcount; }
/* k-ième ligne en partant de la plus récente (0 = dernière) ; NULL si absente */
const char *log_line(uint32_t k) { return k < hcount && k < HLINES ? hist[(hcount - 1 - k) % HLINES] : NULL; }

void uart_puts(const char *s)
{
  uint32_t n = (uint32_t)strlen(s);
  hist_feed(s);
  uart_write(s, n);
  if (net_ready) ring_put(nlog, NLOG_N, &nlog_pos, (const uint8_t *)s, n);
}

/* trame binaire : 0x01, type, longueur (16 bits LE), données */
void uart_frame(char type, const void *data, uint32_t n)
{
  uint8_t h[4] = {0x01, (uint8_t)type, (uint8_t)(n & 0xFF), (uint8_t)(n >> 8)};
  uart_write(h, 4);
  uart_write(data, n);
  if (type == 'A' && net_ready) ring_put(naud, NAUD_N, &naud_pos, (const uint8_t *)data, n);
}
