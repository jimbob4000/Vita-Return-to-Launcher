#include "applist.h"
#include "settings.h"
#include <string.h>
#include <strings.h>

int app_offered(const char *f, int has_menucolor) {
  if (strlen(f) != 9 || !tid_ok(f, 9))
    return 0;
  if (strncmp(f, "PCS", 3) == 0 && strncmp(f, "PCSI", 4) != 0)
    return 0; /* a Vita game */
  if (strncmp(f, "PSPEMU", 6) == 0 && f[6] >= '0' && f[6] <= '9')
    return 0; /* a PSP game bubble */
  if (has_menucolor && strcmp(f, "PSPEMUCFW") != 0)
    return 0; /* an Adrenaline bubble */
  if (strcmp(f, "RETROLNCR") == 0 || strcmp(f, "ADRLANCHR") == 0 || strcmp(f, APP_TITLE_ID) == 0)
    return 0;
  return 1;
}

static unsigned rd16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned rd32(const unsigned char *p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}

/* The value of one key, or NULL. */
static const unsigned char *sfo_get(const unsigned char *sfo, size_t n, const char *key, size_t *len) {
  if (n < 20 || memcmp(sfo, "\0PSF", 4) != 0)
    return NULL;
  unsigned keys = rd32(sfo + 8), data = rd32(sfo + 12), count = rd32(sfo + 16);
  if (count > 1000 || 20 + (size_t)count * 16 > n)
    return NULL;
  for (unsigned i = 0; i < count; i++) {
    const unsigned char *e = sfo + 20 + i * 16;
    size_t ko = (size_t)keys + rd16(e), dl = rd32(e + 4), dof = (size_t)data + rd32(e + 12);
    size_t kl = strlen(key);
    if (ko + kl + 1 > n || memcmp(sfo + ko, key, kl + 1) != 0)
      continue;
    if (dof + dl > n)
      return NULL;
    *len = dl;
    return sfo + dof;
  }
  return NULL;
}

/* Copies a UTF-8 title, cleaned like RetroFlow: line breaks as spaces,
 * "™" and "®" (and a space before "®") removed, spaces trimmed. */
static int clean(const unsigned char *v, size_t vl, char *out, size_t cap) {
  size_t o = 0;
  int cut = 0;
  for (size_t i = 0; i < vl && v[i]; i++) {
    if (i + 2 < vl && v[i] == 0xE2 && v[i + 1] == 0x84 && v[i + 2] == 0xA2) {
      i += 2; /* ™ */
      continue;
    }
    if (i + 1 < vl && v[i] == 0xC2 && v[i + 1] == 0xAE) {
      i += 1; /* ® */
      if (o && out[o - 1] == ' ')
        o--;
      continue;
    }
    char c = (v[i] == '\n' || v[i] == '\r' || v[i] == '\t') ? ' ' : (char)v[i];
    if (c == ' ' && (o == 0 || out[o - 1] == ' '))
      continue;
    if (o + 1 >= cap) {
      cut = 1;
      break;
    }
    out[o++] = c;
  }
  /* don't leave half a UTF-8 character after cutting at cap */
  if (cut) {
    size_t k = o;
    while (k && ((unsigned char)out[k - 1] & 0xC0) == 0x80)
      k--;
    if (k && ((unsigned char)out[k - 1] & 0xC0) == 0xC0) {
      unsigned char lead = (unsigned char)out[k - 1];
      size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
      if (o - (k - 1) < need)
        o = k - 1;
    }
  }
  while (o && out[o - 1] == ' ')
    o--;
  out[o] = 0;
  return o > 0;
}

int sfo_name(const unsigned char *sfo, size_t n, char *out, size_t cap) {
  size_t len;
  const unsigned char *v = sfo_get(sfo, n, "STITLE", &len);
  if (v && clean(v, len, out, cap))
    return 1;
  v = sfo_get(sfo, n, "TITLE", &len);
  if (v && clean(v, len, out, cap))
    return 1;
  out[0] = 0;
  return 0;
}

/* The name without leading symbols, for sorting: ASCII punctuation and
 * spaces, and UTF-8 symbols U+2000-U+2BFF (stars, arrows, dingbats...).
 * Letters in any script (Japanese too) are kept. */
static const char *sort_key(const char *s) {
  const unsigned char *p = (const unsigned char *)s;
  for (;;) {
    if (*p && *p < 0x80 && !((*p >= '0' && *p <= '9') || ((*p | 0x20) >= 'a' && (*p | 0x20) <= 'z'))) {
      p++;
    } else if (p[0] == 0xE2 && p[1] >= 0x80 && p[1] <= 0xAF && p[2]) {
      p += 3; /* U+2000-U+2BFF */
    } else {
      break;
    }
  }
  return *p ? (const char *)p : s; /* all symbols: sort by the whole name */
}

int app_compare(const void *a, const void *b) {
  const App *x = a, *y = b;
  int r = strcasecmp(sort_key(x->name), sort_key(y->name));
  return r ? r : strcmp(x->tid, y->tid);
}
