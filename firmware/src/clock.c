/* clock.c — STM32 Studio : heure de la carte (pas de pile RTC sur la Discovery)
 * Sources : serveur NTP par Internet (pool.ntp.org), ou le studio (@T <secondes UNIX>) à la connexion.
 * Heure locale de la Tunisie : UTC+1, sans changement d'heure. Sert aussi aux dates des fichiers (FatFs). */
#include "main.h"
#include "ff.h"
#include "lwip/apps/sntp.h"

static uint32_t base_s, base_t; static int have, ntp_started;
#define TZ_OFFSET 3600

void clock_set_epoch(unsigned long sec)
{
  if (sec < 1700000000ul) return;
  base_s = (uint32_t)sec; base_t = HAL_GetTick();
  if (!have) uart_puts("@I heure reglee\r\n");
  have = 1;
}
int clock_valid(void) { return have; }
uint32_t clock_epoch(void) { return have ? base_s + (HAL_GetTick() - base_t) / 1000u : 0; }

void clock_start_ntp(void)
{
  if (ntp_started) return;
  ntp_started = 1;
  sntp_setoperatingmode(SNTP_OPMODE_POLL);
  sntp_setservername(0, "pool.ntp.org");
  sntp_init();
}

/* décomposition en date locale (algorithme jours -> civil) */
void clock_local(clock_tm_t *t)
{
  uint32_t e = clock_epoch() + (have ? TZ_OFFSET : 0);
  uint32_t days = e / 86400u, rem = e % 86400u;
  t->hour = (int)(rem / 3600u); t->min = (int)(rem / 60u % 60u); t->sec = (int)(rem % 60u);
  t->wday = (int)((days + 4u) % 7u);                       /* 1970-01-01 était un jeudi (0 = dimanche) */
  int32_t z = (int32_t)days + 719468, era = z / 146097;
  uint32_t doe = (uint32_t)(z - era * 146097);
  uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int32_t y = (int32_t)yoe + era * 400;
  uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  t->day = (int)(doy - (153 * mp + 2) / 5 + 1); t->mon = (int)(mp < 10 ? mp + 3 : mp - 9);
  t->year = (int)(y + (t->mon <= 2));
}

DWORD get_fattime(void)
{
  if (!have) return ((DWORD)(2026 - 1980) << 25) | (1u << 21) | (1u << 16);
  clock_tm_t t; clock_local(&t);
  return ((DWORD)(t.year - 1980) << 25) | ((DWORD)t.mon << 21) | ((DWORD)t.day << 16) | ((DWORD)t.hour << 11) | ((DWORD)t.min << 5) | ((DWORD)t.sec >> 1);
}
