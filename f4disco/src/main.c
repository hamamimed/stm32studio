/* main.c — F4DISCO : coprocesseur USB de STM32 Studio pour la STM32F4DISCOVERY (STM32F407VG, carte MB997)
 * Branchée par sa prise micro-USB CN5 (USB OTG FS, appareil CDC) sur la prise CN13 de la 32F746GDISCOVERY.
 * Horloge : quartz 8 MHz -> PLL -> 168 MHz (USB 48 MHz). */
#include "f4.h"
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_cdc.h"
#include "usbd_cdc_if.h"

static void clock_168(void)
{
  RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
  o.OscillatorType = RCC_OSCILLATORTYPE_HSE; o.HSEState = RCC_HSE_ON;
  o.PLL.PLLState = RCC_PLL_ON; o.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  o.PLL.PLLM = 8; o.PLL.PLLN = 336; o.PLL.PLLP = RCC_PLLP_DIV2; o.PLL.PLLQ = 7;   /* 168 MHz, USB 48 MHz */
  if (HAL_RCC_OscConfig(&o) != HAL_OK) for (;;) {}
  c.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; c.AHBCLKDivider = RCC_SYSCLK_DIV1;
  c.APB1CLKDivider = RCC_HCLK_DIV4; c.APB2CLKDivider = RCC_HCLK_DIV2;          /* 42 / 84 MHz */
  if (HAL_RCC_ClockConfig(&c, FLASH_LATENCY_5) != HAL_OK) for (;;) {}
  /* PLLI2S : 1 MHz x 258 / 3 = 86 MHz pour I2S2 (micro, 1,024 MHz) et I2S3 (casque, 48 kHz) */
  RCC_PeriphCLKInitTypeDef p = {0};
  p.PeriphClockSelection = RCC_PERIPHCLK_I2S; p.PLLI2S.PLLI2SN = 258; p.PLLI2S.PLLI2SR = 3;
  HAL_RCCEx_PeriphCLKConfig(&p);
  __HAL_FLASH_PREFETCH_BUFFER_ENABLE(); __HAL_FLASH_INSTRUCTION_CACHE_ENABLE(); __HAL_FLASH_DATA_CACHE_ENABLE();
}

void SysTick_Handler(void) { HAL_IncTick(); }
#ifdef BOARD_F429
void HardFault_Handler(void) { GPIOG->ODR |= GPIO_PIN_14; for (;;) {} }     /* LED rouge fixe (PG14) */
#else
void HardFault_Handler(void) { GPIOD->ODR |= GPIO_PIN_14; for (;;) {} }     /* LED rouge fixe */
#endif

int main(void)
{
  HAL_Init();
  clock_168();
  board_init();
  audio_init();
#ifdef BOARD_F429
  lcd_init();
#endif
  /* petit salut : les 4 LED s'allument tour à tour */
  for (int k = 0; k < 4; k++) { led_set(k, 1); HAL_Delay(80); led_set(k, 0); }
  USBD_Init(&hUsb, &FS_Desc, DEVICE_FS);
  USBD_RegisterClass(&hUsb, &USBD_CDC);
  USBD_CDC_RegisterInterface(&hUsb, &CDC_fops);
  USBD_Start(&hUsb);
  uint32_t last = HAL_GetTick();
  for (;;) {
    uint32_t now = HAL_GetTick();
    proto_poll();
    if (now != last) {
      last = now; btn_poll(now); io_poll_ms(now); io_adc_poll(now); acc_poll(now);
#ifdef BOARD_F429
      lcd_touch_poll(now); gyro_poll(now);
#endif
    }
    mic_poll(now);
    cdc_poll();
  }
}
