/* STM32 Studio — appli « geo » (Cercle et triangles), appelée par apps.c */
#ifndef GEO_H
#define GEO_H
#include <stdint.h>
#include "lvgl.h"
void geo_create(lv_obj_t *root, int w, int h, uint16_t *canvas_buf);  /* zone w × h, toile RGB565 */
void geo_poll(void);
void geo_leave(void);    /* avant la suppression de l'appli : sauvegarde de 0:/geo.cfg */
#endif
