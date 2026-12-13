/* ReturnToLauncher companion app: installs the plugin and edits its
 * config.txt. File rules:
 *  - ux0:app is only read (names from param.sfo).
 *  - config.txt and the tai config are written to a temp file, compared,
 *    then renamed over, and read back.
 *  - The tai config: backed up first; only our one line is added or
 *    removed (taicfg.c); refused if it looks unusual.
 * Test mode: if ux0:data/ReturnToLauncher/companion_test exists, the tai
 * config and the plugin file are those in ux0:data/ReturnToLauncher/taitest/. */
#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vita2d.h>

#include "applist.h"
#include "settings.h"
#include "taicfg.h"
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
/* The system font is a bitmap font: drawn at its own size (1.0) it is
 * sharp; any other scale blurs it. */
#define TEXT_S    1.0f
#define SMALL_S   1.0f

static vita2d_pgf *font;

static void text(int x, int y, unsigned color, float scale, const char *s) {
  vita2d_pgf_draw_text(font, x, y, color, scale, s);
}
static int text_w(float scale, const char *s) {
  return vita2d_pgf_text_width(font, scale, s);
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

/* msg split on '\n' (blank lines kept) and word-wrapped to the box. */
#define BOX_TEXT_W (W - 220)
static char wrapped[24][200];

static int wrap(const char *msg) {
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
      for (size_t i = 0; i <= cut; i++) {
        if (s[i] != ' ' && s[i] != 0)
          continue;
        save = s[i];
        s[i] = 0;
        int fits = text_w(SMALL_S, s) <= BOX_TEXT_W;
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

static void draw_box_text(int lines, int y0) {
  for (int i = 0; i < lines; i++)
    text(110, y0 + i * 28, C_WHITE, SMALL_S, fit(wrapped[i], SMALL_S, BOX_TEXT_W));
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
    int bh = lines * 28 + 90;
    int by = (H - bh) / 2;
    vita2d_draw_rectangle(90, by, W - 180, bh, C_BOX);
    vita2d_draw_rectangle(90, by, W - 180, 4, C_ACCENT);
    draw_box_text(lines, by + 40);
    int y = by + bh - 26;
    if (ask) {
      glyph(W - 300, y - 6, B_CROSS);
      text(W - 282, y + 1, C_WHITE, SMALL_S, "Yes"); /* +1: centred on the icon, as in the footer */
      glyph(W - 200, y - 6, B_CIRCLE);
      text(W - 182, y + 1, C_WHITE, SMALL_S, "No");
    } else {
      glyph(W - 200, y - 6, B_CROSS);
      text(W - 182, y + 1, C_WHITE, SMALL_S, "OK");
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
  busy("Reading installed apps...");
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
  if (!ok)
    dialog(under, "Could not save " CONFIG ".", 0);
  else if (autoboot_changed)
    dialog(under, "Saved.\nAutoboot applies the next time the Vita starts.", 0);
  else
    dialog(under, "Saved.\nThe plugin uses the new settings within 30 seconds.", 0);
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
  char title[48] = "Choose the app to open at startup";
  if (pick_multi && edit.nlaunchers)
    snprintf(title, sizeof(title), "Choose launchers (%d selected)", edit.nlaunchers);
  else if (pick_multi)
    snprintf(title, sizeof(title), "Choose launchers");
  header(title, NULL);
  /* why games are missing; right-aligned with the title IDs below */
  static const char note[] = "Vita games and PSP bubbles are not listed";
  text(W - 34 - text_w(TEXT_S, note), 36, C_GREY, TEXT_S, note);
  int rows = pick_rows();
  for (int i = 0; i < ROWS && pick_top + i < rows; i++) {
    int r = pick_top + i, y = LIST_Y + i * ROW_H;
    row_bg(i, pick_sel - pick_top);
    int hl = r == pick_sel;
    if (!pick_multi && r == 0) {
      int on = edit.autoboot[0] == 0;
      radio(34, y + 10, on, on || hl);
      text(68, y + BASE, on || hl ? C_WHITE : C_OFF, TEXT_S, "None");
      continue;
    }
    const App *a = &apps[pick_multi ? r : r - 1];
    int on = pick_multi ? settings_has_launcher(&edit, a->tid) : strcmp(edit.autoboot, a->tid) == 0;
    int bright = on || hl;
    if (pick_multi)
      checkbox(34, y + 10, on, bright);
    else
      radio(34, y + 10, on, bright);
    char right[40];
    snprintf(right, sizeof(right), "%s%s", a->installed ? "" : "not installed  ", a->tid);
    int rw = text_w(TEXT_S, right);
    text(W - 34 - rw, y + BASE, bright ? C_ON_ID : C_OFF_ID, TEXT_S, right);
    text(68, y + BASE, bright ? C_WHITE : C_OFF, TEXT_S, fit(a->name, TEXT_S, W - 34 - rw - 68 - 24));
  }
  if (rows == 0)
    text(34, LIST_Y + BASE, C_GREY, TEXT_S, "No apps found in ux0:app.");
  char left[48];
  snprintf(left, sizeof(left), "%d of %d", rows ? pick_sel + 1 : 0, rows);
  /* Triangle resets to the default: no launchers, or None */
  static const Hint h[] = {{B_CROSS, "Select"}, {B_TRIANGLE, "Reset"}, {B_CIRCLE, "Save and close"}};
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
          dialog(draw_picker, "Up to 32 launchers can be selected.", 0);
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
        char q[80];
        snprintf(q, sizeof(q), "Clear all %d launchers?", edit.nlaunchers);
        if (edit.nlaunchers && dialog(draw_picker, edit.nlaunchers == 1 ? "Clear the selected launcher?" : q, 1))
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
          char m[512];
          snprintf(m, sizeof(m),
                   "Open at startup won't work while %s is installed.\n\n"
                   "To use it, remove %s's line from %s and restart the Vita.\n"
                   "Or keep %s and set this to None.",
                   o, o, tai_path, o);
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

/* ------------------------------------------------------------- settings */

static int set_sel;
#define NSET 7

static void draw_settings(void) {
  header("Settings", NULL);
  char v[NSET][48];
  snprintf(v[0], 48, "%s", edit.enabled ? "On" : "Off");
  snprintf(v[1], 48, "%s", skip_names[edit.skip]);
  snprintf(v[2], 48, "%s", edit.input_cancels ? "On" : "Off");
  snprintf(v[3], 48, "%u ms", edit.return_delay_ms);
  snprintf(v[4], 48, "%s", edit.hide_livearea ? "On" : "Off");
  static const char *const locks[] = {"Show", "Skip at start", "Never show"};
  snprintf(v[5], 48, "%s", edit.ps_menu ? "On" : "Off");
  snprintf(v[6], 48, "%s", locks[edit.lockscreen]);
  static const char *const names[NSET] = {"Plugin", "Skip button (hold while closing a game)",
                                          "Touch or press on LiveArea cancels", "Wait before the launcher opens",
                                          "Hide LiveArea (black screen)", "PS menu in games",
                                          "Lock screen"};
  for (int i = 0; i < NSET; i++) {
    int y = LIST_Y + i * ROW_H;
    row_bg(i, set_sel);
    text(34, y + BASE, C_WHITE, TEXT_S, names[i]);
    text(W - 34 - text_w(TEXT_S, v[i]), y + BASE, i == set_sel ? C_WHITE : C_GREY, TEXT_S, v[i]);
  }
  const char *help[NSET] = {
      "Off: the plugin does nothing (no returns, no autoboot).",
      "Hold it while closing a game to stay on LiveArea.",
      "A touch or button press on LiveArea also keeps you there.",
      "After you close a game. L / R: 1000 ms steps.",
      "Black instead of LiveArea while a game starts or closes. PS shows it.",
      "PS in a game your launcher started: Resume, Quit or Go to LiveArea.",
      "Skipping it skips the passcode too. Applies after a restart."};
  text(34, LIST_Y + NSET * ROW_H + 30, C_GREY, SMALL_S, help[set_sel]);
  static const Hint h[] = {{B_LR, "Change"}, {B_TRIANGLE, "Reset"}, {B_CIRCLE, "Save and close"}};
  footer(NULL, h, 3);
}

static void settings_screen(void) {
  edit = saved;
  set_sel = 0;
  for (;;) {
    unsigned b = read_pad();
    if (b & SCE_CTRL_UP)
      set_sel = (set_sel + NSET - 1) % NSET;
    if (b & SCE_CTRL_DOWN)
      set_sel = (set_sel + 1) % NSET;
    int d = (b & SCE_CTRL_RIGHT) ? 1 : (b & SCE_CTRL_LEFT) ? -1 : 0;
    int big = (b & SCE_CTRL_RTRIGGER) ? 1 : (b & SCE_CTRL_LTRIGGER) ? -1 : 0;
    if (b & SCE_CTRL_CROSS)
      d = 1;
    if (d || big) {
      switch (set_sel) {
      case 0: if (d) edit.enabled = !edit.enabled; break;
      case 1: if (d) edit.skip = (edit.skip + d + skip_count) % skip_count; break;
      case 2: if (d) edit.input_cancels = !edit.input_cancels; break;
      case 3: {
        int x = (int)edit.return_delay_ms + d * 100 + big * 1000;
        edit.return_delay_ms = x < 0 ? 0 : x > DELAY_MAX ? DELAY_MAX : (unsigned)x;
        break;
      }
      case 4: if (d) edit.hide_livearea = !edit.hide_livearea; break;
      case 5: if (d) edit.ps_menu = !edit.ps_menu; break;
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
    }
    if (b & SCE_CTRL_CIRCLE) {
      if (memcmp(&edit, &saved, sizeof(edit)) != 0) {
        int lock = edit.lockscreen != saved.lockscreen;
        int ok = save_settings(&edit);
        if (ok && lock && st.nolockscreen)
          dialog(draw_settings,
                 "Saved.\n\nNoLockScreen is installed and skips the lock screen itself.\n"
                 "For this setting to work, remove nolockscreen.suprx's line from the\n"
                 "tai config and restart the Vita.",
                 0);
        else if (ok && lock)
          dialog(draw_settings, "Saved.\nThe lock screen setting applies the next time the Vita starts.", 0);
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
  header("Plugin log", LOG_FILE);
  int rows = (H - LIST_Y - FOOTER_H) / 26;
  for (int i = 0; i < rows && log_top + i < log_n; i++)
    text(24, LIST_Y + 20 + i * 26, C_WHITE, TEXT_S, fit(log_lines[log_top + i], TEXT_S, W - 48));
  if (!log_n)
    text(24, LIST_Y + 28, C_GREY, TEXT_S, "No log yet: the plugin writes it about 20 s after the Vita starts.");
  static const Hint h[] = {{B_CIRCLE, "Back"}};
  footer("Up / Down: scroll", h, 1);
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

/* Writes the plugin and, if wanted, the kernel plugin; 1 on success. */
static int copy_plugins(void) {
  return copy_file(BUNDLED, plugin_path) && (!k_wanted() || copy_file(BUNDLED_K, kplugin_path));
}

enum { T_MAIN = 1, T_KERNEL = 2 };

/* Adds (install=1) or removes the lines of the plugins in `which` (T_MAIN,
 * T_KERNEL) in the tai config, in one write. A line already as asked is
 * left alone. On a failed check after writing, the backup is put back.
 * msg gets the outcome. */
static int edit_tai(int install, int which, char *msg, size_t msz) {
  size_t n;
  char *in = read_file(tai_path, TAI_MAX_SIZE, &n);
  if (!in) {
    snprintf(msg, msz, "Could not read %s.", tai_path);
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
      snprintf(msg, msz, "%s\nNothing was changed.", tai_error_text(r));
    else
      snprintf(msg, msz, "%s", tai_error_text(install ? TAI_ALREADY : TAI_NOT_PRESENT));
    free(in);
    free(cur);
    return r == TAI_OK;
  }
  char backup[160];
  snprintf(backup, sizeof(backup), "%.*sconfig_rtl_backup.txt",
           (int)(strrchr(tai_path, '/') - tai_path + 1), tai_path);
  if (!write_raw(backup, in, n) || !file_equals(backup, in, n)) {
    snprintf(msg, msz, "Could not write the backup %s.\nNothing was changed.", backup);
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
    snprintf(msg, msz, "Writing %s failed its check.\n%s", tai_path,
             restored ? "The original file was put back." : "Restore it from the backup:");
    if (!restored) {
      size_t l = strlen(msg);
      snprintf(msg + l, msz - l, "\n%s", backup);
    }
  } else {
    snprintf(msg, msz, "%s %s\nBackup: %s", install ? "Done: added to" : "Removed from", tai_path, backup);
  }
  free(back);
  free(in);
  free(cur);
  return ok;
}

static void install_plugin(void) {
  char q[800];
  if (k_wanted())
    snprintf(q, sizeof(q),
             "Install the plugin (%s)?\n\n"
             "Copies return-to-launcher.suprx and its kernel plugin\n"
             "(black screen, PS menu), return-to-launcher-hide-livearea.skprx,\n"
             "to ur0:tai, and adds one line for each (under *main and\n"
             "*KERNEL) in %s. A backup is saved first.\n\n"
             "Then restart the Vita. If it does not start properly,\n"
             "hold L while powering on to start without plugins.",
             APP_VERSION, tai_path);
  else
    snprintf(q, sizeof(q),
             "Install the plugin (%s)?\n\n"
             "Copies it to %s and adds one line under *main\n"
             "in %s (a backup is saved first).\n\n"
             "Then restart the Vita. If it does not start properly,\n"
             "hold L while powering on to start without plugins.",
             APP_VERSION, plugin_path, tai_path);
  if (!dialog(draw_main, q, 1))
    return;
  busy("Installing...");
  if (!copy_plugins()) {
    dialog(draw_main, "Could not copy the plugin files.\nThe tai config was not changed.", 0);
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
           ok ? (saved.nlaunchers ? "Restart the Vita to start it." : "Restart the Vita, then choose your launchers.")
              : "");
  dialog(draw_main, m2, 0);
}

/* Copies this app's plugins over the installed files (missing, older or
 * newer), and adds the kernel plugin's line if it is wanted and missing.
 * at_start: offered on opening. */
static void update_plugin(int at_start) {
  char q[600], from[48];
  int add_k = k_wanted() && !st.k_in_config;
  snprintf(from, sizeof(from), "%s", st.running[0] ? st.running : "an older version");
  if (st.file == 0)
    snprintf(q, sizeof(q), "The plugin file is missing.\nCopy this app's plugin (%s) to\n%s?", APP_VERSION,
             plugin_path);
  else if (st.newer)
    snprintf(q, sizeof(q), "Replace the installed plugin (%s) with\nthis app's older %s?\n%s", st.running,
             APP_VERSION, plugin_path);
  else if (st.file == 1 && add_k)
    snprintf(q, sizeof(q), "Add the kernel plugin (black screen, PS menu)?\n\nCopies it to %s\nand adds its line under *KERNEL in %s\n"
             "(a backup is saved first).", kplugin_path, tai_path);
  else if (st.file == 1)
    snprintf(q, sizeof(q), "Update the kernel plugin (black screen, PS menu)?\n%s", kplugin_path);
  else
    snprintf(q, sizeof(q), "%sUpdate the plugin from %s to %s?\n%s",
             at_start ? "This app has a newer plugin.\n\n" : "", from, APP_VERSION, plugin_path);
  size_t l = strlen(q);
  if (add_k && st.file != 1)
    snprintf(q + l, sizeof(q) - l,
             "\n\nAlso adds the kernel plugin for the black screen\nand the PS menu (%s)\nand its line under *KERNEL in the tai config\n"
             "(a backup is saved first).", kplugin_path);
  else if (!add_k)
    snprintf(q + l, sizeof(q) - l, "\n\nThe tai config is not changed.");
  if (!dialog(draw_main, q, 1))
    return;
  busy("Updating...");
  int ok = copy_plugins();
  char msg[512] = "";
  if (ok && add_k)
    ok = edit_tai(1, T_KERNEL, msg, sizeof(msg));
  refresh_status();
  if (ok)
    reboot_needed = 1;
  char m[700];
  if (ok)
    snprintf(m, sizeof(m), "%s%sDone. Restart the Vita to use %s.", msg, msg[0] ? "\n" : "", APP_VERSION);
  else if (msg[0])
    snprintf(m, sizeof(m), "%s", msg);
  else
    snprintf(m, sizeof(m), "Could not write the plugin files:\n%s", plugin_path);
  dialog(draw_main, m, 0);
}

static void remove_plugin(void) {
  char q[400];
  snprintf(q, sizeof(q),
           "Remove the plugin?\n\nRemoves its lines from %s\n(a backup is saved first). The plugin files and\n"
           "your settings stay, so Install puts it back.",
           tai_path);
  if (!dialog(draw_main, q, 1))
    return;
  busy("Removing...");
  char msg[512];
  int ok = edit_tai(0, T_MAIN | T_KERNEL, msg, sizeof(msg));
  refresh_status();
  if (ok)
    reboot_needed = 1;
  char m2[600];
  snprintf(m2, sizeof(m2), "%s%s", msg, ok ? "\nRestart the Vita to unload it." : "");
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
  if (test_mode)
    text(260, 36, C_YELLOW, TEXT_S, "TEST MODE");
  for (int i = 0; i < nmenu; i++) {
    int y = LIST_Y + i * ROW_H;
    row_bg(i, menu_sel);
    char v[160] = "";
    const char *label = "";
    switch (menu[i]) {
    case M_LAUNCHERS:
      label = "Launchers";
      if (saved.nlaunchers == 1)
        snprintf(v, sizeof(v), "%s", app_name(saved.launchers[0]));
      else
        snprintf(v, sizeof(v), "%d selected", saved.nlaunchers);
      break;
    case M_AUTOBOOT:
      label = "Open at startup";
      if (!saved.autoboot[0])
        snprintf(v, sizeof(v), "None");
      else if (!app_installed(saved.autoboot))
        snprintf(v, sizeof(v), "%s (not installed)", saved.autoboot);
      else
        snprintf(v, sizeof(v), "%s", app_name(saved.autoboot));
      break;
    case M_SETTINGS:
      label = "Settings";
      if (!saved.enabled) {
        snprintf(v, sizeof(v), "Off");
      } else { /* the main settings, short */
        static const char *const lock[] = {"", ", lock screen on wake only", ", no lock screen"};
        snprintf(v, sizeof(v), "On, wait %u ms%s%s%s", saved.return_delay_ms,
                 saved.hide_livearea ? ", black screen" : "", saved.ps_menu ? ", PS menu" : "",
                 lock[saved.lockscreen]);
      }
      break;
    case M_INSTALL: label = "Install plugin"; break;
    case M_UPDATE:
      label = st.file == 0 ? "Copy plugin file" : st.newer ? "Replace plugin"
            : st.file == 1 ? (st.k_in_config ? "Update kernel plugin" : "Add kernel plugin")
            : "Update plugin";
      if (st.file == 2 && st.running[0])
        snprintf(v, sizeof(v), "%s  >  %s", st.running, APP_VERSION);
      else
        snprintf(v, sizeof(v), "%s", APP_VERSION);
      break;
    case M_REMOVE: label = "Remove plugin"; break;
    case M_LOG: label = "View plugin log"; break;
    case M_REBOOT: label = "Restart the Vita now"; break;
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
    snprintf(s, sizeof(s), "Could not read the tai config");
  } else if (st.in_config && st.file == 0) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), "The plugin file is missing");
  } else if (st.in_config && reboot_needed) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), "Restart the Vita to use %s", APP_VERSION);
  } else if (st.in_config && st.file == 2 && st.newer) {
    dot = C_GREEN;
    snprintf(s, sizeof(s), "Installed and running (%s, newer than this app's)", st.running);
  } else if (st.in_config && st.file == 1 && update_due()) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), st.k_in_config ? "The kernel plugin needs updating"
                                          : "The kernel plugin (black screen, PS menu) is not installed");
  } else if (st.in_config && st.file == 2) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), "Update available: %s  >  %s", st.running[0] ? st.running : "older", APP_VERSION);
  } else if (st.in_config && strcmp(st.running, APP_VERSION) == 0) {
    dot = C_GREEN;
    snprintf(s, sizeof(s), "Installed and running (%s)", st.running);
  } else if (st.in_config) {
    dot = C_YELLOW;
    snprintf(s, sizeof(s), "Installed: restart the Vita to use %s", APP_VERSION);
  } else {
    dot = C_OFF_BOX;
    snprintf(s, sizeof(s), "Not installed");
  }
  vita2d_draw_fill_circle(40, y - 7, 6, dot);
  text(56, y, C_WHITE, SMALL_S, s);
  y += 26;
  text(56, y, C_GREY, SMALL_S, tai_path);
  if (st.in_config && strcmp(plugin_path, DEFAULT_PLUGIN) != 0 && !test_mode) {
    y += 26;
    text(56, y, C_GREY, SMALL_S, fit(plugin_path, SMALL_S, W - 80));
  }
  y += 32;
  if (st.k_elsewhere) {
    text(34, y, C_YELLOW, SMALL_S,
         fit("The kernel plugin is listed outside *KERNEL in the tai config.", SMALL_S, W - 60));
    y += 28;
  }
  if (st.elsewhere) {
    text(34, y, C_YELLOW, SMALL_S, fit("The plugin is also listed outside *main in the tai config.", SMALL_S, W - 60));
    y += 28;
  }
  if (st.other_autoboot && autoboot_returns(st.other_autoboot)) {
    snprintf(s, sizeof(s), "%s also reopens launchers: remove its line from the tai config.",
             autoboot_name(st.other_autoboot));
    text(34, y, C_YELLOW, SMALL_S, fit(s, SMALL_S, W - 60));
    y += 28;
  } else if (saved.autoboot[0] && st.other_autoboot) {
    snprintf(s, sizeof(s), "Open at startup is off while %s is installed.", autoboot_name(st.other_autoboot));
    text(34, y, C_YELLOW, SMALL_S, fit(s, SMALL_S, W - 60));
    y += 28;
  }
  if (reboot_needed)
    text(34, y, C_YELLOW, SMALL_S, "Restart the Vita to apply the plugin change.");
  static const Hint h[] = {{B_CROSS, "Select"}, {B_CIRCLE, "Exit"}};
  footer(NULL, h, 2);
}

int main(void) {
  vita2d_init();
  vita2d_set_clear_color(C_BG);
  font = vita2d_load_default_pgf();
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
        if (dialog(draw_main, "Restart the Vita now?", 1))
          scePowerRequestColdReset();
        break;
      }
    }
    frame_begin();
    draw_main();
    frame_end();
  }
  vita2d_fini();
  vita2d_free_pgf(font);
  sceKernelExitProcess(0);
  return 0;
}
