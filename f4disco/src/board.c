/* board.c — F4DISCO : LED, bouton, accéléromètre (détection), table des broches libres de la carte MB997 */
#include "f4.h"
#include <string.h>

static SPI_HandleTypeDef hspi1;
static const char *acc = "aucun";
static uint8_t btn_state, btn_raw; static uint32_t btn_t;

/* Broches occupées sur la STM32F4DISCOVERY (MB997, schéma de l'UM1472) — refusées par !DOUT, !DIN, !ADC, !PWM, !SERVO :
 *   USB OTG FS (CN5) : PA9 VBUS, PA10 ID, PA11 D-, PA12 D+, PC0 commande du 5 V, PD5 surintensité
 *   ST-Link (SWD) : PA13 SWDIO, PA14 SWCLK, PB3 SWO
 *   CS43L22 (audio) : PB6 SCL, PB9 SDA (I2C1), PA4 WS, PC7 MCK, PC10 SCK, PC12 SD (I2S3), PD4 RESET
 *   LIS3DSH / LIS302DL : PA5 SCK, PA6 MISO, PA7 MOSI (SPI1), PE3 CS, PE0 INT1, PE1 INT2
 *   micro MP45DT02 : PB10 CLK, PC3 DOUT
 *   LED PD12..PD15, bouton PA0, BOOT1 PB2, quartz PH0 PH1 (8 MHz), PC14 PC15 (32 kHz) */
static const uint16_t BUSY[8] = {
  /* A */ (1u << 0) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 12) | (1u << 13) | (1u << 14),
  /* B */ (1u << 2) | (1u << 3) | (1u << 6) | (1u << 9) | (1u << 10),
  /* C */ (1u << 0) | (1u << 3) | (1u << 7) | (1u << 10) | (1u << 12) | (1u << 14) | (1u << 15),
  /* D */ (1u << 4) | (1u << 5) | (1u << 12) | (1u << 13) | (1u << 14) | (1u << 15),
  /* E */ (1u << 0) | (1u << 1) | (1u << 3),
  /* F */ 0xFFFFu, /* G */ 0xFFFFu,          /* pas sortis sur le boîtier LQFP100 */
  /* H */ 0xFFFFu
};
int pin_free(int port_idx, int pin_idx)
{
  if (port_idx < 0 || port_idx > 7 || pin_idx < 0 || pin_idx > 15) return 0;
  return !(BUSY[port_idx] & (1u << pin_idx));
}
/* "PD12" -> GPIOD, GPIO_PIN_12 ; renvoie 0 si la broche n'existe pas */
int pin_parse(const char *s, GPIO_TypeDef **port, uint16_t *pin, int *pi, int *ni)
{
  static GPIO_TypeDef *const P[8] = { GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, 0, 0, GPIOH };
  if (!s || (s[0] != 'P' && s[0] != 'p')) return 0;
  char c = (char)(s[1] & ~0x20); int p = c - 'A';
  if (p < 0 || p > 7 || !P[p]) return 0;
  if (s[2] < '0' || s[2] > '9') return 0;
  int n = s[2] - '0';
  if (s[3] >= '0' && s[3] <= '9') n = n * 10 + (s[3] - '0');
  if (n > 15) return 0;
  if (port) *port = P[p];
  if (pin) *pin = (uint16_t)(1u << n);
  if (pi) *pi = p;
  if (ni) *ni = n;
  return 1;
}

uint8_t acc_rd(uint8_t reg)
{
  uint8_t tx[2] = { (uint8_t)(0x80u | reg), 0 }, rx[2] = {0};
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(&hspi1, tx, rx, 2, 10);
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_SET);
  return rx[1];
}
void acc_wr(uint8_t reg, uint8_t v)
{
  uint8_t tx[2] = { reg, v };
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_RESET);
  HAL_SPI_Transmit(&hspi1, tx, 2, 10);
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_SET);
}

void board_init(void)
{
  GPIO_InitTypeDef g = {0};
  __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE(); __HAL_RCC_GPIOE_CLK_ENABLE(); __HAL_RCC_GPIOH_CLK_ENABLE();
  /* PC0 à 1 : l'interrupteur STMPS2141 de CN5 reste coupé (la F4 est un appareil USB, elle ne fournit pas le 5 V) */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0, GPIO_PIN_SET);
  g.Pin = GPIO_PIN_0; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &g);
  /* LED */
  g.Pin = GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
  HAL_GPIO_Init(GPIOD, &g);
  /* bouton bleu PA0 (résistance de rappel à la masse sur la carte) */
  g.Pin = GPIO_PIN_0; g.Mode = GPIO_MODE_INPUT;
  HAL_GPIO_Init(GPIOA, &g);
  btn_raw = btn_state = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
  /* accéléromètre : SPI1 (PA5 PA6 PA7), CS = PE3 ; WHO_AM_I (0x0F) : 0x3F LIS3DSH, 0x3B LIS302DL */
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_SET);
  g.Pin = GPIO_PIN_3; g.Mode = GPIO_MODE_OUTPUT_PP; g.Speed = GPIO_SPEED_FREQ_MEDIUM;
  HAL_GPIO_Init(GPIOE, &g);
  __HAL_RCC_SPI1_CLK_ENABLE();
  g.Pin = GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7; g.Mode = GPIO_MODE_AF_PP; g.Alternate = GPIO_AF5_SPI1;
  HAL_GPIO_Init(GPIOA, &g);
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER; hspi1.Init.Direction = SPI_DIRECTION_2LINES; hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_HIGH; hspi1.Init.CLKPhase = SPI_PHASE_2EDGE; hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;      /* 84 MHz / 32 = 2,6 MHz */
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB; hspi1.Init.TIMode = SPI_TIMODE_DISABLE; hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  HAL_SPI_Init(&hspi1);
  HAL_Delay(5);
  uint8_t w = acc_rd(0x0F);
  acc = w == 0x3F ? "LIS3DSH" : w == 0x3B ? "LIS302DL" : "aucun";
}

static uint16_t const LEDPIN[4] = { GPIO_PIN_12, GPIO_PIN_13, GPIO_PIN_14, GPIO_PIN_15 };
void led_set(int n, int on) { if (n >= 0 && n < 4) HAL_GPIO_WritePin(GPIOD, LEDPIN[n], on ? GPIO_PIN_SET : GPIO_PIN_RESET); }
int  led_exists(int n) { return n >= 0 && n < 4; }
int  led_get(int n) { return (n >= 0 && n < 4) ? (int)((GPIOD->ODR & LEDPIN[n]) != 0) : 0; }
const char *acc_name(void) { return acc; }
int btn_read(void) { return btn_state; }
/* anti-rebond 20 ms ; chaque changement est signalé à la F746 */
void btn_poll(uint32_t now)
{
  uint8_t r = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
  if (r != btn_raw) { btn_raw = r; btn_t = now; return; }
  if (r != btn_state && now - btn_t >= 20u) { btn_state = r; replyf("$BTN %d", r); }
}
