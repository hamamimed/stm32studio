/* geo_blk.h — STM32 Studio : blocs « Formules » (mêmes formules que la page Cercle et triangles et l'appli geo)
 * Fichier autonome (math.h seulement) : utilisé par l'interpréteur du firmware et par l'export C du studio. */
#ifndef GEO_BLK_H
#define GEO_BLK_H

enum {
  GB_CERCLE,    /* r                 -> aire, périmètre */
  GB_ARC,       /* r, angle (°)      -> arc, corde */
  GB_PYTHA,     /* a, b              -> hypoténuse c, aire du triangle rectangle */
  GB_HERON,     /* a, b, c           -> aire (NAN si impossible), périmètre */
  GB_KASHI,     /* b, c, angle A (°) -> côté a, aire */
  GB_SINUS,     /* a, A (°), B (°)   -> côté b, côté c */
  GB_TRIGO,     /* angle (°), hyp    -> opposé (hyp sin), adjacent (hyp cos) */
  GB_VERIN,     /* P (bar), D (mm), rendement (%) -> force (kg), force (N) */
  GB_COURANT,   /* P (kW), U (V), phases (1 ou 3) -> courant (A), calibre du disjoncteur (A) */
  GB_SECTION,   /* P (kW), longueur (m), phases   -> section (mm², 0 si aucune), chute de tension (%) */
  GB_CHUTE,     /* h (m), g (m/s²)   -> durée (s), vitesse (m/s) */
  GB_PORTEE,    /* v0 (m/s), angle (°), h0 (m) -> portée (m), durée du vol (s) */
  GB_BINOM,     /* n, p, k           -> P(X = k), P(X <= k) */
  GB_NORMALE,   /* moyenne, écart-type, x -> P(X <= x), z */
  GB_COUNT
};

/* calcule la formule n° code ; renvoie la 1re sortie, la 2e dans *o2 (si o2 non nul) */
double geo_blk(int code, double a, double b, double c, double *o2);

#endif
