/* usbhost.c — STM32 Studio : clé USB (classe MSC) ou ESP8266 par son câble USB (usbser.c)
 * sur le port USB OTG FS (CN13, câble OTG)
 * Lecteur FatFs 2:. Tout tourne en flash interne (interruption OTG_FS comprise).
 * Adaptation de l'exemple ST « USB_Host/MSC_Standalone » de la STM32746G-Discovery. */
#include "main.h"
#include "usbh_core.h"
#include "usbh_msc.h"
#include <string.h>

static HCD_HandleTypeDef hhcd;
static USBH_HandleTypeDef hUSB;
static volatile int ready, changed;
static uint32_t t_act;
extern USBH_ClassTypeDef USBH_SERIAL_CLASS, USBH_SERIAL_CDC;
static int is_msc(void) { return hUSB.pActiveClass == USBH_MSC_CLASS; }

void *usbh_static_alloc(unsigned n)
{
  static uint32_t pool[(sizeof(MSC_HandleTypeDef) + 3) / 4 + 8];
  return n <= sizeof pool ? pool : NULL;
}

/* ---------- broches / horloge / interruption ---------- */
void HAL_HCD_MspInit(HCD_HandleTypeDef *h)
{
  GPIO_InitTypeDef g = {0};
  if (h->Instance != USB_OTG_FS) return;
  __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOD_CLK_ENABLE();
  g.Pin = GPIO_PIN_11 | GPIO_PIN_12; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_VERY_HIGH; g.Alternate = GPIO_AF10_OTG_FS;
  HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_10; g.Mode = GPIO_MODE_AF_OD; g.Pull = GPIO_PULLUP;   /* ID */
  HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_5; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Alternate = 0;   /* interrupteur VBUS */
  HAL_GPIO_Init(GPIOD, &g);
  __HAL_RCC_USB_OTG_FS_CLK_ENABLE();
  HAL_NVIC_SetPriority(OTG_FS_IRQn, 6, 0);
  HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}
void HAL_HCD_MspDeInit(HCD_HandleTypeDef *h) { if (h->Instance == USB_OTG_FS) __HAL_RCC_USB_OTG_FS_CLK_DISABLE(); }
void OTG_FS_IRQHandler(void) { HAL_HCD_IRQHandler(&hhcd); }

/* ---------- HCD -> bibliothèque ---------- */
void usbser_sof_irq(USBH_HandleTypeDef *p); void usbser_urb_irq(USBH_HandleTypeDef *p, uint8_t ch, int st);
void HAL_HCD_SOF_Callback(HCD_HandleTypeDef *h)          { USBH_LL_IncTimer(h->pData); usbser_sof_irq(h->pData); }
void HAL_HCD_Connect_Callback(HCD_HandleTypeDef *h)      { USBH_LL_Connect(h->pData); }
void HAL_HCD_Disconnect_Callback(HCD_HandleTypeDef *h)   { USBH_LL_Disconnect(h->pData); }
void HAL_HCD_PortEnabled_Callback(HCD_HandleTypeDef *h)  { USBH_LL_PortEnabled(h->pData); }
void HAL_HCD_PortDisabled_Callback(HCD_HandleTypeDef *h) { USBH_LL_PortDisabled(h->pData); }
void HAL_HCD_HC_NotifyURBChange_Callback(HCD_HandleTypeDef *h, uint8_t c, HCD_URBStateTypeDef s) { usbser_urb_irq(h->pData, c, (int)s); }

/* ---------- bibliothèque -> HCD ---------- */
USBH_StatusTypeDef USBH_LL_Init(USBH_HandleTypeDef *p)
{
  hhcd.Instance = USB_OTG_FS;
  hhcd.Init.Host_channels = 11; hhcd.Init.dma_enable = 0; hhcd.Init.low_power_enable = 0;
  hhcd.Init.phy_itface = HCD_PHY_EMBEDDED; hhcd.Init.Sof_enable = 0; hhcd.Init.speed = HCD_SPEED_FULL;
  hhcd.Init.vbus_sensing_enable = 0; hhcd.Init.lpm_enable = 0;
  hhcd.pData = p; p->pData = &hhcd;
  HAL_HCD_Init(&hhcd);
  USBH_LL_SetTimer(p, HAL_HCD_GetCurrentFrame(&hhcd));
  return USBH_OK;
}
USBH_StatusTypeDef USBH_LL_DeInit(USBH_HandleTypeDef *p) { HAL_HCD_DeInit(p->pData); return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Start(USBH_HandleTypeDef *p)  { HAL_HCD_Start(p->pData); return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Stop(USBH_HandleTypeDef *p)   { HAL_HCD_Stop(p->pData); return USBH_OK; }
USBH_SpeedTypeDef USBH_LL_GetSpeed(USBH_HandleTypeDef *p)
{
  switch (HAL_HCD_GetCurrentSpeed(p->pData)) { case 0: return USBH_SPEED_HIGH; case 2: return USBH_SPEED_LOW; default: return USBH_SPEED_FULL; }
}
USBH_StatusTypeDef USBH_LL_ResetPort(USBH_HandleTypeDef *p) { HAL_HCD_ResetPort(p->pData); return USBH_OK; }
uint32_t USBH_LL_GetLastXferSize(USBH_HandleTypeDef *p, uint8_t pipe) { return HAL_HCD_HC_GetXferCount(p->pData, pipe); }
USBH_StatusTypeDef USBH_LL_OpenPipe(USBH_HandleTypeDef *p, uint8_t pipe, uint8_t ep, uint8_t addr, uint8_t speed, uint8_t type, uint16_t mps)
{ HAL_HCD_HC_Init(p->pData, pipe, ep, addr, speed, type, mps); return USBH_OK; }
USBH_StatusTypeDef USBH_LL_ClosePipe(USBH_HandleTypeDef *p, uint8_t pipe) { HAL_HCD_HC_Halt(p->pData, pipe); return USBH_OK; }
USBH_StatusTypeDef USBH_LL_SubmitURB(USBH_HandleTypeDef *p, uint8_t pipe, uint8_t dir, uint8_t type, uint8_t token, uint8_t *buf, uint16_t len, uint8_t ping)
{ HAL_HCD_HC_SubmitRequest(p->pData, pipe, dir, type, token, buf, len, ping); return USBH_OK; }
/* relance d'un canal arrêté après des NAK : comme le fait la HAL elle-même (CHDIS effacé, CHENA mis) ;
 * HAL_HCD_HC_Activate ne fait rien si CHDIS est resté à 1 après l'arrêt, et le canal resterait bloqué */
USBH_StatusTypeDef USBH_LL_ActivatePipe(USBH_HandleTypeDef *p, uint8_t pipe)
{
  HCD_HandleTypeDef *h = (HCD_HandleTypeDef *)p->pData;
  uint32_t USBx_BASE = (uint32_t)h->Instance;
  uint32_t r = USBx_HC(pipe)->HCCHAR;
  r &= ~USB_OTG_HCCHAR_CHDIS; r |= USB_OTG_HCCHAR_CHENA;
  USBx_HC(pipe)->HCCHAR = r;
  return USBH_OK;
}
USBH_URBStateTypeDef USBH_LL_GetURBState(USBH_HandleTypeDef *p, uint8_t pipe) { return (USBH_URBStateTypeDef)HAL_HCD_HC_GetURBState(p->pData, pipe); }
USBH_StatusTypeDef USBH_LL_DriverVBUS(USBH_HandleTypeDef *p, uint8_t state)
{
  (void)p;
  HAL_GPIO_WritePin(GPIOD, GPIO_PIN_5, state == 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);   /* comme l'exemple ST */
  HAL_Delay(200);
  return USBH_OK;
}
USBH_StatusTypeDef USBH_LL_SetToggle(USBH_HandleTypeDef *p, uint8_t pipe, uint8_t t)
{
  (void)p;
  if (hhcd.hc[pipe].ep_is_in) hhcd.hc[pipe].toggle_in = t; else hhcd.hc[pipe].toggle_out = t;
  return USBH_OK;
}
uint8_t USBH_LL_GetToggle(USBH_HandleTypeDef *p, uint8_t pipe)
{
  (void)p;
  return hhcd.hc[pipe].ep_is_in ? hhcd.hc[pipe].toggle_in : hhcd.hc[pipe].toggle_out;
}
void USBH_Delay(uint32_t ms) { HAL_Delay(ms); }

/* ---------- application ---------- */
static void user(USBH_HandleTypeDef *p, uint8_t id)
{
  if (id == HOST_USER_CLASS_ACTIVE) { if (p->pActiveClass != USBH_MSC_CLASS) return; ready = 1; changed = 1; t_act = HAL_GetTick(); }   /* le montage attend MSC_IDLE */
  else if (id == HOST_USER_DISCONNECTION) { if (ready) changed = 1; ready = 0; }
}

void usbh_init(void)
{
  if (USBH_Init(&hUSB, user, 0) != USBH_OK) { uart_puts("@W USB hote : initialisation impossible\r\n"); return; }
  USBH_RegisterClass(&hUSB, USBH_MSC_CLASS);
  USBH_RegisterClass(&hUSB, &USBH_SERIAL_CLASS);
  USBH_RegisterClass(&hUSB, &USBH_SERIAL_CDC);
  USBH_Start(&hUSB);
}

void usbh_poll(void)
{
  USBH_Process(&hUSB);
  if (changed) {
    /* à l'annonce « classe active », la pile MSC n'est pas encore au repos : on attend (2 s au plus) */
    if (ready && is_msc() && !USBH_MSC_IsReady(&hUSB) && HAL_GetTick() - t_act < 2000u) return;
    changed = 0;
    usb_drive_changed(ready);
  }
}

int usb_ready(void) { return ready && is_msc() && USBH_MSC_IsReady(&hUSB); }

int usb_read(uint8_t *buf, uint32_t sector, uint32_t count)
{
  if (!ready) return -1;
  return USBH_MSC_Read(&hUSB, 0, sector, buf, count) == USBH_OK ? 0 : -1;
}
int usb_write(const uint8_t *buf, uint32_t sector, uint32_t count)
{
  if (!ready) return -1;
  return USBH_MSC_Write(&hUSB, 0, sector, (uint8_t *)buf, count) == USBH_OK ? 0 : -1;
}
int usb_info(uint32_t *nsec, uint32_t *ssize)
{
  MSC_LUNTypeDef info;
  if (!ready || USBH_MSC_GetLUNInfo(&hUSB, 0, &info) != USBH_OK) return -1;
  *nsec = info.capacity.block_nbr; *ssize = info.capacity.block_size;
  return 0;
}
