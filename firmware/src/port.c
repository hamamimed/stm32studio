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

/* Régions MPU (appelé avant d'activer le D-cache) :
 *   0  0x60000000 512 Mo       : sans accès (banque FMC 1 non câblée)
 *   1  0x80000000 512 Mo       : sans accès (dont la QSPI au-delà de 16 Mo)
 *      gardes : sinon, D-cache actif (SPLIT), le Cortex-M7 peut lire par spéculation une zone externe non câblée,
 *      ce qui fige le bus (plus rien ne tourne, même SysTick ; seul le chien de garde redémarre) — ST AN4861
 *   2  SDRAM 0xC0000000 8 Mo   : normale, non cachée, non exécutable (framebuffers, DMA)
 *   3  SRAM  0x20000000 512 Ko : normale, non cachée (tampons DMA Ethernet / SD / SAI cohérents)
 *   4  QSPI  0x90000000 16 Mo  : normale, cache write-through, exécutable, lecture seule (prioritaire sur 1)
 * Le D-cache ne sert donc qu'aux flashs (interne et QSPI), où se trouvent code, polices et constantes. */
static void region(uint8_t n, uint32_t base, uint8_t size, uint8_t tex, uint8_t c, uint8_t ap, uint8_t xn)
{
  MPU_Region_InitTypeDef r = {0};
  r.Enable = MPU_REGION_ENABLE; r.Number = n; r.BaseAddress = base; r.Size = size; r.SubRegionDisable = 0;
  r.TypeExtField = tex; r.AccessPermission = ap; r.DisableExec = xn;
  r.IsShareable = MPU_ACCESS_NOT_SHAREABLE; r.IsCacheable = c; r.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
  HAL_MPU_ConfigRegion(&r);
}
void port_mpu(void)
{
  HAL_MPU_Disable();
  region(MPU_REGION_NUMBER0, 0x60000000u, MPU_REGION_SIZE_512MB, MPU_TEX_LEVEL0, MPU_ACCESS_NOT_CACHEABLE, MPU_REGION_NO_ACCESS, MPU_INSTRUCTION_ACCESS_DISABLE);
  region(MPU_REGION_NUMBER1, 0x80000000u, MPU_REGION_SIZE_512MB, MPU_TEX_LEVEL0, MPU_ACCESS_NOT_CACHEABLE, MPU_REGION_NO_ACCESS, MPU_INSTRUCTION_ACCESS_DISABLE);
  region(MPU_REGION_NUMBER2, 0xC0000000u, MPU_REGION_SIZE_8MB, MPU_TEX_LEVEL1, MPU_ACCESS_NOT_CACHEABLE, MPU_REGION_FULL_ACCESS, MPU_INSTRUCTION_ACCESS_DISABLE);
  region(MPU_REGION_NUMBER3, 0x20000000u, MPU_REGION_SIZE_512KB, MPU_TEX_LEVEL1, MPU_ACCESS_NOT_CACHEABLE, MPU_REGION_FULL_ACCESS, MPU_INSTRUCTION_ACCESS_ENABLE);
#if FW_SPLIT
  region(MPU_REGION_NUMBER4, 0x90000000u, MPU_REGION_SIZE_16MB, MPU_TEX_LEVEL0, MPU_ACCESS_CACHEABLE, MPU_REGION_PRIV_RO_URO, MPU_INSTRUCTION_ACCESS_ENABLE);
#else
  region(MPU_REGION_NUMBER4, 0x90000000u, MPU_REGION_SIZE_16MB, MPU_TEX_LEVEL0, MPU_ACCESS_NOT_CACHEABLE, MPU_REGION_NO_ACCESS, MPU_INSTRUCTION_ACCESS_DISABLE);  /* jamais lue directement */
#endif
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

/* pendant une écriture QSPI, la région 2 devient « strongly ordered », sans accès ni exécution :
 * le Cortex-M7 n'y fait alors aucune lecture spéculative (recommandation ST, AN4760) */
void port_mpu_qspi(int mapped)
{
  __DMB();
  MPU->RNR = MPU_REGION_NUMBER4;
  MPU->RBAR = 0x90000000u;
  MPU->RASR = mapped
    ? ((uint32_t)MPU_REGION_PRIV_RO_URO << MPU_RASR_AP_Pos) | MPU_RASR_C_Msk | ((uint32_t)MPU_REGION_SIZE_16MB << MPU_RASR_SIZE_Pos) | MPU_RASR_ENABLE_Msk
    : MPU_RASR_XN_Msk | ((uint32_t)MPU_REGION_NO_ACCESS << MPU_RASR_AP_Pos) | ((uint32_t)MPU_REGION_SIZE_16MB << MPU_RASR_SIZE_Pos) | MPU_RASR_ENABLE_Msk;
  __DSB(); __ISB();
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
  swap_pending = 0;      /* LVGL constate la fin de bascule dans s_flush_wait (aucun appel LVGL ici : */
}                        /* l'interruption peut tomber pendant une écriture QSPI) */

void LTDC_IRQHandler(void) { HAL_LTDC_IRQHandler(&hLtdcHandler); }

/* toucher simulé depuis le PC (@TAP / @DRAG, essais) : glissement de (x0,y0) à (x1,y1) en ms millisecondes */
static volatile struct { int x0, y0, x1, y1; uint32_t t0, ms; int on; } inj;
void port_touch_inject(int x0, int y0, int x1, int y1, uint32_t ms)
{
  inj.on = 0; inj.x0 = x0; inj.y0 = y0; inj.x1 = x1; inj.y1 = y1; inj.ms = ms ? ms : 1; inj.t0 = HAL_GetTick(); inj.on = 1;
}
static void s_touch(lv_indev_t *i, lv_indev_data_t *data)
{
  TS_StateTypeDef ts;
  (void)i;
  if (inj.on) {
    uint32_t t = HAL_GetTick() - inj.t0;
    if (t <= inj.ms + 60u) {                       /* reste appuyé 60 ms au point d'arrivée */
      uint32_t u = t > inj.ms ? inj.ms : t;
      data->point.x = inj.x0 + (int32_t)((inj.x1 - inj.x0) * (int32_t)u / (int32_t)inj.ms);
      data->point.y = inj.y0 + (int32_t)((inj.y1 - inj.y0) * (int32_t)u / (int32_t)inj.ms);
      data->state = LV_INDEV_STATE_PRESSED; return;
    }
    inj.on = 0;
  }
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

/* ---- vidéo : LVGL suspendu, l'image est écrite directement dans des tampons d'écran ---- */
void port_video_begin(uint32_t fb)
{
  while (swap_pending) { if (HAL_GetTick() - swap_t0 > 60u) break; }      /* laisse finir une bascule LVGL */
  HAL_LTDC_SetAddress(&hLtdcHandler, fb, 0);
}
void port_video_show(uint32_t fb)
{
  HAL_LTDC_SetAddress_NoReload(&hLtdcHandler, fb, 0);
  HAL_LTDC_Reload(&hLtdcHandler, LTDC_RELOAD_VERTICAL_BLANKING);
}
void port_video_end(void)
{
  HAL_LTDC_SetAddress(&hLtdcHandler, FB0, 0);
  swap_pending = 0;
  if (disp) { lv_display_flush_ready(disp); lv_obj_invalidate(lv_screen_active()); }   /* LVGL redessine tout */
}

/* SDRAM : le pilote ST (BSP) la règle pour 100 MHz, or le cœur à 216 MHz la cadence à 108 MHz.
 * MT48LC4M32B2-6A à 108 MHz (9,26 ns) : CAS 2 n'est garanti que jusqu'à 100 MHz -> CAS 3,
 * tRAS ≥ 42 ns -> 5 cycles (au lieu de 4), tXSR ≥ 70 ns -> 8 cycles (au lieu de 7).
 * Avec les valeurs d'origine, des bits du tas LVGL changeaient sous forte charge (animation Piston). */
static void sdram_108mhz(void)
{
  while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
  FMC_Bank5_6->SDCR[0] = (FMC_Bank5_6->SDCR[0] & ~FMC_SDCR1_CAS) | FMC_SDCR1_CAS_0 | FMC_SDCR1_CAS_1;
  FMC_Bank5_6->SDTR[0] = (FMC_Bank5_6->SDTR[0] & ~(FMC_SDTR1_TXSR | FMC_SDTR1_TRAS)) | (7u << FMC_SDTR1_TXSR_Pos) | (4u << FMC_SDTR1_TRAS_Pos);
  /* registre de mode de la puce : rafale 1, séquentielle, CAS 3, écriture simple */
  FMC_Bank5_6->SDCMR = (4u << FMC_SDCMR_MODE_Pos) | FMC_SDCMR_CTB1 | (0x230u << FMC_SDCMR_MRD_Pos);
  while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
}

void port_init(void)
{
  BSP_LCD_Init();                              /* initialise aussi la SDRAM */
  sdram_108mhz();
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
}

/* LVGL (en flash QSPI) : seulement si la partie 2 du firmware est valide */
void port_ui_init(void)
{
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
