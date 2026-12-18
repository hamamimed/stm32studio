/* expr.h — STM32 Studio : évaluateur de formules scientifiques
 * Syntaxe : nombres (1.5, 2e-3), variables x a b, constantes pi e,
 * + - * / % ^ (puissance, associative à droite), parenthèses, multiplication implicite (2x, 3(x+1), 2pi),
 * fonctions : sin cos tan asin acos atan sinh cosh tanh sqrt exp ln log (base 10) abs floor ceil round
 *             atan2(y,x) min(a,b) max(a,b) pow(a,b)          — angles en radians */
#ifndef STUDIO_EXPR_H
#define STUDIO_EXPR_H
#include <stdint.h>

#define EXPR_MAX 64

typedef struct {
  uint8_t n;
  uint8_t op[EXPR_MAX];
  float   v[EXPR_MAX];
} expr_t;

/* 0 = OK, sinon position (1..) de l'erreur dans le texte */
int   expr_compile(expr_t *e, const char *s);
/* NaN si la formule n'a pas été compilée correctement ou si le calcul est impossible */
float expr_eval(const expr_t *e, float x, float a, float b);

#endif
