/* audio.c — STM32 Studio : 2 micros MEMS numériques (U20/U21) + sortie casque CN10
 * via le codec WM8994 (BSP STM32746G-Discovery), 48 kHz stéréo 16 bits (16 kHz si 48 kHz refusé).
 * - Entrée : niveau sonore (dB) et crête, calculés à chaque demi-tampon (~10 ms)
 * - Sortie : synthétiseur de 4 voix sinusoïdales (blocs Son / Bip)
 *           + flux PCM (lecteur MP3 / vidéo du firmware), rééchantillonné à la fréquence du codec */
#include "main.h"   /* stm32f7xx_hal.h */
#include "audio.h"
#include "stm32746g_discovery_audio.h"
#include <math.h>
#include <string.h>

#define BLK        2048u                /* demi-mots par tampon (stéréo) : 1024 trames */

static float AUD_FS = 48000.0f;
static int16_t inbuf[BLK];
static int16_t outbuf[BLK];
static int16_t sine[256];
static volatile float mic_db, mic_peak;

typedef struct { uint32_t phase, inc; float amp, target; } voice_t;
static voice_t voices[AUDIO_VOICES];

#ifdef STUDIO_FW
/* capture vers le studio (firmware seulement) : 8 kHz mono, µ-law (G.711), trames 'A' de 128 octets */
#define CAPN 4096u
static uint8_t capb[CAPN];
static volatile uint32_t cap_h, cap_t;
static volatile uint8_t cap_on;
static volatile int32_t cap_gain = 4;
static int32_t cap_acc, cap_n;

/* flux PCM stéréo à la fréquence du codec, rempli par la boucle principale, lu par l'interruption */
#define STRN 16384u                                   /* trames (≈ 340 ms à 48 kHz) */
#define strb ((int16_t *)0xC0150000u)                 /* 64 Ko en SDRAM */
static volatile uint32_t st_h, st_t;                  /* compteurs de trames (écriture / lecture) */
static volatile uint32_t st_played, st_under;
static volatile uint8_t st_on, st_pause, st_ext;
static volatile float st_vol = 0.7f;
static uint32_t rs_phase, rs_step;                    /* rééchantillonnage : position 16.16 */
static int16_t rs_prev[2];
#endif

int audio_rate(void) { return (int)AUD_FS; }

int audio_init(void)
{
  for (int i = 0; i < 256; i++) sine[i] = (int16_t)(32767.0f * sinf(6.2831853f * (float)i / 256.0f));
  memset(inbuf, 0, sizeof inbuf);
  memset(outbuf, 0, sizeof outbuf);
  if (BSP_AUDIO_IN_OUT_Init(INPUT_DEVICE_DIGITAL_MICROPHONE_2, OUTPUT_DEVICE_HEADPHONE,
                            AUDIO_FREQUENCY_48K, DEFAULT_AUDIO_IN_BIT_RESOLUTION,
                            DEFAULT_AUDIO_IN_CHANNEL_NBR) != AUDIO_OK) {
    AUD_FS = 16000.0f;                                /* repli : configuration d'origine de ST */
    if (BSP_AUDIO_IN_OUT_Init(INPUT_DEVICE_DIGITAL_MICROPHONE_2, OUTPUT_DEVICE_HEADPHONE,
                              DEFAULT_AUDIO_IN_FREQ, DEFAULT_AUDIO_IN_BIT_RESOLUTION,
                              DEFAULT_AUDIO_IN_CHANNEL_NBR) != AUDIO_OK) return -1;
  }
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
/* ---------- flux PCM (MP3, son des vidéos) ---------- */
void audio_stream_begin(int rate)
{
  st_on = 0; st_pause = 0;
  st_t = st_h;
  st_played = 0;
  rs_phase = 0; rs_prev[0] = rs_prev[1] = 0;
  rs_step = (uint32_t)((float)rate / AUD_FS * 65536.0f);   /* trames source par trame de sortie */
  st_on = 1;
}
void audio_stream_end(void) { st_on = 0; st_pause = 0; st_t = st_h; }
void audio_stream_pause(int p) { st_pause = (uint8_t)(p != 0); }
void audio_stream_volume(float v) { st_vol = v < 0 ? 0 : v > 100 ? 1.0f : v / 100.0f; }
uint32_t audio_stream_free(void) { return STRN - 1u - (st_h - st_t); }      /* en trames de sortie */
uint32_t audio_stream_buffered(void) { return st_h - st_t; }
uint32_t audio_stream_played(void) { return st_played; }
uint32_t audio_underruns(void) { return st_under; }
int audio_stream_active(void) { return st_on; }
void audio_stream_route(int ext) { st_ext = (uint8_t)(ext != 0); }
int audio_stream_route_rate(void) { return AUD_FS > 32000.0f ? (int)AUD_FS / 2 : (int)AUD_FS; }
/* flux vers la F4 : mono (G + D) / 2, volume du lecteur, décimation par 2 avec le filtre [1 2 1] / 4 (48 -> 24 kHz) */
static int32_t pl_prev;
static int32_t st_mono(uint32_t i) { uint32_t k = i % STRN; return ((int32_t)strb[2 * k] + strb[2 * k + 1]) / 2; }
uint32_t audio_stream_pull(int16_t *d, uint32_t max)
{
  if (!st_on || st_pause || !st_ext) return 0;
  uint32_t D = AUD_FS > 32000.0f ? 2u : 1u, n = 0;
  while (n < max && st_h - st_t >= D) {
    int32_t y;
    if (D == 2u) { int32_t x0 = st_mono(st_t), x1 = st_mono(st_t + 1u); y = (pl_prev + 2 * x0 + x1) / 4; pl_prev = x1; }
    else y = st_mono(st_t);
    float v = (float)y * st_vol;
    d[n++] = (int16_t)(v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v);
    st_t += D; st_played += D;
  }
  return n;
}
uint32_t audio_stream_pull2(int16_t *d, uint32_t max)
{
  if (!st_on || st_pause || !st_ext) return 0;
  uint32_t n = 0;
  while (n < max && st_h != st_t) {
    uint32_t k = st_t % STRN;
    for (int c = 0; c < 2; c++) {
      float v = (float)strb[2 * k + c] * st_vol;
      d[2 * n + c] = (int16_t)(v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v);
    }
    n++; st_t++; st_played++;
  }
  return n;
}

/* ajoute n trames source (mono ou stéréo) ; renvoie le nombre de trames source consommées */
uint32_t audio_stream_write(const int16_t *src, uint32_t n, int ch)
{
  uint32_t used;
  while (audio_stream_free() > 0) {
    uint32_t idx = rs_phase >> 16;                     /* trame source à droite de la position */
    if (idx >= n) break;
    uint32_t fr = rs_phase & 0xFFFFu;
    int16_t aL = idx ? src[(idx - 1) * ch] : rs_prev[0];
    int16_t aR = idx ? src[(idx - 1) * ch + (ch > 1)] : rs_prev[1];
    int16_t bL = src[idx * ch], bR = src[idx * ch + (ch > 1)];
    int32_t L = aL + (int32_t)(((int64_t)(bL - aL) * fr) >> 16);
    int32_t R = aR + (int32_t)(((int64_t)(bR - aR) * fr) >> 16);
    uint32_t h = st_h % STRN;
    strb[2 * h] = (int16_t)L; strb[2 * h + 1] = (int16_t)R;
    st_h++;
    rs_phase += rs_step;
  }
  used = rs_phase >> 16;
  if (used > n) used = n;
  if (used) { rs_prev[0] = src[(used - 1) * ch]; rs_prev[1] = src[(used - 1) * ch + (ch > 1)]; }
  rs_phase -= used << 16;
  return used;
}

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

#define RECB ((int16_t *)0xC06A0000u)        /* 128 Ko = 8 s de marge en SDRAM */
#define RECN 65536u
static volatile uint32_t rec_h, rec_t;
static volatile uint8_t rec_on;
void audio_rec(int on) { rec_t = rec_h; rec_on = (uint8_t)(on != 0); }
uint32_t audio_rec_read(int16_t *d, uint32_t max)
{
  uint32_t n = 0;
  while (n < max && rec_t != rec_h) { d[n++] = RECB[rec_t]; rec_t = (rec_t + 1u) % RECN; }
  return n;
}

static void capture_push(const int16_t *p, uint32_t n)
{
  /* fréquence du codec -> 8 kHz mono : moyenne de (FS / 8000) trames stéréo */
  int32_t div = (int32_t)(AUD_FS / 8000.0f);
  for (uint32_t i = 0; i + 1 < n; i += 2) {
    cap_acc += (int32_t)p[i] + p[i + 1];
    if (++cap_n < div) continue;
    int32_t v = cap_acc / (2 * div) * cap_gain;
    cap_acc = 0; cap_n = 0;
    if (rec_on) {                              /* dictaphone : PCM 16 bits 8 kHz */
      int32_t r = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
      uint32_t rn = (rec_h + 1u) % RECN;
      if (rn != rec_t) { RECB[rec_h] = (int16_t)r; rec_h = rn; }
    }
    if (!cap_on) continue;
    uint32_t nx = (cap_h + 1u) % CAPN;
    if (nx == cap_t) continue;                 /* tampon plein : échantillon perdu */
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
  mic_db = mic_db * 0.7f + db * 0.3f;          /* lissage */
  mic_peak = (float)pk;
#ifdef STUDIO_FW
  if (cap_on || rec_on) capture_push(p, n);
#endif
}

static void synth(int16_t *p, uint32_t frames)
{
  for (uint32_t f = 0; f < frames; f++) {
    float s = 0, sl, sr;
    for (int v = 0; v < AUDIO_VOICES; v++) {
      voice_t *vc = &voices[v];
      vc->amp += (vc->target - vc->amp) * 0.003f;    /* rampe anti-clic */
      if (vc->amp < 0.5f && vc->target == 0.0f) { vc->amp = 0; continue; }
      vc->phase += vc->inc;
      s += vc->amp * (float)sine[vc->phase >> 24] * (1.0f / 32767.0f);
    }
    sl = sr = s;
#ifdef STUDIO_FW
    if (st_on && (st_pause || st_ext)) {
      /* en pause : rien ne sort, l'horloge s'arrête ; flux vers la F4 : f4link le lit et fait avancer l'horloge */
    } else if (st_on && st_t != st_h) {              /* flux MP3 / vidéo */
      uint32_t t = st_t % STRN;
      sl += (float)strb[2 * t] * st_vol;
      sr += (float)strb[2 * t + 1] * st_vol;
      st_t++; st_played++;
    } else if (st_on) {
      st_under++;                                    /* manque : le son a « sauté » */
      st_played++;                                   /* l'horloge avance même en cas de manque */
    }
#endif
    if (sl > 32767.0f) sl = 32767.0f;
    if (sl < -32768.0f) sl = -32768.0f;
    if (sr > 32767.0f) sr = 32767.0f;
    if (sr < -32768.0f) sr = -32768.0f;
    p[2 * f] = (int16_t)sl; p[2 * f + 1] = (int16_t)sr;
  }
}

void BSP_AUDIO_IN_HalfTransfer_CallBack(void)     { mic_process(inbuf, BLK / 2u); }
void BSP_AUDIO_IN_TransferComplete_CallBack(void) { mic_process(inbuf + BLK / 2u, BLK / 2u); }
void media_kick(void);                                  /* media.c : relance le décodage MP3 (interruption basse priorité) */
void BSP_AUDIO_OUT_HalfTransfer_CallBack(void)    { synth(outbuf, BLK / 4u); media_kick(); }
void BSP_AUDIO_OUT_TransferComplete_CallBack(void){ synth(outbuf + BLK / 2u, BLK / 4u); media_kick(); }
void BSP_AUDIO_IN_Error_CallBack(void)  {}
void BSP_AUDIO_OUT_Error_CallBack(void) {}

/* ---------- interruptions DMA du SAI2 ---------- */
extern SAI_HandleTypeDef haudio_out_sai, haudio_in_sai;
void AUDIO_OUT_SAIx_DMAx_IRQHandler(void) { HAL_DMA_IRQHandler(haudio_out_sai.hdmatx); }
void AUDIO_IN_SAIx_DMAx_IRQHandler(void)  { HAL_DMA_IRQHandler(haudio_in_sai.hdmarx); }
