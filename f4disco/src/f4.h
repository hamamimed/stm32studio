/* f4.h — F4DISCO : coprocesseur USB de STM32 Studio */
#ifndef F4_H
#define F4_H
#include "stm32f4xx_hal.h"
#ifdef BOARD_F429
#define F4_PROTO 4                           /* version du protocole (dans $HELLO) : v4 = écran (!LCD, $TOUCH) */
#define F4_FW    3                           /* version du firmware (fichier f429disco_fw_v3.bin) */
#define F4_CARTE "carte=F429 "               /* $HELLO : 32F429IDISCOVERY (la F746 l'affiche) */
#define F4_LEDS  "0 vert PG13, 2 rouge PG14"
#else
#define F4_PROTO 3                           /* version du protocole (dans $HELLO) */
#define F4_FW    4                           /* version du firmware (fichier f4disco_fw_v4.bin) */
#define F4_CARTE ""
#define F4_LEDS  "0 a 3"
#endif

/* board.c */
void board_init(void);
void led_set(int n, int on);                 /* n = 0 vert PD12, 1 orange PD13, 2 rouge PD14, 3 bleu PD15 */
int  led_get(int n);
int  led_exists(int n);                      /* 1 si la LED n existe sur la carte */
int  btn_read(void);                         /* bouton bleu PA0 (anti-rebond) */
void btn_poll(uint32_t now);                 /* toutes les ms : signale les changements par « $BTN v » */
const char *acc_name(void);                  /* "LIS3DSH", "LIS302DL" ou "aucun" */
int  pin_parse(const char *s, GPIO_TypeDef **port, uint16_t *pin, int *port_idx, int *pin_idx);
int  pin_free(int port_idx, int pin_idx);    /* 1 si la broche est libre sur la carte MB997 */

uint8_t acc_rd(uint8_t reg); void acc_wr(uint8_t reg, uint8_t v);

/* io.c */
int  io_pin(const char *s, int *pi, int *ni);
void io_dout(const char *p, const char *v); void io_din(const char *p, const char *pull);
void io_adc(const char *p, const char *per); void io_pwm(const char *p, const char *f, const char *d); void io_servo(const char *p, const char *a);
void io_poll_ms(uint32_t now); void io_adc_poll(uint32_t now); void io_stop_streams(void);
/* acc.c, mic.c */
void acc_cmd(const char *a); void acc_poll(uint32_t now); void acc_stop(void);
void mic_cmd(const char *a); void mic_raw(void); void mic_poll(uint32_t now); void mic_stop(void);
/* audio.c */
void audio_init(void); const char *audio_name(void);
void audio_tone(const char *f, const char *ms, const char *v); void audio_volume(const char *v);
void audio_pcm(const char *rate, const char *ch); uint32_t audio_pcm_free(void); void audio_pcm_byte(uint8_t b); void audio_stop(void);

/* lcd429.c (F429 seulement) */
void lcd_init(void); const char *lcd_name(void); void lcd_cmd(char *a); void lcd_touch_poll(uint32_t now);
/* gyro429.c (F429 seulement) */
void gyro_init(SPI_HandleTypeDef *h); const char *gyro_name(void); void gyro_cmd(const char *a); void gyro_poll(uint32_t now); void gyro_stop(void);

/* proto.c */
void proto_poll(void);                       /* lit les commandes « ! » reçues par l'USB */
void reply(const char *s);                   /* envoie une ligne (ajoute \r\n) */
void replyf(const char *fmt, ...);
#endif
