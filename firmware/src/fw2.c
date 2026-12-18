/* fw2.c — STM32 Studio : firmware réparti entre la flash interne et la flash QSPI
 *
 * Flash interne (768 Ko) : démarrage, HAL, pilotes, FatFs, LwIP, serveur HTTP, interpréteur, audio.
 * Flash QSPI, 2 derniers Mo (0x90E00000) : LVGL + polices, lecteur MP3/vidéo, studio HTML intégré.
 *   Ce code est exécuté sur place (mode « memory-mapped », caches I et D actifs).
 *
 * Les deux parties sortent du même build : l'en-tête de la partie QSPI (taille + CRC32)
 * est recopié dans la flash interne (fw2_expect). Au démarrage, si la partie QSPI ne correspond pas,
 * l'écran graphique est désactivé et la carte cherche stm32studio-qspi.bin sur 0: puis 1:
 * pour l'installer. Sinon : commande @FW2 <fichier> (USB, réseau) ou page http://IP/.
 *
 * Règle : pendant une écriture QSPI (mode memory-mapped coupé), seul du code en flash interne tourne.
 *   - les interruptions (SysTick, LTDC, SAI, SDMMC, UART) n'appellent rien qui soit en QSPI ;
 *   - toute écriture du disque 1: part de code interne (sdfs, httpd, interp, fw2). */
#include "main.h"
#include "ff.h"
#include "stm32746g_discovery_lcd.h"
#include <string.h>

/* pas « const » : sinon gcc remplace les lectures par « ???? » au lieu de lire l'en-tête écrit par fw2pack.py */
fw2_hdr_t fw2_expect __attribute__((section(".fw2exp"), used)) = { {'?', '?', '?', '?'}, 0, 0, 0 };
int ui_ok;
crash_t crash_rec __attribute__((section(".noinit")));
crash_prog_t crash_prog __attribute__((section(".noinit")));
int skip_start;
void crash_prog_set(const char *name)
{
  uint32_t sk = crash_prog.magic == CRASH_MAGIC ? crash_prog.skips : 0;
  strncpy(crash_prog.name, name, sizeof crash_prog.name - 1); crash_prog.name[sizeof crash_prog.name - 1] = 0;
  crash_prog.magic = CRASH_MAGIC; crash_prog.skips = sk;
}
volatile uint32_t boot_stage __attribute__((section(".noinit")));
char fw2_status[160] = "demarrage";

/* ---------- chien de garde (IWDG, ~32 s) : un blocage complet redémarre la carte en mode sans échec ---------- */
void wdg_start(void)
{
  IWDG->KR = 0xCCCCu; IWDG->KR = 0x5555u;
  IWDG->PR = 6u;            /* /256 : 125 Hz */
  IWDG->RLR = 4000u;        /* 32 s */
  uint32_t t0 = HAL_GetTick();
  while (IWDG->SR && HAL_GetTick() - t0 < 100u) {}
  IWDG->KR = 0xAAAAu;
}
volatile uint32_t wdg_kick_t;                   /* dernier passage (détecteur de blocage, it.c) */
void wdg_kick(void) { IWDG->KR = 0xAAAAu; wdg_kick_t = HAL_GetTick() | 1u; }

static void hex8(char *d, uint32_t v) { for (int i = 0; i < 8; i++) { uint32_t k = (v >> (28 - 4 * i)) & 15u; d[i] = (char)(k < 10 ? '0' + k : 'A' + k - 10); } d[8] = 0; }
static void status(const char *a, const char *b)
{
  strncpy(fw2_status, a, sizeof fw2_status - 1); fw2_status[sizeof fw2_status - 1] = 0;
  if (b) strncat(fw2_status, b, sizeof fw2_status - 1 - strlen(fw2_status));
  uart_puts("@I FW2 etat : "); uart_puts(fw2_status); uart_puts("\r\n");
}

#define HDR   ((const fw2_hdr_t *)QSPI_BASE_ADDR(FW2_OFF))
#define BODY  ((const uint8_t *)QSPI_BASE_ADDR(FW2_OFF + 16u))
#ifndef IBUF
#define IBUF  ((uint8_t *)0xC0142000u)            /* 4 Ko en SDRAM */
#endif

static uint32_t crc32(uint32_t c, const uint8_t *p, uint32_t n)
{
  static uint32_t t[256]; static int init;
  if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t r = i; for (int k = 0; k < 8; k++) r = r & 1 ? 0xEDB88320u ^ (r >> 1) : r >> 1; t[i] = r; } init = 1; }
  c = ~c;
  while (n--) c = t[(c ^ *p++) & 0xFFu] ^ (c >> 8);
  return ~c;
}

/* ---------- écran sans LVGL (pilote BSP, police en flash interne) ---------- */
static int scr_on;
void fw2_screen(const char *l1, const char *l2)
{
  if (ui_ok) return;
  if (!scr_on) { BSP_LCD_SetBackColor(LCD_COLOR_BLACK); BSP_LCD_Clear(LCD_COLOR_BLACK); scr_on = 1;
    BSP_LCD_SetTextColor(LCD_COLOR_ORANGE); BSP_LCD_SetFont(&Font24);
    BSP_LCD_DisplayStringAt(0, 20, (uint8_t *)"STM32 Studio " FW_VERSION, CENTER_MODE); }
  BSP_LCD_SetFont(&Font16);
  BSP_LCD_SetTextColor(LCD_COLOR_BLACK); BSP_LCD_FillRect(0, 80, 480, 60);
  BSP_LCD_SetTextColor(LCD_COLOR_WHITE);
  if (l1) BSP_LCD_DisplayStringAt(0, 90, (uint8_t *)l1, CENTER_MODE);
  if (l2) BSP_LCD_DisplayStringAt(0, 115, (uint8_t *)l2, CENTER_MODE);
}
void fw2_screen_ip(const char *t)
{
  if (ui_ok || !scr_on) return;
  BSP_LCD_SetFont(&Font16);
  BSP_LCD_SetTextColor(LCD_COLOR_BLACK); BSP_LCD_FillRect(0, 230, 480, 30);
  BSP_LCD_SetTextColor(LCD_COLOR_CYAN); BSP_LCD_DisplayStringAt(0, 238, (uint8_t *)t, CENTER_MODE);
}
static void help_screen(void)
{
  fw2_screen("Partie QSPI du firmware absente ou ancienne", "Copier stm32studio-qspi.bin sur la microSD ou une cle USB");
  BSP_LCD_SetFont(&Font12); BSP_LCD_SetTextColor(LCD_COLOR_LIGHTGRAY);
  BSP_LCD_DisplayStringAt(0, 160, (uint8_t *)"ou ouvrir http://<IP de la carte>/ dans le navigateur,", CENTER_MODE);
  BSP_LCD_DisplayStringAt(0, 178, (uint8_t *)"ou commande @FW2 <fichier> sur le port COM du ST-Link", CENTER_MODE);
}

static int fw2_matches(const char *fn);
static int other_build;

/* ---------- vérification au démarrage ---------- */
static int check(void)
{
  if (memcmp(fw2_expect.magic, "FW2S", 4)) return 0;                 /* build sans partie QSPI ?! */
  if (memcmp(HDR, &fw2_expect, sizeof(fw2_hdr_t))) return 0;
  return crc32(0, BODY, fw2_expect.len) == fw2_expect.crc;
}

/* même contrôle sans le mode memory-mapped : distingue « contenu faux » et « lecture directe fausse » */
static int check_indirect(void)
{
  fw2_hdr_t h;
  if (qspi_read_indirect((uint8_t *)&h, FW2_OFF, sizeof h) || memcmp(&h, &fw2_expect, sizeof h)) return 0;
  uint32_t c = 0;
  for (uint32_t o = 0; o < fw2_expect.len; o += 4096u) {
    uint32_t n = fw2_expect.len - o < 4096u ? fw2_expect.len - o : 4096u;
    if (qspi_read_indirect(IBUF, FW2_OFF + 16u + o, n)) return 0;
    c = crc32(c, IBUF, n);
    wdg_kick();
  }
  return c == fw2_expect.crc;
}

static void diagnose(void)
{
  int ind = check_indirect();
  char t[64]; uint32_t w0 = ((const uint32_t *)HDR)[0], w1 = ((const uint32_t *)HDR)[1];
  if (ind) { status("contenu QSPI correct mais lecture directe (memory-mapped) fausse : ", NULL);
             hex8(t, w0); strcat(fw2_status, t); strcat(fw2_status, " "); hex8(t, w1); strcat(fw2_status, t); }
  else {
    fw2_hdr_t h; memset(&h, 0, sizeof h); qspi_read_indirect((uint8_t *)&h, FW2_OFF, sizeof h);
    if (memcmp(h.magic, "FW2S", 4)) status("partie QSPI absente", NULL);
    else if (memcmp(&h, &fw2_expect, sizeof h)) status("partie QSPI d'un autre build", NULL);
    else status("partie QSPI abimee (CRC faux)", NULL);
  }
}

int fw2_init(void)
{
  /* démarrage précédent : plantage ou blocage dans la partie QSPI ? -> mode sans échec */
  uint32_t csr = RCC->CSR; RCC->CSR |= RCC_CSR_RMVF;
  int safe = 0; char why[96] = "";
  if (crash_rec.magic == CRASH_MAGIC) {
    static const char *const K[] = {"HardFault", "MemManage", "BusFault", "UsageFault", "Blocage"};
    char h[9];
    strcpy(why, K[crash_rec.kind < 5u ? crash_rec.kind : 0u]); strcat(why, " PC="); hex8(h, crash_rec.pc); strcat(why, h);
    strcat(why, " LR="); hex8(h, crash_rec.lr); strcat(why, h); strcat(why, " CFSR="); hex8(h, crash_rec.cfsr); strcat(why, h);
    strcat(why, crash_rec.stage == 'U' ? " (init LVGL)" : crash_rec.stage == 'L' ? " (boucle)" : "");
    safe = (crash_rec.pc >= 0x90000000u || crash_rec.lr >= 0x90000000u || crash_rec.stage == 'U' || crash_rec.stage == 'L');
    if (crash_rec.count >= 2) safe = 1;
    if (crash_prog.magic == CRASH_MAGIC && crash_prog.name[0]) {
      strncat(why, " pendant ", sizeof why - strlen(why) - 1); strncat(why, crash_prog.name, sizeof why - strlen(why) - 1);
    }
    /* plantage dans la boucle : c'est presque toujours le programme affiché. On redémarre avec l'écran, mais sans
     * relancer le programme de démarrage ; le mode sans échec seulement si ça plante encore ainsi. */
    if (crash_rec.stage == 'L' && crash_rec.count < 2 && crash_rec.pc < 0x90000000u) {
      if (crash_prog.magic != CRASH_MAGIC) { crash_prog.magic = CRASH_MAGIC; crash_prog.skips = 0; crash_prog.name[0] = 0; }
      if (crash_prog.skips == 0) { safe = 0; skip_start = 1; }
      crash_prog.skips++;
    }
    crash_rec.magic = 0;
  } else if ((csr & RCC_CSR_IWDGRSTF) && (boot_stage == 'U' || boot_stage == 'L' || boot_stage == 'Q')) {
    strcpy(why, boot_stage == 'U' ? "blocage pendant l'init LVGL" : boot_stage == 'Q' ? "blocage pendant le controle QSPI" : "blocage dans la boucle");
    safe = 1;
  }
  if (why[0]) { uart_puts("@ERR demarrage precedent : "); uart_puts(why); uart_puts("\r\n"); }
#if !FW_SPLIT
  /* firmware en un seul fichier : tout est en flash interne, la QSPI ne sert qu'au disque 1: */
  qspi_init();
  if (safe) {
    ui_ok = 0;
    status("mode sans echec : l'interface a plante, ", why);
    fw2_screen("Mode sans echec : l'interface a plante", NULL);
    BSP_LCD_SetFont(&Font12); BSP_LCD_SetTextColor(LCD_COLOR_YELLOW);
    BSP_LCD_DisplayStringAt(0, 120, (uint8_t *)why, CENTER_MODE);
    BSP_LCD_SetTextColor(LCD_COLOR_LIGHTGRAY);
    BSP_LCD_DisplayStringAt(0, 160, (uint8_t *)"Recopier la ligne jaune pour Claude.", CENTER_MODE);
    BSP_LCD_DisplayStringAt(0, 178, (uint8_t *)"Couper puis remettre l'alimentation pour reessayer.", CENTER_MODE);
    boot_stage = 0;
    return 0;
  }
  ui_ok = 1;
  if (!skip_start && crash_prog.magic == CRASH_MAGIC) crash_prog.skips = 0;      /* démarrage propre */
  status("firmware en un seul fichier", NULL);
  fs_ready("1:");
  boot_stage = 'U';
  return 1;
#endif
  boot_stage = 'Q';
  if (qspi_init() || qspi_map()) { status("flash QSPI inaccessible", NULL); ui_ok = 0; help_screen(); return 0; }
  ui_ok = check();
  if (ui_ok && safe) {
    ui_ok = 0;
    status("mode sans echec : la partie QSPI a plante, ", why);
    fw2_screen("Mode sans echec : l'interface a plante", NULL);
    BSP_LCD_SetFont(&Font12); BSP_LCD_SetTextColor(LCD_COLOR_YELLOW);
    BSP_LCD_DisplayStringAt(0, 120, (uint8_t *)why, CENTER_MODE);
    BSP_LCD_SetTextColor(LCD_COLOR_LIGHTGRAY);
    BSP_LCD_DisplayStringAt(0, 160, (uint8_t *)"Recopier la ligne jaune pour Claude.", CENTER_MODE);
    BSP_LCD_DisplayStringAt(0, 178, (uint8_t *)"Couper puis remettre l'alimentation pour reessayer.", CENTER_MODE);
    boot_stage = 0;
    return 0;
  }
  if (ui_ok) {
    status("partie QSPI OK (", qspi_chip() == 1 ? "Micron)" : "Winbond)");
    fs_ready("1:");          /* montage (et formatage éventuel) du disque 1: depuis du code interne */
    boot_stage = 'U';
    return 1;
  }
  boot_stage = 0;
  diagnose();
  uart_puts("@W partie QSPI du firmware absente ou d'un autre build\r\n");
  help_screen();
  fw2_screen(fw2_status, NULL);
  /* installation automatique : stm32studio-qspi*.bin à la racine de la microSD puis du disque 1:,
   * le premier dont l'en-tête correspond à ce firmware (le nom peut porter un numéro de version) */
  if (fw2_scan_drive("0:/") || fw2_scan_drive("1:/")) return 1;
  help_screen();
  if (other_build) fw2_screen("Le stm32studio-qspi*.bin trouve vient d'un autre build", "Copier celui du meme telechargement que le .bin");
  uart_puts("@I cle USB acceptee aussi (stm32studio-qspi*.bin a la racine)\r\n");
  uart_puts("@I envoyer stm32studio-qspi.bin (explorateur du studio) puis @FW2 <chemin>\r\n");
  return 0;
}

/* cherche stm32studio*qspi*.bin à la racine du lecteur et l'installe s'il vient de ce build */
int fw2_scan_drive(const char *drvroot)
{
#if !FW_SPLIT
  (void)drvroot; return 0;
#endif
  static DIR dir; static FILINFO fi; char p[100];
  if (!fs_ready(drvroot) || f_opendir(&dir, drvroot) != FR_OK) return 0;
  while (f_readdir(&dir, &fi) == FR_OK && fi.fname[0]) {
    if (fi.fattrib & AM_DIR) continue;
    char n[sizeof fi.fname]; size_t k = 0;
    for (; fi.fname[k] && k < sizeof n - 1; k++) n[k] = (char)(fi.fname[k] >= 'A' && fi.fname[k] <= 'Z' ? fi.fname[k] + 32 : fi.fname[k]);
    n[k] = 0;
    if (strncmp(n, "stm32studio", 11) || !strstr(n, "qspi") || k < 4 || strcmp(n + k - 4, ".bin")) continue;
    strcpy(p, drvroot); strncat(p, fi.fname, sizeof p - 4);
    if (fw2_matches(p)) { char u[100]; f_closedir(&dir); fs_to_utf8(p, u, sizeof u); return fw2_install(u) == 0; }
  }
  f_closedir(&dir);
  if (other_build) fw2_screen("Le stm32studio-qspi*.bin trouve vient d'un autre build", "Copier celui du meme telechargement que le .bin");
  return 0;
}

/* ---------- installation ---------- */
static int fw2_matches(const char *fn)            /* nom déjà en CP850 */
{
  static FIL f; UINT br; fw2_hdr_t h;
  if (f_open(&f, fn, FA_READ) != FR_OK) return 0;
  int ok = f_read(&f, &h, sizeof h, &br) == FR_OK && br == sizeof h && !memcmp(&h, &fw2_expect, sizeof h);
  f_close(&f);
  if (!ok) { other_build = 1; uart_puts("@W ignore (autre build) : "); uart_puts(fn); uart_puts("\r\n"); }
  return ok;
}

static void progress(const char *what, uint32_t done, uint32_t total)
{
  char t[64]; int pc = total ? (int)((uint64_t)done * 100u / total) : 100;
  strcpy(t, what); size_t k = strlen(t);
  t[k++] = ' '; if (pc >= 100) t[k++] = '1'; if (pc >= 10) t[k++] = (char)('0' + (pc / 10) % 10); t[k++] = (char)('0' + pc % 10); t[k++] = '%'; t[k] = 0;
  uart_puts("@I "); uart_puts(t); uart_puts("\r\n");
  if (!ui_ok) {
    fw2_screen("Installation de la partie QSPI du firmware", t);
    BSP_LCD_SetTextColor(LCD_COLOR_DARKGRAY); BSP_LCD_DrawRect(40, 150, 400, 16);
    BSP_LCD_SetTextColor(LCD_COLOR_ORANGE); BSP_LCD_FillRect(42, 152, (uint16_t)(396u * (uint32_t)pc / 100u), 12);
  }
}

int fw2_install(const char *path)
{
#if !FW_SPLIT
  (void)path; uart_puts("@ERR FW2 inutile : ce firmware tient en un seul fichier\r\n"); return -1;
#endif
  static FIL f; UINT br; fw2_hdr_t h;
  char fn[100]; strncpy(fn, path, sizeof fn - 1); fn[sizeof fn - 1] = 0; fs_from_utf8(fn);
  if (!fs_ready(fn) || f_open(&f, fn, FA_READ) != FR_OK) { uart_puts("@ERR FW2 fichier introuvable\r\n"); return -1; }
  if (f_read(&f, &h, sizeof h, &br) != FR_OK || br != sizeof h || memcmp(h.magic, "FW2S", 4)) {
    f_close(&f); uart_puts("@ERR FW2 ce n'est pas un fichier stm32studio-qspi.bin\r\n"); return -1;
  }
  if (memcmp(&h, &fw2_expect, sizeof h)) {
    f_close(&f); uart_puts("@ERR FW2 ce fichier vient d'un autre build : flasher le .bin et le -qspi.bin du meme telechargement\r\n");
    if (!ui_ok) fw2_screen("Ce stm32studio-qspi.bin vient d'un autre build", "Utiliser les 2 fichiers du meme telechargement");
    return -1;
  }
  uint32_t total = h.file_len;
  if (f_size(&f) < total || total > FW2_MAX) { f_close(&f); uart_puts("@ERR FW2 fichier tronque\r\n"); return -1; }
  if (check()) { f_close(&f); uart_puts("@OK FW2 deja installee\r\n"); return 0; }
  if (ui_ok && media_playing(0)) media_stop();
  status("installation en cours", NULL);
  f_lseek(&f, 0);
  uint32_t t_prog = 0;
  for (uint32_t off = 0; off < total; off += 4096u) {
    uint32_t n = total - off < 4096u ? total - off : 4096u;
    if (f_read(&f, IBUF, n, &br) != FR_OK || br != n) { f_close(&f); uart_puts("@ERR FW2 lecture\r\n"); return -1; }
    if (n < 4096u) memset(IBUF + n, 0xFF, 4096u - n);
    const uint8_t *cur = (const uint8_t *)QSPI_BASE_ADDR(FW2_OFF + off);
    if (memcmp(cur, IBUF, n)) {
      if (qspi_erase4k(FW2_OFF + off) || qspi_write(IBUF, FW2_OFF + off, 4096u)) { f_close(&f); uart_puts("@ERR FW2 ecriture QSPI\r\n"); return -1; }
    }
    wdg_kick();
    if (HAL_GetTick() - t_prog > 700u || off + n >= total) { t_prog = HAL_GetTick(); progress("FW2", off + n, total); }
  }
  f_close(&f);
  if (!check()) {
    diagnose();
    uart_puts("@ERR FW2 verification echouee\r\n");
    fw2_screen("Verification echouee", fw2_status);
    return -1;
  }
  status("installee, redemarrage", NULL);
  uart_puts("@OK FW2 installee, redemarrage\r\n");
  fw2_screen("Partie QSPI installee", "redemarrage...");
  uart_flush(300);
  NVIC_SystemReset();
  return 0;
}
