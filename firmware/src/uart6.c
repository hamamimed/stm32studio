/* uart6.c — STM32 Studio : port série USART6 sur l'en-tête Arduino (D1 = PC6 TX, D0 = PC7 RX), 115200 bauds
 * Sert de liaison avec un ESP8266 qui fait le pont WiFi vers un adaptateur OBD ELM327.
 * L'ESP8266 peut aussi être branché par son câble USB sur CN13 (usbser.c) : les deux voies sont lues.
 * Réception par interruption dans un tampon circulaire (la boucle principale peut être lente). */
#include "main.h"

#define RXN 1024u
static volatile uint8_t rb[RXN];
static volatile uint16_t rh, rt;
static int on;

void uart6_init(void)
{
  if (on) return;
  on = 1;
  __HAL_RCC_GPIOC_CLK_ENABLE(); __HAL_RCC_USART6_CLK_ENABLE();
  GPIO_InitTypeDef g = {0};
  g.Pin = GPIO_PIN_6 | GPIO_PIN_7; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_NOPULL;   /* pas de rappel au 3,3 V : GPIO15 de l ESP8266 doit rester bas a son demarrage */
  g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = GPIO_AF8_USART6;
  HAL_GPIO_Init(GPIOC, &g);
  USART6->CR1 = 0;
  USART6->BRR = (HAL_RCC_GetPCLK2Freq() + 57600u) / 115200u;
  USART6->CR3 = USART_CR3_OVRDIS;
  USART6->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_UE;
  HAL_NVIC_SetPriority(USART6_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(USART6_IRQn);
}

void USART6_IRQHandler(void)
{
  uint32_t isr = USART6->ISR;
  if (isr & USART_ISR_RXNE) {
    uint8_t c = (uint8_t)USART6->RDR;
    uint16_t n = (uint16_t)((rh + 1u) % RXN);
    if (n != rt) { rb[rh] = c; rh = n; }
  }
  if (isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE)) USART6->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NCF;
}

int uart6_getc(void)
{
  int u = (usbser_is_raw() || usbser_is_f4()) ? -1 : usbser_getc(); if (u >= 0) return u;            /* ESP8266 branché par USB (CN13) */
  if (rt == rh) return -1;
  int c = rb[rt]; rt = (uint16_t)((rt + 1u) % RXN);
  return c;
}

void uart6_write(const char *s, int n)
{
  if (!usbser_is_raw() && !usbser_is_f4()) usbser_write(s, n);              /* même chose vers l'USB si un ESP8266 y est branché */
  if (!on) return;
  for (int i = 0; i < n; i++) {
    uint32_t t0 = HAL_GetTick();
    while (!(USART6->ISR & USART_ISR_TXE)) if (HAL_GetTick() - t0 > 5u) return;
    USART6->TDR = (uint8_t)s[i];
  }
}
