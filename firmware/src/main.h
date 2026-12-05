/* STM32 Studio — firmware pour 32F746GDISCOVERY */
#ifndef MAIN_H
#define MAIN_H

#include "stm32f7xx_hal.h"
#include <stdint.h>

#define FW_NAME    "STM32Studio-FW"
#define FW_VERSION "1.5"

void Error_Handler(void);

/* uart.c — USART1 = port COM virtuel du ST-Link (PA9/PB7) */
void uart_init(void);
int  uart_getc(void);                 /* -1 si rien */
void uart_puts(const char *s);
void uart_write(const void *data, uint32_t n);
void uart_frame(char type, const void *data, uint32_t n);   /* 0x01 type lenLo lenHi data */
uint32_t uart_tx_free(void);
void uart_net_ready(void);
uint32_t netlog_get(uint32_t since, uint8_t *out, uint32_t max, uint32_t *len);
uint32_t netaudio_get(uint32_t since, uint8_t *out, uint32_t max, uint32_t *len);
uint32_t netaudio_pos(void);

/* sdfs.c — microSD (FatFs) + explorateur */
void sdfs_command(char *line);
void sdfs_poll(void);
int  sdfs_busy(void);
int  sd_append(const char *file, const char *line);
int  sd_ready(void);
void fs_from_utf8(char *s);                         /* UTF-8 -> CP850, sur place */
int  fs_to_utf8(const char *s, char *d, int cap);   /* CP850 -> UTF-8 */

/* net.c / httpd.c — Ethernet + serveur HTTP de fichiers */
void net_init(void);
void net_poll(void);
void net_report(void);
void net_set_static(uint32_t ip, uint32_t mask, uint32_t gw);
void httpd_init(void);

/* port.c — écran LTDC + tactile + LVGL */
void port_init(void);

#include "audio.h"           /* audio.c — micros MEMS + sortie casque */

/* interp.c — interpréteur des programmes du studio */
void interp_init(void);
void interp_poll(void);
void interp_feed(const char *d, uint32_t n);     /* commandes reçues par HTTP */

#endif
