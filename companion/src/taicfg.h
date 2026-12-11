/* Editing a taiHEN config.txt in memory: add or remove one of our plugins'
 * lines (the plugin under *main, the hide-livearea kernel plugin under
 * *KERNEL), and nothing else. Pure functions (no file access), so the
 * host test can run them on many sample files. */
#ifndef RTL_TAICFG_H
#define RTL_TAICFG_H
#include <stddef.h>

#define TAI_LINE      "ur0:tai/return-to-launcher.suprx"
#define TAI_KLINE     "ur0:tai/return-to-launcher-hide-livearea.skprx"
#define TAI_MAX_SIZE  (64 * 1024)

enum {
  TAI_OK = 0,
  TAI_ALREADY,      /* install: the line is already under *main */
  TAI_NOT_PRESENT,  /* remove: there is no active line */
  TAI_NO_MAIN,      /* no *main section */
  TAI_TWO_MAIN,     /* more than one *main section */
  TAI_ELSEWHERE,    /* install: an active line in another section */
  TAI_NOT_TEXT,     /* NUL bytes or other binary data */
  TAI_TOO_BIG,
  TAI_NO_ROOM,      /* the output buffer is too small */
  TAI_NO_KERNEL,    /* no *KERNEL section */
  TAI_TWO_KERNEL,   /* more than one *KERNEL section */
};

/* One of our plugins: its file name, the section its line goes in and the
 * line the app adds. Lines are ours when they end in "/name" or ":name". */
typedef struct {
  const char *file;
  const char *section;
  const char *line;
  int no_section, two_sections; /* error codes */
} TaiPlugin;
extern const TaiPlugin TAI_PLUGIN, TAI_KPLUGIN;

void tai_count_p(const TaiPlugin *p, const char *in, size_t n, int *active, int *in_section);
int tai_our_path_p(const TaiPlugin *p, const char *in, size_t n, char *out, size_t cap);
int tai_install_p(const TaiPlugin *p, const char *in, size_t n, char *out, size_t cap, size_t *outn);
int tai_remove_p(const TaiPlugin *p, const char *in, size_t n, char *out, size_t cap, size_t *outn);

/* The functions below are the same for TAI_PLUGIN (under *main). */

const char *tai_error_text(int code);

/* Checks the file is something we may edit: plain text, not too big. */
int tai_check(const char *in, size_t n);

/* How many active lines (any section) load return-to-launcher.suprx, and
 * how many of them are under *main. */
void tai_count(const char *in, size_t n, int *active, int *in_main);

/* The path on the first active line under *main that loads
 * return-to-launcher.suprx (the app's own line or one added by hand, on any
 * device), copied to out; 0 if there is none or it does not fit. */
int tai_our_path(const char *in, size_t n, char *out, size_t cap);

/* out = in with TAI_LINE added after the last plugin line of *main (or
 * after its header), using the file's own line ending. */
int tai_install(const char *in, size_t n, char *out, size_t cap, size_t *outn);

/* out = in without any active line that loads return-to-launcher.suprx. */
int tai_remove(const char *in, size_t n, char *out, size_t cap, size_t *outn);

/* 1 if a and b are the same once every active line of either of our plugins
 * is taken out of both: the check after writing that nothing else changed. */
int tai_same_except_ours(const char *a, size_t an, const char *b, size_t bn);

/* The name of another plugin that opens an app at console start, if an
 * active line loads one (AutoBoot, Pocket Shelf, ...); else NULL. */
const char *tai_other_autoboot(const char *in, size_t n);

/* 1 if an active line loads TheFloW's NoLockScreen (nolockscreen.suprx):
 * it skips the lock screen itself, whatever our lockscreen setting says. */
int tai_has_nolockscreen(const char *in, size_t n);

#endif
