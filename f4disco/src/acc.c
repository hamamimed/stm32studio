/* acc.c — F4DISCO : accéléromètre de la carte (LIS3DSH sur les MB997C et suivantes, LIS302DL sur les MB997B)
 * Mesures en mg (1000 = 1 g), gamme ±2 g, 100 mesures par seconde. */
#include "f4.h"
#include <string.h>
#include <stdlib.h>

static int started; static uint16_t per; static uint32_t t_last;
static void start(void)
{
  if (started) return;
  if (!strcmp(acc_name(), "LIS3DSH")) { acc_wr(0x20, 0x67); acc_wr(0x24, 0x00); }   /* 100 Hz, X Y Z ; ±2 g */
  else if (!strcmp(acc_name(), "LIS302DL")) acc_wr(0x20, 0x47);                     /* marche, 100 Hz, X Y Z, ±2,3 g */
  HAL_Delay(20);
  started = 1;
}
static int read(int *x, int *y, int *z)
{
  if (!strcmp(acc_name(), "LIS3DSH")) {
    int16_t v[3];
    for (int k = 0; k < 3; k++) v[k] = (int16_t)(acc_rd((uint8_t)(0x28 + 2 * k)) | (acc_rd((uint8_t)(0x29 + 2 * k)) << 8));
    *x = v[0] * 6 / 100; *y = v[1] * 6 / 100; *z = v[2] * 6 / 100;            /* 0,06 mg par unité */
    return 1;
  }
  if (!strcmp(acc_name(), "LIS302DL")) {
    *x = (int8_t)acc_rd(0x29) * 18; *y = (int8_t)acc_rd(0x2B) * 18; *z = (int8_t)acc_rd(0x2D) * 18;   /* 18 mg par unité */
    return 1;
  }
  return 0;
}
static void send(void)
{
  int x, y, z;
  if (read(&x, &y, &z)) replyf("$ACC %d %d %d", x, y, z); else reply("$ERR ACC : pas d'accelerometre");
}
/* !ACC : une mesure ; !ACC ms : une mesure toutes les ms (10 au moins) ; !ACC 0 : arrêt */
void acc_cmd(const char *a)
{
  start();
  if (a) { int ms = atoi(a); per = (uint16_t)(ms <= 0 ? 0 : ms < 10 ? 10 : ms > 60000 ? 60000 : ms); t_last = HAL_GetTick(); }
  send();
}
void acc_poll(uint32_t now) { if (per && now - t_last >= per) { t_last = now; send(); } }
void acc_stop(void) { per = 0; }
