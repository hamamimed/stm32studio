/* usbd_conf.c — F4DISCO : liaison entre la bibliothèque USB Device de ST et le pilote HAL PCD
 * F407 (MB997) : USB OTG FS, PA11 = D-, PA12 = D+ (prise micro-USB CN5).
 * F429 (32F429IDISCOVERY) : USB OTG HS avec son PHY plein débit intégré, PB14 = D-, PB15 = D+ (prise micro-USB CN6).
 * Sans détection de VBUS. */
#include "usbd_core.h"
#include "usbd_cdc.h"
#include "stm32f4xx_hal.h"
#ifdef BOARD_F429
#define OTG        USB_OTG_HS
#define OTG_IRQn   OTG_HS_IRQn
#define OTG_GPIO   GPIOB
#define OTG_PINS   (GPIO_PIN_14 | GPIO_PIN_15)
#define OTG_AF     GPIO_AF12_OTG_HS_FS
#define OTG_GPIO_CLK()  __HAL_RCC_GPIOB_CLK_ENABLE()
#define OTG_CLK_ON()    __HAL_RCC_USB_OTG_HS_CLK_ENABLE()
#define OTG_CLK_OFF()   __HAL_RCC_USB_OTG_HS_CLK_DISABLE()
#else
#define OTG        USB_OTG_FS
#define OTG_IRQn   OTG_FS_IRQn
#define OTG_GPIO   GPIOA
#define OTG_PINS   (GPIO_PIN_11 | GPIO_PIN_12)
#define OTG_AF     GPIO_AF10_OTG_FS
#define OTG_GPIO_CLK()  __HAL_RCC_GPIOA_CLK_ENABLE()
#define OTG_CLK_ON()    __HAL_RCC_USB_OTG_FS_CLK_ENABLE()
#define OTG_CLK_OFF()   __HAL_RCC_USB_OTG_FS_CLK_DISABLE()
#endif

PCD_HandleTypeDef hpcd;

void HAL_PCD_MspInit(PCD_HandleTypeDef *h)
{
  if (h->Instance != OTG) return;
  GPIO_InitTypeDef g = {0};
  OTG_GPIO_CLK();
  g.Pin = OTG_PINS; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_VERY_HIGH; g.Alternate = OTG_AF;
  HAL_GPIO_Init(OTG_GPIO, &g);
  OTG_CLK_ON();
  HAL_NVIC_SetPriority(OTG_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(OTG_IRQn);
}
void HAL_PCD_MspDeInit(PCD_HandleTypeDef *h)
{
  if (h->Instance != OTG) return;
  OTG_CLK_OFF();
  HAL_GPIO_DeInit(OTG_GPIO, OTG_PINS);
  HAL_NVIC_DisableIRQ(OTG_IRQn);
}
#ifdef BOARD_F429
void OTG_HS_IRQHandler(void) { HAL_PCD_IRQHandler(&hpcd); }
#else
void OTG_FS_IRQHandler(void) { HAL_PCD_IRQHandler(&hpcd); }
#endif

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *h) { USBD_LL_SetupStage(h->pData, (uint8_t *)h->Setup); }
void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *h, uint8_t ep) { USBD_LL_DataOutStage(h->pData, ep, h->OUT_ep[ep].xfer_buff); }
void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *h, uint8_t ep) { USBD_LL_DataInStage(h->pData, ep, h->IN_ep[ep].xfer_buff); }
void HAL_PCD_SOFCallback(PCD_HandleTypeDef *h) { USBD_LL_SOF(h->pData); }
void HAL_PCD_ResetCallback(PCD_HandleTypeDef *h) { USBD_LL_SetSpeed(h->pData, USBD_SPEED_FULL); USBD_LL_Reset(h->pData); }
void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *h) { USBD_LL_Suspend(h->pData); }
void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *h) { USBD_LL_Resume(h->pData); }
void HAL_PCD_ISOOUTIncompleteCallback(PCD_HandleTypeDef *h, uint8_t ep) { USBD_LL_IsoOUTIncomplete(h->pData, ep); }
void HAL_PCD_ISOINIncompleteCallback(PCD_HandleTypeDef *h, uint8_t ep) { USBD_LL_IsoINIncomplete(h->pData, ep); }
void HAL_PCD_ConnectCallback(PCD_HandleTypeDef *h) { USBD_LL_DevConnected(h->pData); }
void HAL_PCD_DisconnectCallback(PCD_HandleTypeDef *h) { USBD_LL_DevDisconnected(h->pData); }

static USBD_StatusTypeDef st(HAL_StatusTypeDef s)
{
  return s == HAL_OK ? USBD_OK : s == HAL_BUSY ? USBD_BUSY : USBD_FAIL;
}
USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *pdev)
{
  hpcd.pData = pdev; pdev->pData = &hpcd;
  hpcd.Instance = OTG;
  hpcd.Init.dev_endpoints = 4;
  hpcd.Init.speed = PCD_SPEED_FULL;
  hpcd.Init.dma_enable = DISABLE;
  hpcd.Init.phy_itface = PCD_PHY_EMBEDDED;
  hpcd.Init.Sof_enable = DISABLE;
  hpcd.Init.low_power_enable = DISABLE;
  hpcd.Init.lpm_enable = DISABLE;
  hpcd.Init.vbus_sensing_enable = DISABLE;     /* la F4 se présente dès qu'elle est alimentée */
  hpcd.Init.use_dedicated_ep1 = DISABLE;
  if (HAL_PCD_Init(&hpcd) != HAL_OK) return USBD_FAIL;
  /* FIFO de 1,25 Ko (320 mots) : réception 128, EP0 64, données (EP1) 64, notifications (EP2) 64 */
  HAL_PCDEx_SetRxFiFo(&hpcd, 0x80);
  HAL_PCDEx_SetTxFiFo(&hpcd, 0, 0x40);
  HAL_PCDEx_SetTxFiFo(&hpcd, 1, 0x40);
  HAL_PCDEx_SetTxFiFo(&hpcd, 2, 0x40);
  return USBD_OK;
}
USBD_StatusTypeDef USBD_LL_DeInit(USBD_HandleTypeDef *pdev) { return st(HAL_PCD_DeInit(pdev->pData)); }
USBD_StatusTypeDef USBD_LL_Start(USBD_HandleTypeDef *pdev) { return st(HAL_PCD_Start(pdev->pData)); }
USBD_StatusTypeDef USBD_LL_Stop(USBD_HandleTypeDef *pdev) { return st(HAL_PCD_Stop(pdev->pData)); }
USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *pdev, uint8_t ep, uint8_t type, uint16_t mps) { return st(HAL_PCD_EP_Open(pdev->pData, ep, mps, type)); }
USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *pdev, uint8_t ep) { return st(HAL_PCD_EP_Close(pdev->pData, ep)); }
USBD_StatusTypeDef USBD_LL_FlushEP(USBD_HandleTypeDef *pdev, uint8_t ep) { return st(HAL_PCD_EP_Flush(pdev->pData, ep)); }
USBD_StatusTypeDef USBD_LL_StallEP(USBD_HandleTypeDef *pdev, uint8_t ep) { return st(HAL_PCD_EP_SetStall(pdev->pData, ep)); }
USBD_StatusTypeDef USBD_LL_ClearStallEP(USBD_HandleTypeDef *pdev, uint8_t ep) { return st(HAL_PCD_EP_ClrStall(pdev->pData, ep)); }
uint8_t USBD_LL_IsStallEP(USBD_HandleTypeDef *pdev, uint8_t ep)
{
  PCD_HandleTypeDef *h = pdev->pData;
  return (ep & 0x80u) ? h->IN_ep[ep & 0x7Fu].is_stall : h->OUT_ep[ep & 0x7Fu].is_stall;
}
USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *pdev, uint8_t a) { return st(HAL_PCD_SetAddress(pdev->pData, a)); }
USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *pdev, uint8_t ep, uint8_t *p, uint32_t n) { return st(HAL_PCD_EP_Transmit(pdev->pData, ep, p, n)); }
USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *pdev, uint8_t ep, uint8_t *p, uint32_t n) { return st(HAL_PCD_EP_Receive(pdev->pData, ep, p, n)); }
uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *pdev, uint8_t ep) { return HAL_PCD_EP_GetRxCount(pdev->pData, ep); }
void USBD_LL_Delay(uint32_t ms) { HAL_Delay(ms); }

/* mémoire de la classe CDC (une seule instance) */
void *USBD_static_malloc(uint32_t size) { static uint32_t m[(sizeof(USBD_CDC_HandleTypeDef) + 3u) / 4u]; (void)size; return m; }
void USBD_static_free(void *p) { (void)p; }
