/* Which ux0:app folders the app offers, and how they are named and sorted.
 * The rules follow RetroFlow's own scan (index.lua, quickScanVita). Pure
 * functions; the folder scan itself is in main.c. */
#ifndef RTL_APPLIST_H
#define RTL_APPLIST_H
#include <stddef.h>

#define APP_TITLE_ID "RTLCONFIG"

typedef struct {
  char tid[10];
  char name[128];
  int installed; /* 0: only listed in config.txt */
} App;

/* 1 if a ux0:app folder may be offered. has_menucolor: the folder holds
 * menucolor.bin (an Adrenaline PSP/PSX bubble). Left out:
 *  - not exactly 9 characters A-Z / 0-9;
 *  - Vita games: PCS*, except PCSI*;
 *  - PSP bubbles: PSPEMU + digits, and menucolor.bin folders except
 *    PSPEMUCFW (Adrenaline itself);
 *  - launch helpers RETROLNCR and ADRLANCHR, and this app. */
int app_offered(const char *folder, int has_menucolor);

/* The name from a param.sfo: STITLE, else TITLE (as RetroFlow), with line
 * breaks as spaces and the trademark signs removed. Returns 0 if the file
 * is not a param.sfo or has neither. */
int sfo_name(const unsigned char *sfo, size_t n, char *out, size_t cap);

/* Alphabetical by name (case ignored), then by title ID. */
int app_compare(const void *a, const void *b);

#endif
