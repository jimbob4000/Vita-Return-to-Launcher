/* Version numbers like 1.0.0 (MAJOR.MINOR.PATCH). */
#ifndef RTL_VERSION_H
#define RTL_VERSION_H

/* <0, 0 or >0 as a is older than, the same as or newer than b. Missing
 * parts count as 0; anything after the numbers is ignored. */
int ver_cmp(const char *a, const char *b);

#endif
