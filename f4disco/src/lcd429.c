/* lcd429.c — F4DISCO sur la 32F429IDISCOVERY : écran 2,4 pouces (ILI9341, 240 × 320) et dalle tactile (STMPE811)
 * L'image (RGB565, 150 Ko) est en RAM interne ; le LTDC l'envoie en continu à l'ILI9341 (réglé par SPI5).
 * Commandes « !LCD … » (voir PROTOCOLE.md) ; le toucher est signalé par « $TOUCH x y » et « $TOUCH -1 -1 ».
 * Polices : celles de la F746 (../firmware/deps/Utilities/Fonts, ASCII 32..126 ; accents retirés). */
#include "f4.h"
#include "fonts.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define PW 240                                /* taille physique de la dalle */
#define PH 320
static uint16_t fb[PW * PH] __attribute__((aligned(8)));
static int rot, W = PW, H = PH;              /* rotation 0..3 (0 : portrait, prise USB CN6 en bas) */
static int lcd_ok, ts_ok;
static SPI_HandleTypeDef hspi5;
static I2C_HandleTypeDef hi2c3;
extern sFONT Font8, Font12, Font16, Font20, Font24;
static sFONT *const FONT[5] = { &Font8, &Font12, &Font16, &Font20, &Font24 };

/* ---------- ILI9341 par SPI5 : PF7 SCK, PF9 MOSI ; CS PC2, D/C (WRX) PD13 ---------- */
static void ili_send(int data, uint8_t v)
{
  HAL_GPIO_WritePin(GPIOD, GPIO_PIN_13, data ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_2, GPIO_PIN_RESET);
  HAL_SPI_Transmit(&hspi5, &v, 1, 5);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_2, GPIO_PIN_SET);
}
static void ili(uint8_t cmd, const uint8_t *d, int n) { ili_send(0, cmd); for (int i = 0; i < n; i++) ili_send(1, d[i]); }
#define ILI(c, ...) do { static const uint8_t _d[] = { __VA_ARGS__ }; ili(c, _d, (int)sizeof _d); } while (0)

static void ili_init(void)
{
  ILI(0xCA, 0xC3, 0x08, 0x50);
  ILI(0xCF, 0x00, 0xC1, 0x30);                 /* power control B */
  ILI(0xED, 0x64, 0x03, 0x12, 0x81);           /* power on sequence */
  ILI(0xE8, 0x85, 0x00, 0x78);                 /* driver timing A */
  ILI(0xCB, 0x39, 0x2C, 0x00, 0x34, 0x02);     /* power control A */
  ILI(0xF7, 0x20);                             /* pump ratio */
  ILI(0xEA, 0x00, 0x00);                       /* driver timing B */
  ILI(0xB1, 0x00, 0x1B);                       /* frame rate */
  ILI(0xB6, 0x0A, 0xA2);                       /* display function */
  ILI(0xC0, 0x10);                             /* power 1 */
  ILI(0xC1, 0x10);                             /* power 2 */
  ILI(0xC5, 0x45, 0x15);                       /* VCOM 1 */
  ILI(0xC7, 0x90);                             /* VCOM 2 */
  ILI(0x36, 0xC8);                             /* memory access */
  ILI(0xF2, 0x00);                             /* 3 gamma off */
  ILI(0xB0, 0xC2);                             /* interface RGB */
  ILI(0xB6, 0x0A, 0xA7, 0x27, 0x04);
  ILI(0x2A, 0x00, 0x00, 0x00, 0xEF);           /* colonnes 0..239 */
  ILI(0x2B, 0x00, 0x00, 0x01, 0x3F);           /* lignes 0..319 */
  ILI(0xF6, 0x01, 0x00, 0x06);                 /* image reçue par l'interface RGB (LTDC) */
  ili_send(0, 0x2C);
  HAL_Delay(200);
  ILI(0x26, 0x01);                             /* gamma */
  ILI(0xE0, 0x0F, 0x29, 0x24, 0x0C, 0x0E, 0x09, 0x4E, 0x78, 0x3C, 0x09, 0x13, 0x05, 0x17, 0x11, 0x00);
  ILI(0xE1, 0x00, 0x16, 0x1B, 0x04, 0x11, 0x07, 0x31, 0x33, 0x42, 0x05, 0x0C, 0x0A, 0x28, 0x2F, 0x0F);
  ili_send(0, 0x11);                           /* sortie de veille */
  HAL_Delay(200);
  ili_send(0, 0x29);                           /* affichage */
  ili_send(0, 0x2C);
}

static void af(GPIO_TypeDef *p, uint16_t pins, uint8_t a)
{
  GPIO_InitTypeDef g = {0};
  g.Pin = pins; g.Mode = GPIO_MODE_AF_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = a;
  HAL_GPIO_Init(p, &g);
}

/* ---------- LTDC : 240 × 320, horloge pixel 6 MHz (PLLSAI 192 MHz / 4 / 8), synchros de l'ILI9341 ---------- */
static void ltdc_init(void)
{
  RCC_PeriphCLKInitTypeDef p = {0};
  p.PeriphClockSelection = RCC_PERIPHCLK_LTDC;
  p.PLLSAI.PLLSAIN = 192; p.PLLSAI.PLLSAIR = 4; p.PLLSAIDivR = RCC_PLLSAIDIVR_8;
  HAL_RCCEx_PeriphCLKConfig(&p);
  __HAL_RCC_LTDC_CLK_ENABLE();
  /* broches RGB (schéma de la carte MB1075) */
  af(GPIOA, GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_6 | GPIO_PIN_11 | GPIO_PIN_12, GPIO_AF14_LTDC);
  af(GPIOB, GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11, GPIO_AF14_LTDC);
  af(GPIOC, GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_10, GPIO_AF14_LTDC);
  af(GPIOD, GPIO_PIN_3 | GPIO_PIN_6, GPIO_AF14_LTDC);
  af(GPIOF, GPIO_PIN_10, GPIO_AF14_LTDC);
  af(GPIOG, GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_11, GPIO_AF14_LTDC);
  af(GPIOB, GPIO_PIN_0 | GPIO_PIN_1, GPIO_AF9_LTDC);
  af(GPIOG, GPIO_PIN_10 | GPIO_PIN_12, GPIO_AF9_LTDC);
  /* synchro H 10, porche arrière H 20, actif 240, porche avant H 10 ; V : 2, 2, 320, 4 */
  LTDC->SSCR  = (9u << 16) | 1u;
  LTDC->BPCR  = (29u << 16) | 3u;
  LTDC->AWCR  = (269u << 16) | 323u;
  LTDC->TWCR  = (279u << 16) | 327u;
  LTDC->GCR   = 0;                             /* HSYNC, VSYNC, DE actifs à 0 ; horloge non inversée */
  LTDC->BCCR  = 0;
  LTDC_Layer1->WHPCR  = 30u | (269u << 16);
  LTDC_Layer1->WVPCR  = 4u | (323u << 16);
  LTDC_Layer1->PFCR   = 2u;                    /* RGB565 */
  LTDC_Layer1->CACR   = 255u;
  LTDC_Layer1->DCCR   = 0;
  LTDC_Layer1->BFCR   = (4u << 8) | 5u;
  LTDC_Layer1->CFBAR  = (uint32_t)fb;
  LTDC_Layer1->CFBLR  = ((PW * 2u) << 16) | (PW * 2u + 3u);
  LTDC_Layer1->CFBLNR = PH;
  LTDC_Layer1->CR     = LTDC_LxCR_LEN;
  LTDC->SRCR  = LTDC_SRCR_IMR;
  LTDC->GCR  |= LTDC_GCR_LTDCEN;
}

/* ---------- STMPE811 (I2C3 : PA8 SCL, PC9 SDA ; adresse 0x82) ---------- */
#define TS_ADDR 0x82
static void ts_wr(uint8_t r, uint8_t v) { HAL_I2C_Mem_Write(&hi2c3, TS_ADDR, r, 1, &v, 1, 5); }
static uint8_t ts_rd(uint8_t r) { uint8_t v = 0; HAL_I2C_Mem_Read(&hi2c3, TS_ADDR, r, 1, &v, 1, 5); return v; }
static void ts_init(void)
{
  __HAL_RCC_I2C3_CLK_ENABLE();
  GPIO_InitTypeDef g = {0};
  g.Mode = GPIO_MODE_AF_OD; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_HIGH; g.Alternate = GPIO_AF4_I2C3;
  g.Pin = GPIO_PIN_8; HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_9; HAL_GPIO_Init(GPIOC, &g);
  hi2c3.Instance = I2C3;
  hi2c3.Init.ClockSpeed = 100000; hi2c3.Init.DutyCycle = I2C_DUTYCYCLE_2; hi2c3.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c3.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE; hi2c3.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c3.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c3) != HAL_OK) return;
  if (((ts_rd(0x00) << 8) | ts_rd(0x01)) != 0x0811) return;     /* CHIP_ID */
  ts_wr(0x03, 0x02); HAL_Delay(10); ts_wr(0x03, 0x00); HAL_Delay(2);   /* remise à zéro logicielle */
  ts_wr(0x17, (uint8_t)(ts_rd(0x17) & ~0xF0u));                 /* IO4..7 : fonction tactile */
  ts_wr(0x04, (uint8_t)(ts_rd(0x04) & ~0x03u));                 /* horloges ADC et TSC */
  ts_wr(0x20, 0x49); HAL_Delay(2);                              /* ADC : 80 cycles, 12 bits */
  ts_wr(0x21, 0x01);                                            /* ADC 3,25 MHz */
  ts_wr(0x41, 0x9A);                                            /* 4 mesures, attente 500 µs, stabilisation 500 µs */
  ts_wr(0x4A, 0x01);                                            /* FIFO : seuil 1 */
  ts_wr(0x4B, 0x01); ts_wr(0x4B, 0x00);                         /* FIFO vidée */
  ts_wr(0x56, 0x01); ts_wr(0x58, 0x01);
  ts_wr(0x40, 0x01);                                            /* TSC en marche, X et Y */
  ts_wr(0x0B, 0xFF);
  ts_ok = 1;
}

/* ---------- dessin (coordonnées logiques, selon la rotation) ---------- */
static inline void px(int x, int y, uint16_t c)
{
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) return;
  int a, b;
  switch (rot) { case 1: a = PW - 1 - y; b = x; break; case 2: a = PW - 1 - x; b = PH - 1 - y; break;
                 case 3: a = y; b = PH - 1 - x; break; default: a = x; b = y; }
  fb[b * PW + a] = c;
}
static void fill(int x, int y, int w, int h, uint16_t c)
{
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > W) w = W - x;
  if (y + h > H) h = H - y;
  if (w <= 0 || h <= 0) return;
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(x + i, y + j, c);
}
static void line(int x0, int y0, int x1, int y1, uint16_t c)
{
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
  for (int n = 0; n < 2000; n++) {
    px(x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * e;
    if (e2 >= dy) { e += dy; x0 += sx; }
    if (e2 <= dx) { e += dx; y0 += sy; }
  }
}
/* lettre accentuée (Latin-1 0xC0..0xFF) -> lettre simple : les polices ne vont que de 32 à 126 */
static char plain(unsigned c)
{
  static const char L[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  if (c >= 0xC0 && c <= 0xFF) return L[c - 0xC0];
  if (c == 0xB0) return 'o';                   /* degré */
  return c >= 32 && c < 127 ? (char)c : '?';
}
/* texte UTF-8 ; renvoie la largeur dessinée */
static int text(int x, int y, int sz, uint16_t fg, int bg, const char *s)
{
  sFONT *f = FONT[sz < 1 ? 0 : sz > 5 ? 4 : sz - 1];
  int bpr = (f->Width + 7) / 8, x0 = x;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    unsigned c = *p;
    if (c >= 0xC0 && (p[1] & 0xC0) == 0x80) { c = ((c & 0x1Fu) << 6) | (p[1] & 0x3Fu); p++; while ((p[1] & 0xC0) == 0x80) p++; }
    else if (c >= 0x80) continue;
    char ch = plain(c);
    const uint8_t *g = f->table + (unsigned)(ch - 32) * f->Height * (unsigned)bpr;
    for (int j = 0; j < f->Height; j++)
      for (int i = 0; i < f->Width; i++) {
        int on = (g[j * bpr + i / 8] >> (7 - (i & 7))) & 1;
        if (on) px(x + i, y + j, fg); else if (bg >= 0) px(x + i, y + j, (uint16_t)bg);
      }
    x += f->Width;
  }
  return x - x0;
}

/* couleur : RRGGBB, #RRGGBB, 0xRRGGBB ou un nom simple ; « - » = transparent (fond seulement) */
static int color(const char *s, int dflt)
{
  if (!s) return dflt;
  if (s[0] == '-' && !s[1]) return -1;
  static const struct { const char *n; uint32_t v; } N[] = {
    {"noir", 0x000000}, {"blanc", 0xFFFFFF}, {"rouge", 0xFF0000}, {"vert", 0x00C000}, {"bleu", 0x0060FF},
    {"jaune", 0xFFE000}, {"orange", 0xFF8000}, {"gris", 0x808080}, {"cyan", 0x00E0FF}, {"violet", 0xA040FF} };
  for (unsigned k = 0; k < sizeof N / sizeof N[0]; k++) if (!strcmp(s, N[k].n)) { uint32_t v = N[k].v; return (int)(((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x1F)); }
  if (s[0] == '#') s++;
  else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
  uint32_t v = (uint32_t)strtoul(s, NULL, 16);
  return (int)(((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x1F));
}

void lcd_init(void)
{
  __HAL_RCC_GPIOC_CLK_ENABLE(); __HAL_RCC_GPIOD_CLK_ENABLE(); __HAL_RCC_GPIOF_CLK_ENABLE(); __HAL_RCC_GPIOG_CLK_ENABLE();
  GPIO_InitTypeDef g = {0};
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_2, GPIO_PIN_SET);
  HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12 | GPIO_PIN_13, GPIO_PIN_SET);
  g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_HIGH;
  g.Pin = GPIO_PIN_2; HAL_GPIO_Init(GPIOC, &g);                  /* CS */
  g.Pin = GPIO_PIN_12 | GPIO_PIN_13; HAL_GPIO_Init(GPIOD, &g);   /* RDX, WRX (D/C) */
  __HAL_RCC_SPI5_CLK_ENABLE();
  af(GPIOF, GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9, GPIO_AF5_SPI5);
  hspi5.Instance = SPI5;
  hspi5.Init.Mode = SPI_MODE_MASTER; hspi5.Init.Direction = SPI_DIRECTION_2LINES; hspi5.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi5.Init.CLKPolarity = SPI_POLARITY_LOW; hspi5.Init.CLKPhase = SPI_PHASE_1EDGE; hspi5.Init.NSS = SPI_NSS_SOFT;
  hspi5.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;      /* 84 MHz / 16 = 5,25 MHz */
  hspi5.Init.FirstBit = SPI_FIRSTBIT_MSB; hspi5.Init.TIMode = SPI_TIMODE_DISABLE; hspi5.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  HAL_SPI_Init(&hspi5);
  memset(fb, 0, sizeof fb);
  ltdc_init();
  ili_init();
  lcd_ok = 1;
  /* écran d'accueil : en attendant que la F746 dessine */
  fill(0, 0, W, 40, (uint16_t)color("0b3d91", 0));
  text(8, 12, 3, 0xFFFF, -1, "STM32 Studio");
  text(8, 56, 2, (uint16_t)color("b0bec5", 0), -1, "Coprocesseur F429");
  text(8, 76, 2, (uint16_t)color("b0bec5", 0), -1, "Ecran pilote par la F746");
  text(8, 300, 1, (uint16_t)color("607d8b", 0), -1, "USB CN6 -> CN13 de la F746");
  ts_init();
  gyro_init(&hspi5);                           /* le gyroscope partage SPI5 */
}
const char *lcd_name(void) { return !lcd_ok ? "aucun" : ts_ok ? "240x320,tactile" : "240x320"; }

/* nombre entier (avec signe) ; renvoie 0 si absent */
static int num(char **w, int n, int k, int d) { return k < n ? atoi(w[k]) : d; }

/* !LCD sous-commande …  (le dessin ne répond rien, sauf en cas d'erreur : la F746 peut en envoyer beaucoup) */
void lcd_cmd(char *a)
{
  if (!lcd_ok) { reply("$ERR LCD : ecran absent"); return; }
  while (*a == ' ') a++;
  /* TXT : le texte va jusqu'à la fin de la ligne */
  if (!strncmp(a, "TXT ", 4) || !strncmp(a, "txt ", 4)) {
    char *w[6]; int n = 0; char *p = a + 4;
    while (n < 5) {
      while (*p == ' ') p++;
      if (!*p) break;
      w[n++] = p; while (*p && *p != ' ') p++;
      if (*p) *p++ = 0;
    }
    if (n < 5) { reply("$ERR LCD TXT x y taille couleur fond texte"); return; }
    while (*p == ' ') p++;
    text(atoi(w[0]), atoi(w[1]), atoi(w[2]), (uint16_t)color(w[3], 0xFFFF), color(w[4], -1), p);
    return;
  }
  char *w[10]; int n = 0; char *p = a;
  while (n < 10) {
    while (*p == ' ') p++;
    if (!*p) break;
    w[n++] = p; while (*p && *p != ' ') p++;
    if (*p) *p++ = 0;
  }
  if (!n) { replyf("$LCD %s %d %d", lcd_name(), W, H); return; }
  for (char *q = w[0]; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
  const char *c = w[0];
  if (!strcmp(c, "CLR")) { int col = color(n > 1 ? w[1] : NULL, 0); fill(0, 0, W, H, (uint16_t)(col < 0 ? 0 : col)); return; }
  if (!strcmp(c, "ROT")) {
    rot = num(w, n, 1, 0) & 3; W = (rot & 1) ? PH : PW; H = (rot & 1) ? PW : PH;
    replyf("$LCD ROT %d %d %d", rot, W, H); return;
  }
  if (!strcmp(c, "RECT") || !strcmp(c, "CADRE")) {
    if (n < 6) { replyf("$ERR LCD %s x y l h couleur", c); return; }
    int x = atoi(w[1]), y = atoi(w[2]), l = atoi(w[3]), h = atoi(w[4]); int col = color(w[5], 0xFFFF); if (col < 0) return;
    if (c[0] == 'R') fill(x, y, l, h, (uint16_t)col);
    else { fill(x, y, l, 1, (uint16_t)col); fill(x, y + h - 1, l, 1, (uint16_t)col); fill(x, y, 1, h, (uint16_t)col); fill(x + l - 1, y, 1, h, (uint16_t)col); }
    return;
  }
  if (!strcmp(c, "LINE")) {
    if (n < 6) { reply("$ERR LCD LINE x0 y0 x1 y1 couleur"); return; }
    int col = color(w[5], 0xFFFF); if (col >= 0) line(atoi(w[1]), atoi(w[2]), atoi(w[3]), atoi(w[4]), (uint16_t)col);
    return;
  }
  if (!strcmp(c, "BAR")) {                     /* jauge : x y l h pourcent couleur fond (verticale si h > l) */
    if (n < 6) { reply("$ERR LCD BAR x y l h pourcent couleur [fond]"); return; }
    int x = atoi(w[1]), y = atoi(w[2]), l = atoi(w[3]), h = atoi(w[4]);
    float v = strtof(w[5], NULL); if (v < 0) v = 0;
    if (v > 100) v = 100;
    int col = color(n > 6 ? w[6] : NULL, color("00c000", 0)), bg = color(n > 7 ? w[7] : NULL, color("263238", 0));
    if (h > l) { int k = (int)(v * (float)h / 100.f + .5f); if (bg >= 0) fill(x, y, l, h - k, (uint16_t)bg); if (col >= 0) fill(x, y + h - k, l, k, (uint16_t)col); }
    else { int k = (int)(v * (float)l / 100.f + .5f); if (col >= 0) fill(x, y, k, h, (uint16_t)col); if (bg >= 0) fill(x + k, y, l - k, h, (uint16_t)bg); }
    return;
  }
  replyf("$ERR LCD : sous-commande inconnue %s (CLR ROT TXT RECT CADRE LINE BAR)", c);
}

/* toutes les 20 ms : position du doigt, en coordonnées logiques. Correction des mesures brutes comme le BSP de ST. */
static int t_on, t_x, t_y; static uint32_t t_last;
void lcd_touch_poll(uint32_t now)
{
  if (!ts_ok || now - t_last < 20u) return;
  t_last = now;
  int down = (ts_rd(0x40) & 0x80) != 0;
  if (!down) {
    if (t_on) { t_on = 0; reply("$TOUCH -1 -1"); }
    ts_wr(0x4B, 0x01); ts_wr(0x4B, 0x00);
    return;
  }
  if (ts_rd(0x4C) == 0) return;               /* FIFO vide : pas encore de mesure */
  uint8_t d[4] = {0};
  HAL_I2C_Mem_Read(&hi2c3, TS_ADDR, 0xD7, 1, d, 4, 5);
  ts_wr(0x4B, 0x01); ts_wr(0x4B, 0x00);
  uint32_t xyz = (uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
  int rx = (int)((xyz >> 20) & 0xFFF), ry = (int)((xyz >> 8) & 0xFFF);
  int a = (rx <= 3000 ? 3870 - rx : 3800 - rx) / 15, b = (ry - 360) / 11;   /* -> 0..239, 0..319 */
  if (a < 0) a = 0;
  if (a > PW - 1) a = PW - 1;
  if (b < 0) b = 0;
  if (b > PH - 1) b = PH - 1;
  int x, y;
  switch (rot) { case 1: x = b; y = PW - 1 - a; break; case 2: x = PW - 1 - a; y = PH - 1 - b; break;
                 case 3: x = PH - 1 - b; y = a; break; default: x = a; y = b; }
  if (!t_on || abs(x - t_x) > 2 || abs(y - t_y) > 2) { t_on = 1; t_x = x; t_y = y; replyf("$TOUCH %d %d", x, y); }
}
