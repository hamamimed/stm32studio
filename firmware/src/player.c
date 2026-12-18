/* player.c — STM32 Studio : widget « Lecteur MP3 » de l'écran de la carte
 *   - recherche automatique des .mp3 (microSD puis disque 1:, ou un dossier choisi)
 *   - liste des morceaux, lecture / pause, précédent / suivant, barre de position glissable,
 *     volume, enchaînement automatique des morceaux.
 * Un seul lecteur par écran. Le son sort sur la prise casque CN10. */
#include "main.h"
#include "lvgl.h"
#include <string.h>
#include <stdio.h>

static struct {
  lv_obj_t *root, *list, *title, *time, *seek, *play, *vol, *info;
  int cur, seeking, autonext, gen, ends, sel_btn, was_playing;
  uint32_t t_upd;
  lv_color_t col;
  char rootdir[64];
} PL;

static const char *const NOSONG = "Aucun MP3 trouve (microSD, cle USB ou disque 1:)";

static void fmt_time(char *t, float s)
{
  if (s < 0) s = 0;
  int v = (int)s; if (v > 359999) v = 359999;
  snprintf(t, 12, "%d:%02d", v / 60, v % 60);
}

static void set_play_icon(void)
{
  if (!PL.play) return;
  lv_label_set_text(lv_obj_get_child(PL.play, 0), media_playing(1) && !media_paused() ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

static void mark_current(void)
{
  if (!PL.list) return;
  uint32_t n = lv_obj_get_child_count(PL.list);
  for (uint32_t i = 0; i < n; i++) {
    lv_obj_t *b = lv_obj_get_child(PL.list, (int32_t)i);
    if ((int)i == PL.cur) { lv_obj_add_state(b, LV_STATE_CHECKED); }
    else lv_obj_remove_state(b, LV_STATE_CHECKED);
  }
  if (PL.cur >= 0 && PL.cur < (int)n) lv_obj_scroll_to_view(lv_obj_get_child(PL.list, PL.cur), LV_ANIM_ON);
}

static void play_index(int i)
{
  int n = mp3list_count();
  if (n <= 0) return;
  if (i < 0) i = n - 1;
  if (i >= n) i = 0;
  PL.cur = i;
  if (media_play_mp3(mp3list_path(i), 0) == 0) media_volume((float)lv_slider_get_value(PL.vol));
  PL.ends = media_end_count();
  lv_label_set_text(PL.title, mp3list_name(i));
  mark_current();
  set_play_icon();
}

/* ---------- événements ---------- */
static void ev_item(lv_event_t *e) { play_index((int)(intptr_t)lv_event_get_user_data(e)); }
static void ev_play(lv_event_t *e)
{
  (void)e;
  if (media_playing(1)) media_pause(!media_paused());
  else play_index(PL.cur >= 0 ? PL.cur : 0);
  set_play_icon();
}
static void ev_prev(lv_event_t *e)
{
  (void)e;
  if (media_playing(1) && media_time() > 3.0f) { media_seek(0); return; }   /* début du morceau d'abord */
  play_index(PL.cur - 1);
}
static void ev_next(lv_event_t *e) { (void)e; play_index(PL.cur + 1); }
static void ev_rescan(lv_event_t *e) { (void)e; mp3list_scan(PL.rootdir); }
static void ev_vol(lv_event_t *e) { media_volume((float)lv_slider_get_value((lv_obj_t *)lv_event_get_target(e))); }
static void ev_seek(lv_event_t *e)
{
  lv_event_code_t c = lv_event_get_code(e);
  lv_obj_t *s = (lv_obj_t *)lv_event_get_target(e);
  if (c == LV_EVENT_PRESSED) PL.seeking = 1;
  else if (c == LV_EVENT_VALUE_CHANGED && PL.seeking) {          /* aperçu de la position pendant le glissement */
    char a[12], b[12], t[28];
    fmt_time(a, media_duration() * (float)lv_slider_get_value(s) / 1000.0f); fmt_time(b, media_duration());
    snprintf(t, sizeof t, "%s / %s", a, b); lv_label_set_text(PL.time, t);
  } else if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) {
    if (PL.seeking && media_playing(1)) media_seek(media_duration() * (float)lv_slider_get_value(s) / 1000.0f);
    PL.seeking = 0;
  }
}

static lv_obj_t *mkbtn(lv_obj_t *par, const char *sym, lv_event_cb_t cb, int w, int h)
{
  lv_obj_t *b = lv_button_create(par);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(0x2A2F3A), 0);
  lv_obj_set_style_bg_color(b, PL.col, LV_STATE_PRESSED);
  lv_obj_set_style_radius(b, h / 2, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, sym);
  lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  return b;
}

static void fill_list(void)
{
  if (!PL.list) return;
  lv_obj_clean(PL.list);
  int n = mp3list_count();
  for (int i = 0; i < n; i++) {
    lv_obj_t *b = lv_list_add_button(PL.list, LV_SYMBOL_AUDIO, mp3list_name(i));
    lv_obj_set_style_bg_color(b, lv_color_hex(0x1B1F27), 0);
    lv_obj_set_style_bg_color(b, PL.col, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(b, lv_color_hex(0xE0E0E0), 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0x2A2F3A), 0);
    lv_obj_add_event_cb(b, ev_item, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  if (!n) { lv_obj_t *l = lv_list_add_text(PL.list, NOSONG); lv_obj_set_style_text_color(l, lv_color_hex(0x9AA0AE), 0); lv_obj_set_style_bg_opa(l, 0, 0); }
  /* le morceau en cours garde sa place dans la nouvelle liste */
  PL.cur = -1;
  const char *c = media_current();
  for (int i = 0; c[0] && i < n; i++) if (!strcmp(mp3list_path(i), c)) PL.cur = i;
  mark_current();
}

lv_obj_t *player_create(lv_obj_t *scr, int x, int y, int w, int h, uint32_t col, int font, int vol, int autonext, const char *root)
{
  memset(&PL, 0, sizeof PL);
  PL.cur = -1; PL.autonext = autonext; PL.col = lv_color_hex(col);
  strncpy(PL.rootdir, root ? root : "", sizeof PL.rootdir - 1);
  const lv_font_t *f = font >= 20 ? &lv_font_montserrat_20 : &lv_font_montserrat_14;
  int fh = font >= 20 ? 22 : 16;

  lv_obj_t *o = PL.root = lv_obj_create(scr);
  lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(0x12151B), 0);
  lv_obj_set_style_border_color(o, PL.col, 0); lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_radius(o, 8, 0); lv_obj_set_style_pad_all(o, 6, 0);
  lv_obj_set_style_text_font(o, f, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  int iw = w - 14, yy = 0;

  /* titre (défilant) + temps */
  PL.title = lv_label_create(o);
  lv_label_set_long_mode(PL.title, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_width(PL.title, iw * 62 / 100);
  lv_obj_set_style_text_color(PL.title, lv_color_hex(0xFFFFFF), 0);
  lv_label_set_text(PL.title, "Lecteur MP3");
  lv_obj_set_pos(PL.title, 0, yy);
  PL.time = lv_label_create(o);
  lv_obj_set_style_text_color(PL.time, lv_color_hex(0x9AA0AE), 0);
  lv_label_set_text(PL.time, "0:00 / 0:00");
  lv_obj_align(PL.time, LV_ALIGN_TOP_RIGHT, 0, yy);
  yy += fh + 6;

  /* barre de position glissable */
  PL.seek = lv_slider_create(o);
  lv_slider_set_range(PL.seek, 0, 1000);
  lv_obj_set_size(PL.seek, iw - 12, 8);
  lv_obj_set_pos(PL.seek, 6, yy + 4);
  lv_obj_set_style_bg_color(PL.seek, PL.col, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(PL.seek, PL.col, LV_PART_KNOB);
  lv_obj_set_style_pad_all(PL.seek, 4, LV_PART_KNOB);
  lv_obj_set_ext_click_area(PL.seek, 12);
  lv_obj_add_event_cb(PL.seek, ev_seek, LV_EVENT_ALL, NULL);
  yy += 24;

  /* commandes */
  int bh = h >= 150 ? 40 : 32, bw = bh + 12;
  lv_obj_t *b = mkbtn(o, LV_SYMBOL_PREV, ev_prev, bw, bh); lv_obj_set_pos(b, 0, yy);
  PL.play = mkbtn(o, LV_SYMBOL_PLAY, ev_play, bw + 10, bh); lv_obj_set_pos(PL.play, bw + 6, yy);
  lv_obj_set_style_bg_color(PL.play, PL.col, 0);
  b = mkbtn(o, LV_SYMBOL_NEXT, ev_next, bw, bh); lv_obj_set_pos(b, 2 * bw + 22, yy);
  b = mkbtn(o, LV_SYMBOL_REFRESH, ev_rescan, bh, bh); lv_obj_set_pos(b, 3 * bw + 32, yy);
  int vx = 3 * bw + 32 + bh + 12;
  lv_obj_t *vi = lv_label_create(o); lv_label_set_text(vi, LV_SYMBOL_VOLUME_MAX);
  lv_obj_set_style_text_color(vi, lv_color_hex(0x9AA0AE), 0);
  lv_obj_set_pos(vi, vx, yy + (bh - fh) / 2);
  PL.vol = lv_slider_create(o);
  lv_slider_set_range(PL.vol, 0, 100);
  lv_slider_set_value(PL.vol, vol < 0 ? 0 : vol > 100 ? 100 : vol, LV_ANIM_OFF);
  int vw = iw - vx - fh - 14;
  if (vw < 40) { lv_obj_add_flag(PL.vol, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(vi, LV_OBJ_FLAG_HIDDEN); }
  lv_obj_set_size(PL.vol, vw > 40 ? vw : 40, 8);
  lv_obj_set_pos(PL.vol, vx + fh + 8, yy + bh / 2 - 4);
  lv_obj_set_style_bg_color(PL.vol, PL.col, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(PL.vol, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
  lv_obj_set_ext_click_area(PL.vol, 10);
  lv_obj_add_event_cb(PL.vol, ev_vol, LV_EVENT_VALUE_CHANGED, NULL);
  yy += bh + 6;

  /* liste des morceaux (si la place le permet) */
  if (h - 12 - yy >= 40) {
    PL.list = lv_list_create(o);
    lv_obj_set_pos(PL.list, 0, yy);
    lv_obj_set_size(PL.list, iw + 2, h - 12 - yy);
    lv_obj_set_style_bg_color(PL.list, lv_color_hex(0x1B1F27), 0);
    lv_obj_set_style_border_width(PL.list, 0, 0);
    lv_obj_set_style_pad_all(PL.list, 2, 0);
    lv_obj_set_style_radius(PL.list, 6, 0);
    lv_obj_t *l = lv_list_add_text(PL.list, "Recherche des MP3...");
    lv_obj_set_style_bg_opa(l, 0, 0); lv_obj_set_style_text_color(l, lv_color_hex(0x9AA0AE), 0);
  }
  media_volume((float)lv_slider_get_value(PL.vol));
  mp3list_scan(PL.rootdir);
  PL.gen = -1;                                     /* la liste sera remplie dès la fin de la recherche */
  return o;
}

void player_reset(void) { memset(&PL, 0, sizeof PL); }
void player_drives_changed(void) { if (PL.root && !PL.rootdir[0]) mp3list_scan(""); }   /* clé USB branchée / retirée */

void player_poll(void)
{
  mp3list_poll();
  if (!PL.root) return;
  if (PL.gen != mp3list_gen() && !mp3list_busy()) { PL.gen = mp3list_gen(); fill_list(); }
  /* fin naturelle d'un morceau : le suivant */
  if (PL.ends != media_end_count()) {
    PL.ends = media_end_count();
    if (PL.autonext && mp3list_count() > 0 && PL.cur >= 0) play_index(PL.cur + 1);
    else set_play_icon();
  }
  uint32_t now = HAL_GetTick();
  if (now - PL.t_upd < 250u) return;
  PL.t_upd = now;
  int pl = media_playing(1);
  if (pl != PL.was_playing) { PL.was_playing = pl; set_play_icon(); }
  if (mp3list_busy() && !pl) {
    char t[48]; snprintf(t, sizeof t, "Recherche des MP3... %d", mp3list_count());
    lv_label_set_text(PL.title, t);
  } else if (pl && PL.cur < 0) {                         /* lancé par un bloc ou @MP3 : affiche le nom */
    const char *c = media_current(), *s = strrchr(c, '/');
    if (strcmp(lv_label_get_text(PL.title), s ? s + 1 : c)) lv_label_set_text(PL.title, s ? s + 1 : c);
  } else if (!pl && PL.cur < 0 && !mp3list_busy()) {
    const char *t = mp3list_count() ? "Touchez un morceau" : NOSONG;
    if (strcmp(lv_label_get_text(PL.title), t)) lv_label_set_text(PL.title, t);
  }
  if (!PL.seeking) {
    float d = media_duration(), t = pl ? media_time() : 0;
    char a[12], b[12], s[28];
    fmt_time(a, t); fmt_time(b, d);
    snprintf(s, sizeof s, "%s / %s", a, b);
    if (strcmp(lv_label_get_text(PL.time), s)) lv_label_set_text(PL.time, s);
    int v = d > 0 ? (int)(t / d * 1000.0f) : 0;
    if (v > 1000) v = 1000;
    if (lv_slider_get_value(PL.seek) != v) lv_slider_set_value(PL.seek, v, LV_ANIM_OFF);
  }
}
