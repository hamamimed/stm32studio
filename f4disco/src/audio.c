/* audio.c — F4DISCO : sortie casque (CS43L22 : I2C1 PB6/PB9, I2S3 PA4/PC7/PC10/PC12, reset PD4)
 * Sortie fixe 48 kHz stéréo 16 bits par DMA1 flux 5 canal 0 (circulaire), remplie sous interruption :
 *   - bips : !TONE fréquence durée_ms volume ;
 *   - flux PCM 16 bits mono ou stéréo envoyé par la F746 : !PCM débit [voies], puis blocs « !PCMD n » + n octets,
 *     rééchantillonnés à 48 kHz (à 48 kHz : recopiés tels quels). */
#include "f4.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

#define FS 48000
#define HALF 256                              /* trames stéréo par moitié de tampon (5,3 ms) */
#define PCMN 32768                            /* échantillons PCM en attente, en CCM (64 Ko : 0,34 s en stéréo 48 kHz) */
static I2C_HandleTypeDef hi2c1; static I2S_HandleTypeDef hi2s3; static DMA_HandleTypeDef hdma;
static int16_t out[HALF * 4];
static int ready; static const char *chip = "aucun";
static int16_t sine[256];
/* bip */
static volatile uint32_t ph, step, left; static volatile int amp;
/* PCM */
static int16_t pcm[PCMN] __attribute__((section(".ccmram")));   /* lu par le processeur seulement (pas par le DMA) */
static volatile uint32_t ph_w, ph_r; static volatile uint32_t pstep, pfrac;
static volatile int pcm_on, pcm_play, pch = 1; static uint32_t under; static int half;

void DMA1_Stream5_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma); }

static int wr(uint8_t r, uint8_t v) { uint8_t b[2] = { r, v }; return HAL_I2C_Master_Transmit(&hi2c1, 0x94, b, 2, 10) == HAL_OK; }
static int rdr(uint8_t r) { uint8_t v = 0; if (HAL_I2C_Master_Transmit(&hi2c1, 0x94, &r, 1, 10) != HAL_OK) return -1; if (HAL_I2C_Master_Receive(&hi2c1, 0x94, &v, 1, 10) != HAL_OK) return -1; return v; }
static uint32_t pcm_count(void) { return (ph_w - ph_r) % PCMN; }

static void fill(int16_t *d)
{
  for (int i = 0; i < HALF; i++) {
    int32_t s = 0, sl, sr;
    if (left) { s += (sine[(ph >> 24) & 255] * amp) >> 7; ph += step; left--; }
    sl = sr = s;
    if (pcm_on) {
      uint32_t c = (uint32_t)pch;
      if (!pcm_play && pcm_count() > PCMN / 4) pcm_play = 1;        /* on attend un peu de réserve */
      if (pcm_play) {
        if (pcm_count() >= 2u * c) {                                  /* trame courante et suivante */
          int32_t f = (int32_t)(pfrac >> 1);
          int16_t a = pcm[ph_r], b = pcm[(ph_r + c) % PCMN];
          int32_t l = a + (((int32_t)(b - a) * f) >> 15), r = l;       /* interpolation linéaire */
          if (c == 2u) { int16_t a2 = pcm[(ph_r + 1u) % PCMN], b2 = pcm[(ph_r + 3u) % PCMN]; r = a2 + (((int32_t)(b2 - a2) * f) >> 15); }
          sl += l; sr += r;
          pfrac += pstep;
          while (pfrac >= 65536u) { pfrac -= 65536u; ph_r = (ph_r + c) % PCMN; }
        } else { pcm_play = 0; under++; }
      }
    }
    if (sl > 32767) sl = 32767;
    if (sl < -32768) sl = -32768;
    if (sr > 32767) sr = 32767;
    if (sr < -32768) sr = -32768;
    d[2 * i] = (int16_t)sl; d[2 * i + 1] = (int16_t)sr;
  }
}
void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *h) { if (h == &hi2s3) fill(out); }
void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *h) { if (h == &hi2s3) fill(out + HALF * 2); }

static void volume(int pc)
{
  int c = pc * 255 / 100;
  uint8_t v = (uint8_t)(c > 0xE6 ? c - 0xE7 : c + 0x19);
  wr(0x20, v); wr(0x21, v);
}

void audio_init(void)
{
  GPIO_InitTypeDef g = {0};
  for (int i = 0; i < 256; i++) sine[i] = (int16_t)(32000.f * sinf((float)i * 6.2831853f / 256.f));
  __HAL_RCC_GPIOD_CLK_ENABLE();
  g.Pin = GPIO_PIN_4; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &g);
  HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_RESET);
  /* I2C1 */
  __HAL_RCC_I2C1_CLK_ENABLE();
  g.Pin = GPIO_PIN_6 | GPIO_PIN_9; g.Mode = GPIO_MODE_AF_OD; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_MEDIUM; g.Alternate = GPIO_AF4_I2C1;
  HAL_GPIO_Init(GPIOB, &g);
  hi2c1.Instance = I2C1; hi2c1.Init.ClockSpeed = 100000; hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT; hi2c1.Init.OwnAddress1 = 0x33;
  HAL_I2C_Init(&hi2c1);
  /* I2S3 : MCLK, horloge, mot, données */
  __HAL_RCC_SPI3_CLK_ENABLE(); __HAL_RCC_DMA1_CLK_ENABLE();
  g.Mode = GPIO_MODE_AF_PP; g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = GPIO_AF6_SPI3;
  g.Pin = GPIO_PIN_4; HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_7 | GPIO_PIN_10 | GPIO_PIN_12; HAL_GPIO_Init(GPIOC, &g);
  hi2s3.Instance = SPI3;
  hi2s3.Init.Mode = I2S_MODE_MASTER_TX; hi2s3.Init.Standard = I2S_STANDARD_PHILIPS; hi2s3.Init.DataFormat = I2S_DATAFORMAT_16B;
  hi2s3.Init.MCLKOutput = I2S_MCLKOUTPUT_ENABLE; hi2s3.Init.AudioFreq = FS; hi2s3.Init.CPOL = I2S_CPOL_LOW;
  hi2s3.Init.ClockSource = I2S_CLOCK_PLL; hi2s3.Init.FullDuplexMode = I2S_FULLDUPLEXMODE_DISABLE;
  HAL_I2S_Init(&hi2s3);
  hdma.Instance = DMA1_Stream5; hdma.Init.Channel = DMA_CHANNEL_0; hdma.Init.Direction = DMA_MEMORY_TO_PERIPH;
  hdma.Init.PeriphInc = DMA_PINC_DISABLE; hdma.Init.MemInc = DMA_MINC_ENABLE;
  hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; hdma.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
  hdma.Init.Mode = DMA_CIRCULAR; hdma.Init.Priority = DMA_PRIORITY_HIGH; hdma.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  HAL_DMA_Init(&hdma);
  __HAL_LINKDMA(&hi2s3, hdmatx, hdma);
  HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 6, 0); HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
  memset(out, 0, sizeof out);
  HAL_I2S_Transmit_DMA(&hi2s3, (uint16_t *)out, HALF * 4);           /* MCLK présente avant la mise en marche */
  /* CS43L22 */
  HAL_Delay(2); HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_SET); HAL_Delay(5);
  int id = rdr(0x01);
  if (id < 0 || (id & 0xF8) != 0xE0) { chip = "aucun"; return; }
  chip = "CS43L22";
  wr(0x02, 0x01);                                                       /* arrêt */
  wr(0x00, 0x99); wr(0x47, 0x80); { int v = rdr(0x32); wr(0x32, (uint8_t)(v | 0x80)); wr(0x32, (uint8_t)(v & 0x7F)); } wr(0x00, 0x00);
  wr(0x04, 0xAF);                                                       /* casque marche, haut-parleur arrêt */
  wr(0x05, 0x81);                                                       /* horloge automatique */
  wr(0x06, 0x04);                                                       /* esclave, I2S, 16 bits */
  wr(0x0A, 0x00); wr(0x0E, 0x04); wr(0x27, 0x00); wr(0x1F, 0x0F); wr(0x1A, 0x0A); wr(0x1B, 0x0A);
  volume(75);
  wr(0x22, 0x00); wr(0x23, 0x00);
  wr(0x02, 0x9E);                                                       /* marche */
  ready = 1;
}
const char *audio_name(void) { return chip; }

/* !TONE f ms vol : bip sinusoïdal (vol 0..100) */
void audio_tone(const char *fs, const char *ms, const char *vs)
{
  if (!ready) { reply("$ERR TONE : pas de CS43L22"); return; }
  float f = fs ? strtof(fs, NULL) : 440; int d = ms ? atoi(ms) : 200, v = vs ? atoi(vs) : 50;
  if (f < 20) f = 20;
  if (f > 20000) f = 20000;
  if (d < 0) d = 0;
  if (d > 60000) d = 60000;
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  __disable_irq();
  step = (uint32_t)(f / FS * 4294967296.f); amp = v * 128 / 100; left = (uint32_t)d * (FS / 1000u);
  __enable_irq();
  replyf("$TONE %.6g %d %d", (double)f, d, v);
}
/* !VOL n : volume du casque (0..100) */
void audio_volume(const char *vs) { int v = vs ? atoi(vs) : 75; if (v < 0) v = 0; if (v > 100) v = 100; if (ready) volume(v); replyf("$VOL %d", v); }

/* !PCM débit [voies] : début (8000..48000 Hz, 1 = mono, 2 = stéréo entrelacé G D) ; !PCM 0 : fin */
void audio_pcm(const char *rs, const char *cs)
{
  int r = rs ? atoi(rs) : 0, ch = cs && atoi(cs) == 2 ? 2 : 1;
  if (r <= 0) { pcm_on = 0; pcm_play = 0; replyf("$PCM 0 sous-alim %lu", (unsigned long)under); return; }
  if (!ready) { reply("$ERR PCM : pas de CS43L22"); return; }
  if (r < 8000) r = 8000;
  if (r > 48000) r = 48000;
  __disable_irq();
  pcm_on = 0; pcm_play = 0; ph_w = ph_r = 0; pfrac = 0; under = 0; half = 0; pch = ch;
  pstep = (uint32_t)((float)r / FS * 65536.f + .5f);                     /* pas en 1/65536 d'échantillon */
  pcm_on = 1;
  __enable_irq();
  replyf("$PCM %d %lu %d", r, (unsigned long)(audio_pcm_free()), ch);
}
uint32_t audio_pcm_free(void) { return (PCMN - 1u - pcm_count()) * 2u; }
/* octets reçus d'un bloc !PCMD (16 bits signés, petit-boutiste) */
void audio_pcm_byte(uint8_t b)
{
  static uint8_t lo;
  if (!half) { lo = b; half = 1; return; }
  half = 0;
  if (!pcm_on || pcm_count() >= PCMN - 1u) return;                    /* plein : l'émetteur aurait dû attendre */
  pcm[ph_w] = (int16_t)(lo | (b << 8)); ph_w = (ph_w + 1u) % PCMN;
}
void audio_stop(void) { left = 0; pcm_on = 0; pcm_play = 0; }
