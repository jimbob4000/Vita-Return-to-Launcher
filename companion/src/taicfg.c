#include "taicfg.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *tai_error_text(int code) {
  switch (code) {
  case TAI_OK: return "OK";
  case TAI_ALREADY: return "The plugin is already in the tai config.";
  case TAI_NOT_PRESENT: return "The plugin is not in the tai config.";
  case TAI_NO_MAIN: return "The tai config has no *main section.";
  case TAI_TWO_MAIN: return "The tai config has more than one *main section.";
  case TAI_ELSEWHERE: return "A plugin of ours is listed in the wrong section of the tai config.";
  case TAI_NOT_TEXT: return "The tai config is not a plain text file.";
  case TAI_TOO_BIG: return "The tai config is too big (over 64 KB).";
  case TAI_NO_ROOM: return "Out of memory.";
  case TAI_NO_KERNEL: return "The tai config has no *KERNEL section.";
  case TAI_TWO_KERNEL: return "The tai config has more than one *KERNEL section.";
  }
  return "Unknown error.";
}

/* One line: [start, end) without the line break; next = start of the next. */
typedef struct {
  size_t start, end, next;
} Line;

static int next_line(const char *in, size_t n, size_t pos, Line *l) {
  if (pos >= n)
    return 0;
  size_t e = pos;
  while (e < n && in[e] != '\n')
    e++;
  l->start = pos;
  l->next = e < n ? e + 1 : n;
  if (e > pos && in[e - 1] == '\r')
    e--;
  l->end = e;
  return 1;
}

static void trim(const char *in, size_t *s, size_t *e) {
  while (*s < *e && (in[*s] == ' ' || in[*s] == '\t'))
    (*s)++;
  while (*e > *s && (in[*e - 1] == ' ' || in[*e - 1] == '\t'))
    (*e)--;
}

static int is_blank(const char *in, const Line *l) {
  size_t s = l->start, e = l->end;
  trim(in, &s, &e);
  return s == e;
}

static int is_comment(const char *in, const Line *l) {
  size_t s = l->start, e = l->end;
  trim(in, &s, &e);
  return s < e && in[s] == '#';
}

static int is_section(const char *in, const Line *l) {
  size_t s = l->start, e = l->end;
  trim(in, &s, &e);
  return s < e && in[s] == '*';
}

const TaiPlugin TAI_PLUGIN = {"return-to-launcher.suprx", "*main", TAI_LINE, TAI_NO_MAIN, TAI_TWO_MAIN};
const TaiPlugin TAI_KPLUGIN = {"return-to-launcher-hide-livearea.skprx", "*KERNEL", TAI_KLINE, TAI_NO_KERNEL,
                               TAI_TWO_KERNEL};

static int is_named(const char *in, const Line *l, const char *section) {
  size_t s = l->start, e = l->end, sl = strlen(section);
  trim(in, &s, &e);
  return e - s == sl && memcmp(in + s, section, sl) == 0;
}

/* An active (not commented) line that loads p's file. */
static int is_ours(const TaiPlugin *p, const char *in, const Line *l) {
  const size_t nl = strlen(p->file);
  size_t s = l->start, e = l->end;
  trim(in, &s, &e);
  if (s >= e || in[s] == '#' || in[s] == '*' || e - s < nl + 1)
    return 0;
  char before = in[e - nl - 1];
  return (before == '/' || before == ':') && strncasecmp(in + e - nl, p->file, nl) == 0;
}

static int is_any_ours(const char *in, const Line *l) {
  return is_ours(&TAI_PLUGIN, in, l) || is_ours(&TAI_KPLUGIN, in, l);
}

int tai_check(const char *in, size_t n) {
  if (n > TAI_MAX_SIZE)
    return TAI_TOO_BIG;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)in[i];
    if (c == 0 || (c < 32 && c != '\n' && c != '\r' && c != '\t'))
      return TAI_NOT_TEXT;
  }
  return TAI_OK;
}

void tai_count_p(const TaiPlugin *pl, const char *in, size_t n, int *active, int *in_main) {
  Line l;
  int a = 0, m = 0, inside = 0;
  for (size_t p = 0; next_line(in, n, p, &l); p = l.next) {
    if (is_section(in, &l)) {
      inside = is_named(in, &l, pl->section);
    } else if (is_ours(pl, in, &l)) {
      a++;
      if (inside)
        m++;
    }
  }
  if (active)
    *active = a;
  if (in_main)
    *in_main = m;
}

int tai_our_path_p(const TaiPlugin *pl, const char *in, size_t n, char *out, size_t cap) {
  Line l;
  int inside = 0;
  for (size_t p = 0; next_line(in, n, p, &l); p = l.next) {
    if (is_section(in, &l)) {
      inside = is_named(in, &l, pl->section);
    } else if (inside && is_ours(pl, in, &l)) {
      size_t s = l.start, e = l.end;
      trim(in, &s, &e);
      if (e - s >= cap)
        return 0;
      memcpy(out, in + s, e - s);
      out[e - s] = 0;
      return 1;
    }
  }
  return 0;
}

int tai_install_p(const TaiPlugin *pl, const char *in, size_t n, char *out, size_t cap, size_t *outn) {
  int r = tai_check(in, n);
  if (r)
    return r;
  Line l;
  int mains = 0, inside = 0, found = 0;
  size_t insert = 0;      /* byte offset to insert at */
  int needs_eol = 0;      /* the line before has no line break (end of file) */
  for (size_t p = 0; next_line(in, n, p, &l); p = l.next) {
    if (is_section(in, &l)) {
      inside = is_named(in, &l, pl->section);
      if (inside) {
        mains++;
        found = 1;
      }
    }
    /* after the header or the last plugin line of *main: comments at the
     * end of a section often describe the next one */
    if (inside && !is_blank(in, &l) && !is_comment(in, &l)) {
      insert = l.next;
      needs_eol = (l.next == n && (n == 0 || in[n - 1] != '\n'));
    }
  }
  if (!found)
    return pl->no_section;
  if (mains > 1)
    return pl->two_sections;
  int active, in_main;
  tai_count_p(pl, in, n, &active, &in_main);
  if (in_main)
    return TAI_ALREADY;
  if (active)
    return TAI_ELSEWHERE;

  int crlf = 0;
  for (size_t i = 0; i + 1 < n && !crlf; i++)
    crlf = in[i] == '\r' && in[i + 1] == '\n';
  const char *eol = crlf ? "\r\n" : "\n";
  size_t el = strlen(eol), ll = strlen(pl->line);
  size_t total = n + ll + el + (needs_eol ? el : 0);
  if (total > cap)
    return TAI_NO_ROOM;
  size_t o = 0;
  memcpy(out, in, insert);
  o = insert;
  if (needs_eol) {
    memcpy(out + o, eol, el);
    o += el;
  }
  memcpy(out + o, pl->line, ll);
  o += ll;
  memcpy(out + o, eol, el);
  o += el;
  memcpy(out + o, in + insert, n - insert);
  o += n - insert;
  *outn = o;
  return TAI_OK;
}

/* Copies in to out without p's active lines (both plugins' if p is NULL);
 * returns the new length. */
static size_t strip(const TaiPlugin *pl, const char *in, size_t n, char *out) {
  Line l;
  size_t o = 0;
  for (size_t p = 0; next_line(in, n, p, &l); p = l.next) {
    if (pl ? is_ours(pl, in, &l) : is_any_ours(in, &l))
      continue;
    memcpy(out + o, in + l.start, l.next - l.start);
    o += l.next - l.start;
  }
  return o;
}

int tai_remove_p(const TaiPlugin *pl, const char *in, size_t n, char *out, size_t cap, size_t *outn) {
  int r = tai_check(in, n);
  if (r)
    return r;
  int active;
  tai_count_p(pl, in, n, &active, NULL);
  if (!active)
    return TAI_NOT_PRESENT;
  if (cap < n)
    return TAI_NO_ROOM;
  *outn = strip(pl, in, n, out);
  return TAI_OK;
}

void tai_count(const char *in, size_t n, int *active, int *in_main) {
  tai_count_p(&TAI_PLUGIN, in, n, active, in_main);
}
int tai_our_path(const char *in, size_t n, char *out, size_t cap) {
  return tai_our_path_p(&TAI_PLUGIN, in, n, out, cap);
}
int tai_install(const char *in, size_t n, char *out, size_t cap, size_t *outn) {
  return tai_install_p(&TAI_PLUGIN, in, n, out, cap, outn);
}
int tai_remove(const char *in, size_t n, char *out, size_t cap, size_t *outn) {
  return tai_remove_p(&TAI_PLUGIN, in, n, out, cap, outn);
}

int tai_same_except_ours(const char *a, size_t an, const char *b, size_t bn) {
  char *sa = malloc(an + 1), *sb = malloc(bn + 1);
  int same = 0;
  if (sa && sb) {
    size_t la = strip(NULL, a, an, sa), lb = strip(NULL, b, bn, sb);
    /* the line before an added last line may have gained a line break */
    while (la && (sa[la - 1] == '\n' || sa[la - 1] == '\r'))
      la--;
    while (lb && (sb[lb - 1] == '\n' || sb[lb - 1] == '\r'))
      lb--;
    same = la == lb && memcmp(sa, sb, la) == 0;
  }
  free(sa);
  free(sb);
  return same;
}

const char *tai_other_autoboot(const char *in, size_t n) {
  static const char *const names[] = {"autoboot", "pocketshelf_boot", "auto-launcher",
                                      "autolauncher", "vdreturn"};
  Line l;
  for (size_t p = 0; next_line(in, n, p, &l); p = l.next) {
    size_t s = l.start, e = l.end;
    trim(in, &s, &e);
    if (s >= e || in[s] == '#' || in[s] == '*')
      continue;
    for (unsigned k = 0; k < sizeof(names) / sizeof(names[0]); k++) {
      size_t kl = strlen(names[k]);
      for (size_t j = s; j + kl <= e; j++)
        if (strncasecmp(in + j, names[k], kl) == 0)
          return names[k];
    }
  }
  return NULL;
}

int tai_has_nolockscreen(const char *in, size_t n) {
  static const char name[] = "nolockscreen.suprx";
  size_t kl = sizeof(name) - 1;
  Line l;
  for (size_t p = 0; next_line(in, n, p, &l); p = l.next) {
    size_t s = l.start, e = l.end;
    trim(in, &s, &e);
    if (s >= e || in[s] == '#' || in[s] == '*' || e - s < kl)
      continue;
    if (strncasecmp(in + e - kl, name, kl) == 0 && (e - s == kl || in[e - kl - 1] == '/' || in[e - kl - 1] == ':'))
      return 1;
  }
  return 0;
}
