/* qspi.c — STM32 Studio : flash QSPI 16 Mo de la carte (disque 1:)
 * Selon la révision de la carte, la puce est une Micron N25Q128A ou une Winbond W25Q128J.
 * Le pilote BSP de ST est compilé deux fois (voir Makefile : BSP_QSPI_* et BSPW_QSPI_*),
 * et la bonne version est choisie au démarrage d'après l'identifiant JEDEC de la puce. */
#include "main.h"
#include <string.h>

#define QSPI_OK 0
uint8_t BSP_QSPI_Init(void);  uint8_t BSP_QSPI_DeInit(void);
uint8_t BSP_QSPI_Read(uint8_t *p, uint32_t a, uint32_t n);
uint8_t BSP_QSPI_Write(uint8_t *p, uint32_t a, uint32_t n);
uint8_t BSP_QSPI_Erase_Block(uint32_t a);
uint8_t BSPW_QSPI_Init(void); uint8_t BSPW_QSPI_DeInit(void);
uint8_t BSPW_QSPI_Read(uint8_t *p, uint32_t a, uint32_t n);
uint8_t BSPW_QSPI_Write(uint8_t *p, uint32_t a, uint32_t n);
uint8_t BSPW_QSPI_Erase_Block(uint32_t a);
uint8_t BSP_QSPI_EnableMemoryMappedMode(void); uint8_t BSPW_QSPI_EnableMemoryMappedMode(void);
extern QSPI_HandleTypeDef QSPIHandle, QSPIHandleW;

static int chip = -1;          /* -1 pas encore testé, 0 absente, 1 Micron, 2 Winbond */

static int read_jedec(QSPI_HandleTypeDef *h, uint8_t id[3])
{
  QSPI_CommandTypeDef c = {0};
  c.InstructionMode = QSPI_INSTRUCTION_1_LINE; c.Instruction = 0x9F;
  c.AddressMode = QSPI_ADDRESS_NONE; c.AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE;
  c.DataMode = QSPI_DATA_1_LINE; c.DummyCycles = 0; c.NbData = 3;
  c.DdrMode = QSPI_DDR_MODE_DISABLE; c.DdrHoldHalfCycle = QSPI_DDR_HHC_ANALOG_DELAY; c.SIOOMode = QSPI_SIOO_INST_EVERY_CMD;
  if (HAL_QSPI_Command(h, &c, 100) != HAL_OK) return -1;
  return HAL_QSPI_Receive(h, id, 100) == HAL_OK ? 0 : -1;
}

int qspi_init(void)
{
  uint8_t id[3] = {0};
  if (chip >= 0) return chip ? 0 : -1;
  chip = 0;
  if (BSP_QSPI_Init() == QSPI_OK && !read_jedec(&QSPIHandle, id) && id[0] == 0x20) chip = 1;
  else {
    BSP_QSPI_DeInit();
    if (BSPW_QSPI_Init() == QSPI_OK && !read_jedec(&QSPIHandleW, id) && id[0] == 0xEF) chip = 2;
  }
  uart_puts(chip == 1 ? "@I Flash QSPI : Micron N25Q128A 16 Mo\r\n" :
            chip == 2 ? "@I Flash QSPI : Winbond W25Q128J 16 Mo\r\n" : "@W Flash QSPI non detectee\r\n");
  return chip ? 0 : -1;
}

/* ---- mode « memory-mapped » : la flash est lue (et le code de la partie 2 exécuté) à 0x90000000 ----
 * Une écriture ou un effacement le coupe le temps de l'opération : pendant ce temps, seul du code
 * en flash interne doit s'exécuter (voir fw2.c). */
static int mapped;
/* le décodage MP3 tourne dans l'interruption SPDIF_RX, dont le code est dans la partie QSPI (media.c) : elle est
 * bloquée tant que la flash n'est plus lisible (écriture, effacement), sinon MemManage si un MP3 joue pendant une
 * écriture sur le disque 1: */
static int dec_held;
static QSPI_HandleTypeDef *hq(void) { return chip == 1 ? &QSPIHandle : &QSPIHandleW; }

int qspi_map(void)        /* (unmap est fait AVANT toute commande indirecte : port_mpu_qspi(0) d'abord) */
{
  if (chip <= 0) return -1;
  if (mapped) return 0;
  mapped = (chip == 1 ? BSP_QSPI_EnableMemoryMappedMode() : BSPW_QSPI_EnableMemoryMappedMode()) == QSPI_OK;
  port_mpu_qspi(mapped);
  if (mapped && dec_held) { dec_held = 0; NVIC_EnableIRQ(SPDIF_RX_IRQn); }
  return mapped ? 0 : -1;
}
static void unmap(void)
{
  if (!mapped) return;
  if (NVIC_GetEnableIRQ(SPDIF_RX_IRQn)) { NVIC_DisableIRQ(SPDIF_RX_IRQn); dec_held = 1; __DSB(); __ISB(); }
  port_mpu_qspi(0);                                      /* plus aucun accès (même spéculatif) à 0x90000000 */
  QSPI_HandleTypeDef *h = hq();
  if (HAL_QSPI_Abort(h) != HAL_OK) {                     /* secours : abandon manuel */
    uint32_t t0 = HAL_GetTick();
    SET_BIT(h->Instance->CR, QUADSPI_CR_ABORT);
    while ((h->Instance->SR & QUADSPI_SR_BUSY) && HAL_GetTick() - t0 < 10u) {}
    h->Instance->FCR = QUADSPI_FCR_CTCF;
    CLEAR_BIT(h->Instance->CCR, QUADSPI_CCR_FMODE);
  }
  h->State = HAL_QSPI_STATE_READY; __HAL_UNLOCK(h);
  mapped = 0;
}
static void remap(uint32_t a, uint32_t n)
{
  qspi_map();
  if (SCB->CCR & SCB_CCR_DC_Msk) SCB_InvalidateDCache_by_Addr((uint32_t *)(QSPI_BASE_ADDR(a) & ~31u), (int32_t)(n + 64u));   /* plus d'anciennes données en cache */
}

int qspi_chip(void) { return chip; }
/* lecture sans passer par le mode memory-mapped (diagnostic : appelé seulement depuis du code interne) */
int qspi_read_indirect(uint8_t *p, uint32_t a, uint32_t n)
{
  if (chip <= 0) return -1;
  int was = mapped; unmap();
  int r = (chip == 1 ? BSP_QSPI_Read(p, a, n) : BSPW_QSPI_Read(p, a, n)) == QSPI_OK ? 0 : -1;
  if (was) remap(a, n);
  return r;
}

int qspi_read(uint8_t *p, uint32_t a, uint32_t n)
{
  if (chip <= 0) return -1;
  if (mapped) { memcpy(p, (const void *)QSPI_BASE_ADDR(a), n); return 0; }
  return (chip == 1 ? BSP_QSPI_Read(p, a, n) : BSPW_QSPI_Read(p, a, n)) == QSPI_OK ? 0 : -1;
}
int qspi_write(const uint8_t *p, uint32_t a, uint32_t n)
{
  if (chip <= 0) return -1;
  int was = mapped; unmap();
  int r = (chip == 1 ? BSP_QSPI_Write((uint8_t *)p, a, n) : BSPW_QSPI_Write((uint8_t *)p, a, n)) == QSPI_OK ? 0 : -1;
  if (was) remap(a, n);
  return r;
}
int qspi_erase4k(uint32_t a)
{
  if (chip <= 0) return -1;
  int was = mapped; unmap();
  int r = (chip == 1 ? BSP_QSPI_Erase_Block(a) : BSPW_QSPI_Erase_Block(a)) == QSPI_OK ? 0 : -1;
  if (was) remap(a, 4096u);
  return r;
}
