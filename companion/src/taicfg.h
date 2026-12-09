/* Editing a taiHEN config.txt in memory: add or remove the plugin's one line
 * under *main, and nothing else. Pure functions (no file access), so the
 * host test can run them on many sample files. */
#ifndef RTL_TAICFG_H
#define RTL_TAICFG_H
#include <stddef.h>

#define TAI_LINE      "ur0:tai/return-to-launcher.suprx"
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
};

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

/* 1 if a and b are the same once every active return-to-launcher line is
 * taken out of both: the check after writing that nothing else changed. */
int tai_same_except_ours(const char *a, size_t an, const char *b, size_t bn);

/* The name of another plugin that opens an app at console start, if an
 * active line loads one (AutoBoot, Pocket Shelf, ...); else NULL. */
const char *tai_other_autoboot(const char *in, size_t n);

#endif
