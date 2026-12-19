/* httpd.c — STM32 Studio : serveur HTTP de fichiers microSD (LwIP raw API, sans RTOS)
 *
 *   GET    /api/info              {"fw":"1.4","sd":1}
 *   GET    /api/df?d=0|1          {"total":ko,"free":ko}   (0 = microSD, 1 = flash QSPI)
 *   GET    /api/ls?p=/dossier     {"items":[{"d":0,"s":123,"t":"2026-01-01 12:00","n":"nom"},...]}
 *   GET    /f/<chemin>            contenu du fichier
 *   PUT    /f/<chemin>            écrit le corps de la requête dans le fichier (écrase)
 *   DELETE /f/<chemin>            supprime un fichier ou un dossier vide
 *   POST   /api/mkdir?p=/dossier
 *   POST   /api/mv?a=/ancien&b=/nouveau
 *   GET    /                      le studio intégré, ou celui de 1:/www s'il est plus récent (1:/www/version.txt)
 *                                  (mis à jour depuis le studio), sinon la copie intégrée au firmware
 * Les chemins peuvent commencer par un lecteur : 0:/ (microSD, par défaut) ou 1:/ (flash QSPI).
 *   POST   /api/rx                commandes du studio (même protocole que la liaison série)
 *   GET    /api/log?s=pos         sortie texte de la carte : "pos\n" + texte depuis pos
 *   GET    /api/audio?s=pos       capture audio : 4 octets pos + données µ-law depuis pos
 * Toutes les réponses autorisent CORS (le studio est ouvert depuis un fichier local). */
#include "main.h"
#include "lwip/tcp.h"
#include "ff.h"
#include <string.h>
#include <stdlib.h>

#ifndef HTTPD_PORT
#define HTTPD_PORT 80
#endif
#define MAXC  8
#define HMAX  1536

enum { M_HDR, M_BODY, M_SEND, M_DONE };

typedef struct {
  struct tcp_pcb *pcb;
  uint8_t used, mode, file, mem_list, sink;   /* sink : 0 = fichier, 1 = commandes */
  const char *extra;
  char hdr[HMAX]; uint16_t hlen;
  uint32_t clen, got;
  char head[384]; uint16_t hpos, hlen2;
  const char *mem; uint32_t mpos, mlen;
  uint32_t inflight;
} conn_t;

static conn_t C[MAXC];
static struct tcp_pcb *lpcb;

/* une seule transmission de fichier à la fois (tampon aligné pour le DMA SD) */
static FIL xf;
static int xowner = -1;
static uint8_t xbuf[4096] __attribute__((aligned(4)));
static uint32_t xfill;
/* réponse JSON partagée */
#define JBUF_SIZE 12288u
#define jbuf ((char *)0xC0120000u)   /* en SDRAM */
static int jowner = -1;
static char small[256];
#define LBUF ((char *)0xC0138000u)          /* réponses /api/log et /api/audio (SDRAM) */
#define LBUF_N 8192u
static int lowner = -1;
/* page servie quand la partie QSPI du firmware manque (en flash interne) */
static const char FW2_PAGE[] =
"<!DOCTYPE html><html lang=fr><meta charset=utf-8><meta name=viewport content='width=device-width'><title>STM32 Studio - installation</title>"
"<body style='font:16px system-ui;background:#16181d;color:#ddd;max-width:640px;margin:40px auto;padding:0 16px'>"
"<h2 style='color:#ffa726'>STM32 Studio " FW_VERSION " : partie QSPI du firmware</h2>"
"<p>La flash interne contient le d&eacute;marrage, le r&eacute;seau et l'interpr&eacute;teur. L'interface graphique (LVGL), le lecteur multim&eacute;dia "
"et le studio sont dans la flash QSPI de la carte, et cette partie est absente ou vient d'un autre build.</p>"
"<p>Choisis le fichier <b>stm32studio-qspi.bin</b> t&eacute;l&eacute;charg&eacute; avec <b>stm32studio-fw.bin</b> (m&ecirc;me build) :</p>"
"<p><input type=file id=f accept='.bin'></p><pre id=o style='background:#000;padding:10px;min-height:5em;white-space:pre-wrap'></pre>"
"<script>const o=document.getElementById('o'),L=t=>o.textContent+=t+'\\n',W=ms=>new Promise(r=>setTimeout(r,ms));"
"const info=async()=>{try{return await (await fetch('/api/info',{cache:'no-store'})).json()}catch(e){return null}};"
"(async()=>{const j=await info();if(j&&j.fw2)L('Etat de la carte : '+j.fw2)})();"
"document.getElementById('f').onchange=async e=>{const f=e.target.files[0];if(!f)return;"
"L('Envoi de '+f.name+' ('+Math.round(f.size/1024)+' Ko) vers le disque 1: ...');"
"const r=await fetch('/f/1:/stm32studio-qspi.bin',{method:'PUT',body:f}).catch(()=>null);"
"if(!r||!r.ok){L('Echec de l envoi');return}"
"L('Installation dans la flash QSPI (30 s a 1 min), puis redemarrage...');"
"await fetch('/api/rx',{method:'POST',body:'@FW2 1:/stm32studio-qspi.bin\\n'}).catch(()=>0);"
"let last='',lost=0;for(let k=0;k<120;k++){await W(2000);const j=await info();"
"if(!j){if(!lost){L('(la carte ne repond pas : installation ou redemarrage en cours)');lost=1}continue}"
"if(lost){L('La carte repond de nouveau.');lost=0}"
"if(j.fw2&&j.fw2!==last){last=j.fw2;L('Etat : '+j.fw2)}"
"if(j.ui){L('Termine : interface demarree.');setTimeout(()=>location.reload(),1500);return}"
"if(/echec|abimee|plante|autre build|absente|fausse/.test(j.fw2||'')&&k>3){L('Copie ce texte et envoie-le a Claude.');return}}"
"L('Toujours rien apres 4 min : regarder l ecran de la carte et la console serie.')};"
"</script>";

extern const unsigned char studio_html_gz[];
extern const unsigned int studio_html_ver;
extern const unsigned int studio_html_gz_len;

/* ---------------- utilitaires ---------------- */
static char *u2s(uint32_t v, char *t)
{
  char b[11]; int n = 0, k = 0;
  do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  while (n) t[k++] = b[--n];
  t[k] = 0; return t;
}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static void urldec(char *s)
{
  char *d = s;
  for (; *s; s++) {
    if (*s == '%' && hexv(s[1]) >= 0 && hexv(s[2]) >= 0) { *d++ = (char)(hexv(s[1]) * 16 + hexv(s[2])); s += 2; }
    else if (*s == '+') *d++ = ' ';
    else *d++ = *s;
  }
  *d = 0;
}
/* cherche name=valeur dans la chaîne de requête (modifie q) */
static char *qarg(char *q, const char *name)
{
  size_t n = strlen(name);
  while (q && *q) {
    char *amp = strchr(q, '&');
    if (amp) *amp = 0;
    if (!strncmp(q, name, n) && q[n] == '=') { urldec(q + n + 1); fs_from_utf8(q + n + 1); return q + n + 1; }
    q = amp ? amp + 1 : NULL;
  }
  return NULL;
}
static int jesc(char *d, int cap, const char *s)
{
  int n = 0;
  for (; *s && n < cap - 7; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') { d[n++] = '\\'; d[n++] = (char)c; }
    else if (c < 0x20) { d[n++] = ' '; }
    else d[n++] = (char)c;
  }
  d[n] = 0; return n;
}

/* ---------------- envoi ---------------- */
static void conn_free(conn_t *c)
{
  if (c->file && xowner == (int)(c - C)) { f_close(&xf); xowner = -1; }
  if (c->mem_list && jowner == (int)(c - C)) jowner = -1;
  if (lowner == (int)(c - C)) lowner = -1;
  if (c->pcb) {
    tcp_arg(c->pcb, NULL); tcp_recv(c->pcb, NULL); tcp_sent(c->pcb, NULL); tcp_err(c->pcb, NULL); tcp_poll(c->pcb, NULL, 0);
    if (tcp_close(c->pcb) != ERR_OK) tcp_abort(c->pcb);
  }
  memset(c, 0, sizeof *c);
}

static void pump(conn_t *c)
{
  struct tcp_pcb *p = c->pcb;
  if (!p || c->mode != M_SEND) return;
  while (c->hpos < c->hlen2 && tcp_sndbuf(p) > 0) {
    u16_t n = (u16_t)LWIP_MIN((u32_t)tcp_sndbuf(p), (u32_t)(c->hlen2 - c->hpos));
    if (tcp_write(p, c->head + c->hpos, n, TCP_WRITE_FLAG_COPY) != ERR_OK) break;
    c->hpos += n; c->inflight += n;
  }
  if (c->hpos >= c->hlen2) {
    while (c->mem && c->mpos < c->mlen && tcp_sndbuf(p) > 0) {
      u16_t n = (u16_t)LWIP_MIN((u32_t)tcp_sndbuf(p), c->mlen - c->mpos);
      if (tcp_write(p, c->mem + c->mpos, n, TCP_WRITE_FLAG_COPY) != ERR_OK) break;
      c->mpos += n; c->inflight += n;
    }
    while (c->file && tcp_sndbuf(p) >= 1024 && tcp_sndqueuelen(p) < TCP_SND_QUEUELEN - 4) {
      UINT br = 0;
      uint32_t want = LWIP_MIN((u32_t)tcp_sndbuf(p), sizeof xbuf);
      if (f_read(&xf, xbuf, want, &br) != FR_OK || br == 0) { f_close(&xf); xowner = -1; c->file = 0; break; }
      if (tcp_write(p, xbuf, (u16_t)br, TCP_WRITE_FLAG_COPY) != ERR_OK) { f_lseek(&xf, f_tell(&xf) - br); break; }
      c->inflight += br;
      if (br < want) { f_close(&xf); xowner = -1; c->file = 0; break; }
    }
  }
  tcp_output(p);
  int pending = c->hpos < c->hlen2 || (c->mem && c->mpos < c->mlen) || c->file;
  if (!pending) {
    if (c->mem_list && jowner == (int)(c - C)) { jowner = -1; c->mem_list = 0; }
    if (lowner == (int)(c - C)) lowner = -1;
    c->mode = M_DONE;
  }
  if (c->mode == M_DONE && c->inflight == 0) conn_free(c);
}

static void respond(conn_t *c, int code, const char *ctype, uint32_t len, const char *mem)
{
  const char *txt = code == 200 ? "OK" : code == 204 ? "No Content" : code == 404 ? "Not Found" : code == 409 ? "Conflict" :
                    code == 503 ? "Busy" : code == 400 ? "Bad Request" : "Error";
  char n[12];
  c->head[0] = 0;
  strcat(c->head, "HTTP/1.1 "); strcat(c->head, u2s((uint32_t)code, n)); strcat(c->head, " "); strcat(c->head, txt);
  strcat(c->head, "\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, PUT, POST, DELETE, OPTIONS"
                  "\r\nAccess-Control-Allow-Headers: *\r\nAccess-Control-Allow-Private-Network: true"
                  "\r\nAccess-Control-Max-Age: 600\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Type: ");
  strcat(c->head, ctype);
  if (c->extra) { strcat(c->head, "\r\n"); strcat(c->head, c->extra); c->extra = NULL; }
  strcat(c->head, "\r\nContent-Length: "); strcat(c->head, u2s(len, n)); strcat(c->head, "\r\n\r\n");
  c->hlen2 = (uint16_t)strlen(c->head); c->hpos = 0;
  c->mem = mem; c->mpos = 0; c->mlen = mem ? len : 0;
  c->mode = M_SEND;
  pump(c);
}
static void respond_json(conn_t *c, int code, const char *json) { respond(c, code, "application/json", (uint32_t)strlen(json), json); }
static void respond_fr(conn_t *c, FRESULT r)
{
  static const char *const msg[] = { "OK", "erreur disque", "erreur interne", "carte non prete", "fichier introuvable",
    "chemin introuvable", "nom invalide", "acces refuse (dossier non vide ?)", "existe deja", "objet invalide", "protege",
    "lecteur invalide", "non monte", "pas de FAT", "", "delai", "verrouille", "memoire", "trop de fichiers", "parametre" };
  char n[8];
  small[0] = 0;
  if (r == FR_OK) { strcpy(small, "{\"ok\":1}"); respond_json(c, 200, small); return; }
  strcat(small, "{\"err\":"); strcat(small, u2s((uint32_t)r, n)); strcat(small, ",\"msg\":\"");
  strcat(small, (unsigned)r < sizeof msg / sizeof msg[0] ? msg[r] : "?"); strcat(small, "\"}");
  respond_json(c, r == FR_NO_FILE || r == FR_NO_PATH ? 404 : r == FR_EXIST ? 409 : r == FR_DENIED ? 409 : 500, small);
}

/* ---------------- requêtes ---------------- */
static void do_list(conn_t *c, const char *path)
{
  DIR d; FILINFO fi; FRESULT r;
  if (jowner >= 0) { respond_json(c, 503, "{\"err\":99,\"msg\":\"occupe\"}"); return; }
  if ((r = f_opendir(&d, *path ? path : "/")) != FR_OK) { respond_fr(c, r); return; }
  int n = 0, first = 1, trunc = 0;
  n += (int)strlen(strcpy(jbuf, "{\"items\":["));
  while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
    if (n > (int)JBUF_SIZE - 900) { trunc = 1; break; }
    char t[12];
    int y = 1980 + (fi.fdate >> 9), mo = (fi.fdate >> 5) & 15, da = fi.fdate & 31, h = fi.ftime >> 11, mi = (fi.ftime >> 5) & 63;
    char dt[17] = "0000-00-00 00:00";
    dt[0] = (char)('0' + y / 1000); dt[1] = (char)('0' + y / 100 % 10); dt[2] = (char)('0' + y / 10 % 10); dt[3] = (char)('0' + y % 10);
    dt[5] = (char)('0' + mo / 10); dt[6] = (char)('0' + mo % 10); dt[8] = (char)('0' + da / 10); dt[9] = (char)('0' + da % 10);
    dt[11] = (char)('0' + h / 10); dt[12] = (char)('0' + h % 10); dt[14] = (char)('0' + mi / 10); dt[15] = (char)('0' + mi % 10);
    if (!first) jbuf[n++] = ',';
    first = 0;
    n += (int)strlen(strcpy(jbuf + n, (fi.fattrib & AM_DIR) ? "{\"d\":1,\"s\":" : "{\"d\":0,\"s\":"));
    n += (int)strlen(strcpy(jbuf + n, u2s((uint32_t)fi.fsize, t)));
    n += (int)strlen(strcpy(jbuf + n, ",\"t\":\""));
    n += (int)strlen(strcpy(jbuf + n, dt));
    n += (int)strlen(strcpy(jbuf + n, "\",\"n\":\""));
    { char nm[3 * (_MAX_LFN + 1)]; fs_to_utf8(fi.fname, nm, sizeof nm); n += jesc(jbuf + n, 400, nm); }
    n += (int)strlen(strcpy(jbuf + n, "\"}"));
  }
  f_closedir(&d);
  n += (int)strlen(strcpy(jbuf + n, trunc ? "],\"truncated\":1}" : "]}"));
  jowner = (int)(c - C); c->mem_list = 1;
  respond(c, 200, "application/json", (uint32_t)n, jbuf);
}

static void body_flush(void)
{
  UINT bw;
  if (xfill) { f_write(&xf, xbuf, xfill, &bw); xfill = 0; }
}

static void body_data(conn_t *c, const uint8_t *d, uint32_t n)
{
  if (c->sink == 1) {                                  /* commandes du studio */
    uint32_t k = LWIP_MIN(n, c->clen - c->got);
    interp_feed((const char *)d, k); c->got += k;
    if (c->got >= c->clen) respond_json(c, 200, "{\"ok\":1}");
    return;
  }
  while (n && c->got < c->clen) {
    uint32_t k = LWIP_MIN(n, LWIP_MIN((u32_t)sizeof xbuf - xfill, c->clen - c->got));
    memcpy(xbuf + xfill, d, k); xfill += k; d += k; n -= k; c->got += k;
    if (xfill == sizeof xbuf) body_flush();
  }
  if (c->got >= c->clen) {
    char t[12];
    body_flush();
    FRESULT r = f_close(&xf);
    xowner = -1; c->file = 0;
    if (r != FR_OK) { respond_fr(c, r); return; }
    strcpy(small, "{\"ok\":1,\"size\":"); strcat(small, u2s(c->got, t)); strcat(small, "}");
    respond_json(c, 200, small);
  }
}

static void handle(conn_t *c, char *body, uint32_t blen)
{
  char *sp1 = strchr(c->hdr, ' '), *sp2, *q, *path;
  if (!sp1) { respond_json(c, 400, "{\"err\":98}"); return; }
  *sp1 = 0; path = sp1 + 1;
  if (!(sp2 = strchr(path, ' '))) { respond_json(c, 400, "{\"err\":98}"); return; }
  *sp2 = 0;
  /* Content-Length */
  c->clen = 0;
  for (char *h = sp2 + 1; (h = strchr(h, '\n')) != NULL; h++) {
    if (!strncmp(h + 1, "Content-Length:", 15) || !strncmp(h + 1, "content-length:", 15)) { c->clen = (uint32_t)strtoul(h + 16, NULL, 10); break; }
  }
  const char *m = c->hdr;
  if (!strcmp(m, "OPTIONS")) { respond(c, 204, "text/plain", 0, NULL); return; }
  q = strchr(path, '?');
  if (q) *q++ = 0;

  if (FW_SPLIT && !ui_ok && (!strcmp(path, "/") || !strcmp(path, "/index.html"))) {   /* partie QSPI absente : page d'installation */
    respond(c, 200, "text/html; charset=utf-8", (uint32_t)strlen(FW2_PAGE), FW2_PAGE);
    return;
  }
  if (!strcmp(path, "/") || !strcmp(path, "/index.html")) {
    /* version installée dans la flash QSPI, seulement si elle est plus récente que la copie intégrée */
    static const char *const web[2] = { "1:/www/index.html.gz", "1:/www/index.html" };
    unsigned inst = 0;
    if (xowner < 0 && fs_ready("1:") && f_open(&xf, "1:/www/version.txt", FA_READ) == FR_OK) {
      char t[12] = {0}; UINT br; f_read(&xf, t, sizeof t - 1, &br); f_close(&xf); inst = (unsigned)atoi(t);
    }
    if (xowner < 0 && inst > studio_html_ver) {
      for (int k = 0; k < 2; k++) {
        if (f_open(&xf, web[k], FA_READ) != FR_OK) continue;
        if (!f_size(&xf)) { f_close(&xf); continue; }
        xowner = (int)(c - C); c->file = 1;
        if (k == 0) c->extra = "Content-Encoding: gzip";
        respond(c, 200, "text/html; charset=utf-8", (uint32_t)f_size(&xf), NULL);
        return;
      }
    }
  }
  if ((!strcmp(path, "/") || !strcmp(path, "/index.html")) && studio_html_gz_len) {
    c->extra = "Content-Encoding: gzip";
    respond(c, 200, "text/html; charset=utf-8", studio_html_gz_len, (const char *)studio_html_gz);
    return;
  }
  if (!strcmp(path, "/api/shot")) {                 /* capture de l'écran -> 0:/shot.bmp, puis GET /f/0:/shot.bmp */
    if (xowner >= 0) { respond_json(c, 503, "{\"err\":99}"); return; }
    int ok = interp_shot(); respond_json(c, ok ? 200 : 500, ok ? "{\"ok\":1}" : "{\"err\":1}");
    return;
  }
  if (!strcmp(path, "/api/rx") && !strcmp(m, "POST")) {
    c->sink = 1; c->got = 0; c->mode = M_BODY;
    if (!c->clen) { respond_json(c, 200, "{\"ok\":1}"); return; }
    body_data(c, (const uint8_t *)body, blen);
    return;
  }
  if (!strcmp(path, "/api/log") || !strcmp(path, "/api/audio")) {
    if (lowner >= 0) { respond_json(c, 503, "{\"err\":99}"); return; }
    char *sv = qarg(q, "s"); uint32_t since = sv ? (uint32_t)strtoul(sv, NULL, 10) : 0, len = 0, np;
    lowner = (int)(c - C);
    if (path[5] == 'l') {
      char t[12]; u2s(0, t);
      np = netlog_get(since, (uint8_t *)LBUF + 12, LBUF_N - 12, &len);
      u2s(np, t); size_t tl = strlen(t);                 /* "pos\n" juste avant le texte */
      char *start = LBUF + 12 - tl - 1;
      memcpy(start, t, tl); start[tl] = '\n';
      respond(c, 200, "text/plain; charset=utf-8", (uint32_t)(len + tl + 1), start);
    } else {
      np = netaudio_get(since, (uint8_t *)LBUF + 4, LBUF_N - 4, &len);
      memcpy(LBUF, &np, 4);
      respond(c, 200, "application/octet-stream", len + 4, LBUF);
    }
    return;
  }
  if (!strcmp(path, "/api/info") || !strcmp(path, "/")) {
    strcpy(small, "{\"fw\":\"" FW_VERSION "\",\"name\":\"" FW_NAME "\",\"sd\":");
    strcat(small, sd_ready() ? "1" : "0");
    strcat(small, ",\"qspi\":"); strcat(small, fs_ready("1:") ? "1" : "0");
    strcat(small, ",\"ui\":"); strcat(small, ui_ok ? "1" : "0");
    strcat(small, ",\"fw2\":\""); { size_t k = strlen(small); for (const char *p = fw2_status; *p && k < sizeof small - 4; p++) if (*p != '"' && *p != '\\') small[k++] = *p; small[k] = 0; }
    strcat(small, "\"}");
    respond_json(c, 200, small); return;
  }

  if (!strcmp(path, "/api/df")) {
    DWORD fre; FATFS *pf; char t[12];
    char *dv = qarg(q, "d"); const char *drv = (dv && *dv == '1') ? "1:" : (dv && *dv == '2') ? "2:" : "0:";
    if (!fs_ready(drv)) { respond_json(c, 503, "{\"err\":3,\"msg\":\"lecteur indisponible\"}"); return; }
    FRESULT r = f_getfree(drv, &fre, &pf);
    if (r != FR_OK) { respond_fr(c, r); return; }
    strcpy(small, "{\"total\":"); strcat(small, u2s((uint32_t)((pf->n_fatent - 2) * pf->csize * (pf->ssize / 512u) / 2), t));
    strcat(small, ",\"free\":"); strcat(small, u2s((uint32_t)(fre * pf->csize * (pf->ssize / 512u) / 2), t)); strcat(small, "}");
    respond_json(c, 200, small); return;
  }
#define NEED_DRIVE(pth) do { if (!fs_ready(pth)) { respond_json(c, 503, "{\"err\":3,\"msg\":\"lecteur indisponible (pas de carte microSD ou de cle USB ?)\"}"); return; } } while (0)
  if (!strcmp(path, "/api/ls")) { char *p = qarg(q, "p"); if (!p) p = "/"; NEED_DRIVE(p); do_list(c, p); return; }
  if (!strcmp(path, "/api/mkdir") && !strcmp(m, "POST")) { char *p = qarg(q, "p"); if (p) NEED_DRIVE(p); respond_fr(c, p ? f_mkdir(p) : FR_INVALID_PARAMETER); return; }
  if (!strcmp(path, "/api/mv") && !strcmp(m, "POST")) {
    char *b = q ? strstr(q, "b=") : NULL; char *a;
    if (b) { b[-1] = 0; b = qarg(b, "b"); }
    a = qarg(q, "a");
    if (a) NEED_DRIVE(a);
    respond_fr(c, a && b ? f_rename(a, b) : FR_INVALID_PARAMETER); return;
  }
  if (!strncmp(path, "/f/", 3)) {
    char *fp = path + 2;                 /* garde le '/' initial */
    urldec(fp);
    fs_from_utf8(fp);
    if (fp[1] >= '0' && fp[1] <= '9' && fp[2] == ':') fp++;   /* /f/1:/dossier -> 1:/dossier */
    NEED_DRIVE(fp);
    if (!strcmp(m, "DELETE")) { respond_fr(c, f_unlink(fp)); return; }
    if (xowner >= 0) { respond_json(c, 503, "{\"err\":99,\"msg\":\"transfert deja en cours\"}"); return; }
    if (!strcmp(m, "GET")) {
      FRESULT r = f_open(&xf, fp, FA_READ);
      if (r != FR_OK) { respond_fr(c, r); return; }
      xowner = (int)(c - C); c->file = 1;
      respond(c, 200, "application/octet-stream", (uint32_t)f_size(&xf), NULL);
      return;
    }
    if (!strcmp(m, "PUT")) {
      FRESULT r = f_open(&xf, fp, FA_CREATE_ALWAYS | FA_WRITE);
      if (r != FR_OK) { respond_fr(c, r); return; }
      xowner = (int)(c - C); c->file = 1; xfill = 0; c->got = 0;
      c->mode = M_BODY;
      body_data(c, (const uint8_t *)body, blen);
      return;
    }
  }
  respond_json(c, 404, "{\"err\":4,\"msg\":\"inconnu\"}");
}

/* ---------------- callbacks LwIP ---------------- */
static err_t on_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
  conn_t *c = (conn_t *)arg;
  (void)err;
  if (!c) { if (p) pbuf_free(p); tcp_abort(pcb); return ERR_ABRT; }
  if (!p) { if (c->mode == M_BODY && c->file) { f_close(&xf); xowner = -1; c->file = 0; } conn_free(c); return ERR_OK; }
  uint16_t tot = p->tot_len;
  for (struct pbuf *q = p; q; q = q->next) {
    const uint8_t *d = (const uint8_t *)q->payload; uint32_t n = q->len;
    if (c->mode == M_HDR) {
      uint32_t k = LWIP_MIN(n, (u32_t)(HMAX - 1 - c->hlen));
      memcpy(c->hdr + c->hlen, d, k); c->hlen += (uint16_t)k; c->hdr[c->hlen] = 0;
      char *e = strstr(c->hdr, "\r\n\r\n");
      if (e) {
        uint32_t hl = (uint32_t)(e + 4 - c->hdr);
        uint32_t extra = c->hlen - hl;              /* début du corps dans ce paquet */
        static char bodyhead[HMAX];
        memcpy(bodyhead, c->hdr + hl, extra);
        *e = 0;
        handle(c, bodyhead, extra);
        if (c->mode == M_BODY && n > k) body_data(c, d + k, n - k);   /* reste du pbuf non copié */
      } else if (c->hlen >= HMAX - 1) { respond_json(c, 400, "{\"err\":97,\"msg\":\"en-tete trop long\"}"); }
    } else if (c->mode == M_BODY) {
      body_data(c, d, n);
    }
  }
  if (c->used && c->pcb == pcb) tcp_recved(pcb, tot);   /* la connexion a pu être fermée entre-temps */
  pbuf_free(p);
  return ERR_OK;
}

static err_t on_sent(void *arg, struct tcp_pcb *pcb, u16_t len)
{
  conn_t *c = (conn_t *)arg;
  (void)pcb;
  if (!c) return ERR_OK;
  c->inflight = c->inflight > len ? c->inflight - len : 0;
  if (c->mode == M_SEND) pump(c);
  else if (c->mode == M_DONE && c->inflight == 0) conn_free(c);
  return ERR_OK;
}

static err_t on_poll(void *arg, struct tcp_pcb *pcb)
{
  conn_t *c = (conn_t *)arg;
  if (!c) { tcp_abort(pcb); return ERR_ABRT; }
  if (c->mode == M_SEND) pump(c);
  return ERR_OK;
}

static void on_err(void *arg, err_t err)
{
  conn_t *c = (conn_t *)arg;
  (void)err;
  if (!c) return;
  c->pcb = NULL;                       /* déjà libéré par LwIP */
  if (c->file && xowner == (int)(c - C)) { f_close(&xf); xowner = -1; }
  if (c->mem_list && jowner == (int)(c - C)) jowner = -1;
  memset(c, 0, sizeof *c);
}

static err_t on_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
  (void)arg;
  if (err != ERR_OK || !pcb) return ERR_VAL;
  conn_t *c = NULL;
  for (int i = 0; i < MAXC; i++) if (!C[i].used) { c = &C[i]; break; }
  if (!c) { tcp_abort(pcb); return ERR_ABRT; }
  memset(c, 0, sizeof *c);
  c->used = 1; c->pcb = pcb; c->mode = M_HDR;
  tcp_setprio(pcb, TCP_PRIO_MIN);
  tcp_arg(pcb, c);
  tcp_recv(pcb, on_recv);
  tcp_sent(pcb, on_sent);
  tcp_err(pcb, on_err);
  tcp_poll(pcb, on_poll, 2);
  return ERR_OK;
}

void httpd_init(void)
{
  struct tcp_pcb *p = tcp_new();
  if (!p || tcp_bind(p, IP_ADDR_ANY, HTTPD_PORT) != ERR_OK) { uart_puts("@W HTTP: port indisponible\r\n"); return; }
  lpcb = tcp_listen(p);
  tcp_accept(lpcb, on_accept);
}
