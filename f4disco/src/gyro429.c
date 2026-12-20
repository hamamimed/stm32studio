/* gyro429.c — F4DISCO sur la 32F429IDISCOVERY : gyroscope 3 axes (L3GD20, ou I3G4250D sur les cartes récentes)
 * SPI5 partagé avec le réglage de l'écran (PF7 SCK, PF8 MISO, PF9 MOSI), sélection PC1. Mode SPI 3 pour le gyroscope,
 * mode 0 pour l'ILI9341 : la polarité est changée à chaque échange. Mesures en °/s (gamme ±500 °/s, 95 mesures/s),
 * zéro pris au démarrage (carte immobile) ou sur demande (!GYRO Z). */
#include "f4.h"
#include <string.h>
#include <stdlib.h>

static SPI_HandleTypeDef *spi;
static const char *name = "aucun"; static uint8_t who;
static float zero[3]; static uint16_t per; static uint32_t t_last;

static void mode3(int on)                  /* CPOL = CPHA = 1 pour le gyroscope ; 0 pour l'écran */
{
  while (SPI5->SR & SPI_SR_BSY) { }
  SPI5->CR1 &= ~SPI_CR1_SPE;
  if (on) SPI5->CR1 |= SPI_CR1_CPOL | SPI_CR1_CPHA; else SPI5->CR1 &= ~(SPI_CR1_CPOL | SPI_CR1_CPHA);
  SPI5->CR1 |= SPI_CR1_SPE;
}
/* échange octet par octet sur les registres (sans la HAL) : on vide d'abord ce que l'écran a laissé
 * dans le registre de réception (octets reçus pendant ses envois, drapeau OVR) */
static void xfer(uint8_t *tx, uint8_t *rx, int n)
{
  (void)spi;
  mode3(1);
  while (SPI5->SR & SPI_SR_RXNE) (void)SPI5->DR;
  (void)SPI5->SR;
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_RESET);
  for (int i = 0; i < n; i++) {
    uint32_t t0 = HAL_GetTick();
    while (!(SPI5->SR & SPI_SR_TXE)) if (HAL_GetTick() - t0 > 2) break;
    *(volatile uint8_t *)&SPI5->DR = tx[i];
    while (!(SPI5->SR & SPI_SR_RXNE)) if (HAL_GetTick() - t0 > 2) break;
    rx[i] = *(volatile uint8_t *)&SPI5->DR;
  }
  while (SPI5->SR & SPI_SR_BSY) { }
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_SET);
  mode3(0);
}
static uint8_t rd(uint8_t r) { uint8_t t[2] = { (uint8_t)(0x80u | r), 0 }, x[2] = {0}; xfer(t, x, 2); return x[1]; }
static void wr(uint8_t r, uint8_t v) { uint8_t t[2] = { r, v }, x[2]; xfer(t, x, 2); }
static void raw(float *v)                  /* °/s, sans le zéro */
{
  uint8_t t[7] = { 0xC0u | 0x28u }, x[7] = {0};      /* lecture, adresse qui avance : OUT_X_L .. OUT_Z_H */
  xfer(t, x, 7);
  for (int k = 0; k < 3; k++) v[k] = (float)(int16_t)(x[1 + 2 * k] | (x[2 + 2 * k] << 8)) * 0.0175f;   /* 17,5 m°/s par unité */
}
static void calib(void)
{
  float s[3] = {0, 0, 0}, v[3];
  for (int i = 0; i < 32; i++) { HAL_Delay(11); raw(v); for (int k = 0; k < 3; k++) s[k] += v[k]; }
  for (int k = 0; k < 3; k++) zero[k] = s[k] / 32.f;
}
void gyro_init(SPI_HandleTypeDef *h)
{
  spi = h;
  GPIO_InitTypeDef g = {0};
  __HAL_RCC_GPIOC_CLK_ENABLE();
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_SET);
  g.Pin = GPIO_PIN_1; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOC, &g);
  HAL_Delay(10);
  uint8_t w = 0;                                         /* WHO_AM_I ; la 1re lecture après le passage en mode 3 revient vide */
  for (int i = 0; i < 4 && (w == 0 || w == 0xFF); i++) { w = rd(0x0F); HAL_Delay(2); }
  who = w;
  name = w == 0xD4 ? "L3GD20" : w == 0xD3 ? "I3G4250D" : w == 0xD7 ? "L3GD20H" : "aucun";
  if (!strcmp(name, "aucun")) return;
  wr(0x23, 0x10);                                        /* ±500 °/s */
  wr(0x20, 0x0F);                                        /* marche, X Y Z, 95 Hz */
  HAL_Delay(250);                                        /* démarrage du capteur */
  calib();
}
const char *gyro_name(void) { return name; }
static void send(void)
{
  if (!strcmp(name, "aucun")) { replyf("$ERR GYRO : pas de gyroscope (WHO_AM_I = 0x%02X, maintenant 0x%02X)", who, rd(0x0F)); return; }
  float v[3], d[3]; raw(v);
  for (int k = 0; k < 3; k++) d[k] = v[k] - zero[k];
  /* carte immobile (moins de 1,5 °/s sur les 3 axes) : le zéro suit lentement la dérive du capteur (température) */
  if (d[0] > -1.5f && d[0] < 1.5f && d[1] > -1.5f && d[1] < 1.5f && d[2] > -1.5f && d[2] < 1.5f)
    for (int k = 0; k < 3; k++) zero[k] += 0.01f * d[k];
  replyf("$GYRO %.1f %.1f %.1f", (double)d[0], (double)d[1], (double)d[2]);
}
/* !GYRO : une mesure ; !GYRO ms : une mesure toutes les ms (10 au moins) ; !GYRO 0 : arrêt ; !GYRO Z : nouveau zéro */
void gyro_cmd(const char *a)
{
  if (a && (a[0] == 'Z' || a[0] == 'z')) {
    if (strcmp(name, "aucun")) calib();
    send(); return;
  }
  if (a) { int ms = atoi(a); per = (uint16_t)(ms <= 0 ? 0 : ms < 10 ? 10 : ms > 60000 ? 60000 : ms); t_last = HAL_GetTick(); }
  send();
}
void gyro_poll(uint32_t now) { if (per && now - t_last >= per) { t_last = now; send(); } }
void gyro_stop(void) { per = 0; }
