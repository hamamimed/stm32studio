/* media.c — STM32 Studio : lecture MP3 (son) et vidéo .svid (écran + son) depuis la microSD ou la flash QSPI
 *
 * MP3 : décodé par minimp3 (domaine public), son sur la prise casque CN10.
 * Vidéo : format .svid produit par le studio à partir d'un MP4 (le STM32F746 ne peut pas décoder
 *   le H.264). Images JPEG (décodées par TJpgDec) + son PCM 16 bits, entrelacés :
 *   en-tête 32 octets : "SVID" u16 version=1, u16 largeur, u16 hauteur, u16 ips*100, u32 nb images,
 *                       u32 fréquence audio (0 = muet), u16 voies, u16 réservé, u32 réservé x2
 *   puis des blocs : u8 type ('A' son, 'V' image), 3 octets réservés, u32 longueur, données
 *   (longueur arrondie au multiple de 4). Le son est placé ~0,5 s en avance sur les images.
 * Pendant une vidéo, LVGL est suspendu : l'image est écrite directement dans 2 tampons d'écran
 * (SDRAM 0xC0200000 / 0xC0240000). Un appui sur l'écran arrête la vidéo. */
#include "main.h"
#include "ff.h"
#include "tjpgd.h"
#include "stm32746g_discovery_ts.h"
#include <string.h>
#include <stdio.h>

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "minimp3_s.h"                     /* minimp3, zone de travail statique (pas sur la pile) */

#define LCD_W 480
#define LCD_H 272
#define MBUF_N (256u * 1024u)              /* ≈ 16 s de MP3 à 128 kbit/s d'avance */
#define JBUF_N (512u * 1024u)
#ifndef MEDIA_HOST
#define VFB0  0xC0200000u                  /* deux tampons d'écran vidéo (SDRAM) */
#define VFB1  0xC0240000u
#define FBP(a) ((uint16_t *)(a))
#define MBUF  ((uint8_t *)0xC0160000u)     /* 256 Ko : données MP3 (SDRAM, jusqu'à 0xC01A0000) */
#define JBUF  ((uint8_t *)0xC0280000u)     /* 512 Ko : une image JPEG (SDRAM) */
#endif

enum { MD_NONE, MD_MP3, MD_VID };
static int mode, loop_;
static FIL mf;
static char cur[200];

/* ---- MP3 ---- */
static mp3dec_t dec;
static volatile uint32_t mpos, mlen;

/* Le décodage MP3 tourne dans une interruption de basse priorité (SPDIF_RX, inutilisée), déclenchée par le
 * son et par la boucle : il passe avant l'interface (LVGL), l'OBD, l'USB… et le son ne saute plus quand la
 * boucle principale est occupée. La boucle ne fait plus que remplir MBUF depuis le fichier ou la radio. */
#ifndef MEDIA_HOST
#define DEC_IRQn SPDIF_RX_IRQn
#define DEC_LOCK()   NVIC_DisableIRQ(DEC_IRQn)
#define DEC_UNLOCK() NVIC_EnableIRQ(DEC_IRQn)
#else
#define DEC_LOCK()
#define DEC_UNLOCK()
#endif
static void mp3_decode(void);
static void dec_irq_on(void)
{
#ifndef MEDIA_HOST
  HAL_NVIC_SetPriority(DEC_IRQn, 15, 0);                     /* la plus basse : son (14), USB, réseau passent avant */
  NVIC_EnableIRQ(DEC_IRQn);
#endif
}
static int meof, mstarted, mhz;
static int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
static uint32_t pcm_n, pcm_pos; static int pcm_ch;
static uint32_t data_start, fsize;          /* début des trames (après l'étiquette ID3v2), taille du fichier */
static float dur, t_base;                   /* durée totale (s), position du dernier saut (s) */
static int dur_known, paused, ends;
static uint8_t toc[100]; static int has_toc;
static int src;                              /* 0 = fichier MP3, 1 = fichier WAV, 2 = flux réseau MP3 (radio) */
static uint32_t wav_rate, wav_ch, wav_end;   /* WAV : fréquence, canaux, fin des données */
uint32_t radio_read(uint8_t *dst, uint32_t max);
int  radio_eof(void);
void radio_stop(void);  /* table de saut d'un en-tête Xing (MP3 à débit variable) */

/* ---- vidéo ---- */
static uint16_t vw, vh, vfps100, ach; static uint32_t nframes, arate;
static uint32_t vframe, t0, chunk_left; static uint8_t chunk_type; static int vfb, touch_armed;
static uint8_t jwork[10240] __attribute__((aligned(4)));   /* TJpgDec (décodage rapide) */
static int16_t abuf[2048];

int media_playing(int kind) { return kind ? mode == kind : mode != MD_NONE; }
int media_video_active(void) { return mode == MD_VID; }
float media_time(void)
{
  if (mode == MD_NONE) return 0.0f;
  if (mode == MD_VID && !arate) return (float)(HAL_GetTick() - t0) / 1000.0f;
  return (mode == MD_MP3 ? t_base : 0.0f) + (float)audio_stream_played() / (float)audio_rate();
}
float media_duration(void) { return mode == MD_MP3 ? dur : mode == MD_VID && vfps100 ? (float)nframes * 100.0f / (float)vfps100 : 0.0f; }
int media_paused(void) { return mode != MD_NONE && paused; }
int media_end_count(void) { return ends; }
const char *media_current(void) { return mode == MD_NONE ? "" : cur; }
void media_pause(int p)
{
  if (mode != MD_MP3) return;
  paused = p != 0;
  audio_stream_pause(paused);
}
void media_volume(float v) { audio_stream_volume(v); }

void media_stop(void)
{
  if (mode == MD_NONE) return;
  int was_vid = mode == MD_VID;
  DEC_LOCK(); mode = MD_NONE; paused = 0; DEC_UNLOCK();
  audio_stream_end();
  if (src == 2) radio_stop(); else f_close(&mf);
  src = 0;
  if (was_vid) port_video_end();
  uart_puts("@OK lecture terminee\r\n");
}

static int open_media(const char *path)
{
  char fn[200];
  strncpy(fn, path, sizeof fn - 1); fn[sizeof fn - 1] = 0;
  fs_from_utf8(fn);
  if (!fs_ready(fn)) { uart_puts("@ERR lecteur indisponible\r\n"); return -1; }
  if (f_open(&mf, fn, FA_READ) != FR_OK) { uart_puts("@ERR fichier introuvable : "); uart_puts(path); uart_puts("\r\n"); return -1; }
  strncpy(cur, path, sizeof cur - 1); cur[sizeof cur - 1] = 0;
  return 0;
}

/* ================= MP3 ================= */
static void mp3_reset(void)
{
  mp3dec_init(&dec);
  mpos = mlen = 0; meof = 0; mstarted = 0; mhz = 0; pcm_n = pcm_pos = 0; t_base = 0;
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* durée : en-tête Xing/Info (nombre de trames) sinon débit de la 1re trame et taille du fichier */
static void mp3_duration(const uint8_t *fr, int fbytes, const mp3dec_frame_info_t *in)
{
  int spf = (fr[1] & 0x08) ? 1152 : 576;                 /* MPEG-1 : 1152 échantillons par trame, MPEG-2/2.5 : 576 */
  dur_known = 1; has_toc = 0;
  for (int k = 4; k + 120 < fbytes && k < 64; k++) {
    if ((!memcmp(fr + k, "Xing", 4) || !memcmp(fr + k, "Info", 4))) {
      uint32_t fl = be32(fr + k + 4); const uint8_t *q = fr + k + 8;
      if (fl & 1u) { uint32_t nfr = be32(q); q += 4; if (nfr && in->hz) dur = (float)nfr * (float)spf / (float)in->hz; else dur_known = 0; } else dur_known = 0;
      if (fl & 2u) q += 4;
      if (fl & 4u) { memcpy(toc, q, 100); has_toc = 1; }
      if (dur_known) return;
      break;
    }
  }
  dur_known = in->bitrate_kbps > 0;
  dur = dur_known ? (float)(fsize - data_start) * 8.0f / ((float)in->bitrate_kbps * 1000.0f) : 0.0f;
}

/* saut à la position sec (secondes) */
void media_seek(float sec)
{
  if (mode != MD_MP3 || !dur_known || dur <= 0 || src == 2) return;
  if (sec < 0) sec = 0;
  if (sec > dur - 0.5f) sec = dur - 0.5f;
  if (src == 1) {                                          /* WAV : position exacte */
    uint32_t fr = (uint32_t)(sec * (float)wav_rate);
    f_lseek(&mf, data_start + fr * wav_ch * 2u);
    pcm_n = pcm_pos = 0;
    audio_stream_begin((int)wav_rate); audio_stream_pause(paused);
    t_base = sec;
    return;
  }
  float pc = sec / dur * 100.0f;
  float fr;
  if (has_toc) {                                          /* interpolation dans la table Xing */
    int i = (int)pc; if (i > 99) i = 99;
    float a = toc[i], b = i < 99 ? toc[i + 1] : 256.0f;
    fr = (a + (b - a) * (pc - (float)i)) / 256.0f;
  } else fr = pc / 100.0f;
  uint32_t off = data_start + (uint32_t)(fr * (float)(fsize - data_start));
  int hz = mhz;
  DEC_LOCK();
  f_lseek(&mf, off);
  mp3dec_init(&dec);
  mpos = mlen = 0; meof = 0; pcm_n = pcm_pos = 0;
  if (hz) { audio_stream_begin(hz); audio_stream_pause(paused); mstarted = 1; mhz = hz; }
  t_base = sec;
  DEC_UNLOCK();
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* WAV PCM 16 bits (mono / stéréo, toute fréquence) : dictaphone, sons */
static int wav_open(int loop)
{
  uint8_t h[12]; UINT br;
  if (f_read(&mf, h, 12, &br) != FR_OK || br != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return -1;
  uint32_t pos = 12; int fmt_ok = 0;
  fsize = (uint32_t)f_size(&mf);
  while (pos + 8 <= fsize) {
    uint8_t c[8]; f_lseek(&mf, pos);
    if (f_read(&mf, c, 8, &br) != FR_OK || br != 8) return -1;
    uint32_t n = le32(c + 4);
    if (!memcmp(c, "fmt ", 4)) {
      uint8_t f[16]; if (f_read(&mf, f, 16, &br) != FR_OK || br != 16) return -1;
      if ((f[0] | f[1] << 8) != 1 || (f[14] | f[15] << 8) != 16) { uart_puts("@ERR WAV : seul le PCM 16 bits est lu\r\n"); return -1; }
      wav_ch = (uint32_t)(f[2] | f[3] << 8); wav_rate = le32(f + 4); fmt_ok = wav_ch >= 1 && wav_ch <= 2 && wav_rate >= 4000;
    } else if (!memcmp(c, "data", 4)) {
      if (!fmt_ok) return -1;
      data_start = pos + 8; wav_end = data_start + n; if (wav_end > fsize || !n) wav_end = fsize;
      f_lseek(&mf, data_start);
      dur = (float)(wav_end - data_start) / (float)(wav_rate * wav_ch * 2u); dur_known = 1;
      src = 1; loop_ = loop; mode = MD_MP3; pcm_n = pcm_pos = 0; t_base = 0; paused = 0;
      audio_stream_begin((int)wav_rate);
      uart_puts("@OK lecture WAV\r\n");
      return 0;
    }
    pos += 8 + n + (n & 1u);
  }
  return -1;
}

static void wav_poll(void)
{
  if (paused) return;
  int16_t *pb = (int16_t *)(void *)MBUF;
  for (int it = 0; it < 4 && mode == MD_MP3; it++) {
    if (pcm_pos < pcm_n) {
      pcm_pos += audio_stream_write(pb + pcm_pos * wav_ch, pcm_n - pcm_pos, (int)wav_ch);
      if (pcm_pos < pcm_n) return;
    }
    uint32_t at = (uint32_t)f_tell(&mf), left = at < wav_end ? wav_end - at : 0;
    if (!left) {
      if (audio_stream_buffered()) return;
      if (loop_) { f_lseek(&mf, data_start); t_base = 0; audio_stream_begin((int)wav_rate); continue; }
      ends++; media_stop(); return;
    }
    UINT br = 0; uint32_t want = left < 8192u ? left : 8192u;
    want -= want % (wav_ch * 2u);
    if (!want || f_read(&mf, pb, want, &br) != FR_OK || br == 0) { f_lseek(&mf, wav_end); continue; }
    pcm_n = br / (wav_ch * 2u); pcm_pos = 0;
  }
}

/* radio : flux MP3 fourni par radio.c (déjà connecté, en-têtes HTTP sautés) */
int media_play_net(const char *name)
{
  media_stop();
  strncpy(cur, name, sizeof cur - 1); cur[sizeof cur - 1] = 0;
  mp3_reset();
  fsize = 0; data_start = 0; dur = 0; dur_known = 1; has_toc = 0; paused = 0;
  src = 2; loop_ = 0; mode = MD_MP3; dec_irq_on();
  return 0;
}

int media_play_mp3(const char *path, int loop)
{
  media_stop();
  if (open_media(path)) return -1;
  { size_t k = strlen(path);
    if (k > 4 && (path[k - 4] == '.') && (path[k - 3] | 32) == 'w' && (path[k - 2] | 32) == 'a' && (path[k - 1] | 32) == 'v') {
      if (wav_open(loop)) { f_close(&mf); uart_puts("@ERR WAV illisible\r\n"); return -1; }
      return 0;
    } }
  mp3_reset();
  /* étiquette ID3v2 au début : on la saute */
  uint8_t h[10]; UINT br = 0;
  fsize = (uint32_t)f_size(&mf); data_start = 0; dur = 0; dur_known = 0; has_toc = 0; paused = 0;
  if (f_read(&mf, h, 10, &br) == FR_OK && br == 10 && !memcmp(h, "ID3", 3))
    data_start = 10u + (((uint32_t)h[6] & 0x7F) << 21 | ((uint32_t)h[7] & 0x7F) << 14 | ((uint32_t)h[8] & 0x7F) << 7 | ((uint32_t)h[9] & 0x7F)) + ((h[5] & 0x10) ? 10u : 0u);
  if (data_start >= fsize) data_start = 0;
  f_lseek(&mf, data_start);
  loop_ = loop; mode = MD_MP3; dec_irq_on();
  uart_puts("@OK lecture MP3\r\n");
  return 0;
}

/* décodage : appelé par l'interruption DEC (ou directement sur PC) */
static void mp3_decode(void)
{
  if (mode != MD_MP3 || src == 1 || paused) return;
  for (int it = 0; it < 12; it++) {
    if (pcm_pos < pcm_n) {                                   /* PCM décodé pas encore envoyé */
      pcm_pos += audio_stream_write(pcm + pcm_pos * pcm_ch, pcm_n - pcm_pos, pcm_ch);
      if (pcm_pos < pcm_n) return;                           /* tampon audio plein */
    }
    uint32_t l = mlen, p = mpos;
    if (l == p) return;                                      /* plus de données : la boucle recharge */
    if (l - p < 2048u && !meof) return;                      /* trame peut-être incomplète : on attend */
    mp3dec_frame_info_t info;
    int s = mp3dec_decode_frame(&dec, MBUF + p, (int)(l - p), pcm, &info);
    if (info.frame_bytes == 0) {                             /* pas de trame complète */
      if (meof || l - p >= MBUF_N / 2) mpos = l;
      return;
    }
    if (!dur_known && src == 0) mp3_duration(MBUF + p, info.frame_bytes, &info);
    mpos = p + (uint32_t)info.frame_bytes;
    if (s > 0) {
      if (!mstarted || info.hz != mhz) { audio_stream_begin(info.hz); mhz = info.hz; mstarted = 1; }
      pcm_ch = info.channels; pcm_n = (uint32_t)s; pcm_pos = 0;
    }
  }
}
#ifndef MEDIA_HOST
void SPDIF_RX_IRQHandler(void) { mp3_decode(); }
#endif
/* demandé par le son (fin de chaque demi-tampon) et par la boucle.
 * Appelé par l'interruption du son : reste en flash interne (section .itext) même en firmware réparti. */
__attribute__((section(".itext.media_kick"), noinline)) void media_kick(void)
{
#ifndef MEDIA_HOST
  if (mode == MD_MP3 && src != 1 && !paused) NVIC_SetPendingIRQ(DEC_IRQn);
#endif
}

/* boucle principale : recharge MBUF, gère la fin du morceau */
static void mp3_poll(void)
{
  if (src == 1) { wav_poll(); return; }
  if (paused) return;
  for (int k = 0; k < 2 && !meof; k++) {
    uint32_t used = mlen - mpos;
    if (MBUF_N - used < 16384u) break;                       /* assez d'avance */
    if (mpos > MBUF_N / 2 || MBUF_N - mlen < 16384u) {       /* tasse les données au début (décodage suspendu) */
      DEC_LOCK();
      uint32_t p = mpos, l = mlen;
      memmove(MBUF, MBUF + p, l - p); mlen = l - p; mpos = 0;
      DEC_UNLOCK();
    }
    uint32_t room = MBUF_N - mlen; if (room > 32768u) room = 32768u;
    UINT br = 0;
    if (src == 2) { br = radio_read(MBUF + mlen, room); if (!br) { if (radio_eof()) meof = 1; break; } }
    else if (f_read(&mf, MBUF + mlen, room, &br) != FR_OK || br == 0) { meof = 1; break; }
    mlen += br;
  }
#ifdef MEDIA_HOST
  mp3_decode();
#else
  NVIC_SetPendingIRQ(DEC_IRQn);
#endif
  if (meof && mlen == mpos && pcm_pos >= pcm_n) {            /* fin du fichier */
    if (audio_stream_buffered()) return;                     /* laisse finir le son */
    if (loop_) { DEC_LOCK(); f_lseek(&mf, data_start); mp3_reset(); DEC_UNLOCK(); return; }
    ends++;                                                  /* fin naturelle (le lecteur passe au suivant) */
    media_stop();
  }
}

/* ================= vidéo ================= */
typedef struct { const uint8_t *src; uint32_t len, pos; uint16_t *fb; int ox, oy; } jctx_t;

static size_t j_in(JDEC *jd, uint8_t *buf, size_t n)
{
  jctx_t *c = (jctx_t *)jd->device;
  if (c->pos + n > c->len) n = c->len - c->pos;
  if (buf) memcpy(buf, c->src + c->pos, n);
  c->pos += (uint32_t)n;
  return n;
}
static int j_out(JDEC *jd, void *bitmap, JRECT *r)
{
  jctx_t *c = (jctx_t *)jd->device;
  const uint16_t *s = (const uint16_t *)bitmap;
  int w = r->right - r->left + 1;
  for (int y = r->top; y <= r->bottom; y++) {
    int yy = y + c->oy;
    if (yy >= 0 && yy < LCD_H) memcpy(c->fb + yy * LCD_W + r->left + c->ox, s, (size_t)w * 2u);
    s += w;
  }
  return 1;
}

int media_play_video(const char *path, int loop)
{
  uint8_t h[32]; UINT br;
  media_stop();
  if (open_media(path)) return -1;
  if (f_read(&mf, h, 32, &br) != FR_OK || br != 32 || memcmp(h, "SVID", 4)) {
    f_close(&mf); uart_puts("@ERR ce n'est pas une video .svid (a convertir dans le studio)\r\n"); return -1;
  }
  memcpy(&vw, h + 6, 2); memcpy(&vh, h + 8, 2); memcpy(&vfps100, h + 10, 2);
  memcpy(&nframes, h + 12, 4); memcpy(&arate, h + 16, 4); memcpy(&ach, h + 20, 2);
  if (!vfps100 || vw > LCD_W || vh > LCD_H) { f_close(&mf); uart_puts("@ERR en-tete video invalide\r\n"); return -1; }
  if (ach < 1 || ach > 2) ach = 1;
  memset(FBP(VFB0), 0, LCD_W * LCD_H * 2); memset(FBP(VFB1), 0, LCD_W * LCD_H * 2);
  port_video_begin(VFB0);
  vfb = 1; vframe = 0; chunk_left = 0; chunk_type = 0; touch_armed = 0;
  if (arate) audio_stream_begin((int)arate); else audio_stream_end();
  t0 = HAL_GetTick();
  loop_ = loop; mode = MD_VID;
  uart_puts("@OK lecture video\r\n");
  return 0;
}

static uint32_t vid_now_ms(void)
{
  return arate ? (uint32_t)((uint64_t)audio_stream_played() * 1000u / (uint32_t)audio_rate()) : HAL_GetTick() - t0;
}

static int vid_restart_or_stop(void)
{
  if (loop_) {
    f_lseek(&mf, 32); vframe = 0; chunk_left = 0;
    if (arate) audio_stream_begin((int)arate);
    t0 = HAL_GetTick();
    return 1;
  }
  media_stop();
  return 0;
}

static void vid_poll(void)
{
  static uint32_t t_touch;
  /* un appui sur l'écran (après relâchement) arrête la vidéo */
  if (HAL_GetTick() - t_touch > 80u) {
    TS_StateTypeDef ts; t_touch = HAL_GetTick();
    BSP_TS_GetState(&ts);
    if (!ts.touchDetected) touch_armed = 1;
    else if (touch_armed) { media_stop(); return; }
  }
  for (int it = 0; it < 16 && mode == MD_VID; it++) {
    UINT br;
    if (!chunk_left) {                                       /* en-tête du bloc suivant */
      uint8_t ch[8];
      if (f_read(&mf, ch, 8, &br) != FR_OK || br < 8) {
        if (arate && audio_stream_buffered()) return;
        if (!vid_restart_or_stop()) return;
        continue;
      }
      chunk_type = ch[0]; memcpy(&chunk_left, ch + 4, 4);
      chunk_left = (chunk_left + 3u) & ~3u;
      if (!chunk_left) continue;
    }
    if (chunk_type == 'A') {                                 /* son : vers le flux audio */
      uint32_t bpf = 2u * ach;
      uint32_t max_src = (uint32_t)((uint64_t)audio_stream_free() * arate / (uint32_t)audio_rate());
      if (max_src < 256u) return;                           /* tampon audio presque plein : on reviendra */
      max_src -= 2u;                                         /* marge d'arrondi du rééchantillonnage */
      uint32_t want = chunk_left < sizeof abuf ? chunk_left : sizeof abuf;
      if (want > max_src * bpf) want = max_src * bpf;
      want -= want % bpf;
      if (!want) { f_lseek(&mf, f_tell(&mf) + chunk_left); chunk_left = 0; continue; }
      if (f_read(&mf, abuf, want, &br) != FR_OK || br != want) { media_stop(); return; }
      uint32_t frames = want / bpf, done = 0;
      while (done < frames) {
        uint32_t u = audio_stream_write(abuf + done * ach, frames - done, ach);
        done += u;
        if (!u) break;
      }
      chunk_left -= want;
      continue;
    }
    if (chunk_type != 'V') { f_lseek(&mf, f_tell(&mf) + chunk_left); chunk_left = 0; continue; }
    /* image : attendre son heure, ou la sauter si on est en retard */
    uint32_t due = (uint32_t)((uint64_t)vframe * 100000u / vfps100), now = vid_now_ms(), fdur = 100000u / vfps100;
    if (now + 3u < due) return;
    if (now > due + 2u * fdur || chunk_left > JBUF_N) {     /* retard : image sautée */
      f_lseek(&mf, f_tell(&mf) + chunk_left); chunk_left = 0; vframe++;
      continue;
    }
    if (f_read(&mf, JBUF, chunk_left, &br) != FR_OK || br != chunk_left) { media_stop(); return; }
    jctx_t c = { JBUF, chunk_left, 0, FBP(vfb ? VFB1 : VFB0), (LCD_W - vw) / 2, (LCD_H - vh) / 2 };
    JDEC jd;
    if (jd_prepare(&jd, j_in, jwork, sizeof jwork, &c) == JDR_OK) {
      c.ox = (LCD_W - (int)jd.width) / 2; c.oy = (LCD_H - (int)jd.height) / 2;
      if (c.ox < 0) c.ox = 0;
      if (c.oy < 0) c.oy = 0;
      if (jd_decomp(&jd, j_out, 0) == JDR_OK) { port_video_show(vfb ? VFB1 : VFB0); vfb ^= 1; }
    }
    chunk_left = 0; vframe++;
    return;                                                  /* une image par passage : la boucle reste fluide */
  }
}

void media_poll(void)
{
  /* diagnostic : si le son saute, on le dit (au plus toutes les 5 s) avec la plus longue attente de la boucle */
  static uint32_t t_prev, gap_max, t_rep, under_seen;
  uint32_t now = HAL_GetTick();
  if (t_prev && now - t_prev > gap_max) gap_max = now - t_prev;
  t_prev = now;
  if (now - t_rep > 5000u) {
    uint32_t u = audio_underruns();
    if (mode != MD_NONE && u != under_seen) {
      char t[80]; snprintf(t, sizeof t, "@W son : %lu manque(s), boucle jusqu'a %lu ms\r\n", (unsigned long)(u - under_seen), (unsigned long)gap_max);
      uart_puts(t);
    }
    under_seen = u; gap_max = 0; t_rep = now;
  }
  if (mode == MD_MP3) mp3_poll();
  else if (mode == MD_VID) vid_poll();
}
