/* STM32 Studio — firmware pour 32F746GDISCOVERY */
#ifndef MAIN_H
#define MAIN_H

#include "stm32f7xx_hal.h"
#include <stdint.h>

#define FW_NAME    "STM32Studio-FW"
#define FW_VERSION "4.10"

void Error_Handler(void);

/* uart.c — USART1 = port COM virtuel du ST-Link (PA9/PB7) */
void uart_init(void);
int  uart_getc(void);                 /* -1 si rien */
void uart_puts(const char *s);
void uart_flush(uint32_t ms);
uint32_t log_count(void);
const char *log_line(uint32_t k);

/* fw2.c — partie 2 du firmware dans la flash QSPI (LVGL, médias, studio intégré) */
typedef struct { char magic[4]; uint32_t len, crc, file_len; } fw2_hdr_t;
#define QSPI_FAT_SIZE  0x00E00000u                 /* disque 1: = 14 premiers Mo */
#define FW2_OFF        0x00E00000u                 /* partie 2 du firmware = 2 derniers Mo */
#define FW2_MAX        0x00200000u
#define QSPI_BASE_ADDR(o) (0x90000000u + (o))
extern int ui_ok;                                  /* 1 = partie QSPI valide : LVGL et médias disponibles */
int  fw2_init(void);
/* trace de plantage / étape de démarrage (section .noinit : survit à un reset logiciel) */
#define CRASH_MAGIC 0xC0DEFA17u
typedef struct { uint32_t magic, count, kind, pc, lr, cfsr, addr, stage; } crash_t;
extern crash_t crash_rec;
/* programme en cours (survit au reset) : dit lequel a planté ; skip_start : ne pas relancer le programme de démarrage */
typedef struct { uint32_t magic, skips; char name[44]; } crash_prog_t;
extern crash_prog_t crash_prog; extern int skip_start;
void crash_prog_set(const char *name);
extern volatile uint32_t boot_stage;            /* 'Q' contrôle QSPI, 'U' démarrage LVGL, 'L' boucle principale */
extern char fw2_status[160];                    /* état lisible (page d'installation, /api/info) */
void wdg_start(void);
void wdg_kick(void);
int  qspi_read_indirect(uint8_t *p, uint32_t a, uint32_t n);
int  qspi_chip(void);
int  fw2_install(const char *path);
void fw2_screen(const char *l1, const char *l2);
void fw2_screen_ip(const char *t);
int  qspi_map(void);
void port_mpu(void);
void port_mpu_qspi(int mapped);
void port_ui_init(void);
void port_touch_inject(int x0, int y0, int x1, int y1, uint32_t ms);   /* essais : toucher simulé */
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
int  fs_ready(const char *path);                    /* monte le lecteur du chemin (0: microSD, 1: QSPI) */
/* qspi.c — flash QSPI 16 Mo */
int  qspi_init(void);
int  qspi_read(uint8_t *p, uint32_t a, uint32_t n);
int  qspi_write(const uint8_t *p, uint32_t a, uint32_t n);
int  qspi_erase4k(uint32_t a);
void fs_from_utf8(char *s);                         /* UTF-8 -> CP850, sur place */
int  fs_to_utf8(const char *s, char *d, int cap);   /* CP850 -> UTF-8 */

/* net.c / httpd.c — Ethernet + serveur HTTP de fichiers */
void net_init(void);
void net_poll(void);
void net_report(void);
void net_set_static(uint32_t ip, uint32_t mask, uint32_t gw);
void httpd_init(void);

/* media.c — lecture MP3 et vidéo .svid */
int   media_play_mp3(const char *path, int loop);
int   media_play_video(const char *path, int loop);
void  media_stop(void);
void  media_poll(void);
int   media_playing(int kind);                        /* 0 = n'importe, 1 = MP3, 2 = vidéo */
int   media_video_active(void);
float media_time(void);
float media_duration(void);
void  media_seek(float sec);
void  media_pause(int p);
int   media_paused(void);
int   media_end_count(void);                          /* +1 à chaque fin naturelle de morceau */
const char *media_current(void);
/* mp3list.c — recherche automatique des MP3 (en tâche de fond) */
void  mp3list_scan(const char *root);                 /* "" = microSD, clé USB puis flash 1: */
void  mp3list_poll(void);
int   mp3list_busy(void);
int   mp3list_count(void);
int   mp3list_gen(void);                              /* change à chaque nouvelle liste */
const char *mp3list_path(int i);                      /* UTF-8, triée */
const char *mp3list_name(int i);                      /* nom sans dossier ni .mp3 */
/* player.c — widget « Lecteur MP3 » de l'écran */
struct lv_obj_t *player_create(struct lv_obj_t *scr, int x, int y, int w, int h, uint32_t col, int font, int vol, int autonext, const char *root);
void  player_reset(void);
void  player_poll(void);
void  player_drives_changed(void);
/* usbhost.c — clé USB (lecteur 2:) sur le port USB OTG FS */
/* obd.c — OBD-II sur CAN (PB8 = RX, PB9 = TX + module SN65HVD230) */
void  obd_want(int pid);
void  obd_link(int l, const char *host);         /* 0 = CAN direct, 1 = ELM327 WiFi "ip:port" */
int   net_is_up(void);
void  obd_reset(void);
void  obd_poll(void);
int   obd_connected(void);
float obd_value(int pid, int *ok);
uint32_t obd_when(int pid);                     /* heure (ms) de la dernière réponse pour ce PID */
/* interp.c — changer de programme depuis un fichier (.stp) */
int   interp_load_file(const char *path);
/* usbser.c — ESP8266 branché par USB (CH340 / CP2102) sur CN13 */
int   usbser_ready(void); uint32_t usbser_rx_count(void); void usbser_report(void); int usbser_is_raw(void);
/* espflash.c — programmation de l'ESP8266 par la carte (USB CN13) */
void  uart6_init(void); int uart6_getc(void); void uart6_write(const char *s, int n); void clock_set_epoch(uint32_t t);
/* esp.c — coprocesseur ESP32 */
void  esp_line(const char *l); uint32_t esp_heard_ms(void); int usbser_tx_free(void); void interp_command(const char *l); void esp_send(const char *cmd); void esp_poll(void); const char *esp_mode(void);
int   esp_gen(void); int esp_count(void); const char *esp_hist(int i); int obd_uses_uart(void);
int   usbser_lines(int dtr, int rts);
/* f4link.c — coprocesseur STM32F4DISCOVERY sur CN13 */
int   usbser_is_f4(void); void f4_poll(void); int f4_present(void); void f4_console(const char *l); void f4_report(void);
void  f4_program_loaded(void); void f4_led(int n, int on); int f4_btn(void);
int   f4_reg(int kind, int pi, int ni, int par, const char *expr); void f4_reg_stream(int acc_ms, int mic_ms);
void  f4_out(int k, float v); float f4_in(int k); void f4_accel(float *o); float f4_mic(void);
void  f4_reg_gyro(int ms); void f4_gyro(int angle, int zero, float *o);
void  f4_tone(float hz, float ms, float vol); void f4_calc(int k, float x, float a, float b, float *o); void f4_pcm_file(const char *path);
void  f4_audio_set(int on); int f4_audio_want(void);           /* son du lecteur MP3/radio/vidéo vers la F4 */
int   f4_lcd_reg(int kind, const float *n, const char *s1, const char *s2);   /* écran de la F4 (F429) : 0 texte, 1 barre, 2 bouton */
void  f4_lcd_screen(int rot, const char *bg); void f4_lcd_redraw(void); void f4_lcd_val(int k, float v);
int   f4_lcd_btn(int k); void f4_touch(float *o);
int   espflash_start(const char *path); void espflash_poll(void); int espflash_busy(void); const char *usbser_chip(void); int usbser_getc(void); void usbser_write(const char *s, int n);
/* clock.c — heure (NTP / studio) */
typedef struct { int year, mon, day, hour, min, sec, wday; } clock_tm_t;
int      clock_valid(void);
uint32_t clock_epoch(void);
void     clock_local(clock_tm_t *t);
void     clock_start_ntp(void);
/* radio.c — radio Internet (flux MP3 en HTTP) */
int   radio_play(const char *name, const char *url);
void  radio_stop(void);
const char *radio_status(void);
int   media_play_net(const char *name);
/* audio : enregistrement 8 kHz mono (dictaphone) */
void     audio_rec(int on);
uint32_t audio_rec_read(int16_t *dst, uint32_t max);
/* apps.c — applications intégrées (élément d'écran « Application ») */
struct lv_obj_t *app_create(struct lv_obj_t *scr, int x, int y, int w, int h, const char *name, uint32_t col, int param);
void  app_reset(void);
void  app_poll(void);
void  app_boot(void);
void  usbh_init(void);
void  usbh_poll(void);
int   usb_ready(void);
int   usb_read(uint8_t *buf, uint32_t sector, uint32_t count);
int   usb_write(const uint8_t *buf, uint32_t sector, uint32_t count);
int   usb_info(uint32_t *nsec, uint32_t *ssize);
void  usb_drive_changed(int present);
int   fw2_scan_drive(const char *drv);
void  media_volume(float v);
/* port.c — affichage direct des images vidéo */
void  port_video_begin(uint32_t fb);
void  port_video_show(uint32_t fb);
void  port_video_end(void);

/* port.c — écran LTDC + tactile + LVGL */
void port_init(void);

#include "audio.h"           /* audio.c — micros MEMS + sortie casque */

/* interp.c — interpréteur des programmes du studio */
void interp_init(void);
void interp_poll(void);
void interp_feed(const char *d, uint32_t n);     /* commandes reçues par HTTP */
int  interp_shot(void);                          /* capture de l'écran -> 0:/shot.bmp, 1 = réussie */

#endif
