#include "themes.h"
#include <string.h>
#include <strings.h>
#include <zlib.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../plugin/theme.c"
#pragma GCC diagnostic pop
#include "../../themes/shipped.h"

#define NSHIPPED ((int)(sizeof(themes_shipped) / sizeof(themes_shipped[0])))

const char *const theme_files[THEME_FILES] = {"theme.ini", "icon_resume.png", "icon_quit.png", "icon_livearea.png"};

int theme_name_ok(const char *s) { return th_name_ok(s, (int)strlen(s)); }

void theme_info(const char *ini, size_t n, char *name, size_t cap, int *version) {
  static Theme t;
  th_defaults(&t);
  t.name[0] = 0; /* not Full's */
  th_read(&t, ini, n > TH_FILE_MAX ? TH_FILE_MAX : (int)n, NULL);
  th_str(name, (int)cap, t.name, (int)strlen(t.name));
  *version = t.version;
}

/* shipped.h is sorted by name, then version */
static int last_of(int i) { return i + 1 == NSHIPPED || strcmp(themes_shipped[i].name, themes_shipped[i + 1].name) != 0; }

int theme_bundled_count(void) {
  int c = 0;
  for (int i = 0; i < NSHIPPED; i++)
    c += last_of(i);
  return c;
}

const char *theme_bundled(int k) {
  for (int i = 0; i < NSHIPPED; i++)
    if (last_of(i) && !k--)
      return themes_shipped[i].name;
  return NULL;
}

int theme_is_bundled(const char *name) {
  for (int i = 0; i < NSHIPPED; i++)
    if (strcasecmp(themes_shipped[i].name, name) == 0)
      return 1;
  return 0;
}

unsigned theme_crc(unsigned crc, const void *p, size_t n) { return (unsigned)crc32(crc, p, (uInt)n); }

int theme_outdated_in(const ThemeShipped *t, int n, const char *name, unsigned crc) {
  for (int i = 0; i + 1 < n; i++)
    if (strcmp(t[i].name, t[i + 1].name) == 0 /* not its newest */ && strcasecmp(t[i].name, name) == 0 && t[i].crc == crc)
      return 1;
  return 0;
}

int theme_outdated(const char *name, unsigned crc) { return theme_outdated_in(themes_shipped, NSHIPPED, name, crc); }

int theme_is_newest(const char *name, int version, unsigned crc) {
  for (int i = 0; i < NSHIPPED; i++)
    if (last_of(i) && strcmp(themes_shipped[i].name, name) == 0)
      return themes_shipped[i].version == version && themes_shipped[i].crc == crc;
  return 0;
}

int pm_choice(int ps_menu, const char *theme, const char (*names)[32], int nthemes) {
  if (!ps_menu)
    return PM_OFF;
  if (!theme[0])
    return ps_menu == 2 ? PM_MINIMAL : PM_FULL;
  if (strcasecmp(theme, "Full") == 0) /* the built-in ones by name, as the plugin */
    return PM_FULL;
  if (strcasecmp(theme, "Minimal") == 0)
    return PM_MINIMAL;
  for (int i = 0; i < nthemes; i++)
    if (strcasecmp(theme, names[i]) == 0)
      return PM_THEMES + i;
  return -1;
}

void pm_set(int c, const char (*names)[32], int *ps_menu, char *theme) {
  memset(theme, 0, 32);
  *ps_menu = c == PM_OFF ? 0 : c == PM_MINIMAL ? 2 : 1;
  if (c >= PM_THEMES)
    strncpy(theme, names[c - PM_THEMES], 31);
}
