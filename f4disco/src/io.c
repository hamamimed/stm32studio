/* io.c — F4DISCO : sorties et entrées numériques, ADC, PWM et servos sur les broches libres de la MB997 */
#include "f4.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#ifdef BOARD_F429
static GPIO_TypeDef *const PORT[8] = { GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF, GPIOG, GPIOH };
#define ADC_PINS "PA5 PC3"
#define PWM_PINS "PA5 PB4 PB7 PC8 PE5 PE6"
#else
static GPIO_TypeDef *const PORT[8] = { GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, 0, 0, GPIOH };
#define ADC_PINS "PA1 PA2 PA3 PB0 PB1 PC1 PC2 PC4 PC5"
#define PWM_PINS "PA1 PA2 PA3 PA15 PB0 PB1 PB4 PB5 PB7 PB8 PB14 PB15 PC6 PC8 PC9 PE5 PE6 PE9 PE11 PE13 PE14"
#endif
static const char PN[8] = "ABCDEFGH";
enum { M_NONE, M_OUT, M_IN, M_ADC, M_PWM };
static uint8_t mode[8][16];

/* "PD3" -> port, broche ; répond lui-même $ERR si la broche n'existe pas ou est occupée */
int io_pin(const char *s, int *pi, int *ni)
{
  if (!pin_parse(s, NULL, NULL, pi, ni)) { replyf("$ERR broche inconnue %s", s ? s : ""); return 0; }
  if (!pin_free(*pi, *ni)) { replyf("$ERR broche occupee P%c%d", PN[*pi], *ni); return 0; }
  return 1;
}
static void cfg(int pi, int ni, uint32_t m, uint32_t pull, uint32_t af)
{
  GPIO_InitTypeDef g = {0};
  g.Pin = (uint16_t)(1u << ni); g.Mode = m; g.Pull = pull; g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = af;
  HAL_GPIO_Init(PORT[pi], &g);
}

/* ---------- entrées surveillées ---------- */
#define NDIN 16
static struct { int8_t pi, ni; uint8_t st, raw; uint32_t t; } din[NDIN]; static int ndin;
static void din_forget(int pi, int ni)
{
  for (int k = 0; k < ndin; k++) if (din[k].pi == pi && din[k].ni == ni) { din[k] = din[--ndin]; return; }
}
static int rd(int pi, int ni) { return (PORT[pi]->IDR >> ni) & 1u; }
static void pwm_release(int pi, int ni);
static void set_mode(int pi, int ni, int m)
{
  if (mode[pi][ni] == M_IN && m != M_IN) din_forget(pi, ni);
  if (mode[pi][ni] == M_PWM && m != M_PWM) pwm_release(pi, ni);
  mode[pi][ni] = (uint8_t)m;
}

void io_dout(const char *p, const char *v)
{
  int pi, ni; if (!io_pin(p, &pi, &ni)) return;
  if (!v) { reply("$ERR DOUT : !DOUT Pxn 0|1|T"); return; }
  if (mode[pi][ni] != M_OUT) { set_mode(pi, ni, M_OUT); cfg(pi, ni, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, 0); }
  int on = (v[0] == 'T' || v[0] == 't') ? !((PORT[pi]->ODR >> ni) & 1u) : atoi(v) != 0;
  HAL_GPIO_WritePin(PORT[pi], (uint16_t)(1u << ni), on ? GPIO_PIN_SET : GPIO_PIN_RESET);
  replyf("$DOUT P%c%d %d", PN[pi], ni, on);
}
void io_din(const char *p, const char *pull)
{
  int pi, ni; if (!io_pin(p, &pi, &ni)) return;
  uint32_t pu = GPIO_NOPULL;
  if (pull && (pull[0] == 'U' || pull[0] == 'u')) pu = GPIO_PULLUP;
  else if (pull && (pull[0] == 'D' || pull[0] == 'd')) pu = GPIO_PULLDOWN;
  set_mode(pi, ni, M_IN); cfg(pi, ni, GPIO_MODE_INPUT, pu, 0);
  for (volatile int d = 0; d < 200; d++) {}                      /* la résistance de rappel agit */
  int v = rd(pi, ni);
  din_forget(pi, ni);
  if (ndin < NDIN) { din[ndin].pi = (int8_t)pi; din[ndin].ni = (int8_t)ni; din[ndin].st = din[ndin].raw = (uint8_t)v; din[ndin].t = 0; ndin++; }
  replyf("$DIN P%c%d %d", PN[pi], ni, v);
}
/* toutes les ms : anti-rebond 10 ms, chaque changement est signalé */
void io_poll_ms(uint32_t now)
{
  for (int k = 0; k < ndin; k++) {
    uint8_t r = (uint8_t)rd(din[k].pi, din[k].ni);
    if (r != din[k].raw) { din[k].raw = r; din[k].t = now; continue; }
    if (r != din[k].st && now - din[k].t >= 10u) { din[k].st = r; replyf("$DIN P%c%d %d", PN[din[k].pi], din[k].ni, r); }
  }
}

/* ---------- ADC1 ---------- */
static ADC_HandleTypeDef hadc;
static const struct { int8_t pi, ni, ch; } ADCP[] = {
  {0, 1, 1}, {0, 2, 2}, {0, 3, 3}, {1, 0, 8}, {1, 1, 9}, {2, 1, 11}, {2, 2, 12}, {2, 4, 14}, {2, 5, 15},
  {0, 5, 5}, {2, 3, 13} };                  /* (les broches occupées de chaque carte sont refusées avant) */
#define NADC (int)(sizeof ADCP / sizeof ADCP[0])
static uint16_t adc_per[NADC]; static uint32_t adc_t[NADC];
static int adc_ok;
static int adc_read(int k)
{
  if (!adc_ok) {
    __HAL_RCC_ADC1_CLK_ENABLE();
    hadc.Instance = ADC1;
    hadc.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4; hadc.Init.Resolution = ADC_RESOLUTION_12B;
    hadc.Init.ScanConvMode = DISABLE; hadc.Init.ContinuousConvMode = DISABLE; hadc.Init.DiscontinuousConvMode = DISABLE;
    hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE; hadc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc.Init.DataAlign = ADC_DATAALIGN_RIGHT; hadc.Init.NbrOfConversion = 1; hadc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    HAL_ADC_Init(&hadc); adc_ok = 1;
  }
  ADC_ChannelConfTypeDef c = {0};
  c.Channel = (uint32_t)ADCP[k].ch; c.Rank = 1; c.SamplingTime = ADC_SAMPLETIME_84CYCLES;
  HAL_ADC_ConfigChannel(&hadc, &c);
  uint32_t s = 0;
  for (int i = 0; i < 4; i++) { HAL_ADC_Start(&hadc); HAL_ADC_PollForConversion(&hadc, 2); s += HAL_ADC_GetValue(&hadc); }
  return (int)(s / 4u);
}
void io_adc(const char *p, const char *per)
{
  int pi, ni; if (!io_pin(p, &pi, &ni)) return;
  int k = 0; while (k < NADC && !(ADCP[k].pi == pi && ADCP[k].ni == ni)) k++;
  if (k == NADC) { replyf("$ERR P%c%d sans ADC (" ADC_PINS ")", PN[pi], ni); return; }
  if (mode[pi][ni] != M_ADC) { set_mode(pi, ni, M_ADC); cfg(pi, ni, GPIO_MODE_ANALOG, GPIO_NOPULL, 0); }
  if (per) { int ms = atoi(per); adc_per[k] = (uint16_t)(ms <= 0 ? 0 : ms < 10 ? 10 : ms > 60000 ? 60000 : ms); adc_t[k] = HAL_GetTick(); }
  replyf("$ADC P%c%d %d", PN[pi], ni, adc_read(k));
}
void io_adc_poll(uint32_t now)
{
  for (int k = 0; k < NADC; k++) if (adc_per[k] && now - adc_t[k] >= adc_per[k]) {
    adc_t[k] = now;
    replyf("$ADC P%c%d %d", PN[ADCP[k].pi], ADCP[k].ni, adc_read(k));
  }
}
void io_stop_streams(void) { memset(adc_per, 0, sizeof adc_per); }

/* ---------- PWM et servos (une fréquence par timer : les broches d'un même timer la partagent) ---------- */
static const struct { int8_t pi, ni; TIM_TypeDef *tim; uint8_t ch, af, apb2; } PW[] = {
  {0, 1, TIM2, 2, 1, 0}, {0, 2, TIM2, 3, 1, 0}, {0, 3, TIM2, 4, 1, 0}, {0, 15, TIM2, 1, 1, 0}, {0, 5, TIM2, 1, 1, 0},
  {1, 0, TIM3, 3, 2, 0}, {1, 1, TIM3, 4, 2, 0}, {1, 4, TIM3, 1, 2, 0}, {1, 5, TIM3, 2, 2, 0},
  {1, 7, TIM4, 2, 2, 0}, {1, 8, TIM4, 3, 2, 0}, {1, 14, TIM12, 1, 9, 0}, {1, 15, TIM12, 2, 9, 0},
  {2, 6, TIM8, 1, 3, 1}, {2, 8, TIM8, 3, 3, 1}, {2, 9, TIM8, 4, 3, 1},
  {4, 5, TIM9, 1, 3, 1}, {4, 6, TIM9, 2, 3, 1},
  {4, 9, TIM1, 1, 1, 1}, {4, 11, TIM1, 2, 1, 1}, {4, 13, TIM1, 3, 1, 1}, {4, 14, TIM1, 4, 1, 1} };
#define NPW (int)(sizeof PW / sizeof PW[0])
static float tim_hz[NPW];                    /* fréquence réglée, rangée sous la 1re broche de chaque timer */
static int pw_find(int pi, int ni) { for (int k = 0; k < NPW; k++) if (PW[k].pi == pi && PW[k].ni == ni) return k; return -1; }
static int tim_slot(TIM_TypeDef *t) { for (int k = 0; k < NPW; k++) if (PW[k].tim == t) return k; return 0; }
static void tim_clk(TIM_TypeDef *t)
{
  if (t == TIM1) __HAL_RCC_TIM1_CLK_ENABLE(); else if (t == TIM2) __HAL_RCC_TIM2_CLK_ENABLE(); else if (t == TIM3) __HAL_RCC_TIM3_CLK_ENABLE();
  else if (t == TIM4) __HAL_RCC_TIM4_CLK_ENABLE(); else if (t == TIM8) __HAL_RCC_TIM8_CLK_ENABLE(); else if (t == TIM9) __HAL_RCC_TIM9_CLK_ENABLE();
  else if (t == TIM12) __HAL_RCC_TIM12_CLK_ENABLE();
}
static volatile uint32_t *ccr(TIM_TypeDef *t, int ch) { return ch == 1 ? &t->CCR1 : ch == 2 ? &t->CCR2 : ch == 3 ? &t->CCR3 : &t->CCR4; }
/* règle le timer à f Hz (garde le réglage s'il est déjà bon) ; renvoie la fréquence obtenue */
static float tim_set(int k, float f)
{
  TIM_TypeDef *t = PW[k].tim; int s = tim_slot(t);
  uint32_t clk = PW[k].apb2 ? 168000000u : 84000000u;
  if (tim_hz[s] == f && (t->CR1 & TIM_CR1_CEN)) return f;
  tim_clk(t);
  uint32_t total = (uint32_t)((float)clk / f + .5f); if (total < 2) total = 2;
  uint32_t psc = (total - 1u) / 65536u, arr = total / (psc + 1u) - 1u;
  t->CR1 = 0; t->PSC = psc; t->ARR = arr; t->EGR = TIM_EGR_UG; t->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
  if (t == TIM1 || t == TIM8) t->BDTR |= TIM_BDTR_MOE;
  tim_hz[s] = f;
  return (float)clk / (float)((psc + 1u) * (arr + 1u));
}
static const char *TN(TIM_TypeDef *t) { return t == TIM1 ? "TIM1" : t == TIM2 ? "TIM2" : t == TIM3 ? "TIM3" : t == TIM4 ? "TIM4" : t == TIM8 ? "TIM8" : t == TIM9 ? "TIM9" : "TIM12"; }
/* une autre broche du même timer tourne déjà à une autre fréquence : refus (sinon son rapport cyclique serait faux) */
static int tim_busy(int k, float f)
{
  TIM_TypeDef *t = PW[k].tim; int s = tim_slot(t);
  if (tim_hz[s] == f || !(t->CR1 & TIM_CR1_CEN)) return 0;
  for (int j = 0; j < NPW; j++)
    if (j != k && PW[j].tim == t && mode[PW[j].pi][PW[j].ni] == M_PWM) {
      replyf("$ERR P%c%d : %s deja a %.6g Hz pour P%c%d (une frequence par timer)", PN[PW[k].pi], PW[k].ni, TN(t), (double)tim_hz[s], PN[PW[j].pi], PW[j].ni);
      return 1;
    }
  return 0;
}
static void ch_on(int k)
{
  TIM_TypeDef *t = PW[k].tim; int ch = PW[k].ch;
  volatile uint32_t *m = ch <= 2 ? &t->CCMR1 : &t->CCMR2; int sh = (ch & 1) ? 0 : 8;
  *m = (*m & ~(0xFFu << sh)) | ((6u << 4 | TIM_CCMR1_OC1PE) << sh);      /* PWM mode 1, préchargement */
  t->CCER |= 1u << (4 * (ch - 1));
}
static void pwm_release(int pi, int ni)
{
  int k = pw_find(pi, ni); if (k < 0) return;
  PW[k].tim->CCER &= ~(1u << (4 * (PW[k].ch - 1)));
  cfg(pi, ni, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, 0);
  HAL_GPIO_WritePin(PORT[pi], (uint16_t)(1u << ni), GPIO_PIN_RESET);
}
static int pw_pin(const char *p, int *pi, int *ni)
{
  if (!io_pin(p, pi, ni)) return -1;
  int k = pw_find(*pi, *ni);
  if (k < 0) replyf("$ERR P%c%d sans PWM (" PWM_PINS ")", PN[*pi], *ni);
  return k;
}
void io_pwm(const char *p, const char *fs, const char *ds)
{
  int pi, ni, k = pw_pin(p, &pi, &ni); if (k < 0) return;
  float f = fs ? strtof(fs, NULL) : 0, d = ds ? strtof(ds, NULL) : 50;
  if (f <= 0) { if (mode[pi][ni] == M_PWM) set_mode(pi, ni, M_OUT); replyf("$PWM P%c%d 0", PN[pi], ni); return; }
  if (f > 1000000) f = 1000000;
  if (f < 1) f = 1;
  if (d < 0) d = 0;
  if (d > 100) d = 100;
  if (tim_busy(k, f)) return;
  float real = tim_set(k, f);
  *ccr(PW[k].tim, PW[k].ch) = (uint32_t)(d / 100.f * (float)(PW[k].tim->ARR + 1u) + .5f);
  if (mode[pi][ni] != M_PWM) { set_mode(pi, ni, M_PWM); ch_on(k); cfg(pi, ni, GPIO_MODE_AF_PP, GPIO_NOPULL, PW[k].af); }
  replyf("$PWM P%c%d %.6g %.4g", PN[pi], ni, (double)real, (double)d);
}
/* servo de modélisme : 50 Hz, impulsion de 0,5 ms (0°) à 2,5 ms (180°) */
void io_servo(const char *p, const char *as)
{
  int pi, ni, k = pw_pin(p, &pi, &ni); if (k < 0) return;
  if (!as || as[0] == 'O' || as[0] == 'o') { if (mode[pi][ni] == M_PWM) set_mode(pi, ni, M_OUT); replyf("$SERVO P%c%d OFF", PN[pi], ni); return; }
  float a = strtof(as, NULL); if (a < 0) a = 0;
  if (a > 180) a = 180;
  if (tim_busy(k, 50.f)) return;
  tim_set(k, 50.f);
  float us = 500.f + a / 180.f * 2000.f;
  *ccr(PW[k].tim, PW[k].ch) = (uint32_t)(us / 20000.f * (float)(PW[k].tim->ARR + 1u) + .5f);
  if (mode[pi][ni] != M_PWM) { set_mode(pi, ni, M_PWM); ch_on(k); cfg(pi, ni, GPIO_MODE_AF_PP, GPIO_NOPULL, PW[k].af); }
  replyf("$SERVO P%c%d %.4g", PN[pi], ni, (double)a);
}
