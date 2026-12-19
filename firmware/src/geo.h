/* STM32 Studio — appli « geo » (Cercle et triangles), appelée par apps.c */
#ifndef GEO_H
#define GEO_H
#include <stdint.h>
#include "lvgl.h"
void geo_create(lv_obj_t *root, int w, int h, uint16_t *canvas_buf);  /* zone w × h, toile RGB565 */
void geo_poll(void);
void geo_leave(void);    /* avant la suppression de l'appli : sauvegarde de 0:/geo.cfg */
void geo_tab(char t);    /* avant geo_create : onglet imposé ('c' cercle … 'b' probas), 0 = appli complète */
double geo_value(int n, int *count);   /* nombre de la ligne n (0 = formule choisie, en rouge), NAN si aucun ; *count = nb de lignes */
#endif
