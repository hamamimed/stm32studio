/* audio.h — STM32 Studio : micros MEMS + sortie casque (WM8994, BSP STM32746G-Discovery) */
#ifndef STUDIO_AUDIO_H
#define STUDIO_AUDIO_H
#define AUDIO_VOICES 4
int   audio_init(void);                                    /* 0 = OK */
float audio_mic_db(void);                                  /* niveau 0..90 (dBFS + 90) */
float audio_mic_peak(void);                                /* crête 0..32767 */
void  audio_voice(int v, float freq, float vol, int on);   /* voix 0..3, vol 0..100 */
/* capture vers le studio (firmware) : 8 kHz mono µ-law en trames série 'A' */
void  audio_capture(int on, int gain);
int   audio_capture_on(void);
void  audio_capture_poll(void);
/* fréquence réelle du codec (48000, ou 16000 en repli) */
int   audio_rate(void);
/* flux PCM (firmware) : lecteur MP3 / son des vidéos */
void     audio_stream_begin(int rate);
void     audio_stream_end(void);
void     audio_stream_volume(float vol);                 /* 0..100 */
uint32_t audio_stream_free(void);                        /* place libre, en trames de sortie */
uint32_t audio_stream_buffered(void);
uint32_t audio_stream_played(void);
uint32_t audio_underruns(void);          /* manques du flux (le son a sauté) */
void     audio_stream_pause(int p);                      /* trames jouées depuis begin */
uint32_t audio_stream_write(const int16_t *src, uint32_t n, int ch);   /* renvoie les trames source prises */
/* enregistrement 8 kHz mono 16 bits (dictaphone) */
void     audio_rec(int on);
uint32_t audio_rec_read(int16_t *dst, uint32_t max);
#endif
