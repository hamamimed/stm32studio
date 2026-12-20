/* espflash.c — STM32 Studio : la carte programme elle-même l'ESP8266 ou l'ESP32 branché par USB sur CN13
 * (puce détectée par le registre « magique » 0x40001000 : ESP8266 0xFFF0C101, ESP32 0x00F01D83)
 * Commande « @ESPFLASH <fichier.bin> » (envoyée par le studio, ou menu de l'explorateur) :
 *   1. DTR / RTS de la puce USB-série (CH340, CP2102) font redémarrer l'ESP8266 dans son chargeur en ROM,
 *      comme le fait esptool (circuit de réinitialisation automatique des NodeMCU / Wemos D1 mini) ;
 *   2. protocole du chargeur ROM de l'ESP8266 (trames SLIP, 115200 bauds) : SYNC, FLASH_BEGIN,
 *      FLASH_DATA par blocs de 1 Ko, FLASH_END ;
 *   3. nouveau redémarrage : le programme écrit démarre.
 * Le fichier est une image complète écrite à l'adresse 0 : ESP8266 = .bin Arduino ; ESP32 = image fusionnée
 * (chargeur 0x1000 + partitions 0x8000 + boot_app0 0xE000 + programme 0x10000, comme « esptool merge_bin »).
 * Tout se fait en tâche de fond (espflash_poll) : l'écran et le son continuent pendant ≈ 30 s. */
#include "main.h"
#include "ff.h"
#include <string.h>
#include <stdio.h>

int  usbser_lines(int dtr, int rts);         /* usbser.c : lignes DTR / RTS (1 = active) */
void usbser_raw(int on);                     /* usbser.c : réserve la liaison au programmateur */
int  usbser_baud(uint32_t baud);             /* usbser.c : débit de la puce USB-série */
#define FAST 921600u                         /* ESP32 : programmation à 921600 bauds (×8) */

#define BLK 0x400u
enum { S_IDLE, S_RST1, S_RST2, S_RST3, S_SYNC, S_CHIP, S_BAUD, S_BAUDCHK, S_ATTACH, S_PARAMS, S_BEGIN, S_DATA, S_END, S_BOOT, S_BOOT2 };
static struct {
  int st, tries, waiting; uint8_t cmd; uint32_t t, tmo, size, nblk, seq, t0;
  FIL f; char path[64];
  uint8_t frame[64]; int fn, esc, infr;         /* réponse SLIP en cours */
  int pct_said, chip, stlen;                    /* chip : 1 ESP8266, 2 ESP32 ; stlen : octets d'état des réponses */
  uint32_t val; uint8_t b0, b1000;              /* valeur renvoyée ; octets 0 et 0x1000 du fichier */
} E;
#define pkt ((uint8_t *)0xC0784000u)                /* trame FLASH_DATA en SDRAM */

static void say(const char *a, const char *b) { uart_puts("@I ESP : "); uart_puts(a); if (b) uart_puts(b); uart_puts("\r\n"); }
static void fail(const char *why)
{
  uart_puts("@ERR ESP : "); uart_puts(why); uart_puts("\r\n");
  if (E.st >= S_BEGIN) f_close(&E.f);
  usbser_baud(115200);
  usbser_lines(0, 1); HAL_Delay(100); usbser_lines(0, 0);          /* redémarrage normal */
  usbser_raw(0); E.st = S_IDLE;
}

/* envoi SLIP d'une commande du chargeur ROM */
static void slip_put(uint8_t c)
{
  if (c == 0xC0) { static const char e[2] = {(char)0xDB, (char)0xDC}; usbser_write(e, 2); }
  else if (c == 0xDB) { static const char e[2] = {(char)0xDB, (char)0xDD}; usbser_write(e, 2); }
  else usbser_write((const char *)&c, 1);
}
static void send_cmd(uint8_t cmd, const uint8_t *d, uint32_t n, uint32_t chk, uint32_t tmo)
{
  uint8_t h[8] = {0x00, cmd, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)chk, (uint8_t)(chk >> 8), (uint8_t)(chk >> 16), (uint8_t)(chk >> 24)};
  static const char c0 = (char)0xC0;
  usbser_write(&c0, 1);
  for (int i = 0; i < 8; i++) slip_put(h[i]);
  for (uint32_t i = 0; i < n; i++) slip_put(d[i]);
  usbser_write(&c0, 1);
  E.cmd = cmd; E.waiting = 1; E.t = HAL_GetTick(); E.tmo = tmo; E.fn = 0; E.infr = 0;
}
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* lit les octets reçus ; renvoie 1 = bonne réponse, -1 = erreur signalée par la ROM, 0 = rien encore */
static int rx_reply(void)
{
  int c;
  while ((c = usbser_getc()) >= 0) {
    if (c == 0xC0) {
      if (E.infr && E.fn >= 8 && E.frame[0] == 0x01 && E.frame[1] == E.cmd) {
        int n = E.frame[2] | E.frame[3] << 8;
        E.infr = 0;
        E.val = (uint32_t)E.frame[4] | (uint32_t)E.frame[5] << 8 | (uint32_t)E.frame[6] << 16 | (uint32_t)E.frame[7] << 24;
        int sl = E.stlen ? E.stlen : 2;
        if (n >= sl && 8 + n <= E.fn) return E.frame[8 + n - sl] == 0 ? 1 : -1;   /* octets d'état (2 ESP8266, 4 ESP32) */
        return 1;
      }
      E.infr = 1; E.fn = 0; E.esc = 0; continue;
    }
    if (!E.infr) continue;                                          /* messages de démarrage : ignorés */
    if (E.esc) { c = c == 0xDC ? 0xC0 : c == 0xDD ? 0xDB : c; E.esc = 0; }
    else if (c == 0xDB) { E.esc = 1; continue; }
    if (E.fn < (int)sizeof E.frame) E.frame[E.fn++] = (uint8_t)c;
  }
  return 0;
}

/* taille à effacer (contournement du défaut de la ROM ESP8266, repris d'esptool) */
static uint32_t erase_size(uint32_t off, uint32_t size)
{
  uint32_t ns = (size + 4095u) / 4096u, start = off / 4096u, head = 16u - start % 16u;
  if (ns < head) head = ns;
  return ns < 2u * head ? (ns + 1u) / 2u * 4096u : (ns - head) * 4096u;
}

int espflash_busy(void) { return E.st != S_IDLE; }

int espflash_start(const char *path)
{
  FILINFO fi; char fn[64];
  if (E.st != S_IDLE) { uart_puts("@ERR ESP : programmation deja en cours\r\n"); return -1; }
  if (!usbser_ready() || usbser_is_f4()) { uart_puts("@ERR ESP : pas d'ESP8266 / ESP32 branche par USB sur CN13\r\n"); return -1; }
  strncpy(fn, path, sizeof fn - 1); fn[sizeof fn - 1] = 0; fs_from_utf8(fn);
  if (!fs_ready(fn) || f_stat(fn, &fi) != FR_OK || fi.fsize < 1024) { uart_puts("@ERR ESP : fichier introuvable : "); uart_puts(path); uart_puts("\r\n"); return -1; }
  if (fi.fsize > 4u * 1024u * 1024u) { uart_puts("@ERR ESP : fichier trop gros (4 Mo au plus)\r\n"); return -1; }
  memset(&E, 0, sizeof E);
  { static FIL f; UINT br; uint8_t b; if (f_open(&f, fn, FA_READ) == FR_OK) { f_read(&f, &b, 1, &br); E.b0 = b; if (f_lseek(&f, 0x1000) == FR_OK && f_read(&f, &b, 1, &br) == FR_OK && br) E.b1000 = b; f_close(&f); } }
  strcpy(E.path, fn); E.size = (uint32_t)fi.fsize; E.nblk = (E.size + BLK - 1u) / BLK;
  usbser_raw(1);                                                   /* l'OBD ne lit plus l'USB pendant ce temps */
  { char t[80]; snprintf(t, sizeof t, "%s (%lu octets) : passage en mode programmation", path, (unsigned long)E.size); say(t, NULL); }
  E.st = S_RST1; E.t = HAL_GetTick(); E.t0 = E.t;
  usbser_lines(0, 1);                                              /* EN bas : ESP8266 à l'arrêt */
  return 0;
}

void espflash_poll(void)
{
  uint32_t now = HAL_GetTick();
  if (E.st == S_IDLE) return;
  if (!usbser_ready()) { fail("ESP debranche pendant la programmation"); return; }
  switch (E.st) {
    case S_RST1: if (now - E.t >= 100u) { usbser_lines(1, 0); E.st = S_RST2; E.t = now; } break;   /* GPIO0 bas, EN haut */
    case S_RST2: if (now - E.t >= 50u)  { usbser_lines(0, 0); E.st = S_RST3; E.t = now; } break;   /* GPIO0 relâché */
    case S_RST3:
      if (now - E.t >= 100u) { while (usbser_getc() >= 0) {} E.st = S_SYNC; E.tries = 0; E.waiting = 0; }
      break;
    case S_SYNC:
      if (!E.waiting) {
        uint8_t d[36] = {0x07, 0x07, 0x12, 0x20}; memset(d + 4, 0x55, 32);
        send_cmd(0x08, d, 36, 0, 150);
      } else {
        int r = rx_reply();
        if (r > 0) {                                               /* la ROM répond (plusieurs fois) : on attend qu'elle se taise */
          HAL_Delay(50); while (usbser_getc() >= 0) {}
          uint8_t d[4]; put32(d, 0x40001000u);                     /* lecture du registre « magique » : quelle puce ? */
          E.st = S_CHIP; send_cmd(0x0A, d, 4, 0, 1000);
        } else if (now - E.t > E.tmo) {
          E.waiting = 0;
          if (++E.tries == 25) {                                   /* nouvel essai de réinitialisation */
            usbser_lines(0, 1); HAL_Delay(100); usbser_lines(1, 0); HAL_Delay(50); usbser_lines(0, 0); HAL_Delay(50);
            while (usbser_getc() >= 0) {}
          }
          if (E.tries > 50) fail("le chargeur de l'ESP ne repond pas (bouton FLASH maintenu + RST, puis recommencer)");
        }
      }
      break;
    case S_CHIP: case S_BAUD: case S_BAUDCHK: case S_ATTACH: case S_PARAMS: {
      int r = rx_reply();
      if (r == 0 && now - E.t <= E.tmo) break;
      if (E.st == S_CHIP) {
        if (r == 0) { fail("pas de reponse a la lecture du type de puce"); return; }
        E.chip = E.val == 0x00F01D83u ? 2 : 1; E.stlen = E.chip == 2 ? 4 : 2;
        if (E.val != 0x00F01D83u && E.val != 0xFFF0C101u) { char t[64]; snprintf(t, sizeof t, "puce inconnue (0x%08lX) : ni ESP8266 ni ESP32", (unsigned long)E.val); fail(t); return; }
        say(E.chip == 2 ? "puce ESP32 detectee" : "puce ESP8266 detectee", NULL);
        if (E.chip == 2 && (E.b0 != 0xFF || E.b1000 != 0xE9)) { fail("ce fichier n'est pas une image ESP32 complete (chargeur attendu en 0x1000)"); return; }
        if (E.chip == 1 && E.b0 != 0xE9) { fail("ce fichier n'est pas un programme ESP8266 (.bin Arduino attendu)"); return; }
        if (E.chip == 2) { uint8_t d[8]; put32(d, FAST); put32(d + 4, 0); E.st = S_BAUD; send_cmd(0x0F, d, 8, 0, 1000); break; }   /* CHANGE_BAUDRATE */
      } else if (E.st == S_BAUD || E.st == S_BAUDCHK) {
        if (E.st == S_BAUD && r > 0) {                           /* la ROM passe à 921600 : la puce USB aussi, puis vérification */
          HAL_Delay(20); usbser_baud(FAST); HAL_Delay(30); while (usbser_getc() >= 0) {}
          uint8_t d[4]; put32(d, 0x40001000u); E.st = S_BAUDCHK; send_cmd(0x0A, d, 4, 0, 1000); break;
        }
        if (E.st == S_BAUDCHK && r > 0) say("liaison a 921600 bauds", NULL);
        else { usbser_baud(115200); HAL_Delay(30); while (usbser_getc() >= 0) {} say("reste a 115200 bauds (plus lent)", NULL); }
        uint8_t d[8] = {0}; E.st = S_ATTACH; send_cmd(0x0D, d, 8, 0, 3000); break;                            /* SPI_ATTACH */
      } else if (E.st == S_ATTACH) {
        if (r < 0) { fail("acces a la flash de l'ESP32 refuse"); return; }
        uint8_t d[24]; put32(d, 0); put32(d + 4, 4u * 1024u * 1024u); put32(d + 8, 64u * 1024u); put32(d + 12, 4096u); put32(d + 16, 256u); put32(d + 20, 0xFFFFu);
        E.st = S_PARAMS; send_cmd(0x0B, d, 24, 0, 3000); break;                                           /* SPI_SET_PARAMS 4 Mo */
      }
      /* effacement puis écriture */
      uint32_t es = E.chip == 1 ? erase_size(0, E.size) : E.size;
      uint8_t d[16]; put32(d, es); put32(d + 4, E.nblk); put32(d + 8, BLK); put32(d + 12, 0);
      if (f_open(&E.f, E.path, FA_READ) != FR_OK) { fail("lecture du fichier impossible"); return; }
      say("effacement de la flash...", NULL);
      E.st = S_BEGIN; send_cmd(0x02, d, 16, 0, 20000u + E.size / 25u);
      break; }
    case S_BEGIN: case S_DATA: {
      int r = rx_reply();
      if (r < 0) { fail(E.st == S_BEGIN ? "effacement refuse" : "ecriture refusee"); return; }
      if (!r) { if (now - E.t > E.tmo) fail(E.st == S_BEGIN ? "pas de reponse a l'effacement" : "pas de reponse pendant l'ecriture"); break; }
      if (E.seq >= E.nblk) {                                       /* tout est écrit */
        uint8_t d[4]; put32(d, 1);                                 /* 1 = rester dans le chargeur : on redémarre nous-mêmes */
        f_close(&E.f); E.st = S_END; send_cmd(0x04, d, 4, 0, 2000);
        break;
      }
      UINT br = 0; uint8_t *blk = pkt + 16;
      memset(blk, 0xFF, BLK);
      if (f_read(&E.f, blk, BLK, &br) != FR_OK) { fail("lecture du fichier"); return; }
      uint32_t chk = 0xEF; for (uint32_t i = 0; i < BLK; i++) chk ^= blk[i];
      put32(pkt, BLK); put32(pkt + 4, E.seq); put32(pkt + 8, 0); put32(pkt + 12, 0);
      E.st = S_DATA; E.seq++;
      send_cmd(0x03, pkt, 16 + BLK, chk, 5000);
      int pct = (int)(E.seq * 100u / E.nblk);
      if (pct / 10 != E.pct_said / 10) { char t[40]; snprintf(t, sizeof t, "ecriture %d %%", pct); say(t, NULL); E.pct_said = pct; }
      break; }
    case S_END:
      if (rx_reply() != 0 || now - E.t > E.tmo) {                  /* certaines ROM ne répondent pas à la fin */
        usbser_baud(115200);                                       /* le programme écrit parle à 115200 */
        usbser_lines(0, 1); E.st = S_BOOT; E.t = now;
      }
      break;
    case S_BOOT: if (now - E.t >= 100u) { usbser_lines(0, 0); E.st = S_BOOT2; E.t = now; } break;
    case S_BOOT2:
      if (now - E.t >= 300u) {
        char t[80]; snprintf(t, sizeof t, "programme ecrit en %lu s, l'ESP redemarre", (unsigned long)((now - E.t0) / 1000u));
        say(t, NULL); usbser_raw(0); E.st = S_IDLE;
      }
      break;
  }
}
