/* board429.c — F4DISCO sur la 32F429IDISCOVERY (STM32F429ZI, écran 2,4 pouces) : LED, bouton, broches
 * Remplace board.c quand on compile avec « make BOARD=F429 ». Étape 1 : $HELLO, LED, bouton. */
#include "f4.h"
#include <string.h>

static uint8_t btn_state, btn_raw; static uint32_t btn_t;

/* Étape 1 : aucune broche n'est encore proposée à !DOUT, !DIN, !ADC, !PWM, !SERVO (l'écran, la SDRAM et le
 * gyroscope occupent la plupart des broches ; la liste des broches libres viendra avec l'étape suivante). */
int pin_free(int port_idx, int pin_idx) { (void)port_idx; (void)pin_idx; return 0; }
int pin_parse(const char *s, GPIO_TypeDef **port, uint16_t *pin, int *pi, int *ni)
{
  static GPIO_TypeDef *const P[8] = { GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF, GPIOG, GPIOH };
  if (!s || (s[0] != 'P' && s[0] != 'p')) return 0;
  int p = (char)(s[1] & ~0x20) - 'A';
  if (p < 0 || p > 7) return 0;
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

void board_init(void)
{
  GPIO_InitTypeDef g = {0};
  __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE(); __HAL_RCC_GPIOH_CLK_ENABLE();
  /* PC4 à 1 : l'interrupteur 5 V de CN6 reste coupé (la F429 est un appareil USB, c'est la F746 qui fournit le 5 V) */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_SET);
  g.Pin = GPIO_PIN_4; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &g);
  /* LED : LD3 verte PG13, LD4 rouge PG14 */
  g.Pin = GPIO_PIN_13 | GPIO_PIN_14;
  HAL_GPIO_Init(GPIOG, &g);
  /* bouton bleu B1 = PA0 (résistance de rappel à la masse sur la carte) */
  g.Pin = GPIO_PIN_0; g.Mode = GPIO_MODE_INPUT;
  HAL_GPIO_Init(GPIOA, &g);
  btn_raw = btn_state = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
}

/* numéros du protocole : 0 vert, 2 rouge (comme sur la F4DISCOVERY) ; 1 orange et 3 bleu n'existent pas ici */
static uint16_t led_pin(int n) { return n == 0 ? GPIO_PIN_13 : n == 2 ? GPIO_PIN_14 : 0; }
int  led_exists(int n) { return led_pin(n) != 0; }
void led_set(int n, int on) { uint16_t p = led_pin(n); if (p) HAL_GPIO_WritePin(GPIOG, p, on ? GPIO_PIN_SET : GPIO_PIN_RESET); }
int  led_get(int n) { uint16_t p = led_pin(n); return p ? (int)((GPIOG->ODR & p) != 0) : 0; }
const char *acc_name(void) { return "aucun"; }
int btn_read(void) { return btn_state; }
/* anti-rebond 20 ms ; chaque changement est signalé à la F746 */
void btn_poll(uint32_t now)
{
  uint8_t r = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
  if (r != btn_raw) { btn_raw = r; btn_t = now; return; }
  if (r != btn_state && now - btn_t >= 20u) { btn_state = r; replyf("$BTN %d", r); }
}
