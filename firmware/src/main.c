/* STM32 Studio — firmware interpréteur pour 32F746GDISCOVERY
 * Le programme (blocs + écran) est envoyé par le studio sur le port COM du ST-Link,
 * enregistré en flash (secteur 7) et exécuté sans recompilation. */
#include "main.h"
#include <string.h>
#include "lvgl.h"

static void SystemClock_Config(void);

static void status_ok(void) { strcpy(fw2_status, "interface demarree"); }

int main(void)
{
  port_mpu();                  /* SDRAM et SRAM non cachées */
  SCB_EnableICache();
#if FW_SPLIT
  SCB_EnableDCache();          /* code et constantes lus dans la flash QSPI */
#endif
  HAL_Init();
  SystemClock_Config();

  uart_init();
  uart_puts("\r\n@I " FW_NAME " " FW_VERSION " demarrage\r\n");
  wdg_start();                 /* chien de garde 32 s : un blocage redémarre en mode sans échec */
  port_init();                 /* SDRAM, écran, tactile (pilotes en flash interne) */
  fw2_init();                  /* flash QSPI en lecture directe + contrôle de la partie 2 (LVGL…) */
  if (ui_ok) { uart_puts(FW_SPLIT ? "@I demarrage de l'interface LVGL (flash QSPI)\r\n" : "@I demarrage de l'interface LVGL\r\n"); uart_flush(50); port_ui_init(); uart_puts("@I interface LVGL prete\r\n"); }
  if (audio_init() != 0) uart_puts("@W audio: WM8994 non detecte\r\n");
  interp_init();
  net_init();
  usbh_init();                 /* clé USB sur CN13 (lecteur 2:) */
  app_boot();                  /* trajet interrompu par la coupure du contact -> historique */

  uint32_t loops = 0;
  while (1) {
    wdg_kick();
    if (ui_ok && boot_stage == 'U' && ++loops > 200u) { boot_stage = 'L'; status_ok(); }
    net_poll();
    interp_poll();
    usbh_poll();
    if (!ui_ok) continue;                            /* partie QSPI absente : réseau, explorateur et @FW2 seulement */
    media_poll();
    if (!media_video_active()) lv_timer_handler();   /* LVGL suspendu pendant une vidéo */
  }
}

/* 216 MHz depuis le quartz 25 MHz (repris du template ST STM32746G-Discovery) */
static void SystemClock_Config(void)
{
  RCC_ClkInitTypeDef clk = {0};
  RCC_OscInitTypeDef osc = {0};

  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.HSIState = RCC_HSI_OFF;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLM = 25;
  osc.PLL.PLLN = 432;
  osc.PLL.PLLP = RCC_PLLP_DIV2;
  osc.PLL.PLLQ = 9;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();
  if (HAL_PWREx_EnableOverDrive() != HAL_OK) Error_Handler();

  clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV4;
  clk.APB2CLKDivider = RCC_HCLK_DIV2;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_7) != HAL_OK) Error_Handler();
}

void Error_Handler(void)
{
  __disable_irq();
  /* LD1 clignote rapidement */
  __HAL_RCC_GPIOI_CLK_ENABLE();
  GPIOI->MODER = (GPIOI->MODER & ~(3u << 2)) | (1u << 2);
  while (1) { GPIOI->ODR ^= (1u << 1); for (volatile uint32_t i = 0; i < 3000000; i++); }
}
