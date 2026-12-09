#include "version.h"

static const char *part(const char *s, unsigned long *v) {
  *v = 0;
  while (*s >= '0' && *s <= '9')
    *v = *v * 10 + (unsigned long)(*s++ - '0');
  return *s == '.' ? s + 1 : s;
}

int ver_cmp(const char *a, const char *b) {
  for (int i = 0; i < 3; i++) {
    unsigned long x, y;
    a = part(a, &x);
    b = part(b, &y);
    if (x != y)
      return x < y ? -1 : 1;
  }
  return 0;
}
