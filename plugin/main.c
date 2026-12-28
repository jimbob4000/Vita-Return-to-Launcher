/*
 * ReturnToLauncher (return-to-launcher.suprx): a taiHEN user plugin for
 * SceShell (the `*main` section of ur0:tai/config.txt) that opens a launcher
 * again after a game the launcher started has closed. Launchers need no
 * changes.
 *
 * It hooks nothing. Every POLL_US it reads which app is in front
 * (sceAppMgrGetRunningAppIdListForShell lists only that one: a suspended app
 * drops out of it) and whether the tracked game's process is still alive
 * (sceAppMgrGetNameById, which stays true while the game is suspended).
 *
 * Files, in ux0:data/ReturnToLauncher/:
 *   config.txt   settings (see README.md); missing = do nothing
 *   log.txt      this boot's log (log.old.txt: the previous boot's), 64 KB max
 *   plugin.ver   the running plugin's version, for launchers to show
 *   off          if this file exists at load, the plugin does nothing at all
 *
 * A launch is seen when a title listed in `launchers=` ends its own process
 * while in front and a game appears within launch_window_ms. Leaving the
 * launcher with PS (suspended) and starting a game from LiveArea does not
 * count. The launcher opens again once every process of that launch has
 * closed and nothing else started within return_delay_ms.
 * Never after: a game started from LiveArea; the launcher being opened again
 * first; another game started while the tracked one was suspended; the skip
 * button (default D-pad Up) held while on LiveArea in the last
 * skip_lookback_ms before the close or during return_delay_ms.
 *
 * Optional autoboot=TITLEID opens a title once at console start, unless
 * another autoboot plugin is listed in the tai config, an app already runs,
 * or the skip button was held during the first START_DELAY_US.
 *
 * Start-up rule (found with the probe, 2026-12-09): module_start does no file
 * writes, only a read-only check and the thread. File writes in module_start
 * made vita-agent's loader fail with 0x8002D003 on every boot. Nothing but
 * button reads happens before START_DELAY_US.
 *
 * MIT License. Hardware findings credited in README.md (Pocket Shelf and
 * VitaDeck return plugins, both MIT; no code copied).
 */
#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/touch.h>
#include <psp2/vshbridge.h>
#ifndef RTL_HOST_TEST
#include <taihen.h>
#endif
#include <stdarg.h>

#include "../hide-livearea/hide_livearea.h"

#ifndef RTL_VERSION
#error "RTL_VERSION comes from the VERSION file: build with make"
#endif
#define DIR       "ux0:data/ReturnToLauncher"
#define CONFIG    DIR "/config.txt"
#define LOG       DIR "/log.txt"
#define LOG_OLD   DIR "/log.old.txt"
#define VER_FILE  DIR "/plugin.ver"
#define OFF_FILE  DIR "/off"
#define LOG_MAX   (64 * 1024)

#define POLL_US          (200 * 1000)
#define START_DELAY_US   (20 * 1000 * 1000)
#define CONFIG_RELOAD_MS 30000
#define HEARTBEAT_MS     60000 /* a log line every minute: shows when a power-off happened */
/* Autoboot follows AutoBoot (Rinnegatamante; idea only, no code copied):
 * open the title as soon as NPXS10079 shows in the app list (~10-11 s after
 * boot, for about 1 s), with flags 0xFFFFF, and repeat the request only while
 * it returns an error. 1.1.0 instead opened at a fixed ~22 s, flags 0x20000
 * first, plus a second request with other flags if the app was not seen
 * running within 4 s: that froze LiveArea and the Vita shut down. Build with
 * -DRTL_AUTOBOOT=0 for a plugin that never opens anything at boot. */
#ifndef RTL_AUTOBOOT
#define RTL_AUTOBOOT     1
#endif
#define AB_POLL_US       (100 * 1000) /* AutoBoot polls every 100 ms */
#define AB_FROM_MS       5000         /* start watching 5 s after load */
#define AB_GIVE_UP_MS    60000        /* no NPXS10079 by then: no autoboot */
#define OPEN_TRIES       50           /* error returns: 50 x 100 ms at most */
#define OPEN_RETRY_US    (100 * 1000)
#define LAUNCH_VERIFY_MS 4000 /* only watched for the log; never a second request */
#define MAX_LAUNCHERS    32 /* 10 bytes each */
/* A process that dies within this long of leaving the front may have ended
 * itself (RetroArch's restart: left the front, died 0.6 s after starting).
 * A close from the page corner can be this fast too (M1, 2026-12-09), so this
 * only lets the SAME title count as a restart; a different title must follow
 * a death in front. */
#define CHAIN_LEFT_MS    1500
#define STACK_SIZE       0x8000 /* 1.6: the PS menu art uses the font library from this thread */
/* A game that ended by itself (in front, or within CHAIN_LEFT_MS of leaving
 * it) may be restarting: RetroArch's second process appeared up to 1.4 s
 * after the first ended. The wait is at least this long then, whatever
 * return_delay_ms says. */
#define RESTART_MIN_MS   1500
/* Presses and touches in this long after a launcher exits or a game closes
 * are ignored: the finger or button that closed it. */
#define INPUT_GRACE_MS   400

#include "theme.c" /* 1.3.0: the PS menu's themes */

typedef struct {
  char id[10];
} Tid;

static struct {
  int enabled;
  Tid launchers[MAX_LAUNCHERS];
  int nlaunchers;
  Tid autoboot;
  unsigned skip_button;
  unsigned return_delay_ms;
  unsigned skip_lookback_ms;
  unsigned launch_window_ms;
  int input_cancels;
  int hide_livearea; /* use return-to-launcher-hide-livearea.skprx if installed */
  int ps_menu;       /* its PS menu (1.5+) in games the launcher started; 2: minimal (1.2.0) */
  char ps_menu_theme[32]; /* 1.3.0: a folder in themes, or empty */
  int launcher_themes;    /* 1.3.0: a launcher's own theme comes first */
  int lockscreen;    /* LS_SYSTEM, LS_BOOT, LS_NEVER (lockscreen.c), at start only */
} cfg;

#include "lockscreen.c"

#include "default_config.h"

static volatile int g_run = 1;
static SceUID g_thread = -1;
static int g_log_bytes;

/* ------------------------------------------------------------------ util */

static SceUInt64 now_ms(void) {
  return sceKernelGetProcessTimeWide() / 1000;
}

/* Until the log is ready (START_DELAY_US: no file writes before), lines
 * wait in memory. */
static int g_log_ready;
static char g_pending[1024];
static int g_pending_len;

static void log_line(const char *fmt, ...) {
  if (g_log_bytes >= LOG_MAX)
    return;
  static char buf[320];
  unsigned ms = (unsigned)now_ms();
  int n = sceClibSnprintf(buf, sizeof(buf), "[%7u.%03u] ", ms / 1000, ms % 1000);
  if (n < 0)
    return;
  va_list ap;
  va_start(ap, fmt);
  int m = sceClibVsnprintf(buf + n, sizeof(buf) - n - 1, fmt, ap);
  va_end(ap);
  if (m < 0)
    return;
  n += m;
  if (n > (int)sizeof(buf) - 2)
    n = sizeof(buf) - 2;
  buf[n++] = '\n';
  if (!g_log_ready) {
    if (g_pending_len + n <= (int)sizeof(g_pending)) {
      sceClibMemcpy(g_pending + g_pending_len, buf, n);
      g_pending_len += n;
    }
    return;
  }
  SceUID fd = sceIoOpen(LOG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  if (fd < 0)
    return;
  sceIoWrite(fd, buf, n);
  sceIoClose(fd);
  g_log_bytes += n;
}

static int stat_file(const char *path, SceIoStat *st) {
  return sceIoGetstat(path, st) >= 0;
}

static int exists(const char *path) {
  SceIoStat st;
  return stat_file(path, &st);
}

/* Reads a small text file into buf (NUL-terminated); returns the length or -1. */
static int read_text(const char *path, char *buf, int cap) {
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return -1;
  int n = sceIoRead(fd, buf, cap - 1);
  sceIoClose(fd);
  if (n < 0)
    return -1;
  buf[n] = 0;
  return n;
}

static int is_system(const char *name) {
  return sceClibStrncmp(name, "NPXS", 4) == 0;
}

/* A title ID: 9 characters A-Z or 0-9. */
static int parse_tid(const char *s, int len, Tid *out) {
  if (len != 9)
    return 0;
  for (int i = 0; i < 9; i++) {
    char c = s[i];
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
      return 0;
    out->id[i] = c;
  }
  out->id[9] = 0;
  return 1;
}

static int tid_eq(const Tid *t, const char *name) {
  return t->id[0] && sceClibStrncmp(t->id, name, 9) == 0 && (name[9] == 0);
}

static int tid_in(const Tid *list, int n, const char *name) {
  for (int i = 0; i < n; i++)
    if (tid_eq(&list[i], name))
      return 1;
  return 0;
}

/* Splits "A,B C" into title IDs; returns how many were valid. */
static int parse_tid_list(const char *s, int len, Tid *list, int max) {
  int n = 0, i = 0;
  while (i < len && n < max) {
    while (i < len && (s[i] == ',' || s[i] == ' ' || s[i] == '\t'))
      i++;
    int start = i;
    while (i < len && s[i] != ',' && s[i] != ' ' && s[i] != '\t')
      i++;
    if (i > start && parse_tid(s + start, i - start, &list[n]))
      n++;
  }
  return n;
}

static unsigned parse_uint(const char *s, int len, unsigned def) {
  unsigned v = 0;
  int digits = 0;
  for (int i = 0; i < len && s[i] >= '0' && s[i] <= '9'; i++, digits++)
    v = v * 10 + (unsigned)(s[i] - '0');
  return digits ? v : def;
}

static unsigned parse_button(const char *s, int len) {
  static const struct { const char *name; unsigned mask; } names[] = {
    {"UP", SCE_CTRL_UP}, {"DOWN", SCE_CTRL_DOWN}, {"LEFT", SCE_CTRL_LEFT},
    {"RIGHT", SCE_CTRL_RIGHT}, {"L", SCE_CTRL_LTRIGGER}, {"R", SCE_CTRL_RTRIGGER},
    {"SELECT", SCE_CTRL_SELECT}, {"START", SCE_CTRL_START},
    {"TRIANGLE", SCE_CTRL_TRIANGLE}, {"CIRCLE", SCE_CTRL_CIRCLE},
    {"CROSS", SCE_CTRL_CROSS}, {"SQUARE", SCE_CTRL_SQUARE}, {"NONE", 0},
  };
  for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    if ((int)sceClibStrnlen(names[i].name, 16) == len &&
        sceClibStrncasecmp(s, names[i].name, len) == 0)
      return names[i].mask;
  return SCE_CTRL_UP;
}

/* Calls fn(key, keylen, value, valuelen) for each "key=value" line; '#'
 * starts a comment; spaces around key and value are ignored. */
typedef void (*kv_fn)(const char *k, int kl, const char *v, int vl);
static void parse_kv(const char *buf, int len, kv_fn fn) {
  int i = 0;
  while (i < len) {
    int start = i;
    while (i < len && buf[i] != '\n')
      i++;
    int end = i;
    i++;
    for (int j = start; j < end; j++)
      if (buf[j] == '#') {
        end = j;
        break;
      }
    while (start < end && (buf[start] == ' ' || buf[start] == '\t'))
      start++;
    while (end > start && (buf[end - 1] == ' ' || buf[end - 1] == '\t' || buf[end - 1] == '\r'))
      end--;
    int eq = -1;
    for (int j = start; j < end; j++)
      if (buf[j] == '=') {
        eq = j;
        break;
      }
    if (eq <= start)
      continue;
    int kend = eq;
    while (kend > start && (buf[kend - 1] == ' ' || buf[kend - 1] == '\t'))
      kend--;
    int vstart = eq + 1;
    while (vstart < end && (buf[vstart] == ' ' || buf[vstart] == '\t'))
      vstart++;
    fn(buf + start, kend - start, buf + vstart, end - vstart);
  }
}

static int key_is(const char *k, int kl, const char *name) {
  return (int)sceClibStrnlen(name, 32) == kl && sceClibStrncasecmp(k, name, kl) == 0;
}

/* ---------------------------------------------------------------- config */

static void config_kv(const char *k, int kl, const char *v, int vl) {
  if (key_is(k, kl, "enabled"))
    cfg.enabled = parse_uint(v, vl, 1) != 0;
  else if (key_is(k, kl, "launchers")) /* may repeat: lines add up */
    cfg.nlaunchers += parse_tid_list(v, vl, cfg.launchers + cfg.nlaunchers, MAX_LAUNCHERS - cfg.nlaunchers);
  else if (key_is(k, kl, "autoboot")) {
    if (!parse_tid(v, vl, &cfg.autoboot))
      cfg.autoboot.id[0] = 0;
  } else if (key_is(k, kl, "skip_button"))
    cfg.skip_button = parse_button(v, vl);
  else if (key_is(k, kl, "return_delay_ms"))
    cfg.return_delay_ms = parse_uint(v, vl, cfg.return_delay_ms);
  else if (key_is(k, kl, "skip_lookback_ms"))
    cfg.skip_lookback_ms = parse_uint(v, vl, cfg.skip_lookback_ms);
  else if (key_is(k, kl, "input_cancels"))
    cfg.input_cancels = parse_uint(v, vl, 1) != 0;
  else if (key_is(k, kl, "launch_window_ms"))
    cfg.launch_window_ms = parse_uint(v, vl, cfg.launch_window_ms);
  else if (key_is(k, kl, "hide_livearea"))
    cfg.hide_livearea = parse_uint(v, vl, 1) != 0;
  else if (key_is(k, kl, "ps_menu"))
    cfg.ps_menu = (int)parse_uint(v, vl, 1) == 2 ? 2 : parse_uint(v, vl, 1) != 0;
  else if (key_is(k, kl, "ps_menu_theme")) {
    cfg.ps_menu_theme[0] = 0;
    if (th_name_ok(v, vl))
      th_str(cfg.ps_menu_theme, sizeof(cfg.ps_menu_theme), v, vl);
  } else if (key_is(k, kl, "launcher_themes"))
    cfg.launcher_themes = parse_uint(v, vl, 1) != 0;
  else if (key_is(k, kl, "lockscreen"))
    cfg.lockscreen = ls_parse(v, vl);
}

/* Returns 1 if config.txt was read. Without it the plugin does nothing. */
static int config_load(int verbose) {
  static char buf[4096];
  sceClibMemset(&cfg, 0, sizeof(cfg));
  cfg.enabled = 1;
  cfg.skip_button = SCE_CTRL_UP;
  cfg.return_delay_ms = 1000;
  cfg.input_cancels = 1;
  cfg.skip_lookback_ms = 5000;
  cfg.launch_window_ms = 8000;
  cfg.hide_livearea = 1;
  cfg.ps_menu = 1;
  cfg.launcher_themes = 1;
  int n = read_text(CONFIG, buf, sizeof(buf));
  if (n < 0) {
    cfg.enabled = 0;
    if (verbose)
      log_line("config: %s missing, plugin idle", CONFIG);
    return 0;
  }
  parse_kv(buf, n, config_kv);
  /* sanity limits */
  if (cfg.return_delay_ms > 30000)
    cfg.return_delay_ms = 30000;
  if (cfg.launch_window_ms > 15000)
    cfg.launch_window_ms = 15000;
  if (verbose) {
    log_line("config: enabled=%d launchers=%d autoboot=%s skip=0x%X input_cancels=%d delay=%u lookback=%u window=%u hide=%d menu=%d theme=%s launcher_themes=%d lockscreen=%s",
             cfg.enabled, cfg.nlaunchers, cfg.autoboot.id[0] ? cfg.autoboot.id : "-",
             cfg.skip_button, cfg.input_cancels, cfg.return_delay_ms, cfg.skip_lookback_ms,
             cfg.launch_window_ms, cfg.hide_livearea, cfg.ps_menu, cfg.ps_menu_theme[0] ? cfg.ps_menu_theme : "-",
             cfg.launcher_themes,
             cfg.lockscreen == LS_BOOT ? "boot" : cfg.lockscreen == LS_NEVER ? "never" : "system");
    for (int i = 0; i < cfg.nlaunchers; i++)
      log_line("config: launcher %s", cfg.launchers[i].id);
  }
  return 1;
}

/* ------------------------------------------------------------ app state */

typedef struct {
  char name[16];
  SceUID pid;
  SceInt32 appid;
} Front;

/* The app in front, or name "" if none. On hardware the list held only the
 * app in front (0 or 1 entries); if it ever holds more, the first non-system
 * entry wins, else the first entry. */
static void front_get(Front *f) {
  sceClibMemset(f, 0, sizeof(*f));
  SceInt32 ids[4];
  sceClibMemset(ids, 0, sizeof(ids));
  int n = sceAppMgrGetRunningAppIdListForShell(ids, 4);
  if (n > 4)
    n = 4;
  for (int i = 0; i < n; i++) {
    SceUID pid = sceAppMgrGetProcessIdByAppIdForShell(ids[i]);
    char name[16];
    sceClibMemset(name, 0, sizeof(name));
    if (pid <= 0 || sceAppMgrGetNameById(pid, name) < 0)
      continue;
    name[sizeof(name) - 1] = 0;
    if (!f->name[0] || (is_system(f->name) && !is_system(name))) {
      sceClibMemcpy(f->name, name, sizeof(f->name));
      f->pid = pid;
      f->appid = ids[i];
    }
  }
}

static int front_is_game(const Front *f) {
  return f->name[0] && !is_system(f->name);
}

/* Alive while running or suspended; false once the process is gone. */
static int proc_alive(SceUID pid, const char *name) {
  char n[16];
  sceClibMemset(n, 0, sizeof(n));
  if (pid <= 0 || sceAppMgrGetNameById(pid, n) < 0)
    return 0;
  return sceClibStrncmp(n, name, 9) == 0;
}

/* The process of a running (or suspended) title, or 0. */
static SceUID title_pid(const char *id) {
  SceUID pid = -1;
  return (sceAppMgrGetIdByName(&pid, id) >= 0 && pid > 0) ? pid : 0;
}

static int title_running(const char *id) {
  return title_pid(id) != 0;
}

/* Buttons and the front touch panel since the last call. Up to IN_BUFS
 * buffered samples are read, so a short tap between two polls is still seen. */
typedef struct {
  unsigned held;     /* every button down in any new sample */
  unsigned pressed;  /* buttons that went down (not held from before) */
  int touched;       /* a finger went down on the front panel */
} Input;

#define IN_BUFS 16
static SceCtrlData in_cbuf[IN_BUFS];
static SceTouchData in_tbuf[IN_BUFS];
static struct {
  int primed;
  unsigned prev_btn;
  int prev_touch;
  SceUInt64 ts_c, ts_t;
  int touch_err_logged;
} in;

#define IN_USER_BUTTONS 0x0001FFFFu /* SCE_CTRL_SELECT .. SCE_CTRL_PSBUTTON */
static void input_read(Input *o) {
  sceClibMemset(o, 0, sizeof(*o));
  int n = sceCtrlPeekBufferPositive(0, in_cbuf, IN_BUFS);
  if (n > 0) {
    int rev = n > 1 && in_cbuf[0].timeStamp > in_cbuf[n - 1].timeStamp;
    for (int k = 0; k < n; k++) {
      const SceCtrlData *d = &in_cbuf[rev ? n - 1 - k : k];
      if (in.primed && d->timeStamp <= in.ts_c)
        continue;
      o->held |= d->buttons;
      if (in.primed) /* the buttons and PS only: not the volume keys, headphones and the like
                      * (1.1.0-dev19: volume up during a launch counted as staying on LiveArea) */
        o->pressed |= d->buttons & ~in.prev_btn & IN_USER_BUTTONS;
      in.prev_btn = d->buttons;
      in.ts_c = d->timeStamp;
    }
  }
  n = sceTouchPeek(SCE_TOUCH_PORT_FRONT, in_tbuf, IN_BUFS);
  if (n < 0 && !in.touch_err_logged) {
    in.touch_err_logged = 1;
    log_line("input: front touch not readable: 0x%08X", (unsigned)n);
  }
  if (n > 0) {
    int rev = n > 1 && in_tbuf[0].timeStamp > in_tbuf[n - 1].timeStamp;
    for (int k = 0; k < n; k++) {
      const SceTouchData *d = &in_tbuf[rev ? n - 1 - k : k];
      if (in.primed && d->timeStamp <= in.ts_t)
        continue;
      int down = d->reportNum > 0;
      if (in.primed && down && !in.prev_touch)
        o->touched = 1;
      in.prev_touch = down;
      in.ts_t = d->timeStamp;
    }
  }
  in.primed = 1;
}

/* Asks the system to open a title: ONE request, repeated (every 100 ms, at
 * most OPEN_TRIES times) only while the call returns an error, as AutoBoot
 * does. Never a second request once one was accepted: in 1.1.0 a second
 * request with other flags while the first app was still opening is the
 * suspected cause of a frozen LiveArea and a shutdown. Repeats also stop if
 * another game comes to the front or `closed` (the title that just closed,
 * "" if none) runs again. Afterwards it only watches, for the log. */
static void open_title(const char *id, int flags, const char *closed, const char *why) {
  char uri[40];
  sceClibSnprintf(uri, sizeof(uri), "psgm:play?titleid=%s", id);
  for (int attempt = 1; attempt <= OPEN_TRIES && g_run; attempt++) {
    if (attempt > 1) {
      Front f;
      front_get(&f);
      if (front_is_game(&f) && sceClibStrncmp(f.name, id, 9) != 0) {
        log_line("%s: %s is in front, not asking again", why, f.name);
        return;
      }
      if (closed[0] && title_running(closed)) {
        log_line("%s: %s is running again, not asking again", why, closed);
        return;
      }
    }
    int r = sceAppMgrLaunchAppByUri(flags, uri);
    if (r == 0) {
      log_line("%s: open %s requested (flags 0x%X, try %d)", why, id, flags, attempt);
      for (unsigned t = 0; t < LAUNCH_VERIFY_MS && g_run; t += 250) {
        sceKernelDelayThread(250 * 1000);
        if (title_running(id)) {
          log_line("%s: %s is running", why, id);
          return;
        }
      }
      log_line("%s: %s not seen running after %u ms (no second request)", why, id, LAUNCH_VERIFY_MS);
      return;
    }
    if (attempt == 1 || attempt % 10 == 0)
      log_line("%s: open %s, try %d: 0x%08X", why, id, attempt, (unsigned)r);
    sceKernelDelayThread(OPEN_RETRY_US);
  }
  log_line("%s: %s could not be opened; giving up", why, id);
}

/* --------------------------------------------------------------- autoboot */

/* 1 if one line of a tai config is an active entry naming another plugin
 * that opens an app at console start. */
static int line_names_autoboot(const char *line, int len) {
  static const char *const names[] = {"autoboot", "pocketshelf_boot", "auto-launcher",
                                      "autolauncher", "vdreturn"};
  int start = 0;
  while (start < len && (line[start] == ' ' || line[start] == '\t'))
    start++;
  if (start >= len || line[start] == '#' || line[start] == '*')
    return 0;
  for (unsigned k = 0; k < sizeof(names) / sizeof(names[0]); k++) {
    int kl = (int)sceClibStrnlen(names[k], 32);
    for (int j = start; j + kl <= len; j++)
      if (sceClibStrncasecmp(line + j, names[k], kl) == 0)
        return 1;
  }
  return 0;
}

/* 1 if the tai config taiHEN uses (ux0:tai first, then ur0:tai) lists another
 * autoboot plugin. Read in 1 KB chunks to keep SceShell memory small. */
static int other_autoboot_plugin(void) {
  static char chunk[1024], line[256];
  static const char *const paths[] = {"ux0:tai/config.txt", "ur0:tai/config.txt"};
  for (unsigned p = 0; p < 2; p++) {
    SceUID fd = sceIoOpen(paths[p], SCE_O_RDONLY, 0);
    if (fd < 0)
      continue;
    int found = 0, ll = 0, n;
    while (!found && (n = sceIoRead(fd, chunk, sizeof(chunk))) > 0) {
      for (int i = 0; i < n && !found; i++) {
        if (chunk[i] == '\n') {
          found = line_names_autoboot(line, ll);
          ll = 0;
        } else if (ll < (int)sizeof(line)) {
          line[ll++] = chunk[i];
        }
      }
    }
    if (!found && ll)
      found = line_names_autoboot(line, ll);
    sceIoClose(fd);
    if (found)
      log_line("autoboot: %s lists another autoboot plugin", paths[p]);
    return found; /* taiHEN uses the first config it finds */
  }
  return 0;
}

static struct {
  int done;
  SceUInt64 t0;       /* when the worker started */
  unsigned held;      /* buttons seen held since AB_FROM_MS */
  int prepared;       /* config.txt and the tai config were read */
  int conflict;       /* another autoboot plugin is listed */
} ab;

/* Called every poll from AB_FROM_MS until it has decided. File access here
 * is read-only: it may run before the log is ready. */
/* Quiet boot (1.2.0, kernel interface 1.9): when this start will open a
 * title, LiveArea's sound and theme music are muted from module_start (the
 * hiss at ~12 s), and the screen goes black at the open request until the
 * title draws (its LiveArea page and launch sound at ~16 s). The health
 * warning shows before this plugin loads and is not touched. */
#define HIDE_MODULE "RtlHideLiveArea"
static struct {
  int ver;   /* the kernel plugin's interface, from module_start; 0: none */
  int muted; /* rtlHideMute is on */
} boot;

static void boot_quiet_start(void) {
  if (!cfg.enabled || !cfg.autoboot.id[0] || !cfg.hide_livearea || !RTL_AUTOBOOT)
    return;
  int buf[2] = {0, 0};
  if (_vshKernelSearchModuleByName(HIDE_MODULE, buf) < 0)
    return;
  int r = rtlHideInit();
  boot.ver = r > 0 ? r : 0;
  if (boot.ver >= RTL_HIDE_MUTE_VER && rtlHideMute(RTL_MUTE_MAX_MS) >= 0)
    boot.muted = 1;
}

/* not opening a title at boot: LiveArea's sound back now */
static void boot_quiet_end(void) {
  if (boot.muted) {
    rtlHideMute(0);
    boot.muted = 0;
    log_line("autoboot: LiveArea sound back");
  }
}

static void autoboot_poll(SceUInt64 now, const Front *f, unsigned buttons) {
  if (ab.done)
    return;
  ab.held |= buttons;
  /* The reads happen while waiting, so the request goes out in the same poll
   * NPXS10079 is seen (1.2.0 read them then: 0.48 s later). */
  if (!ab.prepared) {
    ab.prepared = 1;
    config_load(0);
    if (cfg.enabled && cfg.autoboot.id[0] && RTL_AUTOBOOT)
      ab.conflict = other_autoboot_plugin();
  }
  if (sceClibStrncmp(f->name, "NPXS10079", 10) != 0) {
    if (now - ab.t0 >= AB_GIVE_UP_MS) {
      ab.done = 1;
      boot_quiet_end();
      if (cfg.enabled && cfg.autoboot.id[0])
        log_line("autoboot: NPXS10079 not seen within %u s, not opening %s",
                 AB_GIVE_UP_MS / 1000, cfg.autoboot.id);
    }
    return;
  }
  ab.done = 1;
  if (!cfg.enabled || !cfg.autoboot.id[0] || !RTL_AUTOBOOT ||
      (cfg.skip_button && (ab.held & cfg.skip_button)) || ab.conflict)
    boot_quiet_end();
  if (!cfg.enabled || !cfg.autoboot.id[0])
    return;
  log_line("autoboot: NPXS10079 seen %u ms after start", (unsigned)(now - ab.t0));
  if (!RTL_AUTOBOOT) {
    log_line("autoboot: disabled in this build, not opening %s", cfg.autoboot.id);
    return;
  }
  if (cfg.skip_button && (ab.held & cfg.skip_button)) {
    log_line("autoboot: skip button held, not opening %s", cfg.autoboot.id);
    return;
  }
  if (ab.conflict) {
    log_line("autoboot: another autoboot plugin is installed, not opening %s", cfg.autoboot.id);
    return;
  }
  if (boot.muted)
    log_line("autoboot: LiveArea sound muted since start (interface %d.%d)", boot.ver >> 8, boot.ver & 0xFF);
  /* black until the title draws: its LiveArea page and launch sound */
  if (boot.ver && cfg.hide_livearea) {
    int r = rtlHideShow(RTL_HIDE_MAX_MS, 0);
    if (r < 0)
      log_line("autoboot: hide refused 0x%08X", (unsigned)r);
    else
      log_line("autoboot: hiding LiveArea until %s draws", cfg.autoboot.id);
    boot.muted = 0; /* the hide takes over the mute */
  }
  /* 0xFFFFF: AutoBoot's and Pocket Shelf's flags at boot */
  open_title(cfg.autoboot.id, 0xFFFFF, "", "autoboot");
}

/* ----------------------------------------------------------------- main */

enum { IDLE, ARMED, GONE };
static const char *const state_names[] = {"idle", "armed", "gone"};

static struct {
  int state;
  Tid ret_to;           /* the launcher to open again */
  SceUInt64 t_state;    /* when the current state began */
  Tid trk;              /* the tracked title and process */
  SceUID trk_pid;
  SceInt32 trk_appid;   /* its app id, seen while in front (for quitting it) */
  int trk_in_front;     /* it was in front at the last poll it was alive */
  int stay;             /* LiveArea was chosen in the PS menu: no return */
  int stay_left;        /* after that choice, the game was observed off screen */
  SceUInt64 t_left;     /* when it last left the front */
  int gone_in_front;    /* died in front or just after leaving it: the same
                           title starting again is a restart */
  int died_in_front;    /* died while in front: a different title may follow
                           as the next step of the launch */
  unsigned wait_ms;     /* this close's wait before opening the launcher */
  SceUInt64 t_skip;     /* last time the skip button was seen on LiveArea */
  Front prev;           /* previous poll's front app */
  Tid cand;             /* launcher that just exited while in front */
  int cand_req;         /* 1.11 kernel: it asked to launch an app before exiting */
  SceUInt64 t_cand;
} st;

static SceUInt64 g_now; /* the current poll's time: every state uses it */

/* ms from `since` to the current poll; 0 if `since` is later. (1.0 bug: a
 * state set later in the same poll made this underflow, so the return fired
 * without waiting return_delay_ms.) */
static SceUInt64 elapsed(SceUInt64 since) {
  return g_now > since ? g_now - since : 0;
}

static void set_state(int s, const char *why) {
  if (st.state != s)
    log_line("%s -> %s: %s", state_names[st.state], state_names[s], why);
  st.state = s;
  st.t_state = g_now;
}

/* ------------------------------------------------------- hide LiveArea */

/* The optional kernel plugin, linked weakly so this plugin still loads
 * without it. A weak import that was never resolved must NOT be called: on
 * hardware that ran garbage and shut the Vita down (1.1.0-dev1, 2026-12-10).
 * So no rtlHide* call is made unless the kernel module is found loaded;
 * every call goes through the hide.ver check below. */
static struct {
  int ver;            /* its version (> 0) if installed and ready */
  int active;         /* asked to hide and not seen ending yet */
  SceUInt64 t_on;
  SceUID w_pid;       /* process the kernel plugin watches (1.1+), 0 = none */
  unsigned w_ms;
  int created_seen;   /* 1.2+: a new process followed the launcher's exit */
  SceUID m_pid;       /* 1.5+: the game the PS menu is armed for, 0 = none */
  int m_showing;
  SceUID m_art;       /* 1.6+: the game whose art the menu has (1.3.0: its process, a theme is read at each start) */
  int m_art_style;    /* 1.2.0: and in which style (1 minimal; 1.3.0: + 2 with launchers' themes) */
  char m_art_theme[32]; /* 1.3.0: and the theme asked for */
  int m_old_said;     /* 1.3.0: logged that the kernel plugin is too old for art */
  int m_off;          /* 1.11: told the kernel the menu is off (its screens go back) */
} hide;

#define HIDE_UNTIL_OPEN_MS 2000 /* after the wait, until the open request */
#define HIDE_LAUNCH_GIVEUP_MS 6000 /* a launcher exited but no game came (AC III took 5 s) */
/* 1.2+: no new process at all this long after a launcher exited: it quit */
#define HIDE_NO_PROCESS_MS 3000 /* GoldenEye's process came 1.3 s after */
/* 1.11 kernel: a launch request or a new process proves a launch: the game
 * may take as long as it needs to appear (AC III Liberation: 8.7 s), up to
 * this. A launcher seen asking once this boot that exits without asking
 * has quit: LiveArea at once. Launchers that never ask keep the times above. */
#define LAUNCH_SURE_MAX_MS 60000
#define MAX_REQUESTERS 8
static Tid requesters[MAX_REQUESTERS];
static int nrequesters;

static void requester_note(const Tid *t) {
  if (tid_in(requesters, nrequesters, t->id) || nrequesters >= MAX_REQUESTERS)
    return;
  requesters[nrequesters++] = *t;
}


static void hide_init(void) {
  hide.ver = 0;
  int buf[2] = {0, 0};
  SceUID mod = _vshKernelSearchModuleByName(HIDE_MODULE, buf);
  if (mod < 0) {
    log_line("hide-livearea: not installed (0x%08X)", (unsigned)mod);
    return;
  }
  int r = rtlHideInit();
  hide.ver = r > 0 ? r : 0;
  if (hide.ver)
    log_line("hide-livearea: loaded (interface %d.%d)", hide.ver >> 8, hide.ver & 0xFF);
  else
    log_line("hide-livearea: not installed (0x%08X)", (unsigned)r);
}

static void hide_show(unsigned ms, SceUID closed_pid, const char *why) {
  if (!hide.ver || !cfg.hide_livearea)
    return;
  int r = rtlHideShow(ms, closed_pid);
  if (r < 0) {
    log_line("hide-livearea: %s: refused 0x%08X", why, (unsigned)r);
    return;
  }
  if (!hide.active)
    hide.t_on = g_now;
  hide.active = 1;
  log_line("hide-livearea: hiding (%s, up to %u ms)", why, ms);
}

/* 1.1+: ask the kernel plugin to hide the instant `pid` ends (0 = none). */
static void hide_watch(SceUID pid, unsigned ms) {
  if (hide.ver < RTL_HIDE_WATCH_VER || (!cfg.hide_livearea && pid))
    return;
  if (pid == hide.w_pid && (!pid || ms == hide.w_ms))
    return;
  int r = rtlHideWatch(pid, ms);
  hide.w_pid = r < 0 ? 0 : pid;
  hide.w_ms = ms;
  if (r < 0)
    log_line("hide-livearea: watch 0x%X refused 0x%08X", (unsigned)pid, (unsigned)r);
}

/* LiveArea's own close requests (hooked in SceShell, our process). When you
 * peel a game closed, LiveArea starts sliding to the next page before the
 * process is killed, so the kernel's kill event is too late to cover it.
 * Hiding at the request is earlier. Which function LiveArea uses isn't
 * documented, so all five are hooked; the log names the one that fired.
 * Hooks run on LiveArea's thread: they only call rtlHideShow and note what
 * they saw; the worker logs it. */
enum { CLOSE_BY_PID, CLOSE_BY_APPID_SHELL, CLOSE_BY_APPID, CLOSE_OTHER, CLOSE_BY_NAME, CLOSE_N };
static const char *const close_fn[CLOSE_N] = {
  "DestroyOtherAppByPidForShell", "DestroyOtherAppByAppIdForShell", "DestroyAppByAppId",
  "DestroyOtherApp", "DestroyAppByName"};
static volatile SceUID close_target; /* the tracked game while it's watched, else 0 */
static volatile unsigned close_ms;
static volatile int close_seen, close_arg, close_pid, close_hid;

static void on_close_request(int kind, int arg) {
  SceUID pid = kind == CLOSE_BY_PID ? arg
             : (kind == CLOSE_BY_APPID_SHELL || kind == CLOSE_BY_APPID) ? sceAppMgrGetProcessIdByAppIdForShell(arg)
             : 0;
  SceUID t = close_target;
  if (t && (pid == t || kind == CLOSE_OTHER) && hide.ver && cfg.hide_livearea && rtlHideShow(close_ms, t) >= 0)
    close_hid = 1;
  close_arg = kind == CLOSE_BY_NAME ? 0 : arg;
  close_pid = pid;
  close_seen = kind + 1;
}

#ifndef RTL_HOST_TEST
#include "menu_art.c"
#else
static int menu_art_style_drawn = -1; /* the host test: what was asked for */
static char menu_art_theme[32], menu_art_launcher[10];
static void menu_art(const char *id, int style, const char *theme, const char *launcher) {
  (void)id;
  menu_art_style_drawn = style;
  sceClibMemcpy(menu_art_theme, theme, sizeof(menu_art_theme));
  th_str(menu_art_launcher, sizeof(menu_art_launcher), launcher, (int)sceClibStrnlen(launcher, 9));
  rtlMenuLayer(RTL_MENU_LAYER_BUILTIN, 0, 0, NULL);
}
#endif

/* 1.1.0 (kernel 0x010E): SceShell's own PS-button lock, the one video apps
 * use (sceShellUtilLock, type 0x800: no stop sign), held while the tracked
 * game is in front. SceShell then ignores a short PS press and the kernel
 * opens the menu straight on the game's frame; holding PS is still the quick
 * menu (a lock of its own). Let go when the game leaves the front, and for
 * Go to LiveArea until the game has left the front once. */
#define PSL_TYPE 0x800
static struct {
  int (*lock)(int), (*unlock)(int);
  int ready, locked, la_hold, fails;
  SceUID pid, fail_pid;
  /* from SceShell's own thread (the event handler): counted there, logged by
   * the worker, so two lines are never written at once */
  volatile int presses, odd, odd_mode, odd_type, odd_result;
  int presses_logged, odd_logged;
} psl;

#ifndef RTL_HOST_TEST
static void psl_event(int result, int mode, int type, void *ud) {
  (void)ud;
  if (mode == 21) { /* a PS press while locked */
    psl.presses++;
  } else if (mode != 1 && mode != 2) { /* 1, 2: our own lock and unlock, logged already */
    psl.odd_mode = mode;
    psl.odd_type = type;
    psl.odd_result = result;
    psl.odd++;
  }
}

static void psl_init(void) {
  uintptr_t fi = 0, fl = 0, fu = 0, fr = 0;
  const unsigned lib = 0xD2B1C8AE; /* SceShellSvc: SceShellUtil */
  int r = taiGetModuleExportFunc("SceShellSvc", lib, 0xA9537233, &fl);
  taiGetModuleExportFunc("SceShellSvc", lib, 0x21A6CF54, &fu);
  taiGetModuleExportFunc("SceShellSvc", lib, 0xE8AD11EC, &fi);
  taiGetModuleExportFunc("SceShellSvc", lib, 0x7B5EDFE7, &fr);
  if (r < 0 || !fl || !fu) {
    log_line("PS lock: not available (0x%08X): PS shows LiveArea first", (unsigned)r);
    return;
  }
  psl.lock = (int (*)(int))fl;
  psl.unlock = (int (*)(int))fu;
  int ri = fi ? ((int (*)(int))fi)(0) : -1; /* 0x80101802 on hardware: SceShell's are set up already */
  int rr = fr ? ((int (*)(void *, void *))fr)((void *)psl_event, NULL) : -1;
  psl.ready = 1;
  log_line("PS lock: ready (init 0x%08X, events 0x%08X)", (unsigned)ri, (unsigned)rr);
}
#endif

static void psl_release(const char *why) {
  if (!psl.locked)
    return;
  int r = psl.unlock ? psl.unlock(PSL_TYPE) : -1;
  rtlMenuPsLock(0);
  psl.locked = 0;
  log_line("PS lock: off (%s) -> 0x%08X", why, (unsigned)r);
}

static void psl_step(const Front *f) {
  if (!psl.ready || hide.ver < RTL_MENU_PSLOCK_VER)
    return;
  int pr = psl.presses, od = psl.odd;
  if (pr != psl.presses_logged) {
    log_line("PS lock: PS pressed%s", pr - psl.presses_logged > 1 ? " (more than once)" : "");
    psl.presses_logged = pr;
  }
  if (od != psl.odd_logged) {
    log_line("PS lock: event mode %d type 0x%X result 0x%08X", psl.odd_mode, psl.odd_type, (unsigned)psl.odd_result);
    psl.odd_logged = od;
  }
  int in_front = st.state == ARMED && st.trk_pid && f->pid == st.trk_pid;
  if (psl.la_hold && !in_front)
    psl.la_hold = 0; /* left the front once: the next time in, locked again */
  int want = cfg.enabled && cfg.ps_menu && in_front && !psl.la_hold;
  if (st.trk_pid != psl.fail_pid) {
    psl.fail_pid = st.trk_pid;
    psl.fails = 0;
  }
  if (want && (!psl.locked || psl.pid != st.trk_pid)) {
    if (psl.fails >= 3)
      return; /* refused 3 times for this game: PS shows LiveArea first */
    int r = psl.lock(PSL_TYPE);
    if (r < 0) {
      log_line("PS lock: refused 0x%08X", (unsigned)r);
      psl.fails++;
      return;
    }
    psl.locked = 1;
    psl.pid = st.trk_pid;
    rtlMenuPsLock(1);
    log_line("PS lock: on for %s", st.trk.id);
  } else if (!want && psl.locked) {
    psl_release(!in_front ? "game not in front" : psl.la_hold ? "Go to LiveArea" : "menu off");
  }
}

/* 1.5+: the PS menu (hide-livearea/menu.c). Armed while a game the launcher
 * started is tracked: a short PS press in it shows our menu instead of
 * LiveArea. The kernel plugin shows it and reads the keys; this carries out
 * the choice. Quit closes the game the way LiveArea does (by app id), so the
 * usual return follows; the kernel has already turned the black screen on. */
static void menu_step(void) {
  if (hide.ver < RTL_MENU_VER)
    return;
  SceUID want = st.state == ARMED && cfg.ps_menu ? st.trk_pid : 0;
  /* 1.11: menu off in the config: told once (1.11-dev18 kernels gave back
   * screens held from boot; later ones hold none outside the menu) */
  if (!cfg.ps_menu && !hide.m_off) {
    rtlMenuArm(RTL_MENU_OFF);
    hide.m_off = 1;
    hide.m_pid = 0;
    log_line("PS menu: off");
  } else if (cfg.ps_menu) {
    hide.m_off = 0;
  }
  int style = (cfg.ps_menu == 2) + 2 * cfg.launcher_themes;
  if (want && hide.ver >= RTL_MENU_THEME_VER) {
    if (hide.m_art != want || hide.m_art_style != style ||
        sceClibStrncmp(hide.m_art_theme, cfg.ps_menu_theme, sizeof(hide.m_art_theme)) != 0) {
      /* once each time a game starts (or the settings change) */
      menu_art(st.trk.id, style & 1, cfg.ps_menu_theme, cfg.launcher_themes ? st.ret_to.id : "");
      hide.m_art = want;
      hide.m_art_style = style;
      sceClibMemcpy(hide.m_art_theme, cfg.ps_menu_theme, sizeof(hide.m_art_theme));
    }
  } else if (want && !hide.m_old_said) {
    hide.m_old_said = 1;
    log_line("PS menu: the kernel plugin is older than this one: its plain English menu (update it in the app)");
  }
  if (want != hide.m_pid) {
    int r = rtlMenuArm(want);
    hide.m_pid = want;
    if (r < 0 && want)
      log_line("PS menu: refused 0x%08X", (unsigned)r);
  }
  int c = rtlMenuPoll();
  if (c < 0)
    return;
  /* 1.11: a press the kernel gave to LiveArea for want of memory (it takes
   * the menu's memory only at a press); older kernels answer -1 */
  static int nomem_seen = -1;
  int nomem = hide.ver >= RTL_MENU_INFO_VER ? rtlMenuInfo(10) : -1;
  if (nomem >= 0 && nomem_seen >= 0 && nomem != nomem_seen)
  {
    int ew = rtlMenuInfo(12), es = rtlMenuInfo(13), k = rtlMenuInfo(14);
    if (ew < 0 && k > 0) /* the screen was had, the working memory not */
      log_line("PS menu: no memory at the press, LiveArea instead (working memory refused 0x%08X)", (unsigned)ew);
    else
      log_line("PS menu: no memory at the press, LiveArea instead (no screen at any size: 0x%08X)",
               (unsigned)es);
  }
  nomem_seen = nomem;
  /* 1.11: the menu's screen, held from a press until it has closed */
  static int held_seen;
  static SceUInt64 held_t;
  int held = hide.ver >= RTL_MENU_INFO_VER ? rtlMenuInfo(15) : 0;
  if (held == 1 && held_seen != 1)
    held_t = sceKernelGetProcessTimeWide();
  else if (held == 0 && held_seen == 1) {
    int fe = rtlMenuInfo(16); /* the display refused the half-size screen */
    log_line("PS menu: screen memory given back (held %u ms)%s", (unsigned)((sceKernelGetProcessTimeWide() - held_t) / 1000),
             fe < 0 ? ", the display refused the half-size screen" : "");
    if (fe < 0)
      log_line("PS menu: half-size screen refused by the display: 0x%08X", (unsigned)fe);
  }
  if (held >= 0)
    held_seen = held;
  int an = hide.ver >= RTL_MENU_PSLOCK_VER ? rtlMenuInfo(17) : 0; /* Adrenaline's LiveArea requests held for the menu */
  static int an_seen;
  if (an > an_seen) {
    static const char *const how[] = {"?", "let through (Go to LiveArea)", "dropped", "let through (no menu came)",
                                      "dropped (the game is going)"};
    int w = rtlMenuInfo(18);
    log_line("PS menu: Adrenaline's LiveArea request held, then %s", how[w >= 1 && w <= 4 ? w : 0]);
    an_seen = an;
  }
  int nf = hide.ver >= RTL_MENU_THEME_VER ? rtlMenuInfo(29) : 0; /* presses that got LiveArea: no frame to draw on */
  static int nf_seen;
  if (nf > nf_seen) {
    static const char *const why[] = {"?", "the last frame isn't the game's", "the game's last frame is too old",
                                      "the game couldn't be paused", "a frame the menu can't draw on", "no memory",
                                      "the frame shown isn't the game's", "the game's picture couldn't be put back later",
                                      "our own screen wasn't shown"};
    int w = rtlMenuInfo(30), z = rtlMenuInfo(32);
    log_line("PS menu: couldn't open, LiveArea instead: %s (frame %d x %d, pitch %d, format 0x%08X, %d ms old, answer 0x%08X)",
             why[w >= 1 && w <= 8 ? w : 0], z & 0xFFFF, z >> 16 & 0xFFFF, rtlMenuInfo(33), (unsigned)rtlMenuInfo(31),
             rtlMenuInfo(34) / 1000, (unsigned)rtlMenuInfo(35));
    nf_seen = nf;
  }
  int fs = hide.ver >= RTL_MENU_THEME_VER ? rtlMenuInfo(36) : 0; /* menus opened on a frame the display was asked for */
  static int fs_seen;
  if (fs > fs_seen) {
    log_line("PS menu: opened on the frame shown (%s one last seen, %d ms old)", rtlMenuInfo(37) ? "the" : "not the",
             rtlMenuInfo(38) / 1000);
    fs_seen = fs;
  }
  int on = hide.ver >= RTL_MENU_THEME_VER ? rtlMenuInfo(39) : 0, ob = on > 0 ? rtlMenuInfo(42) : 0; /* menus on our own screen */
  static int on_seen, ob_seen;
  if (on > on_seen) {
    int z = rtlMenuInfo(40);
    int o = rtlMenuInfo(44), m = rtlMenuInfo(45);
    log_line("PS menu: opened on its own screen (%d x %d, %s memory, try %d; the game's picture %d x %d, pitch %d, "
             "format 0x%08X%s, handed over %d ms before)",
             o & 0xFFFF, o >> 16 & 0xFFFF, (m & 0xFF) == 1 ? "video" : (m & 0xFF) == 2 ? "main" : "kernel", m >> 8 & 0xFF,
             z & 0xFFFF, z >> 16 & 0xFFFF, rtlMenuInfo(46), (unsigned)rtlMenuInfo(47),
             m >> 16 & 1 ? ", not readable: black" : "", rtlMenuInfo(41) / 1000);
    on_seen = on;
  }
  if (ob > ob_seen) {
    log_line("PS menu: the game's picture put back -> 0x%08X", (unsigned)rtlMenuInfo(43));
    ob_seen = ob;
  }
  int sn = hide.ver >= RTL_MENU_THEME_VER ? rtlMenuInfo(19) : 0; /* menus with a sharp background asked for */
  static int sn_seen;
  if (sn > sn_seen) {
    static const char *const how[] = {"not drawn", "drawn", "no memory, blurred instead", "not readable, blurred instead"};
    int r = rtlMenuInfo(20);
    int m = rtlMenuInfo(24);
    log_line("PS menu: sharp background: %s (%d KB kept, drawn in %d ms, reading %d, on screen in %d parts %d; memory %d+%d of 17)",
             how[r & 3], r >> 4 & 0xFFF, rtlMenuInfo(21) / 1000, rtlMenuInfo(23) / 1000, r >> 16, rtlMenuInfo(22) / 1000, m & 0xFF,
             m >> 8);
    sn_seen = sn;
  }
  int sl = hide.ver >= RTL_MENU_THEME_VER ? rtlMenuInfo(26) : 0;
  static int sl_seen;
  if (sl > sl_seen) {
    log_line("PS menu: closed, the game carries on (the Vita took it out of the front: going to sleep)");
    sl_seen = sl;
  }
  int sa = hide.ver >= RTL_MENU_THEME_VER ? rtlMenuInfo(27) : 0;
  static int sa_seen;
  if (sa > 0 && sa != sa_seen) {
    log_line("PS menu: the game called the sleep off: asked for it (%d so far, %d didn't sleep: paused again)", sa & 0xFFFF, sa >> 16);
    sa_seen = sa;
  }
  int sm = hide.ver >= RTL_MENU_THEME_VER ? rtlMenuInfo(25) : -1; /* the sticks' mode, once a menu has opened */
  if (sm != -1) {
    static int st_seen; /* 1 the mode logged, 2 a move seen too */
    int l = rtlMenuInfo(9), st = (l & 0xFF) < 64 || (l >> 8 & 0xFF) > 192 ? 2 : 1;
    if (st > st_seen) {
      log_line("PS menu: left stick: mode 0x%08X when opened, read from %d to %d (source %d)", sm, l & 0xFF, l >> 8 & 0xFF, l >> 16);
      st_seen = st;
    }
  }
  int showing = (c & RTL_MENU_SHOWING) != 0;
  if (showing != hide.m_showing) {
    hide.m_showing = showing;
    if (showing) {
      static const char *const bg[] = {"none", "the game's picture", "black (pixel format)", "black (frame size)",
                                        "black (could not read it)", "black (no frame)", "black (no reader)"};
      int b = (c >> 16) & 0xF;
      int kind = hide.ver >= RTL_MENU_INFO_VER ? rtlMenuInfo(14) : 0;
      log_line("PS menu: shown over %s, background: %s (format 0x%02X)%s%s%s%s", st.trk.id, b < 7 ? bg[b] : "?",
               (unsigned)(c >> 20) & 0xFF, kind & 2 ? ", screen in main memory" : "",
               kind & 4 ? ", half size" : kind & 16 ? ", three-quarter size" : "", kind & 8 ? ", moves drawn on screen" : "",
               kind & 64 ? ", working memory apart" : "");
    }
  }
  switch (c & 0xFF) {
  case RTL_MENU_RESUME:
    st.stay = 0;
    st.stay_left = 0;
    log_line("PS menu: resume %s", st.trk.id);
    if (st.state == ARMED)
      open_title(st.trk.id, 0x20000, "", "PS menu");
    break;
  case RTL_MENU_QUIT:
    st.stay = 0; /* Quit always goes back to the launcher */
    st.stay_left = 0;
    if (st.state == ARMED) {
      if (!hide.active)
        hide.t_on = g_now;
      hide.active = 1; /* the kernel plugin turned the black screen on */
      int r = st.trk_appid ? sceAppMgrDestroyAppByAppId(st.trk_appid) : sceAppMgrDestroyAppByName(st.trk.id);
      log_line("PS menu: quit %s (app id 0x%X) -> 0x%08X", st.trk.id, (unsigned)st.trk_appid, (unsigned)r);
    }
    break;
  case RTL_MENU_UNLOCK: /* Go to LiveArea from the PS-lock menu: let go, the kernel then presses PS */
    psl.la_hold = 1;
    psl_release("Go to LiveArea");
    break;
  case RTL_MENU_LIVEAREA:
    /* you chose LiveArea: closing the game from there stays on LiveArea */
    if (st.state == ARMED) {
      st.stay = 1;
      st.stay_left = 0;
    }
    log_line("PS menu: LiveArea (closing %s will stay on LiveArea)", st.trk.id);
    break;
  }
}

/* Worker side: log a close request and take over a hide it started. */
static void close_absorb(void) {
  int k = close_seen;
  if (!k)
    return;
  close_seen = 0;
  log_line("LiveArea close request: %s(0x%X) pid 0x%X%s", close_fn[k - 1], (unsigned)close_arg,
           (unsigned)close_pid, close_hid ? " -> hiding" : "");
  if (close_hid) {
    close_hid = 0;
    if (!hide.active)
      hide.t_on = g_now;
    hide.active = 1;
  }
}

#ifndef RTL_HOST_TEST
static tai_hook_ref_t close_ref[CLOSE_N];
static SceUID close_hook[CLOSE_N] = {-1, -1, -1, -1, -1};
static int h_by_pid(int a, int b, int c, int d) {
  on_close_request(CLOSE_BY_PID, a);
  return TAI_CONTINUE(int, close_ref[CLOSE_BY_PID], a, b, c, d);
}
static int h_by_appid_shell(int a, int b, int c, int d) {
  on_close_request(CLOSE_BY_APPID_SHELL, a);
  return TAI_CONTINUE(int, close_ref[CLOSE_BY_APPID_SHELL], a, b, c, d);
}
static int h_by_appid(int a, int b, int c, int d) {
  on_close_request(CLOSE_BY_APPID, a);
  return TAI_CONTINUE(int, close_ref[CLOSE_BY_APPID], a, b, c, d);
}
static int h_other(int a, int b, int c, int d) {
  on_close_request(CLOSE_OTHER, 0);
  return TAI_CONTINUE(int, close_ref[CLOSE_OTHER], a, b, c, d);
}
static int h_by_name(int a, int b, int c, int d) {
  on_close_request(CLOSE_BY_NAME, 0);
  return TAI_CONTINUE(int, close_ref[CLOSE_BY_NAME], a, b, c, d);
}

#define APPMGR_LIB 0x8AF17416
static void close_hooks_install(void) {
  static const uint32_t nid[CLOSE_N] = {0x5420D23C, 0xDC70C5F7, 0x54368A0B, 0x3EF143BF, 0xEB318002};
  static const void *const fn[CLOSE_N] = {h_by_pid, h_by_appid_shell, h_by_appid, h_other, h_by_name};
  char got[CLOSE_N + 1];
  for (int i = 0; i < CLOSE_N; i++) {
    close_hook[i] = taiHookFunctionImport(&close_ref[i], TAI_MAIN_MODULE, APPMGR_LIB, nid[i], fn[i]);
    got[i] = close_hook[i] >= 0 ? '+' : '-';
  }
  got[CLOSE_N] = 0;
  log_line("close hooks (pid, appid-shell, appid, other, name): %s", got);
}

static void close_hooks_release(void) {
  for (int i = 0; i < CLOSE_N; i++)
    if (close_hook[i] >= 0) {
      taiHookRelease(close_hook[i], close_ref[i]);
      close_hook[i] = -1;
    }
}
#endif


static void hide_stop(const char *why) {
  if (!hide.ver || !hide.active)
    return;
  rtlHideStop();
  hide.active = 0;
  log_line("hide-livearea: shown again after %u ms (%s)", (unsigned)elapsed(hide.t_on), why);
}

/* How the hide ended, if it has: RTL_HIDE_BY_*, else 0. */
static int hide_poll(void) {
  if (!hide.ver || !hide.active)
    return 0;
  int s = rtlHideState();
  if (s < 0 || (s & RTL_HIDE_ON))
    return 0;
  hide.active = 0;
  log_line("hide-livearea: shown again after %u ms (%s)", (unsigned)elapsed(hide.t_on),
           s & RTL_HIDE_BY_APP ? "an app is on screen" : s & RTL_HIDE_BY_PS ? "PS pressed"
           : s & RTL_HIDE_BY_TIME ? "time limit" : "stopped");
  return s ? s : RTL_HIDE_BY_STOP;
}

static void cancel(const char *why) {
  set_state(IDLE, why);
  hide_stop("return cancelled");
}

static void track(const Front *f) {
  sceClibMemcpy(st.trk.id, f->name, 9);
  st.trk.id[9] = 0;
  st.trk_pid = f->pid;
  st.trk_appid = f->appid;
  st.trk_in_front = 1;
  st.stay = 0;
  st.stay_left = 0;
  st.t_left = 0;
  log_line("tracking %s pid=0x%X", st.trk.id, (unsigned)st.trk_pid);
}

/* A new press or touch on LiveArea (no game in front) that counts as the
 * user's own action: logged with what it was. */
static int user_input(const Input *in, int game, const char *when) {
  if (!cfg.input_cancels || game || (!in->pressed && !in->touched))
    return 0;
  log_line("input on LiveArea %s:%s%s press=0x%X", when, in->touched ? " touch" : "",
           in->pressed ? " button" : "", in->pressed);
  return 1;
}

static void step(SceUInt64 t, const Front *f, const Input *in) {
  g_now = t;
  int game = front_is_game(f);

  /* Every change of the app in front, with whether the previous one's
   * process is still alive (to explain a launch that was not seen). */
  if (f->pid != st.prev.pid)
    log_line("front: %s -> %s (%s)", st.prev.name[0] ? st.prev.name : "none",
             f->name[0] ? f->name : "none",
             !st.prev.name[0] ? "-" : proc_alive(st.prev.pid, st.prev.name) ? "alive" : "gone");

  /* The skip button counts only while no game is in front (LiveArea), so
   * D-pad presses inside a game never cancel a return. */
  if (cfg.skip_button && (in->held & cfg.skip_button) && !game)
    st.t_skip = t;

  /* LiveArea hidden: PS shows it and, before the open request, also cancels
   * the return. A press or touch shows it too (and cancels below, in GONE,
   * when input_cancels is on). */
  if (hide_poll() & RTL_HIDE_BY_PS) {
    if (st.state == GONE)
      cancel("PS pressed while LiveArea was hidden");
  } else if (hide.active && elapsed(hide.t_on) > INPUT_GRACE_MS && !game &&
             (in->pressed || in->touched) && !(st.state == GONE && cfg.input_cancels)) {
    hide_stop("button or touch");
  }

  switch (st.state) {
  case IDLE:
    if (!cfg.nlaunchers)
      break;
    /* A launcher left the front and its process ended in the same poll:
     * it exited itself while in front (as it does when it starts a game). */
    if (st.prev.name[0] && tid_in(cfg.launchers, cfg.nlaunchers, st.prev.name) &&
        sceClibStrncmp(f->name, st.prev.name, 16) != 0 &&
        !proc_alive(st.prev.pid, st.prev.name)) {
      sceClibMemcpy(st.cand.id, st.prev.name, 9);
      st.cand.id[9] = 0;
      st.t_cand = t;
      log_line("%s exited while in front", st.cand.id);
      hide_show(RTL_HIDE_MAX_MS, st.prev.pid, "a launcher is starting a game");
      hide.created_seen = 0;
      st.cand_req = 0;
      if (hide.ver >= RTL_HIDE_LAUNCH_VER && cfg.hide_livearea) {
        st.cand_req = rtlHideLaunched() > 0;
        if (st.cand_req) {
          requester_note(&st.cand);
          log_line("%s asked to launch an app: a launch", st.cand.id);
        } else if (tid_in(requesters, nrequesters, st.cand.id)) {
          log_line("%s exited without asking to launch: it quit", st.cand.id);
          st.cand.id[0] = 0;
          hide_stop("the launcher quit");
        } else {
          log_line("%s: no launch request seen (timed rules)", st.cand.id);
        }
      }
    }
    if (st.cand.id[0]) {
      int sure = st.cand_req || hide.created_seen;
      if (hide.active && !game && hide.ver >= RTL_HIDE_CREATED_VER && !hide.created_seen) {
        int c = rtlHideCreated();
        if (c > 0) {
          hide.created_seen = 1;
          log_line("hide-livearea: a process started %d ms after %s exited", c - 1, st.cand.id);
        } else if (c == 0 && !st.cand_req && elapsed(st.t_cand) > HIDE_NO_PROCESS_MS) {
          hide_stop("no process started: the launcher quit");
        }
      }
      if (hide.active && !game && !sure && elapsed(st.t_cand) > HIDE_LAUNCH_GIVEUP_MS)
        hide_stop("no game started");
      unsigned window = sure ? LAUNCH_SURE_MAX_MS : cfg.launch_window_ms;
      if (elapsed(st.t_cand) > window) {
        log_line("nothing started within %u ms of %s exiting", window, st.cand.id);
        st.cand.id[0] = 0;
      } else if (elapsed(st.t_cand) > INPUT_GRACE_MS &&
                 user_input(in, game, "after the launcher exited")) {
        /* the user is on LiveArea: a game now is theirs, not the launcher's */
        log_line("%s: not a launch", st.cand.id);
        st.cand.id[0] = 0;
        hide_stop("not a launch");
      } else if (game && !tid_eq(&st.cand, f->name)) {
        st.ret_to = st.cand;
        st.cand.id[0] = 0;
        track(f);
        set_state(ARMED, "game started after the launcher exited");
      }
    }
    break;

  case ARMED:
    if (game && tid_eq(&st.ret_to, f->name)) {
      cancel("the launcher was opened again");
      break;
    }
    if (proc_alive(st.trk_pid, st.trk.id)) {
      int in_front = (f->pid == st.trk_pid);
      if (in_front && f->appid)
        st.trk_appid = f->appid;
      if (st.stay) {
        if (!in_front) {
          st.stay_left = 1; /* ignore stale foreground samples until LiveArea was seen */
        } else if (st.stay_left) { /* back in from LiveArea: closing it returns again */
          st.stay = 0;
          st.stay_left = 0;
          log_line("%s is back in front: closing it opens the launcher again", st.trk.id);
        }
      }
      if (st.trk_in_front && !in_front)
        st.t_left = g_now;
      st.trk_in_front = in_front;
      break;
    }
    if (st.stay) {
      cancel("closed after LiveArea was chosen in the PS menu");
      break;
    }
    st.died_in_front = st.trk_in_front;
    st.gone_in_front = st.trk_in_front || elapsed(st.t_left) <= CHAIN_LEFT_MS;
    st.wait_ms = st.gone_in_front && cfg.return_delay_ms < RESTART_MIN_MS ? RESTART_MIN_MS
                                                                          : cfg.return_delay_ms;
    log_line("%s closed (%s), waiting %u ms", st.trk.id,
             st.trk_in_front ? "was in front"
             : st.gone_in_front ? "had just left the front" : "was suspended",
             st.wait_ms);
    /* the check above can stall while the process dies: the wait starts
     * when it ended (a stale time cut RetroArch's restart wait to 0.25 s) */
    g_now = now_ms();
    set_state(GONE, "tracked process gone");
    {
      SceUInt64 since = g_now > cfg.skip_lookback_ms ? g_now - cfg.skip_lookback_ms : 0;
      if (!(st.t_skip && st.t_skip >= since))
        hide_show(st.wait_ms + HIDE_UNTIL_OPEN_MS, st.trk_pid, "game closed");
    }
    /* a successor may already be in front: handle it in this poll */
    __attribute__((fallthrough));
  case GONE:
    if (st.gone_in_front) {
      /* the same title running again, in front or not yet: a restart */
      SceUID pid = title_pid(st.trk.id);
      if (pid && pid != st.trk_pid) {
        st.trk_pid = pid;
        st.trk_appid = f->pid == pid ? f->appid : 0;
        st.trk_in_front = (f->pid == pid);
        st.t_left = g_now;
        log_line("tracking %s pid=0x%X (restarted)", st.trk.id, (unsigned)pid);
        set_state(ARMED, "the same title started again");
        hide_stop("the game is restarting");
        break;
      }
    }
    if (game) {
      if (tid_eq(&st.ret_to, f->name)) {
        cancel("the launcher was opened again");
      } else if (st.died_in_front) {
        track(f); /* a chain: one title opening the next while in front */
        set_state(ARMED, "next title of the same launch");
        hide_stop("the next title started");
      } else {
        cancel(st.died_in_front ? "an unexpected title started" : "another game was started from LiveArea");
      }
      break;
    }
    if (st.state == GONE && elapsed(st.t_state) > INPUT_GRACE_MS &&
        user_input(in, game, "while waiting")) {
      cancel("staying on LiveArea, not opening the launcher");
      break;
    }
    if (st.state == GONE && elapsed(st.t_state) >= st.wait_ms) {
      SceUInt64 since = st.t_state > cfg.skip_lookback_ms ? st.t_state - cfg.skip_lookback_ms : 0;
      if (st.t_skip && st.t_skip >= since) {
        cancel("skip button held, not opening the launcher");
        break;
      }
      Tid target = st.ret_to, closed = st.trk;
      set_state(IDLE, "everything closed");
      /* 0x20000: VitaDeck's flags; opened the launcher in every return test */
      if (hide.active)
        hide_show(RTL_HIDE_MAX_MS, st.trk_pid, "opening the launcher");
      open_title(target.id, 0x20000, closed.id, "return");
    }
    break;
  }
  st.prev = *f;

  /* What the kernel plugin should watch, for hiding without poll delay: a
   * launcher in front (it exits when it starts a game), or the tracked game
   * (unless the skip button says stay on LiveArea). */
  SceUID w = 0;
  unsigned wms = 0;
  if (st.state == IDLE && game && cfg.nlaunchers && tid_in(cfg.launchers, cfg.nlaunchers, f->name)) {
    w = f->pid;
    wms = RTL_HIDE_MAX_MS;
  } else if (st.state == ARMED && !st.stay) {
    SceUInt64 since = g_now > cfg.skip_lookback_ms ? g_now - cfg.skip_lookback_ms : 0;
    if (!(st.t_skip && st.t_skip >= since)) {
      w = st.trk_pid;
      wms = (cfg.return_delay_ms > RESTART_MIN_MS ? cfg.return_delay_ms : RESTART_MIN_MS) + HIDE_UNTIL_OPEN_MS;
    }
  }
  hide_watch(w, wms);
  close_ms = wms;
  close_target = st.state == ARMED ? w : 0;
  close_absorb();
  menu_step();
}


static int worker(SceSize args, void *argp) {
  (void)args;
  (void)argp;

  /* Nothing at all for the first 5 s (vita-agent's loader runs at ~2 s).
   * Then, until START_DELAY_US, only reads: buttons, the app list for
   * autoboot, config.txt. No file writes: log lines wait in memory. */
  ab.t0 = now_ms();
  sceKernelDelayThread(AB_FROM_MS * 1000);
  while (g_run && now_ms() - ab.t0 < START_DELAY_US / 1000) {
    Front f;
    front_get(&f);
    Input inp;
    input_read(&inp);
    autoboot_poll(now_ms(), &f, inp.held);
    sceKernelDelayThread(ab.done ? POLL_US : AB_POLL_US);
  }
  if (!g_run)
    return 0;

  sceIoMkdir(DIR, 0777);
  sceIoRemove(LOG_OLD);
  sceIoRename(LOG, LOG_OLD);
  g_log_bytes = 0;
  g_log_ready = 1;
  log_line("ReturnToLauncher %s started", RTL_VERSION);
#ifndef RTL_HOST_TEST
  if (ls_report[0])
    log_line("%s", ls_report);
#endif
  if (g_pending_len) { /* lines from before the log was ready */
    SceUID fd = sceIoOpen(LOG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd >= 0) {
      sceIoWrite(fd, g_pending, g_pending_len);
      sceIoClose(fd);
      g_log_bytes += g_pending_len;
    }
  }
  SceUID vf = sceIoOpen(VER_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (vf >= 0) {
    sceIoWrite(vf, RTL_VERSION "\n", sizeof(RTL_VERSION));
    sceIoClose(vf);
  }
  if (!exists(CONFIG)) {
    SceUID cf = sceIoOpen(CONFIG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (cf >= 0) {
      sceIoWrite(cf, DEFAULT_CONFIG, sizeof(DEFAULT_CONFIG) - 1);
      sceIoClose(cf);
      log_line("config: none found, wrote the default %s", CONFIG);
    }
  }
  config_load(1);
  hide_init();
#ifndef RTL_HOST_TEST
  if (hide.ver)
    close_hooks_install();
  if (hide.ver >= RTL_MENU_PSLOCK_VER)
    psl_init();
#endif

  sceClibMemset(&st, 0, sizeof(st));
  st.state = IDLE;
  SceUInt64 last_reload = now_ms();
  SceUInt64 last_beat = now_ms();
  while (g_run) {
    SceUInt64 t = now_ms();
    if (t - last_beat >= HEARTBEAT_MS) {
      log_line("alive, %s", state_names[st.state]);
      last_beat = t;
    }
    if (st.state == IDLE && t - last_reload >= CONFIG_RELOAD_MS) {
      config_load(0);
      last_reload = t;
    }
    Front f;
    front_get(&f);
    Input inp;
    input_read(&inp);
    /* the reads above can stall while a process is dying (1.3 s seen on
     * hardware): time the step from after them */
    t = now_ms();
    autoboot_poll(t, &f, inp.held); /* if NPXS10079 shows after START_DELAY_US */
    if (!cfg.enabled) {
      hide_stop("plugin switched off");
      hide_watch(0, 0);
      st.state = IDLE;
      st.cand.id[0] = 0;
    } else {
      step(t, &f, &inp);
    }
    psl_step(&f);
    if (hide.ver >= RTL_MENU_WAIT_VER)
      rtlMenuWait(POLL_US); /* woken at once when a PS menu choice waits */
    else
      sceKernelDelayThread(POLL_US);
  }
  return 0;
}

int module_start(SceSize argc, const void *args);
#ifndef RTL_HOST_TEST /* test/sim.c builds this file on the Mac */
int _start(SceSize argc, const void *args) __attribute__((weak, alias("module_start")));
#endif
int module_start(SceSize argc, const void *args) {
  (void)argc;
  (void)args;
  /* Read-only checks and the thread only: no file writes here. */
  if (exists(OFF_FILE))
    return SCE_KERNEL_START_SUCCESS;
#ifndef RTL_HOST_TEST
  /* the lock screen setting: now, before SceShell shows it at boot (a
   * read of config.txt; the worker reads it again later) */
  if (config_load(0) && cfg.enabled)
    ls_apply(cfg.lockscreen);
  boot_quiet_start(); /* uses the config just read */
#endif
  g_thread = sceKernelCreateThread("return_to_launcher", worker, 0xA0, STACK_SIZE, 0, 0, NULL);
  if (g_thread >= 0 && sceKernelStartThread(g_thread, 0, NULL) < 0) {
    sceKernelDeleteThread(g_thread);
    g_thread = -1;
  }
  return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
  (void)argc;
  (void)args;
  g_run = 0;
  if (g_thread >= 0) {
    SceUInt timeout = 2 * POLL_US + LAUNCH_VERIFY_MS * 1000;
    sceKernelWaitThreadEnd(g_thread, NULL, &timeout);
    sceKernelDeleteThread(g_thread);
  }
  psl_release("plugin stopping");
#ifndef RTL_HOST_TEST
  close_hooks_release();
  ls_release();
#endif
  return SCE_KERNEL_STOP_SUCCESS;
}
