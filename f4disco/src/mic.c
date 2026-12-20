/* mic.c — F4DISCO : niveau sonore du micro MEMS MP45DT02 (sortie PDM)
 * I2S2 maître en réception : horloge PB10 (1,024 MHz), données PC3 ; DMA1 flux 3 canal 0, circulaire.
 * Filtre CIC d'ordre 4 bit par bit (1,024 MHz -> 16 kHz, décimation 64) qui retire le bruit de quantification
 * du PDM (rejeté vers les hautes fréquences, il se replierait sinon dans la bande audio) ; passe-haut (≈ 5 Hz) ;
 * niveau = moyenne quadratique sur la période, en dB (approximatif : 94 dB = -26 dBFS, valeur du constructeur). */
#include "f4.h"
#include <math.h>
#include <stdlib.h>

#define N 2048                                /* mots de 16 bits : 32 ms */
static I2S_HandleTypeDef hi2s2; static DMA_HandleTypeDef hdma;
static uint16_t buf[N]; static uint32_t pos;
static int on; static uint16_t per; static uint32_t t_last;
static float dc, sq, l1, l2; static uint32_t nsq;
static uint32_t i1, i2, i3, i4, c1, c2, c3, c4; static int nb;
static float peak;

void DMA1_Stream3_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma); }

static void start(void)
{
  if (on) return;
  GPIO_InitTypeDef g = {0};
  __HAL_RCC_SPI2_CLK_ENABLE(); __HAL_RCC_DMA1_CLK_ENABLE();
  g.Pin = GPIO_PIN_10; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = GPIO_AF5_SPI2;
  HAL_GPIO_Init(GPIOB, &g);
  g.Pin = GPIO_PIN_3; HAL_GPIO_Init(GPIOC, &g);
  hi2s2.Instance = SPI2;
  hi2s2.Init.Mode = I2S_MODE_MASTER_RX; hi2s2.Init.Standard = I2S_STANDARD_LSB; hi2s2.Init.DataFormat = I2S_DATAFORMAT_16B;
  hi2s2.Init.MCLKOutput = I2S_MCLKOUTPUT_DISABLE; hi2s2.Init.AudioFreq = 32000;     /* 32 kHz x 32 bits = 1,024 MHz */
  hi2s2.Init.CPOL = I2S_CPOL_HIGH; hi2s2.Init.ClockSource = I2S_CLOCK_PLL; hi2s2.Init.FullDuplexMode = I2S_FULLDUPLEXMODE_DISABLE;
  HAL_I2S_Init(&hi2s2);
  hdma.Instance = DMA1_Stream3; hdma.Init.Channel = DMA_CHANNEL_0; hdma.Init.Direction = DMA_PERIPH_TO_MEMORY;
  hdma.Init.PeriphInc = DMA_PINC_DISABLE; hdma.Init.MemInc = DMA_MINC_ENABLE;
  hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; hdma.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
  hdma.Init.Mode = DMA_CIRCULAR; hdma.Init.Priority = DMA_PRIORITY_HIGH; hdma.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  HAL_DMA_Init(&hdma);
  __HAL_LINKDMA(&hi2s2, hdmarx, hdma);
  HAL_NVIC_SetPriority(DMA1_Stream3_IRQn, 7, 0); HAL_NVIC_EnableIRQ(DMA1_Stream3_IRQn);
  HAL_I2S_Receive_DMA(&hi2s2, buf, N);
  pos = 0; on = 1;
}
/* boucle principale : traite les mots arrivés depuis le dernier passage */
void mic_poll(uint32_t now)
{
  if (!on) return;
  uint32_t w = N - __HAL_DMA_GET_COUNTER(&hdma);
  while (pos != w) {
    uint32_t w16 = buf[pos]; pos = (pos + 1u) % N;
    for (int b = 15; b >= 0; b--) {           /* intégrateurs (arithmétique modulo 2^32, exacte pour un CIC) */
      i1 += ((w16 >> b) & 1u) ? 1u : (uint32_t)-1; i2 += i1; i3 += i2; i4 += i3;
    }
    if ((nb += 16) < 64) continue;
    nb = 0;                                   /* décimation par 64 : peignes */
    uint32_t d1 = i4 - c1; c1 = i4; uint32_t d2 = d1 - c2; c2 = d1; uint32_t d3 = d2 - c3; c3 = d2; uint32_t d4 = d3 - c4; c4 = d3;
    float x = (float)(int32_t)d4 * (1.f / 16777216.f);                             /* gain 64^4 = 2^24 : -1..+1 */
    l1 += (x - l1) * 0.7f; l2 += (l1 - l2) * 0.7f;                                 /* passe-bas ≈ 3 kHz (x2) */
    dc += (l2 - dc) * 0.04f;                                                        /* passe-haut ≈ 100 Hz */
    x = l2 - dc; sq += x * x; nsq++;
    if (fabsf(x) > peak) peak = fabsf(x);
  }
  if (per && now - t_last >= per) {
    t_last = now;
    float ms = nsq ? sq / (float)nsq : 0; sq = 0; nsq = 0; peak = 0;
    float dbfs = ms > 1e-6f ? 10.f * log10f(ms / 0.5f) : -120.f;   /* sinus pleine échelle = 0 dBFS */
    float db = dbfs + 120.f; if (db < 0) db = 0;
    replyf("$MIC %d", (int)(db + .5f));
  }
}
/* !MIC ms : niveau toutes les ms (20 au moins) ; !MIC 0 : arrêt */
void mic_cmd(const char *a)
{
  int ms = a ? atoi(a) : 100;
  if (ms <= 0) { per = 0; reply("$MIC OFF"); return; }
  start();
  per = (uint16_t)(ms < 20 ? 20 : ms > 60000 ? 60000 : ms); t_last = HAL_GetTick(); sq = 0; nsq = 0;
  replyf("$OK MIC %d", per);
}
void mic_stop(void) { per = 0; }
/* !MICRAW : diagnostic (proportion de 1 dans le flux PDM, quelques mots bruts, niveau en dBFS) */
void mic_raw(void)
{
  start(); HAL_Delay(50);
  uint32_t ones = 0, w = N - __HAL_DMA_GET_COUNTER(&hdma);
  for (int i = 0; i < 1024; i++) ones += (uint32_t)__builtin_popcount(buf[(w + N - 1024u + (uint32_t)i) % N]);
  uint32_t k = (w + N - 8u) % N;
  replyf("$MICRAW uns=%lu/16384 %04X %04X %04X %04X %04X %04X", (unsigned long)ones, buf[k], buf[(k+1)%N], buf[(k+2)%N], buf[(k+3)%N], buf[(k+4)%N], buf[(k+5)%N]);
}
