/* f4.h — F4DISCO : coprocesseur USB de STM32 Studio */
#ifndef F4_H
#define F4_H
#include "stm32f4xx_hal.h"
#define F4_PROTO 1                           /* version du protocole (dans $HELLO) */
#define F4_FW    1                           /* version du firmware (fichier f4disco_fw_v1.bin) */

/* board.c */
void board_init(void);
void led_set(int n, int on);                 /* n = 0 vert PD12, 1 orange PD13, 2 rouge PD14, 3 bleu PD15 */
int  led_get(int n);
int  btn_read(void);                         /* bouton bleu PA0 (anti-rebond) */
void btn_poll(uint32_t now);                 /* toutes les ms : signale les changements par « $BTN v » */
const char *acc_name(void);                  /* "LIS3DSH", "LIS302DL" ou "aucun" */
int  pin_parse(const char *s, GPIO_TypeDef **port, uint16_t *pin, int *port_idx, int *pin_idx);
int  pin_free(int port_idx, int pin_idx);    /* 1 si la broche est libre sur la carte MB997 */

/* proto.c */
void proto_poll(void);                       /* lit les commandes « ! » reçues par l'USB */
void reply(const char *s);                   /* envoie une ligne (ajoute \r\n) */
void replyf(const char *fmt, ...);
#endif
