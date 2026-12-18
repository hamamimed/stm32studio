/* mp3list.c — STM32 Studio : recherche automatique des fichiers MP3
 * Parcours récursif (6 niveaux) de la microSD, de la clé USB puis du disque 1:, quelques entrées à chaque
 * passage de la boucle principale : l'écran reste fluide pendant la recherche.
 * La liste (300 morceaux au plus) est rangée en SDRAM et triée par chemin. */
#include "main.h"
#include "ff.h"
#include <string.h>
#include <strings.h>

#define LMAX  300
#define LPATH 200
#define DEPTH 6
#ifndef LST
#define LST   ((char (*)[LPATH])0xC0600000u)     /* 300 × 200 o = 59 Ko en SDRAM */
#endif

static uint16_t ord[LMAX];
static int n, busy, gen, nroots, root_i, depth;
static char roots[3][64];
static DIR dirs[DEPTH];
static char path[LPATH];                          /* chemin CP850 du dossier courant */
static size_t plen[DEPTH];

int mp3list_busy(void)  { return busy; }
int mp3list_count(void) { return n; }
int mp3list_gen(void)   { return gen; }
const char *mp3list_path(int i) { return (i >= 0 && i < n) ? LST[ord[i]] : ""; }
const char *mp3list_name(int i)
{
  static char nm[LPATH];
  const char *p = mp3list_path(i), *s = strrchr(p, '/');
  strncpy(nm, s ? s + 1 : p, sizeof nm - 1); nm[sizeof nm - 1] = 0;
  size_t k = strlen(nm);
  if (k > 4 && !strcasecmp(nm + k - 4, ".mp3")) nm[k - 4] = 0;
  return nm;
}

static void close_all(void) { while (depth > 0) f_closedir(&dirs[--depth]); }

static int open_dir(void)                         /* ouvre path au niveau depth */
{
  if (f_opendir(&dirs[depth], path) != FR_OK) return 0;
  plen[depth] = strlen(path);
  depth++;
  return 1;
}

static int next_root(void)
{
  while (root_i < nroots) {
    const char *r = roots[root_i++];
    if (!fs_ready(r)) continue;
    strncpy(path, r, sizeof path - 1); path[sizeof path - 1] = 0;
    fs_from_utf8(path);
    size_t k = strlen(path);
    if (k > 3 && path[k - 1] == '/') path[k - 1] = 0;   /* "0:/Musique/" -> "0:/Musique" */
    if (open_dir()) return 1;
  }
  return 0;
}

static int cmp(int a, int b) { return strcasecmp(LST[a], LST[b]); }

static void finish(void)
{
  close_all();
  for (int i = 0; i < n; i++) ord[i] = (uint16_t)i;
  for (int i = 1; i < n; i++) {                   /* tri par insertion (300 éléments au plus) */
    uint16_t v = ord[i]; int j = i - 1;
    while (j >= 0 && cmp(ord[j], v) > 0) { ord[j + 1] = ord[j]; j--; }
    ord[j + 1] = v;
  }
  busy = 0; gen++;
  char t[12]; int k = 0, v = n; do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
  uart_puts("@I MP3 trouves : "); while (k) { char c[2] = { t[--k], 0 }; uart_puts(c); } uart_puts("\r\n");
}

void mp3list_scan(const char *root)
{
  close_all();
  n = 0; nroots = 0; root_i = 0;
  if (root && *root) { strncpy(roots[0], root, 63); roots[0][63] = 0; nroots = 1; }
  else { strcpy(roots[0], "0:/"); strcpy(roots[1], "2:/"); strcpy(roots[2], "1:/"); nroots = 3; }
  busy = 1; gen++;
  if (!next_root()) finish();
}

void mp3list_poll(void)
{
  static FILINFO fi;
  if (!busy) return;
  for (int it = 0; it < 12 && busy; it++) {
    if (depth == 0) { if (!next_root()) { finish(); return; } continue; }
    DIR *d = &dirs[depth - 1];
    path[plen[depth - 1]] = 0;
    if (f_readdir(d, &fi) != FR_OK || !fi.fname[0]) {          /* fin du dossier : on remonte */
      f_closedir(d); depth--;
      continue;
    }
    if (fi.fname[0] == '.' || (fi.fattrib & (AM_SYS | AM_HID))) continue;
    size_t k = strlen(fi.fname), pl = plen[depth - 1];
    if (pl + 1 + k + 1 >= LPATH) continue;
    if (fi.fattrib & AM_DIR) {
      if (depth >= DEPTH || !strcasecmp(fi.fname, "www")) continue;
      path[pl] = '/'; strcpy(path + pl + 1, fi.fname);
      if (path[pl - 1] == '/') memmove(path + pl, path + pl + 1, k + 1);  /* racine "0:/" */
      open_dir();
      continue;
    }
    if (k < 5 || strcasecmp(fi.fname + k - 4, ".mp3") || n >= LMAX) continue;
    char full[LPATH];
    strcpy(full, path);
    if (full[pl - 1] != '/') strcat(full, "/");
    strcat(full, fi.fname);
    fs_to_utf8(full, LST[n], LPATH);
    n++;
  }
}
