#ifndef USBD_CDC_IF_H
#define USBD_CDC_IF_H
#include "usbd_cdc.h"
extern USBD_CDC_ItfTypeDef CDC_fops;
extern USBD_HandleTypeDef hUsb;
int  cdc_getc(void);                         /* octet reçu, -1 si rien */
int  cdc_write(const char *s, int n);        /* met en file d'attente ; renvoie le nombre d'octets acceptés */
void cdc_poll(void);                         /* envoie la file d'attente (boucle principale) */
int  cdc_connected(void);                    /* configuré par l'hôte */
uint32_t cdc_dropped(void);
int  cdc_tx_free(void);                      /* place libre dans la file d'émission */                  /* octets perdus (file pleine, hôte qui ne lit pas) */
#endif
