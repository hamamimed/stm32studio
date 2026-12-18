/* usbh_conf.h — bibliothèque USB Host de ST : clé USB sur le port USB OTG FS (CN13) */
#ifndef USBH_CONF_H
#define USBH_CONF_H
#include "stm32f7xx.h"
#include <string.h>

/* lecture en bloc : après 2 NAK le canal s'arrête au lieu d'être relancé sans fin par l'interruption
 * (sinon un adaptateur USB-série qui n'a rien à dire occupe le processeur et le son MP3 saute) */
#define USBH_IN_NAK_PROCESS           1U
#define USBH_MAX_NUM_ENDPOINTS        3U   /* CH340 : 2 en bloc + 1 interruption */
#define USBH_MAX_NUM_INTERFACES       2U
#define USBH_MAX_NUM_CONFIGURATION    1U
#define USBH_MAX_NUM_SUPPORTED_CLASS  3U   /* clé USB (MSC) + USB-série (ESP8266) */
#define USBH_KEEP_CFG_DESCRIPTOR      0U
#define USBH_MAX_SIZE_CONFIGURATION   0x200U
#define USBH_MAX_DATA_BUFFER          0x200U
#define USBH_DEBUG_LEVEL              0U
#define USBH_USE_OS                   0U

void *usbh_static_alloc(unsigned n);
#define USBH_malloc  usbh_static_alloc            /* une seule classe (MSC) : pas de tas */
#define USBH_free(p) ((void)(p))
#define USBH_memset  memset
#define USBH_memcpy  memcpy
#define USBH_UsrLog(...)
#define USBH_ErrLog(...)
#define USBH_DbgLog(...)
#endif
