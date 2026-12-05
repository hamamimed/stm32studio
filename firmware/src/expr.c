/* expr.c — STM32 Studio : évaluateur de formules (algorithme de la gare de triage -> notation polonaise inverse) */
#include "expr.h"
#include <math.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

enum {
  O_NUM, O_X, O_A, O_B,
  O_ADD, O_SUB, O_MUL, O_DIV, O_MOD, O_POW, O_NEG,
  O_SIN, O_COS, O_TAN, O_ASIN, O_ACOS, O_ATAN, O_SINH, O_COSH, O_TANH,
  O_SQRT, O_EXP, O_LN, O_LOG, O_ABS, O_FLOOR, O_CEIL, O_ROUND,
  O_ATAN2, O_MIN, O_MAX, O_POWF,
  O_LPAR                               /* seulement sur la pile des opérateurs */
};

static const struct { const char *name; uint8_t op, args; } FN[] = {
  {"sin", O_SIN, 1}, {"cos", O_COS, 1}, {"tan", O_TAN, 1}, {"asin", O_ASIN, 1}, {"acos", O_ACOS, 1},
  {"atan", O_ATAN, 1}, {"sinh", O_SINH, 1}, {"cosh", O_COSH, 1}, {"tanh", O_TANH, 1}, {"sqrt", O_SQRT, 1},
  {"exp", O_EXP, 1}, {"ln", O_LN, 1}, {"log", O_LOG, 1}, {"abs", O_ABS, 1}, {"floor", O_FLOOR, 1},
  {"ceil", O_CEIL, 1}, {"round", O_ROUND, 1}, {"atan2", O_ATAN2, 2}, {"min", O_MIN, 2}, {"max", O_MAX, 2},
  {"pow", O_POWF, 2},
};

static int prec(int op) { return op == O_ADD || op == O_SUB ? 1 : op == O_NEG ? 2 : op == O_MUL || op == O_DIV || op == O_MOD ? 3 : op == O_POW ? 5 : 0; }
static int is_fn(int op) { return op >= O_SIN && op <= O_POWF; }
static int nargs(int op)
{
  if (op <= O_B) return 0;
  if (op == O_NEG || (is_fn(op) && op < O_ATAN2)) return 1;
  return 2;
}

int expr_compile(expr_t *e, const char *s)
{
  uint8_t st[EXPR_MAX]; int sp = 0, depth = 0;
  int prev_val = 0;                         /* le jeton précédent est-il une valeur ? */
  const char *p = s;
  e->n = 0;

#define EMIT(o, val) do { if (e->n >= EXPR_MAX) goto err; e->op[e->n] = (uint8_t)(o); e->v[e->n] = (val); e->n++; \
                          depth += 1 - nargs(o); if (depth < 1) goto err; } while (0)
#define PUSH(o) do { if (sp >= EXPR_MAX) goto err; st[sp++] = (uint8_t)(o); } while (0)
#define IMPLICIT() do { if (prev_val) { while (sp && st[sp - 1] != O_LPAR && !is_fn(st[sp - 1]) && prec(st[sp - 1]) >= prec(O_MUL)) { sp--; EMIT(st[sp], 0); } PUSH(O_MUL); } } while (0)

  while (*p) {
    char c = *p;
    if (c == ' ' || c == '\t') { p++; continue; }
    if (isdigit((unsigned char)c) || (c == '.' && isdigit((unsigned char)p[1]))) {
      char *end; float v = strtof(p, &end);
      IMPLICIT();
      EMIT(O_NUM, v); p = end; prev_val = 1; continue;
    }
    if (isalpha((unsigned char)c)) {
      char id[8]; int k = 0;
      while (isalnum((unsigned char)*p) && k < 7) id[k++] = (char)tolower((unsigned char)*p++);
      id[k] = 0;
      if (isalnum((unsigned char)*p)) goto err;
      IMPLICIT();
      if (!strcmp(id, "x")) { EMIT(O_X, 0); prev_val = 1; continue; }
      if (!strcmp(id, "a")) { EMIT(O_A, 0); prev_val = 1; continue; }
      if (!strcmp(id, "b")) { EMIT(O_B, 0); prev_val = 1; continue; }
      if (!strcmp(id, "pi")) { EMIT(O_NUM, 3.14159265f); prev_val = 1; continue; }
      if (!strcmp(id, "e")) { EMIT(O_NUM, 2.71828183f); prev_val = 1; continue; }
      int f = -1;
      for (unsigned i = 0; i < sizeof FN / sizeof FN[0]; i++) if (!strcmp(id, FN[i].name)) f = (int)i;
      if (f < 0) goto err;
      while (*p == ' ') p++;
      if (*p != '(') goto err;
      PUSH(FN[f].op); PUSH(O_LPAR); p++; prev_val = 0; continue;
    }
    if (c == '(') { IMPLICIT(); PUSH(O_LPAR); p++; prev_val = 0; continue; }
    if (c == ')' || c == ',') {
      while (sp && st[sp - 1] != O_LPAR) { sp--; EMIT(st[sp], 0); }
      if (!sp || !prev_val) goto err;
      if (c == ')') {
        sp--;                                         /* enlève '(' */
        if (sp && is_fn(st[sp - 1])) { sp--; EMIT(st[sp], 0); }
        prev_val = 1;
      } else {
        if (sp < 2 || !is_fn(st[sp - 2]) || nargs(st[sp - 2]) != 2) goto err;
        prev_val = 0;
      }
      p++; continue;
    }
    int op = c == '+' ? O_ADD : c == '-' ? O_SUB : c == '*' ? O_MUL : c == '/' ? O_DIV : c == '%' ? O_MOD : c == '^' ? O_POW : -1;
    if (op < 0) goto err;
    if (!prev_val) {
      if (op == O_SUB) op = O_NEG;
      else if (op == O_ADD) { p++; continue; }
      else goto err;
    }
    if (op != O_NEG) {
      while (sp && st[sp - 1] != O_LPAR && !is_fn(st[sp - 1]) &&
             (prec(st[sp - 1]) > prec(op) || (prec(st[sp - 1]) == prec(op) && op != O_POW))) { sp--; EMIT(st[sp], 0); }
    }
    PUSH(op); p++; prev_val = 0;
  }
  if (!prev_val) goto err;
  while (sp) { sp--; if (st[sp] == O_LPAR) goto err; EMIT(st[sp], 0); }
  if (depth != 1) goto err;
  return 0;
err:
  e->n = 0;
  return (int)(p - s) + 1;
#undef EMIT
#undef PUSH
#undef IMPLICIT
}

float expr_eval(const expr_t *e, float x, float a, float b)
{
  float s[EXPR_MAX]; int n = 0;
  if (!e->n) return NAN;
  for (int i = 0; i < e->n; i++) {
    int o = e->op[i];
    float r, u = n ? s[n - 1] : 0, w = n > 1 ? s[n - 2] : 0;
    switch (o) {
      case O_NUM: s[n++] = e->v[i]; continue;
      case O_X: s[n++] = x; continue;
      case O_A: s[n++] = a; continue;
      case O_B: s[n++] = b; continue;
      case O_ADD: r = w + u; break;
      case O_SUB: r = w - u; break;
      case O_MUL: r = w * u; break;
      case O_DIV: r = w / u; break;
      case O_MOD: r = fmodf(w, u); break;
      case O_POW: case O_POWF: r = powf(w, u); break;
      case O_ATAN2: r = atan2f(w, u); break;
      case O_MIN: r = w < u ? w : u; break;
      case O_MAX: r = w > u ? w : u; break;
      case O_NEG: s[n - 1] = -u; continue;
      case O_SIN: s[n - 1] = sinf(u); continue;
      case O_COS: s[n - 1] = cosf(u); continue;
      case O_TAN: s[n - 1] = tanf(u); continue;
      case O_ASIN: s[n - 1] = asinf(u); continue;
      case O_ACOS: s[n - 1] = acosf(u); continue;
      case O_ATAN: s[n - 1] = atanf(u); continue;
      case O_SINH: s[n - 1] = sinhf(u); continue;
      case O_COSH: s[n - 1] = coshf(u); continue;
      case O_TANH: s[n - 1] = tanhf(u); continue;
      case O_SQRT: s[n - 1] = sqrtf(u); continue;
      case O_EXP: s[n - 1] = expf(u); continue;
      case O_LN: s[n - 1] = logf(u); continue;
      case O_LOG: s[n - 1] = log10f(u); continue;
      case O_ABS: s[n - 1] = fabsf(u); continue;
      case O_FLOOR: s[n - 1] = floorf(u); continue;
      case O_CEIL: s[n - 1] = ceilf(u); continue;
      case O_ROUND: s[n - 1] = roundf(u); continue;
      default: return NAN;
    }
    s[n - 2] = r; n--;                 /* opérateurs à 2 arguments */
  }
  return n == 1 ? s[0] : NAN;
}
