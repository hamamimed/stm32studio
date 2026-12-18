/* sdfs.c — STM32 Studio : carte microSD (SDMMC1 + DMA, FatFs) et explorateur de fichiers
 *
 * Lecteurs FatFs : 0: = carte microSD, 1: = flash QSPI (14 Mo, formatée au premier usage),
 *                  2: = clé USB sur le port USB OTG FS (CN13, câble ou adaptateur OTG).
 * Un chemin sans lecteur désigne la microSD.
 *
 * Commandes (PC -> carte) :
 *   @FS [0:|1:]      espace : "@FS total_ko libre_ko lecteur"
 *   @FL <dossier>    liste  : "@FE D|F taille AAAA-MM-JJ_HH:MM nom" ... puis "@OK FL n"
 *   @FR <fichier>    lecture : "@OK FR taille", trames binaires 'F' (512 o), "@OK FR END"
 *   @FO <fichier>    ouvre en écriture (écrase)        -> "@OK FO"
 *   @FW <base64>     ajoute des données                -> "@OK FW n"
 *   @FC              ferme le fichier écrit            -> "@OK FC taille"
 *   @FX              annule le transfert en cours
 *   @FD <chemin>     supprime un fichier ou un dossier vide
 *   @FM <dossier>    crée un dossier
 *   @FN <ancien>|<nouveau>  renomme / déplace
 * Erreurs : "@ERR F <code> <texte>" */
#include "main.h"
#include "ff.h"
#include "diskio.h"
#include "stm32746g_discovery_sd.h"
#include <string.h>
#include <stdlib.h>

/* ================= couche disque (FatFs <-> BSP SD en DMA) ================= */
extern SD_HandleTypeDef uSdHandle;
static volatile uint8_t rd_done, wr_done;
static uint32_t abuf[128];                       /* tampon aligné 512 o pour le DMA */
static DSTATUS dstat = STA_NOINIT, qstat = STA_NOINIT;
#define QSEC 4096u                               /* secteur FatFs du disque QSPI = bloc d'effacement */
#define qtmp ((uint8_t *)0xC0140000u)            /* 4 Ko en SDRAM */
#define mkfs_work ((uint8_t *)0xC0141000u)       /* 4 Ko en SDRAM */

void BSP_SD_ReadCpltCallback(void)  { rd_done = 1; }
void BSP_SD_WriteCpltCallback(void) { wr_done = 1; }
void SDMMC1_IRQHandler(void)       { HAL_SD_IRQHandler(&uSdHandle); }
void DMA2_Stream3_IRQHandler(void) { HAL_DMA_IRQHandler(uSdHandle.hdmarx); }
void DMA2_Stream6_IRQHandler(void) { HAL_DMA_IRQHandler(uSdHandle.hdmatx); }

static int wait_flag(volatile uint8_t *f, uint32_t to)
{
  uint32_t t = HAL_GetTick();
  while (!*f) if (HAL_GetTick() - t > to) return -1;
  t = HAL_GetTick();
  while (BSP_SD_GetCardState() != SD_TRANSFER_OK) if (HAL_GetTick() - t > to) return -1;
  return 0;
}

DSTATUS disk_initialize(BYTE pdrv)
{
  if (pdrv == 2) return usb_ready() ? 0 : STA_NOINIT;
  if (pdrv == 1) { qstat = qspi_init() == 0 ? 0 : STA_NOINIT; return qstat; }
  if (pdrv) return STA_NOINIT;
  dstat = (BSP_SD_Init() == MSD_OK) ? 0 : STA_NOINIT;
  return dstat;
}
DSTATUS disk_status(BYTE pdrv) { return pdrv == 2 ? (usb_ready() ? 0 : STA_NOINIT) : pdrv == 1 ? qstat : pdrv ? STA_NOINIT : dstat; }

DRESULT disk_read(BYTE pdrv, BYTE *buff, DWORD sector, UINT count)
{
  if (pdrv == 2) return usb_read(buff, sector, count) ? RES_ERROR : RES_OK;
  if (pdrv == 1) return qstat ? RES_NOTRDY : qspi_read(buff, sector * QSEC, count * QSEC) ? RES_ERROR : RES_OK;
  if (pdrv || dstat) return RES_NOTRDY;
  if (((uint32_t)buff & 3u) == 0) {                /* aligné : DMA direct, plusieurs blocs */
    rd_done = 0;
    if (BSP_SD_ReadBlocks_DMA((uint32_t *)buff, sector, count) != MSD_OK) return RES_ERROR;
    return wait_flag(&rd_done, 1000u + 50u * count) ? RES_ERROR : RES_OK;
  }
  for (UINT i = 0; i < count; i++) {
    rd_done = 0;
    if (BSP_SD_ReadBlocks_DMA(abuf, sector + i, 1) != MSD_OK) return RES_ERROR;
    if (wait_flag(&rd_done, 1000)) return RES_ERROR;
    memcpy(buff + 512u * i, abuf, 512);
  }
  return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, DWORD sector, UINT count)
{
  if (pdrv == 2) return usb_write(buff, sector, count) ? RES_ERROR : RES_OK;
  if (pdrv == 1) {                     /* flash : on n'efface le bloc de 4 Ko que si c'est nécessaire */
    if (qstat) return RES_NOTRDY;
    for (UINT i = 0; i < count; i++) {
      const uint8_t *nw = buff + QSEC * i; uint32_t a = (sector + i) * QSEC; int erase = 0;
      if (qspi_read(qtmp, a, QSEC)) return RES_ERROR;
      if (!memcmp(qtmp, nw, QSEC)) continue;                       /* identique : rien à faire */
      for (uint32_t k = 0; k < QSEC; k++) if ((qtmp[k] & nw[k]) != nw[k]) { erase = 1; break; }   /* un bit doit repasser à 1 */
      if (erase && qspi_erase4k(a)) return RES_ERROR;
      if (qspi_write(nw, a, QSEC)) return RES_ERROR;
    }
    return RES_OK;
  }
  if (pdrv || dstat) return RES_NOTRDY;
  if (((uint32_t)buff & 3u) == 0) {
    wr_done = 0;
    if (BSP_SD_WriteBlocks_DMA((uint32_t *)buff, sector, count) != MSD_OK) return RES_ERROR;
    return wait_flag(&wr_done, 2000u + 100u * count) ? RES_ERROR : RES_OK;
  }
  for (UINT i = 0; i < count; i++) {
    memcpy(abuf, buff + 512u * i, 512);
    wr_done = 0;
    if (BSP_SD_WriteBlocks_DMA(abuf, sector + i, 1) != MSD_OK) return RES_ERROR;
    if (wait_flag(&wr_done, 2000)) return RES_ERROR;
  }
  return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
  HAL_SD_CardInfoTypeDef ci;
  if (pdrv == 2) {
    uint32_t n, ss;
    if (usb_info(&n, &ss)) return RES_NOTRDY;
    switch (cmd) {
      case CTRL_SYNC: return RES_OK;
      case GET_SECTOR_COUNT: *(DWORD *)buff = n; return RES_OK;
      case GET_SECTOR_SIZE: *(WORD *)buff = (WORD)ss; return RES_OK;
      case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
      default: return RES_PARERR;
    }
  }
  if (pdrv == 1) {
    if (qstat) return RES_NOTRDY;
    switch (cmd) {
      case CTRL_SYNC: return RES_OK;
      case GET_SECTOR_COUNT: *(DWORD *)buff = QSPI_FAT_SIZE / QSEC; return RES_OK;   /* 14 Mo : les 2 derniers = firmware */
      case GET_SECTOR_SIZE: *(WORD *)buff = QSEC; return RES_OK;
      case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
      default: return RES_PARERR;
    }
  }
  if (pdrv || dstat) return RES_NOTRDY;
  switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: BSP_SD_GetCardInfo(&ci); *(DWORD *)buff = ci.LogBlockNbr; return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buff = 512; return RES_OK;
    case GET_BLOCK_SIZE: BSP_SD_GetCardInfo(&ci); *(DWORD *)buff = ci.LogBlockSize / 512u; return RES_OK;
    default: return RES_PARERR;
  }
}

/* entier -> texte (indépendant de la libc) */
static char *u2s(uint32_t v, char *t)
{
  char b[11]; int n = 0, k = 0;
  do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  while (n) t[k++] = b[--n];
  t[k] = 0;
  return t;
}

/* ---------- noms de fichiers : UTF-8 (PC) <-> page de code 850 (FatFs) ---------- */
void fs_from_utf8(char *s)
{
  unsigned char *r = (unsigned char *)s, *w = (unsigned char *)s;
  while (*r) {
    uint32_t u; int n;
    if (*r < 0x80) { *w++ = *r++; continue; }
    if ((*r & 0xE0) == 0xC0) { u = *r & 0x1Fu; n = 1; }
    else if ((*r & 0xF0) == 0xE0) { u = *r & 0x0Fu; n = 2; }
    else { u = '_'; n = 0; r++; while ((*r & 0xC0) == 0x80) r++; *w++ = '_'; continue; }
    r++;
    for (int k = 0; k < n; k++) { if ((*r & 0xC0) != 0x80) break; u = (u << 6) | (*r++ & 0x3Fu); }
    WCHAR o = u < 0x10000u ? ff_convert((WCHAR)u, 0) : 0;
    *w++ = o ? (unsigned char)o : '_';
  }
  *w = 0;
}
int fs_to_utf8(const char *s, char *d, int cap)
{
  int n = 0;
  for (const unsigned char *r = (const unsigned char *)s; *r && n < cap - 4; r++) {
    WCHAR u = *r < 0x80 ? *r : ff_convert(*r, 1);
    if (!u) u = '?';
    if (u < 0x80) d[n++] = (char)u;
    else if (u < 0x800) { d[n++] = (char)(0xC0 | (u >> 6)); d[n++] = (char)(0x80 | (u & 0x3F)); }
    else { d[n++] = (char)(0xE0 | (u >> 12)); d[n++] = (char)(0x80 | ((u >> 6) & 0x3F)); d[n++] = (char)(0x80 | (u & 0x3F)); }
  }
  d[n] = 0;
  return n;
}

/* ================= montage ================= */
static FATFS fs[3];
static int mounted[3];
static const char *const DRV[3] = {"0:", "1:", "2:"};
static int drv_of(const char *p) { return (p && (p[0] == '1' || p[0] == '2') && p[1] == ':') ? p[0] - '0' : 0; }
static const char *const FRS[] = {
  "OK", "erreur disque", "erreur interne", "carte non prete", "fichier introuvable", "chemin introuvable",
  "nom invalide", "acces refuse", "existe deja", "objet invalide", "protege en ecriture", "lecteur invalide",
  "non monte", "pas de systeme FAT", "mkfs annule", "delai depasse", "verrouille", "memoire", "trop de fichiers", "parametre"
};

static void ferr(FRESULT r)
{
  char t[12]; u2s((uint32_t)r, t);
  uart_puts("@ERR F "); uart_puts(t); uart_puts(" ");
  uart_puts((unsigned)r < sizeof FRS / sizeof FRS[0] ? FRS[r] : "?"); uart_puts("\r\n");
  if (r == FR_DISK_ERR || r == FR_NOT_READY || r == FR_INT_ERR) { f_mount(NULL, "0:", 0); mounted[0] = 0; }
}

/* monte le lecteur d ; la flash QSPI est formatée en FAT au premier usage */
static int fs_mount(int d, int quiet)
{
  if (mounted[d]) return 1;
  if (d == 0 && BSP_SD_IsDetected() != SD_PRESENT) { if (!quiet) uart_puts("@ERR F 3 pas de carte microSD\r\n"); return 0; }
  if (d == 2 && !usb_ready()) { if (!quiet) uart_puts("@ERR F 3 pas de cle USB\r\n"); return 0; }
  FRESULT r = f_mount(&fs[d], DRV[d], 1);
  if (r == FR_OK && d == 1 && fs[1].database + (fs[1].n_fatent - 2u) * fs[1].csize > QSPI_FAT_SIZE / QSEC) {
    /* ancien disque de 16 Mo : il déborderait sur la partie 2 du firmware */
    uart_puts("@W Flash QSPI : ancien disque 1: de 16 Mo, reformate a 14 Mo (contenu efface)\r\n");
    f_mount(NULL, DRV[1], 0);
    r = FR_NO_FILESYSTEM;
  }
  if (r == FR_NO_FILESYSTEM && d == 1) {
    uart_puts("@I Flash QSPI : formatage FAT (premiere utilisation, quelques secondes)...\r\n");
    r = f_mkfs(DRV[1], FM_FAT | FM_SFD, 0, mkfs_work, QSEC);
    if (r == FR_OK) r = f_mount(&fs[1], DRV[1], 1);
  }
  if (r != FR_OK) { if (!quiet) ferr(r); f_mount(NULL, DRV[d], 0); return 0; }
  mounted[d] = 1;
  return 1;
}
static int sd_mount_path(const char *p) { return fs_mount(drv_of(p), 0); }

/* clé USB branchée / retirée (appelé par usbhost.c, boucle principale) */
void usb_drive_changed(int present)
{
  f_mount(NULL, "2:", 0); mounted[2] = 0;
  uart_puts(present ? "@I cle USB branchee (lecteur 2:)\r\n" : "@I cle USB retiree\r\n");
  if (present && fs_mount(2, 0)) {
    DWORD fre; FATFS *pf;
    if (f_getfree("2:", &fre, &pf) == FR_OK) {
      char t[12]; uart_puts("@FS "); uart_puts(u2s((uint32_t)((pf->n_fatent - 2) * pf->csize * (pf->ssize / 512u) / 2), t));
      uart_puts(" "); uart_puts(u2s((uint32_t)(fre * pf->csize * (pf->ssize / 512u) / 2), t)); uart_puts(" 2:\r\n");
    }
  }
  if (!ui_ok) { if (present) fw2_scan_drive("2:/"); return; }
  if (!present && !strncmp(media_current(), "2:", 2)) media_stop();
  player_drives_changed();
}

/* montage silencieux (serveur HTTP, journal) */
int sd_ready(void) { return fs_mount(0, 1); }
int fs_ready(const char *path) { return fs_mount(drv_of(path), 1); }

/* ================= journal (bloc SD_LOG) ================= */
int sd_append(const char *file, const char *line)
{
  FIL f; UINT bw;
  char fn[64];
  strncpy(fn, file, sizeof fn - 1); fn[sizeof fn - 1] = 0; fs_from_utf8(fn);
  if (!fs_ready(fn)) return -1;
  if (f_open(&f, fn, FA_OPEN_APPEND | FA_WRITE) != FR_OK) return -1;
  f_write(&f, line, (UINT)strlen(line), &bw);
  f_close(&f);
  return 0;
}

/* ================= explorateur ================= */
static FIL rf, wf;
static uint8_t rd_active, wr_active;
static uint32_t wr_total;

int sdfs_busy(void) { return rd_active || wr_active; }

static void say_u(const char *a, uint32_t v, const char *b)
{
  char t[12]; u2s(v, t);
  uart_puts(a); uart_puts(t); if (b) uart_puts(b); uart_puts("\r\n");
}

static int b64v(char c)
{
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}
static uint32_t b64dec(const char *s, uint8_t *out)
{
  uint32_t n = 0, acc = 0; int bits = 0, v;
  for (; *s; s++) {
    if ((v = b64v(*s)) < 0) continue;      /* '=' et espaces ignorés */
    acc = (acc << 6) | (uint32_t)v; bits += 6;
    if (bits >= 8) { bits -= 8; out[n++] = (uint8_t)(acc >> bits); }
  }
  return n;
}

static void list_dir(const char *path)
{
  DIR d; FILINFO fi; FRESULT r; uint32_t n = 0;
  if ((r = f_opendir(&d, *path ? path : "/")) != FR_OK) { ferr(r); return; }
  while ((r = f_readdir(&d, &fi)) == FR_OK && fi.fname[0]) {
    char t[64], num[12];
    int y = 1980 + (fi.fdate >> 9), mo = (fi.fdate >> 5) & 15, da = fi.fdate & 31, h = fi.ftime >> 11, mi = (fi.ftime >> 5) & 63;
    u2s((uint32_t)fi.fsize, num);
    t[0] = 0;
    strcat(t, (fi.fattrib & AM_DIR) ? "@FE D " : "@FE F ");
    strcat(t, num); strcat(t, " ");
    char dt[20] = "0000-00-00_00:00 ";
    dt[0] = (char)('0' + y / 1000); dt[1] = (char)('0' + y / 100 % 10); dt[2] = (char)('0' + y / 10 % 10); dt[3] = (char)('0' + y % 10);
    dt[5] = (char)('0' + mo / 10); dt[6] = (char)('0' + mo % 10); dt[8] = (char)('0' + da / 10); dt[9] = (char)('0' + da % 10);
    dt[11] = (char)('0' + h / 10); dt[12] = (char)('0' + h % 10); dt[14] = (char)('0' + mi / 10); dt[15] = (char)('0' + mi % 10);
    strcat(t, dt);
    char nm[3 * (_MAX_LFN + 1)];
    fs_to_utf8(fi.fname, nm, sizeof nm);
    uart_puts(t); uart_puts(nm); uart_puts("\r\n");
    n++;
  }
  f_closedir(&d);
  if (r != FR_OK) { ferr(r); return; }
  say_u("@OK FL ", n, NULL);
}

void sdfs_command(char *l)
{
  char c = l[2];
  char *arg = l + 3;
  while (*arg == ' ') arg++;
  FRESULT r;

  if (c == 'X') {                                   /* annulation */
    if (rd_active) { f_close(&rf); rd_active = 0; }
    if (wr_active) { f_close(&wf); wr_active = 0; }
    uart_puts("@OK FX\r\n");
    return;
  }
  if (c == 'W') {                                   /* données d'écriture */
    static uint8_t buf[480];
    UINT bw = 0;
    if (!wr_active) { uart_puts("@ERR F 9 aucun fichier ouvert\r\n"); return; }
    uint32_t n = b64dec(arg, buf);
    if ((r = f_write(&wf, buf, n, &bw)) != FR_OK || bw != n) { f_close(&wf); wr_active = 0; ferr(r ? r : FR_DENIED); return; }
    wr_total += n;
    say_u("@OK FW ", n, NULL);
    return;
  }
  fs_from_utf8(arg);
  if (c == 'C') {
    if (wr_active) { f_close(&wf); wr_active = 0; }
    say_u("@OK FC ", wr_total, NULL);
    return;
  }
  if (!sd_mount_path(arg)) return;
  switch (c) {
    case 'S': {
      DWORD fre; FATFS *pf;
      if ((r = f_getfree(*arg ? arg : "0:", &fre, &pf)) != FR_OK) { ferr(r); return; }
      char t[12];
      uart_puts("@FS "); uart_puts(u2s((uint32_t)((pf->n_fatent - 2) * pf->csize * (pf->ssize / 512u) / 2), t));
      uart_puts(" "); uart_puts(u2s((uint32_t)(fre * pf->csize * (pf->ssize / 512u) / 2), t)); { static const char *const DS[3] = {" 0:\r\n", " 1:\r\n", " 2:\r\n"}; uart_puts(DS[drv_of(arg)]); }
      break; }
    case 'L': list_dir(arg); break;
    case 'R':
      if (rd_active) { f_close(&rf); rd_active = 0; }
      if ((r = f_open(&rf, arg, FA_READ)) != FR_OK) { ferr(r); return; }
      rd_active = 1;
      say_u("@OK FR ", (uint32_t)f_size(&rf), NULL);
      break;
    case 'O':
      if (wr_active) { f_close(&wf); wr_active = 0; }
      if ((r = f_open(&wf, arg, FA_CREATE_ALWAYS | FA_WRITE)) != FR_OK) { ferr(r); return; }
      wr_active = 1; wr_total = 0;
      uart_puts("@OK FO\r\n");
      break;
    case 'D': if ((r = f_unlink(arg)) != FR_OK) ferr(r); else uart_puts("@OK FD\r\n"); break;
    case 'M': if ((r = f_mkdir(arg)) != FR_OK) ferr(r); else uart_puts("@OK FM\r\n"); break;
    case 'N': {
      char *sep = strchr(arg, '|');
      if (!sep) { ferr(FR_INVALID_PARAMETER); return; }
      *sep = 0;
      if ((r = f_rename(arg, sep + 1)) != FR_OK) ferr(r); else uart_puts("@OK FN\r\n");
      break; }
    default: uart_puts("@ERR F 19 commande inconnue\r\n");
  }
}

/* envoi progressif du fichier en cours de lecture (appelé dans la boucle principale) */
void sdfs_poll(void)
{
  static uint8_t buf[512];
  if (!rd_active || uart_tx_free() < 600) return;
  UINT br = 0;
  FRESULT r = f_read(&rf, buf, sizeof buf, &br);
  if (r != FR_OK) { f_close(&rf); rd_active = 0; ferr(r); return; }
  if (br) uart_frame('F', buf, br);
  if (br < sizeof buf) { f_close(&rf); rd_active = 0; uart_puts("@OK FR END\r\n"); }
}
