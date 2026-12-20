#include "settings.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "../../plugin/default_config.h"
#include "themes.h"

const char *const skip_names[] = {"UP", "DOWN", "LEFT", "RIGHT", "L", "R", "SELECT",
                                  "START", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE", "NONE"};
const int skip_count = (int)(sizeof(skip_names) / sizeof(skip_names[0]));

const char *const lock_names[] = {"system", "boot", "never"};
const int lock_count = 3;

static const char *const keys[] = {"enabled",       "launchers",       "autoboot",      "skip_button",
                                   "input_cancels", "return_delay_ms", "hide_livearea", "lockscreen",
                                   "ps_menu",       "ps_menu_theme", "launcher_themes"};
#define NKEYS 11

int tid_ok(const char *s, size_t len) {
  if (len != 9)
    return 0;
  for (size_t i = 0; i < 9; i++)
    if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9')))
      return 0;
  return 1;
}

static unsigned parse_uint(const char *v, size_t vl, unsigned def) {
  unsigned x = 0;
  size_t d = 0;
  for (; d < vl && v[d] >= '0' && v[d] <= '9'; d++)
    x = x * 10 + (unsigned)(v[d] - '0');
  return d ? x : def;
}

int settings_has_launcher(const Settings *s, const char *tid) {
  for (int i = 0; i < s->nlaunchers; i++)
    if (strcmp(s->launchers[i], tid) == 0)
      return 1;
  return 0;
}

static void add_launcher(Settings *s, const char *tid) {
  if (s->nlaunchers < MAX_LAUNCHERS && !settings_has_launcher(s, tid)) {
    memcpy(s->launchers[s->nlaunchers], tid, 9);
    s->launchers[s->nlaunchers][9] = 0;
    s->nlaunchers++;
  }
}

void settings_toggle_launcher(Settings *s, const char *tid) {
  for (int i = 0; i < s->nlaunchers; i++)
    if (strcmp(s->launchers[i], tid) == 0) {
      memmove(s->launchers[i], s->launchers[i + 1], (size_t)(s->nlaunchers - i - 1) * 10);
      s->nlaunchers--;
      return;
    }
  add_launcher(s, tid);
}

/* Splits one line into key and value, as the plugin does: '#' starts a
 * comment, spaces around both are ignored. Returns 0 for no key=value. */
static int split(const char *l, size_t len, const char **k, size_t *kl, const char **v, size_t *vl) {
  size_t s = 0, e = len;
  for (size_t j = 0; j < len; j++)
    if (l[j] == '#') {
      e = j;
      break;
    }
  while (s < e && (l[s] == ' ' || l[s] == '\t'))
    s++;
  while (e > s && (l[e - 1] == ' ' || l[e - 1] == '\t' || l[e - 1] == '\r'))
    e--;
  size_t eq = s;
  while (eq < e && l[eq] != '=')
    eq++;
  if (eq >= e || eq == s)
    return 0;
  size_t ke = eq;
  while (ke > s && (l[ke - 1] == ' ' || l[ke - 1] == '\t'))
    ke--;
  size_t vs = eq + 1;
  while (vs < e && (l[vs] == ' ' || l[vs] == '\t'))
    vs++;
  *k = l + s;
  *kl = ke - s;
  *v = l + vs;
  *vl = e - vs;
  return 1;
}

static int key_index(const char *k, size_t kl) {
  for (int i = 0; i < NKEYS; i++)
    if (strlen(keys[i]) == kl && strncasecmp(k, keys[i], kl) == 0)
      return i;
  return -1;
}

void settings_parse(const char *buf, size_t n, Settings *s) {
  memset(s, 0, sizeof(*s));
  s->enabled = 1;
  s->skip = 0;
  s->input_cancels = 1;
  s->return_delay_ms = 1000;
  s->hide_livearea = 1;
  s->ps_menu = 1;
  s->launcher_themes = 1;
  size_t p = 0;
  while (buf && p < n) {
    size_t e = p;
    while (e < n && buf[e] != '\n')
      e++;
    const char *k, *v;
    size_t kl, vl;
    if (split(buf + p, e - p, &k, &kl, &v, &vl)) {
      switch (key_index(k, kl)) {
      case 0: s->enabled = parse_uint(v, vl, 1) != 0; break;
      case 1: { /* may repeat: lines add up */
        size_t i = 0;
        while (i < vl) {
          while (i < vl && (v[i] == ',' || v[i] == ' ' || v[i] == '\t'))
            i++;
          size_t st = i;
          while (i < vl && v[i] != ',' && v[i] != ' ' && v[i] != '\t')
            i++;
          if (tid_ok(v + st, i - st))
            add_launcher(s, v + st);
        }
        break;
      }
      case 2:
        if (tid_ok(v, vl)) {
          memcpy(s->autoboot, v, 9);
          s->autoboot[9] = 0;
        } else {
          s->autoboot[0] = 0;
        }
        break;
      case 3:
        s->skip = 0; /* the plugin's fallback for an unknown name is UP */
        for (int i = 0; i < skip_count; i++)
          if (strlen(skip_names[i]) == vl && strncasecmp(v, skip_names[i], vl) == 0)
            s->skip = i;
        break;
      case 4: s->input_cancels = parse_uint(v, vl, 1) != 0; break;
      case 5: {
        unsigned d = parse_uint(v, vl, 1000);
        s->return_delay_ms = d > DELAY_MAX ? DELAY_MAX : d;
        break;
      }
      case 6: s->hide_livearea = parse_uint(v, vl, 1) != 0; break;
      case 7:
        s->lockscreen = 0; /* the plugin's fallback for an unknown value is system */
        for (int i = 0; i < lock_count; i++)
          if (strlen(lock_names[i]) == vl && strncasecmp(v, lock_names[i], vl) == 0)
            s->lockscreen = i;
        break;
      case 8: s->ps_menu = (int)parse_uint(v, vl, 1) == 2 ? 2 : parse_uint(v, vl, 1) != 0; break;
      case 10: s->launcher_themes = parse_uint(v, vl, 1) != 0; break;
      case 9:
        memset(s->ps_menu_theme, 0, sizeof(s->ps_menu_theme));
        if (vl < sizeof(s->ps_menu_theme))
          memcpy(s->ps_menu_theme, v, vl);
        if (!theme_name_ok(s->ps_menu_theme)) /* as the plugin: none */
          memset(s->ps_menu_theme, 0, sizeof(s->ps_menu_theme));
        break;
      }
    }
    p = e + 1;
  }
}

static size_t value_line(const Settings *s, int key, char *out, size_t cap) {
  char val[MAX_LAUNCHERS * 10 + 16];
  val[0] = 0;
  switch (key) {
  case 0: snprintf(val, sizeof(val), "%d", s->enabled ? 1 : 0); break;
  case 1:
    for (int i = 0; i < s->nlaunchers; i++) {
      if (i)
        strcat(val, ",");
      strcat(val, s->launchers[i]);
    }
    break;
  case 2: snprintf(val, sizeof(val), "%s", s->autoboot); break;
  case 3: snprintf(val, sizeof(val), "%s", skip_names[s->skip]); break;
  case 4: snprintf(val, sizeof(val), "%d", s->input_cancels ? 1 : 0); break;
  case 5: snprintf(val, sizeof(val), "%u", s->return_delay_ms); break;
  case 6: snprintf(val, sizeof(val), "%d", s->hide_livearea ? 1 : 0); break;
  case 7: snprintf(val, sizeof(val), "%s", lock_names[s->lockscreen]); break;
  case 8: snprintf(val, sizeof(val), "%d", s->ps_menu == 2 ? 2 : s->ps_menu ? 1 : 0); break;
  case 9: snprintf(val, sizeof(val), "%s", s->ps_menu_theme); break;
  case 10: snprintf(val, sizeof(val), "%d", s->launcher_themes ? 1 : 0); break;
  }
  int r = snprintf(out, cap, "%s=%s", keys[key], val);
  return r < 0 || (size_t)r >= cap ? 0 : (size_t)r;
}

size_t settings_write(const char *old, size_t n, const Settings *s, char *out, size_t cap) {
  if (!old) {
    old = DEFAULT_CONFIG;
    n = sizeof(DEFAULT_CONFIG) - 1;
  }
  int crlf = 0;
  for (size_t i = 0; i + 1 < n && !crlf; i++)
    crlf = old[i] == '\r' && old[i + 1] == '\n';
  const char *eol = crlf ? "\r\n" : "\n";
  size_t el = strlen(eol);
  int done[NKEYS] = {0};
  size_t o = 0, p = 0;
  char line[MAX_LAUNCHERS * 10 + 64];
  while (p < n) {
    size_t e = p;
    while (e < n && old[e] != '\n')
      e++;
    size_t next = e < n ? e + 1 : n;
    const char *k, *v;
    size_t kl, vl;
    int key = split(old + p, e - p, &k, &kl, &v, &vl) ? key_index(k, kl) : -1;
    if (key < 0) { /* not one of ours: copied as it is */
      if (o + (next - p) > cap)
        return 0;
      memcpy(out + o, old + p, next - p);
      o += next - p;
    } else if (!done[key]) { /* the first line of a key gets the value */
      done[key] = 1;
      size_t ll = value_line(s, key, line, sizeof(line));
      if (!ll || o + ll + el > cap)
        return 0;
      memcpy(out + o, line, ll);
      o += ll;
      memcpy(out + o, eol, el);
      o += el;
    } /* later lines of the same key are dropped: their values are merged */
    p = next;
  }
  for (int key = 0; key < NKEYS; key++) {
    if (done[key])
      continue;
    if (o && out[o - 1] != '\n') {
      if (o + el > cap)
        return 0;
      memcpy(out + o, eol, el);
      o += el;
    }
    size_t ll = value_line(s, key, line, sizeof(line));
    if (!ll || o + ll + el > cap)
      return 0;
    memcpy(out + o, line, ll);
    o += ll;
    memcpy(out + o, eol, el);
    o += el;
  }
  return o;
}
