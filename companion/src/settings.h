/* The plugin's config.txt: read the settings the app shows, and write
 * them back changing only their own lines (comments, unknown keys and
 * hand-added settings stay). Pure functions, tested on the Mac. */
#ifndef RTL_SETTINGS_H
#define RTL_SETTINGS_H
#include <stddef.h>

#define MAX_LAUNCHERS 32
#define DELAY_MAX     30000

typedef struct {
  int enabled;
  char launchers[MAX_LAUNCHERS][10];
  int nlaunchers;
  char autoboot[10];       /* "" = off */
  int skip;                /* index into skip_names */
  int input_cancels;
  unsigned return_delay_ms;
  int hide_livearea;
  int lockscreen;          /* index into lock_names: system, boot, never */
  int ps_menu;             /* PS in a game the launcher started: our menu (1), minimal (2, 1.2.0) */
  char ps_menu_theme[32];  /* 1.3.0: a themes folder or ""; zeros after the end */
  int launcher_themes;     /* 1.3.0: a launcher's own theme comes first */
} Settings;

extern const char *const lock_names[];
extern const int lock_count;

extern const char *const skip_names[];
extern const int skip_count;

/* 1 if s is a title ID: 9 characters A-Z or 0-9. */
int tid_ok(const char *s, size_t len);

/* Defaults first, then whatever buf sets (buf may be NULL). */
void settings_parse(const char *buf, size_t n, Settings *s);

int settings_has_launcher(const Settings *s, const char *tid);
void settings_toggle_launcher(Settings *s, const char *tid);

/* out = old (or the default config when old is NULL) with these settings'
 * lines set to s. Returns the length, or 0 if cap is too small. */
size_t settings_write(const char *old, size_t n, const Settings *s, char *out, size_t cap);

#endif
