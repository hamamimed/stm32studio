/* nodev429.c — F4DISCO sur la 32F429IDISCOVERY : pas d'accéléromètre LIS302DL, de micro MEMS ni de codec CS43L22.
 * Les commandes correspondantes répondent une erreur claire (« make BOARD=F429 » remplace acc.c, mic.c, audio.c). */
#include "f4.h"

#define ABSENT(what) replyf("$ERR %s absent sur la F429", what)
void acc_cmd(const char *a) { (void)a; ABSENT("accelerometre"); }
void acc_poll(uint32_t now) { (void)now; }
void acc_stop(void) {}
void mic_cmd(const char *a) { (void)a; ABSENT("micro"); }
void mic_raw(void) { ABSENT("micro"); }
void mic_poll(uint32_t now) { (void)now; }
void mic_stop(void) {}
void audio_init(void) {}
const char *audio_name(void) { return "aucun"; }
void audio_tone(const char *f, const char *ms, const char *v) { (void)f; (void)ms; (void)v; ABSENT("son"); }
void audio_volume(const char *v) { (void)v; ABSENT("son"); }
void audio_pcm(const char *rate, const char *ch) { (void)rate; (void)ch; replyf("$PCM 0 0 0"); ABSENT("son"); }
uint32_t audio_pcm_free(void) { return 0; }
void audio_pcm_byte(uint8_t b) { (void)b; }
void audio_stop(void) {}
