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
#endif
