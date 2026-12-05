/* STM32 Studio — firmware interpréteur pour 32F746GDISCOVERY
 * Le programme (blocs + écran) est envoyé par le studio sur le port COM du ST-Link,
 * enregistré en flash (secteur 7) et exécuté sans recompilation. */
#include "main.h"
#include "lvgl.h"

static void SystemClock_Config(void);

int main(void)
{
  SCB_EnableICache();          /* D-Cache laissé désactivé : framebuffers SDRAM et DMA audio cohérents */
  HAL_Init();
  SystemClock_Config();

  uart_init();
  uart_puts("\r\n@I " FW_NAME " " FW_VERSION " demarrage\r\n");
  port_init();
  if (audio_init() != 0) uart_puts("@W audio: WM8994 non detecte\r\n");
  interp_init();
  net_init();

  while (1) {
    net_poll();
    interp_poll();
    lv_timer_handler();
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
