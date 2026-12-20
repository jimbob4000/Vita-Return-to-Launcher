/* The PS menu's themes, for the app: what a theme.ini says, which themes the
 * app brings, and whether one on the Vita may be updated. Pure functions,
 * tested on the Mac; theme.ini is read by the plugin's own theme.c. */
#ifndef RTL_THEMES_H
#define RTL_THEMES_H
#include <stddef.h>

#define THEME_FILES 4 /* theme.ini first, then the icons */
#define THEME_FILE_MAX (64 * 1024)
#define THEME_INI_MAX 8192

extern const char *const theme_files[THEME_FILES];

/* A folder name the plugin takes. */
int theme_name_ok(const char *s);
/* The theme's name= ("" if it has none) and version=. */
void theme_info(const char *ini, size_t n, char *name, size_t cap, int *version);

/* A version of one of the app's themes (themes/shipped.h, sorted by name,
 * then version). */
typedef struct {
  const char *name;
  int version;
  unsigned crc;
} ThemeShipped;

/* The themes the app brings, 0 to theme_bundled_count() - 1. */
int theme_bundled_count(void);
const char *theme_bundled(int i);
int theme_is_bundled(const char *name);

/* A checksum over a theme's files, in theme_files' order, missing ones left
 * out: start with 0. */
unsigned theme_crc(unsigned crc, const void *p, size_t n);
/* The theme on the Vita, with this checksum, is an older version of the
 * app's own and nobody changed it. */
int theme_outdated(const char *name, unsigned crc);
int theme_outdated_in(const ThemeShipped *t, int n, const char *name, unsigned crc); /* for the tests */
/* name's newest version in shipped.h has this version and checksum (a test:
 * make_shipped.py was run) */
int theme_is_newest(const char *name, int version, unsigned crc);

/* The setting's choices, by number: Off, Full, Minimal, then the themes. */
enum { PM_OFF, PM_FULL, PM_MINIMAL, PM_THEMES };
/* the choice ps_menu and ps_menu_theme make, -1 for a theme not in names */
int pm_choice(int ps_menu, const char *theme, const char (*names)[32], int nthemes);
/* ps_menu and ps_menu_theme (32 bytes, filled up with zeros) for a choice */
void pm_set(int choice, const char (*names)[32], int *ps_menu, char *theme);

#endif
