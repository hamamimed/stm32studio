/* LVGL v9 sur 32F746GDISCOVERY : LTDC RGB565 + tactile FT5336
 * Double tampon en SDRAM : LVGL dessine dans le tampon caché, puis le LTDC bascule
 * dessus pendant le retour vertical (pas de parasites, pas de déchirure).
 * La SDRAM est déclarée en mémoire « Normal » par le MPU : sans cela, le Cortex-M7 la traite
 * en « Device » et les accès non alignés de LVGL (RGB565) provoquent un HardFault.
 * lv_conf.h : LV_COLOR_DEPTH 16 */
#include "main.h"
#include "lvgl.h"
#include "stm32746g_discovery_lcd.h"
#include "stm32746g_discovery_ts.h"

#define W 480
#define H 272
#define FB_SIZE (W * H * 2u)
#define FB0 (LCD_FB_START_ADDRESS)
#define FB1 (LCD_FB_START_ADDRESS + FB_SIZE)

extern LTDC_HandleTypeDef hLtdcHandler;
static lv_display_t *disp;
static volatile uint8_t swap_pending;
static volatile uint32_t swap_t0;
static uint8_t swap_timeouts;

/* SDRAM 0xC0000000 (8 Mo) : mémoire normale, non cachée, non exécutable */
static void s_mpu_sdram(void)
{
  MPU_Region_InitTypeDef r = {0};
  HAL_MPU_Disable();
  r.Enable = MPU_REGION_ENABLE;
  r.Number = MPU_REGION_NUMBER0;
  r.BaseAddress = 0xC0000000;
  r.Size = MPU_REGION_SIZE_8MB;
  r.SubRegionDisable = 0x00;
  r.TypeExtField = MPU_TEX_LEVEL1;               /* TEX=1, C=0, B=0 : Normal non cachée */
  r.AccessPermission = MPU_REGION_FULL_ACCESS;
  r.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  r.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
  r.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  r.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
  HAL_MPU_ConfigRegion(&r);
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

static void s_flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
  (void)a;
  if (!lv_display_flush_is_last(d)) { lv_display_flush_ready(d); return; }
  /* nouvelle image complète : bascule au prochain retour vertical */
  swap_t0 = HAL_GetTick();
  swap_pending = 1;
  HAL_LTDC_SetAddress_NoReload(&hLtdcHandler, (uint32_t)px, 0);
  HAL_LTDC_Reload(&hLtdcHandler, LTDC_RELOAD_VERTICAL_BLANKING);
}

/* Appelé par LVGL avant de réutiliser un tampon : attend la bascule, 60 ms au plus */
static void s_flush_wait(lv_display_t *d)
{
  (void)d;
  while (swap_pending) {
    if (HAL_GetTick() - swap_t0 > 60u) {
      swap_pending = 0;
      hLtdcHandler.Instance->SRCR = LTDC_SRCR_IMR;   /* bascule immédiate */
      if (swap_timeouts < 3) { swap_timeouts++; uart_puts("@W LTDC: pas d'interruption de bascule\r\n"); }
    }
  }
}

void HAL_LTDC_ReloadEventCallback(LTDC_HandleTypeDef *h)
{
  (void)h;
  swap_pending = 0;
  if (disp) lv_display_flush_ready(disp);
}

void LTDC_IRQHandler(void) { HAL_LTDC_IRQHandler(&hLtdcHandler); }

static void s_touch(lv_indev_t *i, lv_indev_data_t *data)
{
  TS_StateTypeDef ts;
  (void)i;
  BSP_TS_GetState(&ts);
  if (ts.touchDetected) {
    data->point.x = ts.touchX[0];
    data->point.y = ts.touchY[0];
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

static uint32_t s_tick(void) { return HAL_GetTick(); }

void port_init(void)
{
  s_mpu_sdram();
  BSP_LCD_Init();                              /* initialise aussi la SDRAM */
  uart_net_ready();
  for (uint32_t i = 0; i < FB_SIZE / 2u; i++) {   /* deux tampons à noir */
    ((volatile uint32_t *)FB0)[i] = 0;
  }
  BSP_LCD_LayerRgb565Init(0, FB0);
  BSP_LCD_SelectLayer(0);
  BSP_LCD_DisplayOn();
  HAL_NVIC_SetPriority(LTDC_IRQn, 6, 0);
  HAL_NVIC_EnableIRQ(LTDC_IRQn);
  if (BSP_TS_Init(W, H) != TS_OK) uart_puts("@W tactile non detecte\r\n");

  lv_init();
  lv_tick_set_cb(s_tick);
  disp = lv_display_create(W, H);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(disp, (void *)FB0, (void *)FB1, FB_SIZE, LV_DISPLAY_RENDER_MODE_DIRECT);
  lv_display_set_flush_cb(disp, s_flush);
  lv_display_set_flush_wait_cb(disp, s_flush_wait);

  lv_indev_t *t = lv_indev_create();
  lv_indev_set_type(t, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(t, s_touch);
}
