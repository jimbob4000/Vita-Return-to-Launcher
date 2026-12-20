/* ReturnToLauncher companion app: installs the plugin and edits its
 * config.txt. File rules:
 *  - ux0:app is only read (names from param.sfo).
 *  - config.txt and the tai config are written to a temp file, compared,
 *    then renamed over, and read back.
 *  - The tai config: backed up first; only our one line is added or
 *    removed (taicfg.c); refused if it looks unusual.
 * Test mode: if ux0:data/ReturnToLauncher/companion_test exists, the tai
 * config and the plugin file are those in ux0:data/ReturnToLauncher/taitest/. */
#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/pgf.h>
#include <psp2/power.h>
#include <psp2/pvf.h>
#include <psp2/system_param.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <vita2d.h>

#include "applist.h"
#include "lang.h"
#include "preview.h"
#include "settings.h"
#include "taicfg.h"
#include "themes.h"
#include "version.h"

/* One version for the app and the plugin it carries: the VERSION file. */
#ifndef APP_VERSION
#error "APP_VERSION comes from the VERSION file: build with build.sh"
#endif
#define DEFAULT_PLUGIN "ur0:tai/return-to-launcher.suprx"
#define DEFAULT_KPLUGIN "ur0:tai/return-to-launcher-hide-livearea.skprx"

#define DATA_DIR   "ux0:data/ReturnToLauncher"
#define CONFIG     DATA_DIR "/config.txt"
#define LOG_FILE   DATA_DIR "/log.txt"
#define VER_FILE   DATA_DIR "/plugin.ver"
#define THEMES     DATA_DIR "/themes"
#define TEST_FLAG  DATA_DIR "/companion_test"
#define TEST_DIR   DATA_DIR "/taitest"
#define BUNDLED    "app0:return-to-launcher.suprx"
#define BUNDLED_K  "app0:return-to-launcher-hide-livearea.skprx"

/* ------------------------------------------------------------- drawing */

#define W 960
#define H 544
/* The dark look (approved 2026-12-09, mockups/look_A2_launchers.png). */
#define C_BG      RGBA8(24, 26, 31, 255)
#define C_FOOT    RGBA8(31, 34, 41, 255)
#define C_SEL     RGBA8(44, 49, 60, 255)
#define C_LINE    RGBA8(46, 50, 60, 255)
#define C_ACCENT  RGBA8(0, 112, 209, 255)
#define C_WHITE   RGBA8(236, 238, 242, 255)
#define C_GREY    RGBA8(140, 148, 160, 255)   /* values, hints */
#define C_OFF     RGBA8(128, 134, 146, 255)   /* an unticked name */
#define C_OFF_BOX RGBA8(84, 90, 102, 255)     /* an unticked box */
#define C_OFF_ID  RGBA8(92, 98, 110, 255)     /* an unticked title ID */
#define C_ON_ID   RGBA8(170, 178, 190, 255)
#define C_DIM     C_OFF_ID
#define C_YELLOW  RGBA8(255, 206, 84, 255)
#define C_GREEN   RGBA8(76, 196, 120, 255)
#define C_SHADE   RGBA8(0, 0, 0, 170)
#define C_BOX     C_SEL

#define HEADER_H  55
#define FOOTER_H  46
#define ROW_H     42
#define LIST_Y    62
#define ROWS      ((H - LIST_Y - FOOTER_H) / ROW_H)
#define BASE      27     /* text baseline within a row */
/* Fonts. The app's old font (the Vita's default ScePgf font, as before
 * 1.1.0) for a language whose every letter it has; otherwise the Vita's
 * ScePvf fonts, as the PS menu uses: Latin (with Cyrillic and the
 * accented letters), Korean, Chinese and Japanese, each character from
 * the first that has it. Drawn at their own size (1.0). */
#define TEXT_S    1.0f
#define SMALL_S   1.0f

static vita2d_pgf *pgf;
static vita2d_pvf *font;
static int pgf_missing = -1; /* letters of the language the old font lacks; -1 not checked */

/* A second ScePgf library, only to ask whether the old font has a letter:
 * a missing one is drawn as the "alt" character, so its metrics change
 * when the alt character does. */
static void *pgf_alloc(void *u, unsigned int n) { (void)u; return malloc(n); }
static void pgf_free(void *u, void *p) { (void)u; free(p); }

static int utf8_next(const char **ps) {
  const unsigned char *p = (const unsigned char *)*ps;
  int c = *p++, n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
  if (n)
    c &= 0x3F >> n;
  for (int i = 0; i < n && (*p & 0xC0) == 0x80; i++)
    c = (c << 6) | (*p++ & 0x3F);
  *ps = (const char *)p;
  return c;
}

/* how many different letters of the language set the old font lacks */
static int pgf_lacks(void) {
  SceFontNewLibParams prm = {NULL, 1, NULL, pgf_alloc, pgf_free, NULL, NULL, NULL, NULL, NULL, NULL};
  unsigned int e = 0;
  SceFontLibHandle lib = sceFontNewLib(&prm, &e);
  if (e || !lib)
    return 9999;
  SceFontStyle st;
  memset(&st, 0, sizeof(st));
  st.fontH = st.fontV = 10;
  st.fontLanguage = SCE_FONT_LANGUAGE_DEFAULT;
  int idx = sceFontFindOptimumFont(lib, &st, &e);
  SceFontHandle f = e ? NULL : sceFontOpen(lib, idx, 0, &e);
  if (e || !f) {
    sceFontDoneLib(lib);
    return 9999;
  }
  static int seen[256];
  int nseen = 0, lack = 0;
  for (int id = 0; id < S_COUNT; id++) {
    const char *t = tr(id);
    while (*t) {
      int c = utf8_next(&t);
      if (c < 0x80) /* ASCII: the old font always had it */
        continue;
      int dup = 0;
      for (int i = 0; i < nseen && !dup; i++)
        dup = seen[i] == c;
      if (dup)
        continue;
      if (nseen < 256)
        seen[nseen++] = c;
      if (c >= 0x0370 && c < 0x0530) { /* Greek, Cyrillic: the old font has them only */
        lack++;                        /* as wide Japanese-style letters */
        continue;
      }
      SceFontCharInfo a, b;
      memset(&a, 0, sizeof(a));
      memset(&b, 0, sizeof(b));
      sceFontSetAltCharacterCode(lib, 'W');
      sceFontFlush(f);
      int ra = sceFontGetCharInfo(f, (unsigned)c, &a);
      sceFontSetAltCharacterCode(lib, '.');
      sceFontFlush(f);
      int rb = sceFontGetCharInfo(f, (unsigned)c, &b);
      if (ra < 0 || rb < 0 || memcmp(&a, &b, sizeof(a)) != 0)
        lack++;
    }
  }
  sceFontClose(f);
  sceFontDoneLib(lib);
  return lack;
}

/* A ScePvf library, only to ask which ScePvf font has a character. */
static ScePvfLibId chk_lib;
static ScePvfFontId chk_font[4]; /* Latin, Korean, Chinese, Japanese */
static void *chk_alloc(void *u, ScePvfU32 n) { (void)u; return malloc(n); }
static void *chk_realloc(void *u, void *p, ScePvfU32 n) { (void)u; return realloc(p, n); }
static void chk_free(void *u, void *p) { (void)u; free(p); }
static int chk_has(int k, unsigned int c) { return chk_font[k] && scePvfIsElement(chk_font[k], c); }
static int in_latin(unsigned int c) { return c < 0x80 || chk_has(0, c); }
static int in_korean(unsigned int c) { return c >= 0x1100 && chk_has(1, c); }
static int in_chinese(unsigned int c) { return c >= 0x2E80 && chk_has(2, c); }
static int in_japanese(unsigned int c) { return c >= 0x2E80 && chk_has(3, c); }

static void pvf_load(void) {
  static const ScePvfLanguageCode codes[4] = {SCE_PVF_LANGUAGE_LATIN, SCE_PVF_LANGUAGE_K, SCE_PVF_LANGUAGE_C,
                                              SCE_PVF_LANGUAGE_J};
  ScePvfError e = 0;
  ScePvfInitRec r = {NULL, 4, NULL, NULL, chk_alloc, chk_realloc, chk_free};
  if (!chk_lib)
    chk_lib = scePvfNewLib(&r, &e);
  for (int k = 0; k < 4 && chk_lib && !e && !chk_font[k]; k++) {
    ScePvfFontStyleInfo st;
    memset(&st, 0, sizeof(st));
    st.languageCode = codes[k];
    ScePvfError fe = 0;
    ScePvfFontIndex i = scePvfFindOptimumFont(chk_lib, &st, &fe);
    chk_font[k] = fe ? NULL : scePvfOpen(chk_lib, i, 0, &fe);
    if (fe)
      chk_font[k] = NULL;
  }
  /* the system language's own font first (kanji, hanzi and hanja differ),
   * as the PS menu does; the last takes what the others lack */
  int lg = lang_get();
  vita2d_system_pvf_config c[4] = {
      {SCE_PVF_LANGUAGE_LATIN, in_latin},
      {SCE_PVF_LANGUAGE_J, in_japanese},
      {SCE_PVF_LANGUAGE_K, in_korean},
      {SCE_PVF_LANGUAGE_C, NULL},
  };
  if (lg == 9) { /* Korean */
    c[1] = (vita2d_system_pvf_config){SCE_PVF_LANGUAGE_K, in_korean};
    c[2] = (vita2d_system_pvf_config){SCE_PVF_LANGUAGE_J, in_japanese};
  } else if (lg == 10 || lg == 11) { /* Chinese */
    c[1] = (vita2d_system_pvf_config){SCE_PVF_LANGUAGE_C, in_chinese};
    c[3] = (vita2d_system_pvf_config){SCE_PVF_LANGUAGE_K, NULL};
  }
  font = vita2d_load_system_pvf(4, c);
  if (!font)
    font = vita2d_load_default_pvf();
}

/* the old font if it has every letter of the language set, else ScePvf */
static void fonts_load(void) {
  pgf_missing = pgf_lacks();
  if (pgf_missing == 0) {
    if (!pgf)
      pgf = vita2d_load_default_pgf();
    if (pgf)
      return;
  }
  pvf_load();
}

static void fonts_free(void) {
  vita2d_wait_rendering_done();
  if (font)
    vita2d_free_pvf(font);
  font = NULL;
}

static int use_pgf(void) { return pgf_missing == 0 && pgf; }

static void text(int x, int y, unsigned color, float scale, const char *s) {
  if (use_pgf())
    vita2d_pgf_draw_text(pgf, x, y, color, scale, s);
  else
    vita2d_pvf_draw_text(font, x, y, color, scale, s);
}
static int text_w(float scale, const char *s) {
  return use_pgf() ? vita2d_pgf_text_width(pgf, scale, s) : vita2d_pvf_text_width(font, scale, s);
}

/* s cut (with "...") to fit max_w pixels, never splitting a UTF-8 character */
static const char *fit(const char *s, float scale, int max_w) {
  static char buf[256];
  if (text_w(scale, s) <= max_w)
    return s;
  snprintf(buf, sizeof(buf), "%s", s);
  size_t n = strlen(buf);
  while (n) {
    n--;
    while (n && ((unsigned char)buf[n] & 0xC0) == 0x80)
      n--;
    buf[n] = 0;
    static char t[264];
    snprintf(t, sizeof(t), "%s...", buf);
    if (text_w(scale, t) <= max_w)
      return t;
  }
  return "...";
}

static void thick_line(float x0, float y0, float x1, float y1, unsigned c) {
  vita2d_draw_line(x0, y0, x1, y1, c);
  vita2d_draw_line(x0 + 1, y0, x1 + 1, y1, c);
  vita2d_draw_line(x0, y0 + 1, x1, y1 + 1, c);
}

enum { B_CROSS, B_CIRCLE, B_TRIANGLE, B_SQUARE, B_LR };

/* A white button disc with its symbol, centred at (x, y). */
static void glyph(int x, int y, int b) {
  vita2d_draw_fill_circle(x, y, 11, C_WHITE);
  unsigned c = C_FOOT;
  switch (b) {
  case B_CROSS:
    thick_line(x - 5, y - 5, x + 5, y + 5, c);
    thick_line(x - 5, y + 5, x + 5, y - 5, c);
    break;
  case B_CIRCLE:
    vita2d_draw_fill_circle(x, y, 7, c);
    vita2d_draw_fill_circle(x, y, 4, C_WHITE);
    break;
  case B_TRIANGLE:
    thick_line(x, y - 6, x - 6, y + 4, c);
    thick_line(x, y - 6, x + 6, y + 4, c);
    thick_line(x - 6, y + 4, x + 6, y + 4, c);
    break;
  case B_SQUARE:
    thick_line(x - 5, y - 5, x + 5, y - 5, c);
    thick_line(x + 5, y - 5, x + 5, y + 5, c);
    thick_line(x + 5, y + 5, x - 5, y + 5, c);
    thick_line(x - 5, y + 5, x - 5, y - 5, c);
    break;
  case B_LR: /* left/right arrows */
    thick_line(x - 7, y, x - 2, y - 5, c);
    thick_line(x - 7, y, x - 2, y + 5, c);
    thick_line(x + 7, y, x + 2, y - 5, c);
    thick_line(x + 7, y, x + 2, y + 5, c);
    break;
  }
}

static void header(const char *title, const char *right) {
  text(24, 36, C_WHITE, TEXT_S, title);
  if (right)
    text(W - 24 - text_w(SMALL_S, right), 36, C_GREY, SMALL_S, right);
  vita2d_draw_rectangle(0, HEADER_H - 1, W, 1, C_LINE);
}

/* The footer: optional left text, and button hints right-aligned. */
typedef struct {
  int button;
  const char *label;
} Hint;

static void footer(const char *left, const Hint *hints, int n) {
  vita2d_draw_rectangle(0, H - FOOTER_H, W, FOOTER_H, C_FOOT);
  vita2d_draw_rectangle(0, H - FOOTER_H, W, 1, C_LINE);
  if (left)
    text(24, H - 16, C_GREY, TEXT_S, left);
  int x = W - 20;
  for (int i = n - 1; i >= 0; i--) {
    x -= text_w(TEXT_S, hints[i].label);
    text(x, H - 16, C_WHITE, TEXT_S, hints[i].label);
    x -= 18;
    glyph(x, H - 23, hints[i].button);
    x -= 30;
  }
}

/* Row i of the list: the highlight with its accent bar, or a thin line
 * under it (none next to the highlight). sel = the highlighted row. */
static void row_bg(int i, int sel) {
  int y = LIST_Y + i * ROW_H;
  if (i == sel) {
    vita2d_draw_rectangle(12, y, W - 24, ROW_H - 4, C_SEL);
    vita2d_draw_rectangle(12, y, 5, ROW_H - 4, C_ACCENT);
  } else if (i + 1 != sel) {
    vita2d_draw_rectangle(34, y + ROW_H - 2, W - 68, 1, C_LINE);
  }
}

static void outline(int x, int y, int w, int h, unsigned c) {
  vita2d_draw_rectangle(x, y, w, 2, c);
  vita2d_draw_rectangle(x, y + h - 2, w, 2, c);
  vita2d_draw_rectangle(x, y, 2, h, c);
  vita2d_draw_rectangle(x + w - 2, y, 2, h, c);
}

static void checkbox(int x, int y, int on, int bright) {
  outline(x, y, 18, 18, bright ? C_WHITE : C_OFF_BOX);
  if (on)
    vita2d_draw_rectangle(x + 4, y + 4, 10, 10, C_ACCENT);
}

static void radio(int x, int y, int on, int bright) {
  vita2d_draw_fill_circle(x + 9, y + 9, 10, bright ? C_WHITE : C_OFF_BOX);
  vita2d_draw_fill_circle(x + 9, y + 9, 8, C_BG);
  if (on)
    vita2d_draw_fill_circle(x + 9, y + 9, 5, C_ACCENT);
}

static void frame_begin(void) {
  vita2d_start_drawing();
  vita2d_clear_screen();
}
static void frame_end(void) {
  vita2d_end_drawing();
  vita2d_swap_buffers();
}

/* --------------------------------------------------------------- input */

static unsigned pad_prev;
static unsigned held_since[32];

/* The left stick pushed up or down counts as the D-pad (dead zone around
 * the centre, 128); pushed far, the list moves twice as fast. */
#define STICK_DEAD 60
#define STICK_FAST 110
static int stick_fast;

/* Buttons newly pressed, plus Up/Down/Left/Right/L/R repeating when held. */
static unsigned read_pad(void) {
  SceCtrlData pad;
  memset(&pad, 0, sizeof(pad));
  sceCtrlPeekBufferPositive(0, &pad, 1);
  unsigned now = pad.buttons;
  int dy = (int)pad.ly - 128;
  if (dy < -STICK_DEAD)
    now |= SCE_CTRL_UP;
  else if (dy > STICK_DEAD)
    now |= SCE_CTRL_DOWN;
  stick_fast = dy < -STICK_FAST || dy > STICK_FAST;
  unsigned pressed = now & ~pad_prev;
  unsigned t = (unsigned)(sceKernelGetProcessTimeWide() / 1000);
  static const unsigned rep = SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT |
                              SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER;
  for (int b = 0; b < 32; b++) {
    unsigned m = 1u << b;
    if (!(rep & m))
      continue;
    if (pressed & m) {
      held_since[b] = t;
    } else if ((now & m) && t - held_since[b] > 400) {
      pressed |= m;
      /* then every 70 ms, or 35 ms with the stick pushed far */
      held_since[b] = t - 400 + (stick_fast && (m & (SCE_CTRL_UP | SCE_CTRL_DOWN)) ? 35 : 70);
    }
  }
  pad_prev = now;
  return pressed;
}

/* --------------------------------------------------------------- files */

static int exists(const char *p) {
  SceIoStat st;
  return sceIoGetstat(p, &st) >= 0;
}

/* Reads a whole file (at most max bytes) into a malloc'd, NUL-ended buffer. */
static char *read_file(const char *path, size_t max, size_t *n) {
  *n = 0;
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return NULL;
  SceOff size = sceIoLseek(fd, 0, SCE_SEEK_END);
  sceIoLseek(fd, 0, SCE_SEEK_SET);
  if (size < 0 || (size_t)size > max) {
    sceIoClose(fd);
    return NULL;
  }
  char *buf = malloc((size_t)size + 1);
  if (!buf) {
    sceIoClose(fd);
    return NULL;
  }
  size_t got = 0;
  while (got < (size_t)size) {
    int r = sceIoRead(fd, buf + got, (SceSize)((size_t)size - got));
    if (r <= 0)
      break;
    got += (size_t)r;
  }
  sceIoClose(fd);
  if (got != (size_t)size) {
    free(buf);
    return NULL;
  }
  buf[got] = 0;
  *n = got;
  return buf;
}

static int write_raw(const char *path, const void *buf, size_t n) {
  SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd < 0)
    return 0;
  size_t done = 0;
  while (done < n) {
    int r = sceIoWrite(fd, (const char *)buf + done, (SceSize)(n - done));
    if (r <= 0)
      break;
    done += (size_t)r;
  }
  sceIoClose(fd);
  return done == n;
}

static int file_equals(const char *path, const void *buf, size_t n) {
  size_t got;
  char *b = read_file(path, n + 1, &got);
  int same = b && got == n && memcmp(b, buf, n) == 0;
  free(b);
  return same;
}

/* path.tmp written and checked, then renamed over path, then checked. */
static int write_safe(const char *path, const void *buf, size_t n) {
  char tmp[256];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  if (!write_raw(tmp, buf, n) || !file_equals(tmp, buf, n)) {
    sceIoRemove(tmp);
    return 0;
  }
  if (exists(path) && sceIoRemove(path) < 0) {
    sceIoRemove(tmp);
    return 0;
  }
  if (sceIoRename(tmp, path) < 0)
    return 0;
  return file_equals(path, buf, n);
}

/* ------------------------------------------------------------- state */

static int test_mode;
static char tai_path[128];     /* the tai config taiHEN uses */
static char plugin_path[128];  /* where the plugin file goes */
static char kplugin_path[128]; /* where the hide-livearea kernel plugin goes */
static int reboot_needed;

static Settings saved;         /* as in config.txt */
static char *cfg_text;         /* config.txt as read (NULL: missing) */
static size_t cfg_len;

static App *apps;
static int napps, apps_loaded;

static struct {
  int in_config;       /* line under *main */
  int elsewhere;       /* active line in another section */
  int file;            /* 0 missing, 1 same as bundled, 2 different */
  char running[16];    /* plugin.ver: the version that last started */
  int newer;           /* running is newer than this app's plugin */
  const char *other_autoboot;
  int nolockscreen;    /* TheFloW's NoLockScreen is loaded */
  int tai_ok;          /* the tai config could be read */
  int k_in_config;     /* the kernel plugin's line under *KERNEL */
  int k_elsewhere;     /* its active line in another section */
  int kfile;           /* as file, for the kernel plugin */
} st;

/* The kernel plugin is wanted: it does the black screen and the PS menu
 * (both Off leaves it alone). */
static int k_wanted(void) { return saved.hide_livearea || saved.ps_menu; }

/* Something Update would do: a file differs, or the kernel line is missing. */
static int update_due(void) {
  return st.file != 1 || (k_wanted() && (st.kfile != 1 || !st.k_in_config));
}

static void find_paths(void) {
  test_mode = exists(TEST_FLAG);
  if (test_mode) {
    snprintf(tai_path, sizeof(tai_path), "%s/config.txt", TEST_DIR);
    snprintf(plugin_path, sizeof(plugin_path), "%s/return-to-launcher.suprx", TEST_DIR);
    snprintf(kplugin_path, sizeof(kplugin_path), "%s/return-to-launcher-hide-livearea.skprx", TEST_DIR);
  } else {
    snprintf(tai_path, sizeof(tai_path), "%s",
             exists("ux0:tai/config.txt") ? "ux0:tai/config.txt" : "ur0:tai/config.txt");
    snprintf(plugin_path, sizeof(plugin_path), "%s", DEFAULT_PLUGIN);
    snprintf(kplugin_path, sizeof(kplugin_path), "%s", DEFAULT_KPLUGIN);
  }
}

/* 0 missing, 1 the same as the app's copy, 2 different. */
static int file_state(const char *bundled, const char *path) {
  size_t bn, pn;
  char *b = read_file(bundled, 1 << 20, &bn);
  char *p = read_file(path, 1 << 20, &pn);
  int r = !p ? 0 : (b && bn == pn && memcmp(b, p, bn) == 0) ? 1 : 2;
  free(b);
  free(p);
  return r;
}

static void load_settings(void) {
  free(cfg_text);
  cfg_text = read_file(CONFIG, 64 * 1024, &cfg_len);
  settings_parse(cfg_text, cfg_len, &saved);
}

static void refresh_status(void) {
  memset(&st, 0, sizeof(st));
  if (!test_mode) {
    snprintf(plugin_path, sizeof(plugin_path), "%s", DEFAULT_PLUGIN);
    snprintf(kplugin_path, sizeof(kplugin_path), "%s", DEFAULT_KPLUGIN);
  }
  size_t n;
  char *t = read_file(tai_path, TAI_MAX_SIZE, &n);
  if (t) {
    st.tai_ok = 1;
    int active, in_main;
    tai_count(t, n, &active, &in_main);
    st.in_config = in_main > 0;
    st.elsewhere = active > in_main;
    st.other_autoboot = tai_other_autoboot(t, n);
    st.nolockscreen = tai_has_nolockscreen(t, n);
    /* installed by hand: use the file that line loads, wherever it is */
    char path[sizeof(plugin_path)];
    if (!test_mode && tai_our_path(t, n, path, sizeof(path)))
      snprintf(plugin_path, sizeof(plugin_path), "%s", path);
    int ka, kin;
    tai_count_p(&TAI_KPLUGIN, t, n, &ka, &kin);
    st.k_in_config = kin > 0;
    st.k_elsewhere = ka > kin;
    if (!test_mode && tai_our_path_p(&TAI_KPLUGIN, t, n, path, sizeof(path)))
      snprintf(kplugin_path, sizeof(kplugin_path), "%s", path);
    free(t);
  }
  st.file = file_state(BUNDLED, plugin_path);
  st.kfile = file_state(BUNDLED_K, kplugin_path);
  char *v = read_file(VER_FILE, 64, &n);
  if (v) {
    snprintf(st.running, sizeof(st.running), "%s", v);
    char *nl = strpbrk(st.running, "\r\n");
    if (nl)
      *nl = 0;
    free(v);
  }
  st.newer = st.running[0] && ver_cmp(st.running, APP_VERSION) > 0;
}

/* ------------------------------------------------------------- dialogs */

/* msg split on '\n' (blank lines kept) and word-wrapped to max_w: at
 * spaces, or between Chinese and Japanese characters (no spaces there). */
#define BOX_TEXT_W (W - 220)
static char wrapped[24][200];

static int cjk_at(const char *s, size_t i) { return (unsigned char)s[i] >= 0xE3; }

static int wrap_to(const char *msg, int max_w) {
  int n = 0;
  const char *p = msg;
  while (*p && n < 24) {
    const char *e = strchr(p, '\n');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    char line[400];
    snprintf(line, sizeof(line), "%.*s", (int)len, p);
    char *s = line;
    do {
      /* the longest run of words that fits */
      size_t cut = strlen(s), best = 0;
      char save;
      size_t prev = 0; /* where the character before i starts */
      for (size_t i = 0; i <= cut; i++) {
        if (((unsigned char)s[i] & 0xC0) == 0x80)
          continue; /* inside a character */
        int brk = s[i] == ' ' || s[i] == 0 || (i > 0 && (cjk_at(s, i) || cjk_at(s, prev)));
        if (i > 0)
          prev = i;
        if (!brk || i == 0)
          continue;
        save = s[i];
        s[i] = 0;
        int fits = text_w(SMALL_S, s) <= max_w;
        s[i] = save;
        if (!fits)
          break;
        best = i;
      }
      if (best == 0) /* one word too long: cut it */
        best = cut;
      snprintf(wrapped[n], sizeof(wrapped[n]), "%.*s", (int)best, s);
      n++;
      s += best;
      while (*s == ' ')
        s++;
    } while (*s && n < 24);
    p = e ? e + 1 : p + len;
  }
  return n;
}
static int wrap(const char *msg) { return wrap_to(msg, BOX_TEXT_W); }

/* the box's line step: 28, closer if a long (translated) text would not
 * fit on the screen */
static int box_step(int lines) {
  int room = (H - 16 - 90) / (lines ? lines : 1);
  return room < 28 ? (room < 20 ? 20 : room) : 28;
}

static void draw_box_text(int lines, int y0) {
  int step = box_step(lines);
  for (int i = 0; i < lines; i++)
    text(110, y0 + i * step, C_WHITE, SMALL_S, fit(wrapped[i], SMALL_S, BOX_TEXT_W));
}

/* Shows msg over the last screen; returns 1 for Cross, 0 for Circle. */
static int dialog(void (*under)(void), const char *msg, int ask) {
  for (;;) {
    unsigned b = read_pad();
    frame_begin();
    if (under)
      under();
    vita2d_draw_rectangle(0, 0, W, H, C_SHADE);
    int lines = wrap(msg);
    int bh = lines * box_step(lines) + 90;
    int by = (H - bh) / 2;
    vita2d_draw_rectangle(90, by, W - 180, bh, C_BOX);
    vita2d_draw_rectangle(90, by, W - 180, 4, C_ACCENT);
    draw_box_text(lines, by + 40);
    int y = by + bh - 26;
    if (ask) {
      glyph(W - 300, y - 6, B_CROSS);
      text(W - 282, y + 1, C_WHITE, SMALL_S, tr(S_YES)); /* +1: centred on the icon, as in the footer */
      glyph(W - 200, y - 6, B_CIRCLE);
      text(W - 182, y + 1, C_WHITE, SMALL_S, tr(S_NO));
    } else {
      glyph(W - 200, y - 6, B_CROSS);
      text(W - 182, y + 1, C_WHITE, SMALL_S, tr(S_OK));
    }
    frame_end();
    if (b & SCE_CTRL_CROSS)
      return 1;
    if (ask && (b & SCE_CTRL_CIRCLE))
      return 0;
  }
}

static void busy(const char *msg) {
  frame_begin();
  header("Return to Launcher", NULL);
  text(34, 100, C_WHITE, TEXT_S, msg);
  frame_end();
}

/* ------------------------------------------------------------- app list */

static void add_app(const char *tid, const char *name, int installed, int *cap) {
  if (napps == *cap) {
    int nc = *cap ? *cap * 2 : 256;
    App *na = realloc(apps, (size_t)nc * sizeof(App));
    if (!na)
      return;
    apps = na;
    *cap = nc;
  }
  App *a = &apps[napps++];
  snprintf(a->tid, sizeof(a->tid), "%s", tid);
  snprintf(a->name, sizeof(a->name), "%s", name);
  a->installed = installed;
}

static int app_listed(const char *tid) {
  for (int i = 0; i < napps; i++)
    if (strcmp(apps[i].tid, tid) == 0)
      return 1;
  return 0;
}

static void load_apps(void) {
  if (apps_loaded)
    return;
  busy(tr(S_READING_APPS));
  int cap = 0;
  napps = 0;
  SceUID d = sceIoDopen("ux0:app");
  if (d >= 0) {
    SceIoDirent e;
    unsigned char *sfo = malloc(64 * 1024);
    memset(&e, 0, sizeof(e));
    while (sceIoDread(d, &e) > 0) {
      if (SCE_S_ISDIR(e.d_stat.st_mode) && tid_ok(e.d_name, strlen(e.d_name))) {
        char p[128];
        snprintf(p, sizeof(p), "ux0:app/%s/menucolor.bin", e.d_name);
        if (app_offered(e.d_name, exists(p))) {
          char name[128];
          snprintf(p, sizeof(p), "ux0:app/%s/sce_sys/param.sfo", e.d_name);
          size_t n = 0;
          SceUID fd = sfo ? sceIoOpen(p, SCE_O_RDONLY, 0) : -1;
          if (fd >= 0) {
            int r = sceIoRead(fd, sfo, 64 * 1024);
            n = r > 0 ? (size_t)r : 0;
            sceIoClose(fd);
          }
          if (!n || !sfo_name(sfo, n, name, sizeof(name)))
            snprintf(name, sizeof(name), "%s", e.d_name);
          add_app(e.d_name, name, 1, &cap);
        }
      }
      memset(&e, 0, sizeof(e));
    }
    free(sfo);
    sceIoDclose(d);
  }
  /* settings that name apps not found (deleted, or hidden by the rules) */
  for (int i = 0; i < saved.nlaunchers; i++)
    if (!app_listed(saved.launchers[i]))
      add_app(saved.launchers[i], saved.launchers[i], 0, &cap);
  if (saved.autoboot[0] && !app_listed(saved.autoboot))
    add_app(saved.autoboot, saved.autoboot, 0, &cap);
  qsort(apps, (size_t)napps, sizeof(App), app_compare);
  apps_loaded = 1;
}

/* ------------------------------------------------------------- saving */

static int save_settings(const Settings *s) {
  size_t cap = cfg_len + 2048;
  char *out = malloc(cap);
  if (!out)
    return 0;
  size_t n = settings_write(cfg_text, cfg_len, s, out, cap);
  sceIoMkdir(DATA_DIR, 0777);
  int ok = n && write_safe(CONFIG, out, n);
  free(out);
  load_settings();
  return ok;
}

static void after_save(void (*under)(void), int ok, int autoboot_changed) {
  char m[200];
  snprintf(m, sizeof(m), tr(S_SAVE_FAILED), CONFIG);
  if (!ok)
    dialog(under, m, 0);
  else if (autoboot_changed)
    dialog(under, tr(S_SAVED_AUTOBOOT), 0);
  else
    dialog(under, tr(S_SAVED), 0);
}

/* ------------------------------------------------------------- pickers */

/* The name people know another autoboot plugin by (tai_other_autoboot
 * gives the part of the file name it matched). */
static const char *autoboot_name(const char *match) {
  if (!strcmp(match, "autoboot"))
    return "AutoBoot";
  if (!strcmp(match, "pocketshelf_boot"))
    return "Pocket Shelf";
  if (!strcmp(match, "vdreturn"))
    return "VitaDeck's vdreturn";
  return "vita-auto-launcher";
}

/* 1 if that plugin also reopens a launcher after a game, not only at
 * start-up: two plugins opening a launcher at once can freeze LiveArea. */
static int autoboot_returns(const char *match) {
  return !strcmp(match, "vdreturn") || !strcmp(match, "auto-launcher") || !strcmp(match, "autolauncher");
}

static int pick_sel, pick_top, pick_multi;
static Settings edit;

static int pick_rows(void) { return napps + (pick_multi ? 0 : 1); }

static void draw_picker(void) {
  char title[160];
  snprintf(title, sizeof(title), "%s", tr(S_PICK_AUTOBOOT));
  if (pick_multi && edit.nlaunchers)
    snprintf(title, sizeof(title), tr(S_PICK_LAUNCHERS_N), edit.nlaunchers);
  else if (pick_multi)
    snprintf(title, sizeof(title), "%s", tr(S_PICK_LAUNCHERS));
  header(title, NULL);
  /* why games are missing; right-aligned with the title IDs below, in the
   * room the title leaves */
  const char *note = fit(tr(S_NOT_LISTED_NOTE), TEXT_S, W - 34 - 24 - text_w(TEXT_S, title) - 30);
  text(W - 34 - text_w(TEXT_S, note), 36, C_GREY, TEXT_S, note);
  int rows = pick_rows();
  for (int i = 0; i < ROWS && pick_top + i < rows; i++) {
    int r = pick_top + i, y = LIST_Y + i * ROW_H;
    row_bg(i, pick_sel - pick_top);
    int hl = r == pick_sel;
    if (!pick_multi && r == 0) {
      int on = edit.autoboot[0] == 0;
      radio(34, y + 10, on, on || hl);
      text(68, y + BASE, on || hl ? C_WHITE : C_OFF, TEXT_S, tr(S_NONE));
      continue;
    }
    const App *a = &apps[pick_multi ? r : r - 1];
    int on = pick_multi ? settings_has_launcher(&edit, a->tid) : strcmp(edit.autoboot, a->tid) == 0;
    int bright = on || hl;
    if (pick_multi)
      checkbox(34, y + 10, on, bright);
    else
      radio(34, y + 10, on, bright);
    char right[96];
    snprintf(right, sizeof(right), "%s%s%s", a->installed ? "" : tr(S_NOT_INSTALLED_TAG), a->installed ? "" : "  ", a->tid);
    int rw = text_w(TEXT_S, right);
    text(W - 34 - rw, y + BASE, bright ? C_ON_ID : C_OFF_ID, TEXT_S, right);
    text(68, y + BASE, bright ? C_WHITE : C_OFF, TEXT_S, fit(a->name, TEXT_S, W - 34 - rw - 68 - 24));
  }
  if (rows == 0)
    text(34, LIST_Y + BASE, C_GREY, TEXT_S, tr(S_NO_APPS));
  char left[64];
  snprintf(left, sizeof(left), tr(S_N_OF_N), rows ? pick_sel + 1 : 0, rows);
  /* Triangle resets to the default: no launchers, or None */
  const Hint h[] = {{B_CROSS, tr(S_SELECT)}, {B_TRIANGLE, tr(S_RESET)}, {B_CIRCLE, tr(S_SAVE_CLOSE)}};
  footer(left, h, 3);
}

static void picker(int multi) {
  load_apps();
  pick_multi = multi;
  edit = saved;
  pick_sel = pick_top = 0;
  if (!multi && saved.autoboot[0]) /* start on the current choice */
    for (int i = 0; i < napps; i++)
      if (strcmp(apps[i].tid, saved.autoboot) == 0)
        pick_sel = i + 1;
  for (;;) {
    unsigned b = read_pad();
    int rows = pick_rows();
    if (b & SCE_CTRL_UP)
      pick_sel = pick_sel > 0 ? pick_sel - 1 : rows - 1;
    if (b & SCE_CTRL_DOWN)
      pick_sel = pick_sel < rows - 1 ? pick_sel + 1 : 0;
    if (b & SCE_CTRL_LEFT || b & SCE_CTRL_LTRIGGER)
      pick_sel = pick_sel - ROWS < 0 ? 0 : pick_sel - ROWS;
    if (b & SCE_CTRL_RIGHT || b & SCE_CTRL_RTRIGGER)
      pick_sel = pick_sel + ROWS >= rows ? rows - 1 : pick_sel + ROWS;
    if (pick_sel < 0)
      pick_sel = 0;
    if (pick_sel < pick_top)
      pick_top = pick_sel;
    if (pick_sel >= pick_top + ROWS)
      pick_top = pick_sel - ROWS + 1;
    if ((b & SCE_CTRL_CROSS) && rows) {
      if (multi) {
        if (!settings_has_launcher(&edit, apps[pick_sel].tid) && edit.nlaunchers >= MAX_LAUNCHERS)
          dialog(draw_picker, tr(S_MAX_LAUNCHERS), 0);
        else
          settings_toggle_launcher(&edit, apps[pick_sel].tid);
      } else if (pick_sel == 0) {
        edit.autoboot[0] = 0;
      } else {
        snprintf(edit.autoboot, sizeof(edit.autoboot), "%s", apps[pick_sel - 1].tid);
      }
    }
    if (b & SCE_CTRL_TRIANGLE) {
      if (multi) {
        /* the default is no launchers; ask, since leaving always saves */
        char q[160];
        snprintf(q, sizeof(q), tr(S_CLEAR_ALL), edit.nlaunchers);
        if (edit.nlaunchers && dialog(draw_picker, edit.nlaunchers == 1 ? tr(S_CLEAR_ONE) : q, 1))
          edit.nlaunchers = 0;
      } else { /* None, at the top of the list */
        edit.autoboot[0] = 0;
        pick_sel = pick_top = 0;
      }
    }
    if (b & SCE_CTRL_CIRCLE) {
      if (memcmp(&edit, &saved, sizeof(edit)) != 0) {
        int ab = strcmp(edit.autoboot, saved.autoboot) != 0;
        if (ab && edit.autoboot[0] && st.other_autoboot) {
          const char *o = autoboot_name(st.other_autoboot);
          char m[700];
          snprintf(m, sizeof(m), tr(S_AUTOBOOT_BLOCKED), o, o, tai_path, o);
          dialog(draw_picker, m, 0);
        }
        /* no "applies at the next start" when another plugin stops it */
        after_save(draw_picker, save_settings(&edit), ab && !(edit.autoboot[0] && st.other_autoboot));
      }
      return;
    }
    frame_begin();
    draw_picker();
    frame_end();
  }
}

/* ------------------------------------------------------------- themes */

/* The PS menu's themes: the folders in THEMES with a theme.ini, and the ones
 * the app brings (copied there when chosen, if they are missing). */
#define MAX_THEMES 64
static char theme_names[MAX_THEMES][32];  /* folders */
static char theme_labels[MAX_THEMES][48]; /* their name= */
static int nthemes;

static void theme_path(char *p, size_t cap, const char *name, int file) {
  snprintf(p, cap, THEMES "/%s/%s", name, theme_files[file]);
}

static void add_theme(const char *name, int bundled) {
  char p[128];
  size_t n;
  int version;
  for (int i = 0; i < nthemes; i++)
    if (strcasecmp(theme_names[i], name) == 0)
      return;
  if (nthemes == MAX_THEMES || !theme_name_ok(name))
    return;
  if (bundled)
    snprintf(p, sizeof(p), "app0:themes/%s/theme.ini", name);
  else
    theme_path(p, sizeof(p), name, 0);
  char *ini = read_file(p, THEME_FILE_MAX, &n);
  if (!ini)
    return;
  char label[sizeof(theme_labels[0])];
  theme_info(ini, n, label, sizeof(label), &version);
  if (!label[0])
    snprintf(label, sizeof(label), "%s", name);
  int at = nthemes++;
  for (; at > 0; at--) { /* by the name shown, then the folder's */
    int c = strcasecmp(theme_labels[at - 1], label);
    if (c < 0 || (c == 0 && strcasecmp(theme_names[at - 1], name) < 0))
      break;
    memcpy(theme_names[at], theme_names[at - 1], sizeof(theme_names[0]));
    memcpy(theme_labels[at], theme_labels[at - 1], sizeof(theme_labels[0]));
  }
  snprintf(theme_names[at], sizeof(theme_names[0]), "%s", name);
  memcpy(theme_labels[at], label, sizeof(label));
  free(ini);
}

static void load_themes(void) {
  nthemes = 0;
  SceUID d = sceIoDopen(THEMES);
  if (d >= 0) {
    SceIoDirent e;
    memset(&e, 0, sizeof(e));
    while (sceIoDread(d, &e) > 0) {
      if (SCE_S_ISDIR(e.d_stat.st_mode))
        add_theme(e.d_name, 0);
      memset(&e, 0, sizeof(e));
    }
    sceIoDclose(d);
  }
  for (int i = 0; i < theme_bundled_count(); i++)
    add_theme(theme_bundled(i), 1);
}

/* One of the launchers chosen brings a theme: a folder with its title ID. */
static int launcher_theme(const Settings *s) {
  for (int i = 0; i < s->nlaunchers; i++) {
    char p[128];
    theme_path(p, sizeof(p), s->launchers[i], 0);
    if (exists(p))
      return 1;
  }
  return 0;
}

/* Copies a theme the app brings to THEMES if it is missing, or there in an
 * older version nobody edited. 1: nothing to do or done. */
static int put_theme(const char *name) {
  char p[128], from[128];
  size_t n;
  unsigned crc = 0;
  theme_path(p, sizeof(p), name, 0);
  if (exists(p)) {
    for (int f = 0; f < THEME_FILES; f++) {
      theme_path(p, sizeof(p), name, f);
      char *b = read_file(p, THEME_FILE_MAX, &n);
      if (b)
        crc = theme_crc(crc, b, n);
      free(b);
    }
    if (!theme_outdated(name, crc))
      return 1;
  }
  sceIoMkdir(DATA_DIR, 0777);
  sceIoMkdir(THEMES, 0777);
  snprintf(p, sizeof(p), THEMES "/%s", name);
  sceIoMkdir(p, 0777);
  for (int f = THEME_FILES - 1; f >= 0; f--) { /* theme.ini last: without it there is no theme */
    snprintf(from, sizeof(from), "app0:themes/%s/%s", name, theme_files[f]);
    theme_path(p, sizeof(p), name, f);
    char *b = read_file(from, THEME_FILE_MAX, &n);
    int ok = b ? write_safe(p, b, n) : f > 0;
    if (!b && f > 0)
      sceIoRemove(p); /* an icon the new version has no more */
    free(b);
    if (!ok)
      return 0;
  }
  return 1;
}

/* ------------------------------------------------------------- settings */

static int set_sel; /* a row, top to bottom */
#define NSET 8
/* Settings by what they act on: the plugin; after a game closes (wait,
 * skip button, touch); in games (black screen, PS menu and its themes); the lock screen.
 * set_order: the setting on each row (the setting numbers are those of the
 * switch below). */
static const int set_order[NSET] = {0, 3, 1, 2, 4, 5, 7, 6};

static int has_launcher; /* one of the launchers chosen brings a theme */

/* why setting k does nothing as set (a text id), or -1 */
static int set_idle(int k) {
  if (k == 0)
    return -1;
  if (!edit.enabled)
    return S_IDLE_OFF;
  if ((k == 1 || k == 2 || k == 3 || k == 5 || k == 7) && !edit.nlaunchers)
    return S_IDLE_NO_LAUNCHERS;
  if (k == 4 && !edit.nlaunchers && !edit.autoboot[0]) /* also quiets the start of the autoboot app */
    return S_IDLE_NO_APPS;
  if (k == 7 && !edit.ps_menu)
    return S_IDLE_NO_PSMENU;
  if (k == 7 && !has_launcher)
    return S_IDLE_NO_LTHEMES;
  return -1;
}

static void draw_settings(void) {
  header(tr(S_SETTINGS), NULL);
  char v[NSET][64];
  snprintf(v[0], 64, "%s", tr(edit.enabled ? S_ON : S_OFF));
  snprintf(v[1], 64, "%s", skip_names[edit.skip]);
  snprintf(v[2], 64, "%s", tr(edit.input_cancels ? S_ON : S_OFF));
  snprintf(v[3], 64, "%u ms", edit.return_delay_ms);
  snprintf(v[4], 64, "%s", tr(edit.hide_livearea ? S_ON : S_OFF));
  static const int locks[] = {S_LOCK_SHOW, S_LOCK_SKIP_START, S_LOCK_NEVER};
  static const int menus[] = {S_OFF, S_PSMENU_FULL, S_PSMENU_MIN};
  int choice = pm_choice(edit.ps_menu, edit.ps_menu_theme, theme_names, nthemes);
  if (choice < 0) /* a folder that isn't there */
    snprintf(v[5], 64, tr(S_NOT_INSTALLED_PAREN), edit.ps_menu_theme);
  else
    snprintf(v[5], 64, "%s", choice >= PM_THEMES ? fit(theme_labels[choice - PM_THEMES], TEXT_S, W / 2) : tr(menus[choice]));
  snprintf(v[7], 64, "%s", tr(edit.launcher_themes ? S_ON : S_OFF));
  snprintf(v[6], 64, "%s", tr(locks[edit.lockscreen]));
  static const int names[NSET] = {S_SET_PLUGIN, S_SET_SKIP, S_SET_INPUT, S_SET_WAIT,
                                  S_SET_HIDE, S_SET_PSMENU, S_SET_LOCK, S_SET_LTHEMES};
  for (int i = 0; i < NSET; i++) {
    int k = set_order[i], y = LIST_Y + i * ROW_H, sel = i == set_sel;
    row_bg(i, set_sel);
    /* greyed when it does nothing as set; still changeable */
    int idle = set_idle(k) >= 0;
    int vw = text_w(TEXT_S, v[k]);
    text(34, y + BASE, idle ? (sel ? C_GREY : C_DIM) : C_WHITE, TEXT_S,
         fit(tr(names[k]), TEXT_S, W - 34 - 34 - vw - 30));
    text(W - 34 - vw, y + BASE, idle ? C_DIM : sel ? C_WHITE : C_GREY, TEXT_S, v[k]);
  }
  static const int help[NSET] = {S_HELP_PLUGIN, S_HELP_SKIP, S_HELP_INPUT, S_HELP_WAIT,
                                 S_HELP_HIDE,   S_HELP_PSMENU, S_HELP_LOCK, S_HELP_LTHEMES};
  /* why it does nothing (if so), then the help: up to two lines in all */
  int k = set_order[set_sel], why = set_idle(k), hy = LIST_Y + NSET * ROW_H + 30;
  if (why >= 0) {
    text(34, hy, C_YELLOW, SMALL_S, fit(tr(why), SMALL_S, W - 68));
    hy += 26;
  }
  int hl = wrap_to(tr(help[k]), W - 68);
  for (int i = 0; i < hl && i < (why >= 0 ? 1 : 2); i++)
    text(34, hy + i * 26, C_GREY, SMALL_S, fit(wrapped[i], SMALL_S, W - 68));
  /* Cross on the PS menu's row opens the list of themes */
  const Hint h[] = {{B_CROSS, tr(S_SELECT)}, {B_LR, tr(S_CHANGE)}, {B_TRIANGLE, tr(S_RESET)}, {B_CIRCLE, tr(S_SAVE_CLOSE)}};
  footer(NULL, k == 5 ? h : h + 1, k == 5 ? 4 : 3);
}

/* ------------------------------------------------------------- the theme list */

/* PS menu in games, as a list: the same choices as left and right go
 * through, with a picture of the highlighted one. */
#define LIST_W (W - PREVIEW_W - 18) /* the picture is at the right */
static int tl_sel, tl_top, tl_preview;
static vita2d_texture *tl_tex;
static int tl_shown; /* the texture has the highlighted theme */

static void draw_theme_list(void) {
  header(tr(S_SET_PSMENU), NULL);
  static const int menus[] = {S_OFF, S_PSMENU_FULL, S_PSMENU_MIN};
  int rows = PM_THEMES + nthemes, on = pm_choice(edit.ps_menu, edit.ps_menu_theme, theme_names, nthemes);
  for (int i = 0; i < ROWS && tl_top + i < rows; i++) {
    int c = tl_top + i, y = LIST_Y + i * ROW_H, hl = c == tl_sel, bright = c == on || hl;
    if (hl) {
      vita2d_draw_rectangle(12, y, LIST_W - 24, ROW_H - 4, C_SEL);
      vita2d_draw_rectangle(12, y, 5, ROW_H - 4, C_ACCENT);
    } else if (c + 1 != tl_sel) {
      vita2d_draw_rectangle(34, y + ROW_H - 2, LIST_W - 68, 1, C_LINE);
    }
    radio(34, y + 10, c == on, bright);
    text(68, y + BASE, bright ? C_WHITE : C_OFF, TEXT_S,
         fit(c < PM_THEMES ? tr(menus[c]) : theme_labels[c - PM_THEMES], TEXT_S, LIST_W - 68 - 24));
  }
  if (tl_sel != PM_OFF && tl_preview) {
    int state = preview_state();
    if (tl_shown)
      vita2d_draw_texture(tl_tex, LIST_W, LIST_Y);
    else
      vita2d_draw_rectangle(LIST_W, LIST_Y, PREVIEW_W, PREVIEW_H, C_FOOT);
    int y = LIST_Y + PREVIEW_H + 28;
    if (tl_sel >= PM_THEMES) { /* its folder: two themes may have the same name */
      text(LIST_W, y, C_GREY, SMALL_S, theme_names[tl_sel - PM_THEMES]);
      y += 26;
    }
    if (state == PREVIEW_FAILED) {
      int n = wrap_to(preview_why(), PREVIEW_W);
      for (int i = 0; i < n && i < 3; i++)
        text(LIST_W, y + i * 26, C_YELLOW, SMALL_S, fit(wrapped[i], SMALL_S, PREVIEW_W));
    }
  }
  char left[64];
  snprintf(left, sizeof(left), tr(S_N_OF_N), tl_sel + 1, rows);
  const Hint h[] = {{B_CROSS, tr(S_SELECT)}, {B_CIRCLE, tr(S_BACK)}};
  footer(left, h, 2);
}

static void tl_ask(void) {
  char p[128];
  tl_shown = 0;
  if (tl_sel == PM_OFF)
    return;
  if (tl_sel < PM_THEMES) {
    preview_ask(NULL, tl_sel == PM_MINIMAL ? "Minimal" : "Full");
    return;
  }
  const char *name = theme_names[tl_sel - PM_THEMES];
  theme_path(p, sizeof(p), name, 0);
  preview_ask(exists(p) ? THEMES : "app0:themes", name);
}

/* Changes edit; the settings screen saves it. */
static void theme_list(void) {
  int enter = 1, rows = PM_THEMES + nthemes, asked = -1, still = 0;
  sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &enter);
  tl_sel = pm_choice(edit.ps_menu, edit.ps_menu_theme, theme_names, nthemes);
  if (tl_sel < 0)
    tl_sel = PM_FULL;
  tl_top = tl_sel >= ROWS ? tl_sel - ROWS + 1 : 0;
  tl_shown = 0;
  tl_tex = vita2d_create_empty_texture(PREVIEW_W, PREVIEW_H);
  tl_preview = tl_tex && preview_start(lang_get(), enter == 0);
  for (;;) {
    unsigned b = read_pad();
    int was = tl_sel;
    if (b & SCE_CTRL_UP)
      tl_sel = tl_sel > 0 ? tl_sel - 1 : rows - 1;
    if (b & SCE_CTRL_DOWN)
      tl_sel = tl_sel < rows - 1 ? tl_sel + 1 : 0;
    if (b & (SCE_CTRL_LEFT | SCE_CTRL_LTRIGGER))
      tl_sel = tl_sel < ROWS ? 0 : tl_sel - ROWS;
    if (b & (SCE_CTRL_RIGHT | SCE_CTRL_RTRIGGER))
      tl_sel = tl_sel + ROWS >= rows ? rows - 1 : tl_sel + ROWS;
    if (tl_sel < tl_top)
      tl_top = tl_sel;
    if (tl_sel >= tl_top + ROWS)
      tl_top = tl_sel - ROWS + 1;
    if (b & SCE_CTRL_CROSS)
      pm_set(tl_sel, theme_names, &edit.ps_menu, edit.ps_menu_theme);
    if (b & SCE_CTRL_CIRCLE)
      break;
    /* not for every theme passed on the way: when the list stands still */
    still = tl_sel == was ? still + 1 : 0;
    if (tl_sel != was)
      tl_shown = 0;
    if (tl_preview && tl_sel != asked && (still >= 8 || asked < 0)) {
      asked = tl_sel;
      tl_ask();
    }
    if (tl_preview && !tl_shown && asked == tl_sel && tl_sel != PM_OFF && preview_state() == PREVIEW_READY) {
      vita2d_wait_rendering_done();
      unsigned stride = vita2d_texture_get_stride(tl_tex);
      char *to = vita2d_texture_get_datap(tl_tex);
      for (int y = 0; y < PREVIEW_H; y++)
        memcpy(to + y * stride, preview_pixels() + y * PREVIEW_W, PREVIEW_W * 4);
      tl_shown = 1;
    }
    frame_begin();
    draw_theme_list();
    frame_end();
  }
  preview_stop();
  if (tl_tex) {
    vita2d_wait_rendering_done();
    vita2d_free_texture(tl_tex);
  }
  tl_tex = NULL;
}

static void settings_screen(void) {
  edit = saved;
  set_sel = 0;
  load_themes();
  has_launcher = launcher_theme(&saved);
  for (;;) {
    unsigned b = read_pad();
    if (b & SCE_CTRL_UP)
      set_sel = (set_sel + NSET - 1) % NSET;
    if (b & SCE_CTRL_DOWN)
      set_sel = (set_sel + 1) % NSET;
    int d = (b & SCE_CTRL_RIGHT) ? 1 : (b & SCE_CTRL_LEFT) ? -1 : 0;
    int big = (b & SCE_CTRL_RTRIGGER) ? 1 : (b & SCE_CTRL_LTRIGGER) ? -1 : 0;
    if ((b & SCE_CTRL_CROSS) && set_order[set_sel] == 5) {
      theme_list();
      continue;
    }
    if (b & SCE_CTRL_CROSS)
      d = 1;
    if (d || big) {
      switch (set_order[set_sel]) {
      case 0: if (d) edit.enabled = !edit.enabled; break;
      case 1: if (d) edit.skip = (edit.skip + d + skip_count) % skip_count; break;
      case 2: if (d) edit.input_cancels = !edit.input_cancels; break;
      case 3: {
        int x = (int)edit.return_delay_ms + d * 100 + big * 1000;
        edit.return_delay_ms = x < 0 ? 0 : x > DELAY_MAX ? DELAY_MAX : (unsigned)x;
        break;
      }
      case 4: if (d) edit.hide_livearea = !edit.hide_livearea; break;
      case 5: /* off, full, minimal, the themes */
        if (d) {
          int count = PM_THEMES + nthemes, c = pm_choice(edit.ps_menu, edit.ps_menu_theme, theme_names, nthemes);
          if (c < 0) /* a folder that isn't there */
            c = d > 0 ? count - 1 : 0;
          pm_set((c + d + count) % count, theme_names, &edit.ps_menu, edit.ps_menu_theme);
        }
        break;
      case 7: if (d) edit.launcher_themes = !edit.launcher_themes; break;
      case 6: if (d) edit.lockscreen = (edit.lockscreen + d + lock_count) % lock_count; break;
      }
    }
    if (b & SCE_CTRL_TRIANGLE) { /* the defaults; launchers and autoboot stay */
      Settings d;
      settings_parse(NULL, 0, &d);
      edit.enabled = d.enabled;
      edit.skip = d.skip;
      edit.input_cancels = d.input_cancels;
      edit.return_delay_ms = d.return_delay_ms;
      edit.hide_livearea = d.hide_livearea;
      edit.lockscreen = d.lockscreen;
      edit.ps_menu = d.ps_menu;
      edit.launcher_themes = d.launcher_themes;
      memcpy(edit.ps_menu_theme, d.ps_menu_theme, sizeof(edit.ps_menu_theme));
    }
    if (b & SCE_CTRL_CIRCLE) {
      if (memcmp(&edit, &saved, sizeof(edit)) != 0) {
        int lock = edit.lockscreen != saved.lockscreen;
        if (theme_is_bundled(edit.ps_menu_theme) && !put_theme(edit.ps_menu_theme)) {
          char m[300], p[128];
          theme_path(p, sizeof(p), edit.ps_menu_theme, 0);
          snprintf(m, sizeof(m), tr(S_WRITE_FAIL), p);
          dialog(draw_settings, m, 0);
        }
        int ok = save_settings(&edit);
        if (ok && lock && st.nolockscreen)
          dialog(draw_settings, tr(S_SAVED_NOLOCK), 0);
        else if (ok && lock)
          dialog(draw_settings, tr(S_SAVED_LOCK), 0);
        else
          after_save(draw_settings, ok, 0);
      }
      return;
    }
    frame_begin();
    draw_settings();
    frame_end();
  }
}

/* ------------------------------------------------------------- log */

static char *log_text;
static char **log_lines;
static int log_n, log_top;

static void draw_log(void) {
  header(tr(S_LOG_TITLE), LOG_FILE);
  int rows = (H - LIST_Y - FOOTER_H) / 26;
  for (int i = 0; i < rows && log_top + i < log_n; i++)
    text(24, LIST_Y + 20 + i * 26, C_WHITE, TEXT_S, fit(log_lines[log_top + i], TEXT_S, W - 48));
  if (!log_n)
    text(24, LIST_Y + 28, C_GREY, TEXT_S, fit(tr(S_NO_LOG), TEXT_S, W - 48));
  const Hint h[] = {{B_CIRCLE, tr(S_BACK)}};
  footer(tr(S_SCROLL), h, 1);
}

static void log_screen(void) {
  size_t n;
  log_text = read_file(LOG_FILE, 256 * 1024, &n);
  log_n = 0;
  log_lines = NULL;
  if (log_text) {
    int cap = 1;
    for (size_t i = 0; i < n; i++)
      cap += log_text[i] == '\n';
    log_lines = malloc(sizeof(char *) * (size_t)cap);
    for (char *p = log_text; p && *p && log_lines;) {
      char *e = strchr(p, '\n');
      if (e)
        *e = 0;
      if (e && e > p && e[-1] == '\r')
        e[-1] = 0;
      log_lines[log_n++] = p;
      p = e ? e + 1 : NULL;
    }
  }
  int rows = (H - LIST_Y - FOOTER_H) / 26;
  log_top = log_n > rows ? log_n - rows : 0; /* newest at the bottom */
  for (;;) {
    unsigned b = read_pad();
    if ((b & SCE_CTRL_UP) && log_top > 0)
      log_top--;
    if ((b & SCE_CTRL_DOWN) && log_top + rows < log_n)
      log_top++;
    if (b & SCE_CTRL_LTRIGGER)
      log_top = log_top > rows ? log_top - rows : 0;
    if (b & SCE_CTRL_RTRIGGER)
      log_top = log_top + 2 * rows < log_n ? log_top + rows : (log_n > rows ? log_n - rows : 0);
    if (b & SCE_CTRL_CIRCLE)
      break;
    frame_begin();
    draw_log();
    frame_end();
  }
  free(log_lines);
  free(log_text);
  log_text = NULL;
}

/* ------------------------------------------------------------- install */

static void draw_main(void);

/* Writes one bundled file to path; 1 on success. */
static int copy_file(const char *bundled, const char *path) {
  size_t n;
  char *b = read_file(bundled, 1 << 20, &n);
  if (!b)
    return 0;
  if (test_mode)
    sceIoMkdir(TEST_DIR, 0777);
  int ok = write_safe(path, b, n);
  free(b);
  return ok;
}

/* Writes the plugin and, if wanted, the kernel plugin; 1 on success. Then
 * the example themes (one that can't be written is tried again, and said,
 * when it is chosen). */
static int copy_plugins(void) {
  if (!copy_file(BUNDLED, plugin_path) || (k_wanted() && !copy_file(BUNDLED_K, kplugin_path)))
    return 0;
  for (int i = 0; i < theme_bundled_count(); i++)
    put_theme(theme_bundled(i));
  return 1;
}

enum { T_MAIN = 1, T_KERNEL = 2 };

/* tai_error_text, in the app's language */
static const char *tai_error(int r) {
  switch (r) {
  case TAI_ALREADY: return tr(S_TAI_ALREADY);
  case TAI_NOT_PRESENT: return tr(S_TAI_NOT_PRESENT);
  case TAI_NO_MAIN: return tr(S_TAI_NO_MAIN);
  case TAI_TWO_MAIN: return tr(S_TAI_TWO_MAIN);
  case TAI_ELSEWHERE: return tr(S_TAI_ELSEWHERE);
  case TAI_NOT_TEXT: return tr(S_TAI_NOT_TEXT);
  case TAI_TOO_BIG: return tr(S_TAI_TOO_BIG);
  case TAI_NO_ROOM: return tr(S_TAI_NO_ROOM);
  case TAI_NO_KERNEL: return tr(S_TAI_NO_KERNEL);
  case TAI_TWO_KERNEL: return tr(S_TAI_TWO_KERNEL);
  default: return tr(S_TAI_UNKNOWN);
  }
}

/* Adds (install=1) or removes the lines of the plugins in `which` (T_MAIN,
 * T_KERNEL) in the tai config, in one write. A line already as asked is
 * left alone. On a failed check after writing, the backup is put back.
 * msg gets the outcome. */
static int edit_tai(int install, int which, char *msg, size_t msz) {
  size_t n;
  char *in = read_file(tai_path, TAI_MAX_SIZE, &n);
  if (!in) {
    snprintf(msg, msz, tr(S_TAI_READ_FAIL), tai_path);
    return 0;
  }
  const TaiPlugin *pl[2] = {&TAI_PLUGIN, &TAI_KPLUGIN};
  size_t cap = n + 512, cur_n = n;
  char *cur = malloc(cap), *out = malloc(cap);
  int r = cur && out ? TAI_OK : TAI_NO_ROOM, changed = 0;
  if (r == TAI_OK)
    memcpy(cur, in, n);
  for (int i = 0; i < 2 && r == TAI_OK; i++) {
    if (!(which & (1 << i)))
      continue;
    size_t on = 0;
    int e = install ? tai_install_p(pl[i], cur, cur_n, out, cap, &on) : tai_remove_p(pl[i], cur, cur_n, out, cap, &on);
    if (e == TAI_ALREADY || e == TAI_NOT_PRESENT)
      continue;
    r = e;
    if (e == TAI_OK) {
      char *t = cur;
      cur = out;
      out = t;
      cur_n = on;
      changed = 1;
    }
  }
  free(out);
  if (r != TAI_OK || !changed) {
    if (r != TAI_OK)
      snprintf(msg, msz, "%s\n%s", tai_error(r), tr(S_NOTHING_CHANGED));
    else
      snprintf(msg, msz, "%s", tai_error(install ? TAI_ALREADY : TAI_NOT_PRESENT));
    free(in);
    free(cur);
    return r == TAI_OK;
  }
  char backup[160];
  snprintf(backup, sizeof(backup), "%.*sconfig_rtl_backup.txt",
           (int)(strrchr(tai_path, '/') - tai_path + 1), tai_path);
  if (!write_raw(backup, in, n) || !file_equals(backup, in, n)) {
    snprintf(msg, msz, tr(S_BACKUP_FAIL), backup);
    free(in);
    free(cur);
    return 0;
  }
  int ok = write_safe(tai_path, cur, cur_n);
  size_t bn;
  char *back = read_file(tai_path, TAI_MAX_SIZE, &bn);
  ok = ok && back && tai_same_except_ours(in, n, back, bn);
  for (int i = 0; i < 2 && ok; i++) {
    if (!(which & (1 << i)))
      continue;
    int active = 0, in_sec = 0;
    tai_count_p(pl[i], back, bn, &active, &in_sec);
    ok = install ? (in_sec == 1 && active == 1) : active == 0;
  }
  if (!ok) {
    int restored = write_safe(tai_path, in, n);
    size_t l0;
    snprintf(msg, msz, tr(S_CHECK_FAIL), tai_path);
    l0 = strlen(msg);
    snprintf(msg + l0, msz - l0, "\n%s", tr(restored ? S_PUT_BACK : S_RESTORE_FROM));
    if (!restored) {
      size_t l = strlen(msg);
      snprintf(msg + l, msz - l, "\n%s", backup);
    }
  } else {
    snprintf(msg, msz, tr(install ? S_DONE_ADDED : S_REMOVED_FROM), tai_path, backup);
  }
  free(back);
  free(in);
  free(cur);
  return ok;
}

static void install_plugin(void) {
  char q[800];
  if (k_wanted())
    snprintf(q, sizeof(q), tr(S_INSTALL_Q_K), APP_VERSION, tai_path);
  else
    snprintf(q, sizeof(q), tr(S_INSTALL_Q), APP_VERSION, plugin_path, tai_path);
  if (!dialog(draw_main, q, 1))
    return;
  busy(tr(S_INSTALLING));
  if (!copy_plugins()) {
    dialog(draw_main, tr(S_COPY_FAIL), 0);
    refresh_status();
    return;
  }
  char msg[512];
  int ok = edit_tai(1, T_MAIN | (k_wanted() ? T_KERNEL : 0), msg, sizeof(msg));
  refresh_status();
  if (ok)
    reboot_needed = 1;
  char m2[700];
  snprintf(m2, sizeof(m2), "%s\n%s", msg,
           ok ? tr(saved.nlaunchers ? S_RESTART_TO_START : S_RESTART_THEN_CHOOSE) : "");
  dialog(draw_main, m2, 0);
}

/* Copies this app's plugins over the installed files (missing, older or
 * newer), and adds the kernel plugin's line if it is wanted and missing.
 * at_start: offered on opening. */
static void update_plugin(int at_start) {
  char q[1200], from[96];
  int add_k = k_wanted() && !st.k_in_config;
  snprintf(from, sizeof(from), "%s", st.running[0] ? st.running : tr(S_OLDER_VERSION));
  if (st.file == 0)
    snprintf(q, sizeof(q), tr(S_UPD_MISSING), APP_VERSION, plugin_path);
  else if (st.newer)
    snprintf(q, sizeof(q), tr(S_UPD_REPLACE_NEWER), st.running, APP_VERSION, plugin_path);
  else if (st.file == 1 && add_k)
    snprintf(q, sizeof(q), tr(S_UPD_ADD_K), kplugin_path, tai_path);
  else if (st.file == 1)
    snprintf(q, sizeof(q), tr(S_UPD_K), kplugin_path);
  else {
    q[0] = 0;
    if (at_start)
      snprintf(q, sizeof(q), "%s\n\n", tr(S_UPD_NEWER_AT_START));
    size_t l0 = strlen(q);
    snprintf(q + l0, sizeof(q) - l0, tr(S_UPD_PLUGIN), from, APP_VERSION, plugin_path);
  }
  size_t l = strlen(q);
  if (add_k && st.file != 1) {
    snprintf(q + l, sizeof(q) - l, "\n\n");
    l = strlen(q);
    snprintf(q + l, sizeof(q) - l, tr(S_UPD_ALSO_K), kplugin_path);
  } else if (!add_k)
    snprintf(q + l, sizeof(q) - l, "\n\n%s", tr(S_UPD_TAI_SAME));
  if (!dialog(draw_main, q, 1))
    return;
  busy(tr(S_UPDATING));
  int ok = copy_plugins();
  char msg[512] = "";
  if (ok && add_k)
    ok = edit_tai(1, T_KERNEL, msg, sizeof(msg));
  refresh_status();
  if (ok)
    reboot_needed = 1;
  char m[900];
  if (ok) {
    snprintf(m, sizeof(m), "%s%s", msg, msg[0] ? "\n" : "");
    size_t l1 = strlen(m);
    snprintf(m + l1, sizeof(m) - l1, tr(S_UPD_DONE), APP_VERSION);
  } else if (msg[0])
    snprintf(m, sizeof(m), "%s", msg);
  else
    snprintf(m, sizeof(m), tr(S_WRITE_FAIL), plugin_path);
  dialog(draw_main, m, 0);
}

static void remove_plugin(void) {
  char q[700];
  snprintf(q, sizeof(q), tr(S_REMOVE_Q), tai_path);
  if (!dialog(draw_main, q, 1))
    return;
  busy(tr(S_REMOVING));
  char msg[512];
  int ok = edit_tai(0, T_MAIN | T_KERNEL, msg, sizeof(msg));
  refresh_status();
  if (ok)
    reboot_needed = 1;
  char m2[800];
  snprintf(m2, sizeof(m2), "%s%s%s", msg, ok ? "\n" : "", ok ? tr(S_RESTART_UNLOAD) : "");
  dialog(draw_main, m2, 0);
}

/* ------------------------------------------------------------- main menu */

enum { M_LAUNCHERS, M_AUTOBOOT, M_SETTINGS, M_INSTALL, M_UPDATE, M_REMOVE, M_LOG, M_REBOOT };
static int menu[8], nmenu, menu_sel;

static void build_menu(void) {
  nmenu = 0;
  menu[nmenu++] = M_LAUNCHERS;
  menu[nmenu++] = M_AUTOBOOT;
  menu[nmenu++] = M_SETTINGS;
  if (!st.in_config)
    menu[nmenu++] = M_INSTALL;
  else if (update_due() && !reboot_needed)
    menu[nmenu++] = M_UPDATE;
  if (st.in_config)
    menu[nmenu++] = M_REMOVE;
  menu[nmenu++] = M_LOG;
  if (reboot_needed)
    menu[nmenu++] = M_REBOOT;
  if (menu_sel >= nmenu)
    menu_sel = nmenu - 1;
}

static int app_installed(const char *tid) {
  for (int i = 0; i < napps; i++)
    if (strcmp(apps[i].tid, tid) == 0)
      return apps[i].installed;
  return 0;
}

static const char *app_name(const char *tid) {
  for (int i = 0; i < napps; i++)
    if (strcmp(apps[i].tid, tid) == 0)
      return apps[i].name;
  return tid;
}

static void draw_main(void) {
  char right[64];
  snprintf(right, sizeof(right), "%s", APP_VERSION);
  header("Return to Launcher", right);
  if (test_mode) {
    char tm[64]; /* which font, and how many letters the old one lacks */
    snprintf(tm, sizeof(tm), "TEST MODE  lang %d  %s %d", lang_get(), use_pgf() ? "pgf" : "pvf", pgf_missing);
    text(260, 36, C_YELLOW, TEXT_S, tm);
  }
  for (int i = 0; i < nmenu; i++) {
    int y = LIST_Y + i * ROW_H;
    row_bg(i, menu_sel);
    char v[160] = "";
    const char *label = "";
    switch (menu[i]) {
    case M_LAUNCHERS:
      label = tr(S_LAUNCHERS);
      if (saved.nlaunchers == 1)
        snprintf(v, sizeof(v), "%s", app_name(saved.launchers[0]));
      else
        snprintf(v, sizeof(v), tr(S_N_SELECTED), saved.nlaunchers);
      break;
    case M_AUTOBOOT:
      label = tr(S_OPEN_AT_STARTUP);
      if (!saved.autoboot[0])
        snprintf(v, sizeof(v), "%s", tr(S_NONE));
      else if (!app_installed(saved.autoboot))
        snprintf(v, sizeof(v), tr(S_NOT_INSTALLED_PAREN), saved.autoboot);
      else
        snprintf(v, sizeof(v), "%s", app_name(saved.autoboot));
      break;
    case M_SETTINGS:
      label = tr(S_SETTINGS);
      if (!saved.enabled) {
        snprintf(v, sizeof(v), "%s", tr(S_OFF));
      } else { /* the main settings, short */
        snprintf(v, sizeof(v), tr(S_SUM_ON), saved.return_delay_ms);
        size_t l = strlen(v);
        snprintf(v + l, sizeof(v) - l, "%s%s%s", saved.hide_livearea ? tr(S_SUM_BLACK) : "",
                 saved.ps_menu ? tr(S_SUM_PSMENU) : "",
                 saved.lockscreen == 1 ? tr(S_SUM_LOCK_WAKE) : saved.lockscreen == 2 ? tr(S_SUM_NO_LOCK) : "");
      }
      break;
    case M_INSTALL: label = tr(S_INSTALL); break;
    case M_UPDATE:
      label = tr(st.file == 0 ? S_COPY_FILE : st.newer ? S_REPLACE
              : st.file == 1 ? (st.k_in_config ? S_UPDATE_K : S_ADD_K)
              : S_UPDATE);
      if (st.file == 2 && st.running[0])
        snprintf(v, sizeof(v), "%s  >  %s", st.running, APP_VERSION);
      else
        snprintf(v, sizeof(v), "%s", APP_VERSION);
      break;
    case M_REMOVE: label = tr(S_REMOVE); break;
    case M_LOG: label = tr(S_VIEW_LOG); break;
    case M_REBOOT: label = tr(S_RESTART_NOW); break;
    }
    text(34, y + BASE, C_WHITE, TEXT_S, label);
    int lw = text_w(TEXT_S, label);
    const char *fv = fit(v, TEXT_S, W - 34 - 34 - lw - 40);
    text(W - 34 - text_w(TEXT_S, fv), y + BASE, i == menu_sel ? C_WHITE : C_GREY, TEXT_S, fv);
  }
  /* status, under the menu */
  int y = LIST_Y + nmenu * ROW_H + 30;
  char s[200];
  unsigned dot;
  if (!st.tai_ok) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), "%s", tr(S_ST_TAI_FAIL));
  } else if (st.in_config && st.file == 0) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), "%s", tr(S_ST_MISSING));
  } else if (st.in_config && reboot_needed) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), tr(S_ST_RESTART), APP_VERSION);
  } else if (st.in_config && st.file == 2 && st.newer) {
    dot = C_GREEN;
    snprintf(s, sizeof(s), tr(S_ST_NEWER), st.running);
  } else if (st.in_config && st.file == 1 && update_due()) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), "%s", tr(st.k_in_config ? S_ST_K_UPDATE : S_ST_K_MISSING));
  } else if (st.in_config && st.file == 2) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), tr(S_ST_UPDATE), st.running[0] ? st.running : tr(S_ST_OLDER), APP_VERSION);
  } else if (st.in_config && strcmp(st.running, APP_VERSION) == 0) {
    dot = C_GREEN;
    snprintf(s, sizeof(s), tr(S_ST_RUNNING), st.running);
  } else if (st.in_config) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), tr(S_ST_INSTALLED_RESTART), APP_VERSION);
  } else {
    dot = C_OFF_BOX;
    snprintf(s, sizeof(s), "%s", tr(S_ST_NOT_INSTALLED));
  }
  vita2d_draw_fill_circle(40, y - 7, 6, dot);
  text(56, y, C_WHITE, SMALL_S, fit(s, SMALL_S, W - 80));
  y += 26;
  text(56, y, C_GREY, SMALL_S, tai_path);
  if (st.in_config && strcmp(plugin_path, DEFAULT_PLUGIN) != 0 && !test_mode) {
    y += 26;
    text(56, y, C_GREY, SMALL_S, fit(plugin_path, SMALL_S, W - 80));
  }
  y += 32;
  if (st.k_elsewhere) {
    text(34, y, C_YELLOW, SMALL_S,
         fit(tr(S_W_K_ELSEWHERE), SMALL_S, W - 60));
    y += 28;
  }
  if (st.elsewhere) {
    text(34, y, C_YELLOW, SMALL_S, fit(tr(S_W_ELSEWHERE), SMALL_S, W - 60));
    y += 28;
  }
  if (st.other_autoboot && autoboot_returns(st.other_autoboot)) {
    snprintf(s, sizeof(s), tr(S_W_ALSO_REOPENS), autoboot_name(st.other_autoboot));
    text(34, y, C_YELLOW, SMALL_S, fit(s, SMALL_S, W - 60));
    y += 28;
  } else if (saved.autoboot[0] && st.other_autoboot) {
    snprintf(s, sizeof(s), tr(S_W_AUTOBOOT_OFF), autoboot_name(st.other_autoboot));
    text(34, y, C_YELLOW, SMALL_S, fit(s, SMALL_S, W - 60));
    y += 28;
  }
  if (reboot_needed)
    text(34, y, C_YELLOW, SMALL_S, fit(tr(S_W_RESTART_APPLY), SMALL_S, W - 60));
  const Hint h[] = {{B_CROSS, tr(S_SELECT)}, {B_CIRCLE, tr(S_EXIT)}};
  footer(NULL, h, 2);
}

int main(void) {
  /* the Vita's language (system settings) */
  SceAppUtilInitParam ip;
  SceAppUtilBootParam bp;
  memset(&ip, 0, sizeof(ip));
  memset(&bp, 0, sizeof(bp));
  sceAppUtilInit(&ip, &bp);
  int lang = 1;
  sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
  lang_set(lang);
  vita2d_init();
  vita2d_set_clear_color(C_BG);
  fonts_load();
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG); /* the left stick scrolls */
  find_paths();
  load_settings();
  refresh_status();
  load_apps(); /* names for the main menu */
  /* a new VPK brings a new plugin: offer it once, on opening */
  if (st.tai_ok && st.in_config && (st.file == 0 || (st.file == 2 && !st.newer) ||
                                    (k_wanted() && st.kfile == 2 && st.k_in_config))) {
    build_menu();
    update_plugin(1);
  }
  for (;;) {
    build_menu();
    unsigned b = read_pad();
    if (b & SCE_CTRL_UP)
      menu_sel = (menu_sel + nmenu - 1) % nmenu;
    if (b & SCE_CTRL_DOWN)
      menu_sel = (menu_sel + 1) % nmenu;
    if (b & SCE_CTRL_CIRCLE)
      break;
    if (test_mode && (b & SCE_CTRL_SELECT)) { /* test mode: SELECT tries the next language */
      lang_set((lang_get() + 1) % LANG_COUNT);
      fonts_free();
      fonts_load();
    }
    if (b & SCE_CTRL_CROSS) {
      switch (menu[menu_sel]) {
      case M_LAUNCHERS: picker(1); break;
      case M_AUTOBOOT: picker(0); break;
      case M_SETTINGS: settings_screen(); break;
      case M_INSTALL: install_plugin(); break;
      case M_UPDATE: update_plugin(0); break;
      case M_REMOVE: remove_plugin(); break;
      case M_LOG: log_screen(); break;
      case M_REBOOT:
        if (dialog(draw_main, tr(S_RESTART_Q), 1))
          scePowerRequestColdReset();
        break;
      }
    }
    frame_begin();
    draw_main();
    frame_end();
  }
  fonts_free();
  if (pgf)
    vita2d_free_pgf(pgf);
  vita2d_fini();
  sceKernelExitProcess(0);
  return 0;
}
