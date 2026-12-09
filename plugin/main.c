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
#include <stdarg.h>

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
#define STACK_SIZE       0x2000
/* A game that ended by itself (in front, or within CHAIN_LEFT_MS of leaving
 * it) may be restarting: RetroArch's second process appeared up to 1.4 s
 * after the first ended. The wait is at least this long then, whatever
 * return_delay_ms says. */
#define RESTART_MIN_MS   1500
/* Presses and touches in this long after a launcher exits or a game closes
 * are ignored: the finger or button that closed it. */
#define INPUT_GRACE_MS   400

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
} cfg;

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
    log_line("config: enabled=%d launchers=%d autoboot=%s skip=0x%X input_cancels=%d delay=%u lookback=%u window=%u",
             cfg.enabled, cfg.nlaunchers, cfg.autoboot.id[0] ? cfg.autoboot.id : "-",
             cfg.skip_button, cfg.input_cancels, cfg.return_delay_ms, cfg.skip_lookback_ms,
             cfg.launch_window_ms);
    for (int i = 0; i < cfg.nlaunchers; i++)
      log_line("config: launcher %s", cfg.launchers[i].id);
  }
  return 1;
}

/* ------------------------------------------------------------ app state */

typedef struct {
  char name[16];
  SceUID pid;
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
      if (in.primed)
        o->pressed |= d->buttons & ~in.prev_btn;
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
      if (cfg.enabled && cfg.autoboot.id[0])
        log_line("autoboot: NPXS10079 not seen within %u s, not opening %s",
                 AB_GIVE_UP_MS / 1000, cfg.autoboot.id);
    }
    return;
  }
  ab.done = 1;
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
  int trk_in_front;     /* it was in front at the last poll it was alive */
  SceUInt64 t_left;     /* when it last left the front */
  int gone_in_front;    /* died in front or just after leaving it: the same
                           title starting again is a restart */
  int died_in_front;    /* died while in front: a different title may follow
                           as the next step of the launch */
  unsigned wait_ms;     /* this close's wait before opening the launcher */
  SceUInt64 t_skip;     /* last time the skip button was seen on LiveArea */
  Front prev;           /* previous poll's front app */
  Tid cand;             /* launcher that just exited while in front */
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

static void cancel(const char *why) {
  set_state(IDLE, why);
}

static void track(const Front *f) {
  sceClibMemcpy(st.trk.id, f->name, 9);
  st.trk.id[9] = 0;
  st.trk_pid = f->pid;
  st.trk_in_front = 1;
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
    }
    if (st.cand.id[0]) {
      if (elapsed(st.t_cand) > cfg.launch_window_ms) {
        log_line("nothing started within %u ms of %s exiting", cfg.launch_window_ms, st.cand.id);
        st.cand.id[0] = 0;
      } else if (elapsed(st.t_cand) > INPUT_GRACE_MS &&
                 user_input(in, game, "after the launcher exited")) {
        /* the user is on LiveArea: a game now is theirs, not the launcher's */
        log_line("%s: not a launch", st.cand.id);
        st.cand.id[0] = 0;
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
      if (st.trk_in_front && !in_front)
        st.t_left = g_now;
      st.trk_in_front = in_front;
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
    set_state(GONE, "tracked process gone");
    /* a successor may already be in front: handle it in this poll */
    __attribute__((fallthrough));
  case GONE:
    if (st.gone_in_front) {
      /* the same title running again, in front or not yet: a restart */
      SceUID pid = title_pid(st.trk.id);
      if (pid && pid != st.trk_pid) {
        st.trk_pid = pid;
        st.trk_in_front = (f->pid == pid);
        st.t_left = g_now;
        log_line("tracking %s pid=0x%X (restarted)", st.trk.id, (unsigned)pid);
        set_state(ARMED, "the same title started again");
        break;
      }
    }
    if (game) {
      if (tid_eq(&st.ret_to, f->name)) {
        cancel("the launcher was opened again");
      } else if (st.died_in_front) {
        track(f); /* a chain: one title opening the next while in front */
        set_state(ARMED, "next title of the same launch");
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
      open_title(target.id, 0x20000, closed.id, "return");
    }
    break;
  }
  st.prev = *f;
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
    autoboot_poll(t, &f, inp.held); /* if NPXS10079 shows after START_DELAY_US */
    if (!cfg.enabled) {
      st.state = IDLE;
      st.cand.id[0] = 0;
    } else {
      step(t, &f, &inp);
    }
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
  return SCE_KERNEL_STOP_SUCCESS;
}
