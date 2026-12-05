/* audio.c — STM32 Studio : 2 micros MEMS numériques (U20/U21) + sortie casque CN10
 * via le codec WM8994 (BSP STM32746G-Discovery), 16 kHz stéréo 16 bits.
 * - Entrée : niveau sonore (dB) et crête, calculés à chaque demi-tampon (8 ms)
 * - Sortie : synthétiseur de 4 voix sinusoïdales (blocs Son / Bip) */
#include "main.h"   /* stm32f7xx_hal.h */
#include "audio.h"
#include "stm32746g_discovery_audio.h"
#include <math.h>
#include <string.h>

#define AUD_FS     16000.0f
#define BLK        512u                 /* demi-mots par tampon (stéréo) */

static int16_t inbuf[BLK];
static int16_t outbuf[BLK];
static int16_t sine[256];
static volatile float mic_db, mic_peak;

typedef struct { uint32_t phase, inc; float amp, target; } voice_t;

#ifdef STUDIO_FW
/* capture vers le studio (firmware seulement) : 8 kHz mono, µ-law (G.711), trames 'A' de 128 octets */
#define CAPN 4096u
static uint8_t capb[CAPN];
static volatile uint32_t cap_h, cap_t;
static volatile uint8_t cap_on;
static volatile int32_t cap_gain = 4;
#endif
static voice_t voices[AUDIO_VOICES];

int audio_init(void)
{
  for (int i = 0; i < 256; i++) sine[i] = (int16_t)(32767.0f * sinf(6.2831853f * (float)i / 256.0f));
  memset(inbuf, 0, sizeof inbuf);
  memset(outbuf, 0, sizeof outbuf);
  if (BSP_AUDIO_IN_OUT_Init(INPUT_DEVICE_DIGITAL_MICROPHONE_2, OUTPUT_DEVICE_HEADPHONE,
                            DEFAULT_AUDIO_IN_FREQ, DEFAULT_AUDIO_IN_BIT_RESOLUTION,
                            DEFAULT_AUDIO_IN_CHANNEL_NBR) != AUDIO_OK) return -1;
  BSP_AUDIO_IN_Record((uint16_t *)inbuf, BLK);
  BSP_AUDIO_OUT_SetAudioFrameSlot(CODEC_AUDIOFRAME_SLOT_02);
  BSP_AUDIO_OUT_Play((uint16_t *)outbuf, BLK * 2u);
  BSP_AUDIO_OUT_SetVolume(80);
  return 0;
}

float audio_mic_db(void)   { return mic_db; }
float audio_mic_peak(void) { return mic_peak; }

void audio_voice(int v, float freq, float vol, int on)
{
  if (v < 0 || v >= AUDIO_VOICES) return;
  if (freq < 20.0f) freq = 20.0f;
  if (freq > 7900.0f) freq = 7900.0f;
  if (vol < 0) vol = 0;
  if (vol > 100) vol = 100;
  voices[v].inc = (uint32_t)(freq / AUD_FS * 4294967296.0f);
  voices[v].target = on ? vol * (8000.0f / 100.0f) : 0.0f;   /* 4 voix max sans saturer */
}

#ifdef STUDIO_FW
/* ---------- capture ---------- */
static uint8_t ulaw(int32_t x)
{
  int sign = 0, exp = 7;
  if (x < 0) { x = -x; sign = 0x80; }
  if (x > 32635) x = 32635;
  x += 0x84;
  for (int m = 0x4000; !(x & m) && exp > 0; m >>= 1) exp--;
  return (uint8_t)~(sign | (exp << 4) | ((x >> (exp + 3)) & 0x0F));
}

void audio_capture(int on, int gain)
{
  if (gain < 1) gain = 1;
  if (gain > 64) gain = 64;
  cap_gain = gain;
  cap_t = cap_h;
  cap_on = (uint8_t)(on != 0);
}
int audio_capture_on(void) { return cap_on; }

void audio_capture_poll(void)
{
  static uint8_t pkt[128];
  while (cap_on && ((cap_h + CAPN - cap_t) % CAPN) >= sizeof pkt && uart_tx_free() >= sizeof pkt + 8u) {
    for (uint32_t i = 0; i < sizeof pkt; i++) { pkt[i] = capb[cap_t]; cap_t = (cap_t + 1u) % CAPN; }
    uart_frame('A', pkt, sizeof pkt);
  }
}

static void capture_push(const int16_t *p, uint32_t n)
{
  /* 16 kHz stéréo -> 8 kHz mono : moyenne de 2 trames (4 échantillons) */
  for (uint32_t i = 0; i + 3 < n; i += 4) {
    int32_t v = ((int32_t)p[i] + p[i + 1] + p[i + 2] + p[i + 3]) / 4 * cap_gain;
    uint32_t nx = (cap_h + 1u) % CAPN;
    if (nx == cap_t) return;                 /* tampon plein : échantillons perdus */
    capb[cap_h] = ulaw(v);
    cap_h = nx;
  }
}
#endif

/* ---------- traitement par demi-tampon ---------- */
static void mic_process(const int16_t *p, uint32_t n)
{
  float acc = 0; int32_t pk = 0;
  for (uint32_t i = 0; i < n; i++) {
    int32_t s = p[i];
    acc += (float)s * (float)s;
    if (s < 0) s = -s;
    if (s > pk) pk = s;
  }
  float rms = sqrtf(acc / (float)n);
  float db = (rms > 1.0f) ? 20.0f * log10f(rms / 32768.0f) + 90.0f : 0.0f;
  if (db < 0) db = 0;
  mic_db = mic_db * 0.7f + db * 0.3f;          /* lissage ~25 ms */
  mic_peak = (float)pk;
#ifdef STUDIO_FW
  if (cap_on) capture_push(p, n);
#endif
}

static void synth(int16_t *p, uint32_t frames)
{
  for (uint32_t f = 0; f < frames; f++) {
    float s = 0;
    for (int v = 0; v < AUDIO_VOICES; v++) {
      voice_t *vc = &voices[v];
      vc->amp += (vc->target - vc->amp) * 0.01f;    /* rampe anti-clic */
      if (vc->amp < 0.5f && vc->target == 0.0f) { vc->amp = 0; continue; }
      vc->phase += vc->inc;
      s += vc->amp * (float)sine[vc->phase >> 24] * (1.0f / 32767.0f);
    }
    if (s > 32767.0f) s = 32767.0f;
    if (s < -32768.0f) s = -32768.0f;
    p[2 * f] = p[2 * f + 1] = (int16_t)s;
  }
}

void BSP_AUDIO_IN_HalfTransfer_CallBack(void)     { mic_process(inbuf, BLK / 2u); }
void BSP_AUDIO_IN_TransferComplete_CallBack(void) { mic_process(inbuf + BLK / 2u, BLK / 2u); }
void BSP_AUDIO_OUT_HalfTransfer_CallBack(void)    { synth(outbuf, BLK / 4u); }
void BSP_AUDIO_OUT_TransferComplete_CallBack(void){ synth(outbuf + BLK / 2u, BLK / 4u); }
void BSP_AUDIO_IN_Error_CallBack(void)  {}
void BSP_AUDIO_OUT_Error_CallBack(void) {}

/* ---------- interruptions DMA du SAI2 ---------- */
extern SAI_HandleTypeDef haudio_out_sai, haudio_in_sai;
void AUDIO_OUT_SAIx_DMAx_IRQHandler(void) { HAL_DMA_IRQHandler(haudio_out_sai.hdmatx); }
void AUDIO_IN_SAIx_DMAx_IRQHandler(void)  { HAL_DMA_IRQHandler(haudio_in_sai.hdmarx); }
