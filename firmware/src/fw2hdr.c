/* En-tête de la partie QSPI du firmware (rempli après l'édition de liens par tools/fw2pack.py) */
#include "main.h"
const fw2_hdr_t fw2_hdr __attribute__((section(".fw2hdr"), used)) = { {'?', '?', '?', '?'}, 0, 0, 0 };
