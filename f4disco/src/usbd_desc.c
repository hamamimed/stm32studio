/* usbd_desc.c — F4DISCO : descripteurs USB (port COM virtuel ST, 0483:5740) */
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_conf.h"

#define VID 0x0483u
#define PID 0x5740u                          /* « STM32 Virtual ComPort » : pilote CDC standard de Windows / Linux */

static uint8_t *dev_desc(USBD_SpeedTypeDef s, uint16_t *l);
static uint8_t *lang_desc(USBD_SpeedTypeDef s, uint16_t *l);
static uint8_t *mfc_desc(USBD_SpeedTypeDef s, uint16_t *l);
static uint8_t *prod_desc(USBD_SpeedTypeDef s, uint16_t *l);
static uint8_t *serial_desc(USBD_SpeedTypeDef s, uint16_t *l);
static uint8_t *cfg_desc(USBD_SpeedTypeDef s, uint16_t *l);
static uint8_t *itf_desc(USBD_SpeedTypeDef s, uint16_t *l);

USBD_DescriptorsTypeDef FS_Desc = { dev_desc, lang_desc, mfc_desc, prod_desc, serial_desc, cfg_desc, itf_desc };

__ALIGN_BEGIN static uint8_t DevDesc[USB_LEN_DEV_DESC] __ALIGN_END = {
  0x12, USB_DESC_TYPE_DEVICE, 0x00, 0x02,    /* USB 2.0 */
  0x02, 0x02, 0x00,                          /* classe CDC (communication) */
  USB_MAX_EP0_SIZE, LOBYTE(VID), HIBYTE(VID), LOBYTE(PID), HIBYTE(PID),
  0x00, 0x02,                                /* version de l'appareil 2.00 */
  USBD_IDX_MFC_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR, USBD_MAX_NUM_CONFIGURATION
};
__ALIGN_BEGIN static uint8_t LangID[USB_LEN_LANGID_STR_DESC] __ALIGN_END = { USB_LEN_LANGID_STR_DESC, USB_DESC_TYPE_STRING, 0x09, 0x04 };
__ALIGN_BEGIN static uint8_t StrDesc[USBD_MAX_STR_DESC_SIZ] __ALIGN_END;
__ALIGN_BEGIN static uint8_t Serial[2 + 24] __ALIGN_END = { 2 + 24, USB_DESC_TYPE_STRING };

static uint8_t *dev_desc(USBD_SpeedTypeDef s, uint16_t *l) { (void)s; *l = sizeof DevDesc; return DevDesc; }
static uint8_t *lang_desc(USBD_SpeedTypeDef s, uint16_t *l) { (void)s; *l = sizeof LangID; return LangID; }
static uint8_t *str(const char *t, uint16_t *l) { USBD_GetString((uint8_t *)t, StrDesc, l); return StrDesc; }
static uint8_t *mfc_desc(USBD_SpeedTypeDef s, uint16_t *l) { (void)s; return str("STM32 Studio", l); }
static uint8_t *prod_desc(USBD_SpeedTypeDef s, uint16_t *l) { (void)s; return str("F4DISCO coprocesseur", l); }
static uint8_t *cfg_desc(USBD_SpeedTypeDef s, uint16_t *l) { (void)s; return str("CDC", l); }
static uint8_t *itf_desc(USBD_SpeedTypeDef s, uint16_t *l) { (void)s; return str("F4DISCO", l); }
/* numéro de série : identifiant unique de la puce (96 bits -> 12 chiffres hexadécimaux) */
static void hex(uint32_t v, uint8_t *p, int n) { for (int i = 0; i < n; i++, v <<= 4) { uint8_t d = (uint8_t)(v >> 28); p[2 * i] = (uint8_t)(d < 10 ? '0' + d : 'A' + d - 10); p[2 * i + 1] = 0; } }
static uint8_t *serial_desc(USBD_SpeedTypeDef s, uint16_t *l)
{
  (void)s;
  uint32_t a = *(uint32_t *)UID_BASE + *(uint32_t *)(UID_BASE + 8), b = *(uint32_t *)(UID_BASE + 4);
  hex(a, Serial + 2, 8); hex(b, Serial + 18, 4);
  *l = sizeof Serial; return Serial;
}
