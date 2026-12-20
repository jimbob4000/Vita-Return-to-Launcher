/*
 * Host replay test for ReturnToLauncher.
 * Builds main.c on the Mac with fake Sce* calls and replays timelines taken
 * from the hardware logs (workspace/rtl/logs), checking when the launcher
 * would be opened. Also checks config parsing and autoboot.
 * Run: make -C test   (add any argument to the binary for the plugin's log)
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../main.c"

/* ------------------------------------------------------------ fake system */

static uint64_t T;            /* fake clock, ms */
static char fr_name[16];      /* app in front */
static int fr_pid;
#define NP 16
static struct { int pid; char name[16]; int alive; } procs[NP];
static unsigned BTN;
static int launches;
static int launch_calls, launch_fail; /* launch_fail: next N calls return an error */
static int last_flags, launch_no_start, fail_brings_game;
static uint64_t tai_read_at;   /* fake time of the first ur0:tai/config.txt read */
static void front(const char *name, int pid);
static char launched[16];
static int verbose;
static const char *config_text;   /* ux0:data/ReturnToLauncher/config.txt */
static const char *tai_text;      /* ur0:tai/config.txt */

static void proc_set(int pid, const char *name, int alive);
static void proc_created(void);
static void proc_set(int pid, const char *name, int alive) {
  if (alive) proc_created();
  for (int i = 0; i < NP; i++)
    if (procs[i].pid == pid || procs[i].pid == 0) {
      procs[i].pid = pid;
      snprintf(procs[i].name, 16, "%s", name);
      procs[i].alive = alive;
      return;
    }
}

SceUInt64 sceKernelGetProcessTimeWide(void) { return T * 1000; }
int sceKernelDelayThread(SceUInt d) { T += d / 1000; return 0; }
int sceClibSnprintf(char *b, SceSize n, const char *f, ...) {
  va_list ap; va_start(ap, f); int r = vsnprintf(b, n, f, ap); va_end(ap); return r;
}
int sceClibVsnprintf(char *b, SceSize n, const char *f, va_list ap) { return vsnprintf(b, n, f, ap); }
int sceClibStrncmp(const char *a, const char *b, SceSize n) { return strncmp(a, b, n); }
int sceClibStrncasecmp(const char *a, const char *b, SceSize n) { return strncasecmp(a, b, n); }
SceSize sceClibStrnlen(const char *s, SceSize n) { return strnlen(s, n); }
void *sceClibMemset(void *d, int c, SceSize n) { return memset(d, c, n); }
void *sceClibMemcpy(void *d, const void *s, SceSize n) { return memcpy(d, s, n); }
int sceClibMemcmp(const void *a, const void *b, SceSize n) { return memcmp(a, b, n); }

/* files: config.txt and ur0:tai/config.txt are read; the log is printed */
#define FD_LOG 8
#define FD_READ 9
static const char *rd_text;
static int early_writes; /* file writes before the log is ready: must stay 0 */
static int rd_pos;
SceUID sceIoOpen(const char *p, int flags, SceMode m) {
  (void)m;
  if ((flags & SCE_O_WRONLY) && !g_log_ready) early_writes++; /* RDWR includes WRONLY; RDONLY is 1 */
  if (!strcmp(p, LOG)) return (flags & SCE_O_WRONLY) ? FD_LOG : -1;
  if (!strcmp(p, "ur0:tai/config.txt") && !tai_read_at) tai_read_at = T;
  const char *t = !strcmp(p, CONFIG) ? config_text : !strcmp(p, "ur0:tai/config.txt") ? tai_text : NULL;
  if (!t) return -1;
  rd_text = t;
  rd_pos = 0;
  return FD_READ;
}
int sceIoRead(SceUID fd, void *buf, SceSize n) {
  if (fd != FD_READ) return -1;
  int len = (int)strlen(rd_text) - rd_pos;
  if (len > (int)n) len = n;
  memcpy(buf, rd_text + rd_pos, len);
  rd_pos += len;
  return len;
}
int sceIoWrite(SceUID fd, const void *buf, SceSize n) {
  if (fd == FD_LOG && verbose) printf("        log %.*s", (int)n, (const char *)buf);
  return n;
}
int sceIoClose(SceUID fd) { (void)fd; return 0; }
int sceIoGetstat(const char *p, SceIoStat *s) { (void)p; memset(s, 0, sizeof(*s)); return -1; }
int sceIoRemove(const char *p) { (void)p; if (!g_log_ready) early_writes++; return -1; }
int sceIoMkdir(const char *p, SceMode m) { (void)p; (void)m; if (!g_log_ready) early_writes++; return 0; }
int sceIoRename(const char *a, const char *b) { (void)a; (void)b; if (!g_log_ready) early_writes++; return 0; }

int sceAppMgrGetRunningAppIdListForShell(SceInt32 *ids, int count) {
  if (!fr_name[0] || count < 1) return 0;
  ids[0] = 0x1000 + fr_pid;
  return 1;
}
SceUID sceAppMgrGetProcessIdByAppIdForShell(SceInt32 id) { return id - 0x1000; }
static int stall_pid, stall_ms; /* a check of this (dead) pid stalls once, as on hardware */
int sceAppMgrGetNameById(SceUID pid, char *name) {
  T += 1; /* each system call takes time, as on hardware (caught the 1.0 delay bug) */
  if (stall_ms && pid == stall_pid) {
    int alive = 0;
    for (int i = 0; i < NP; i++)
      if (procs[i].pid == pid && procs[i].alive) alive = 1;
    if (!alive) { T += stall_ms; stall_ms = 0; }
  }
  for (int i = 0; i < NP; i++)
    if (procs[i].pid == pid && procs[i].alive) { strcpy(name, procs[i].name); return 0; }
  return 0x80802002;
}
int sceAppMgrGetIdByName(SceUID *pid, const char *name) {
  for (int i = 0; i < NP; i++)
    if (procs[i].alive && !strcmp(procs[i].name, name)) { *pid = procs[i].pid; return 0; }
  return 0x80802012;
}
static void die(int pid);
static int destroy_calls, destroyed_pid;
int sceAppMgrDestroyAppByAppId(SceInt32 appid) {
  destroy_calls++; destroyed_pid = appid - 0x1000; die(destroyed_pid); return 0;
}
int sceAppMgrDestroyAppByName(const char *name) {
  destroy_calls++;
  for (int i = 0; i < NP; i++)
    if (procs[i].alive && !strcmp(procs[i].name, name)) { destroyed_pid = procs[i].pid; die(procs[i].pid); return 0; }
  return -1;
}
int sceAppMgrLaunchAppByUri(int flags, const char *uri) {
  launch_calls++;
  last_flags = flags;
  if (launch_fail > 0) {
    launch_fail--;
    if (fail_brings_game) front("PCSE00089", 30); /* the user starts a game meanwhile */
    return (int)0x80801001;
  }
  launches++;
  snprintf(launched, 16, "%s", strstr(uri, "titleid=") + 8);
  if (verbose) printf("        LAUNCH %s at %.1f s\n", launched, T / 1000.0);
  for (int i = 0; i < NP; i++) /* already running (suspended): it comes back */
    if (procs[i].alive && !strcmp(procs[i].name, launched)) { front(launched, procs[i].pid); return 0; }
  if (!launch_no_start)
    proc_set(900 + launches, launched, 1); /* the title comes up at once in this fake */
  return 0;
}
static uint64_t sample_no;     /* keeps fake sample timestamps increasing */
static int TOUCH;              /* finger on the front panel */
static int TAP;                /* a short tap since the last read (down and up between polls) */
int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad, int count) {
  (void)port; (void)count;
  memset(pad, 0, sizeof(*pad));
  pad->buttons = BTN;
  pad->timeStamp = T * 1000 + (++sample_no % 1000);
  return 1;
}
int sceTouchPeek(SceUInt32 port, SceTouchData *d, SceUInt32 n) {
  (void)port;
  uint64_t ts = T * 1000 + (++sample_no % 1000);
  if (TAP && n >= 2) { /* oldest first: down, then up */
    memset(d, 0, 2 * sizeof(*d));
    d[0].timeStamp = ts - 100; d[0].reportNum = 1;
    d[1].timeStamp = ts;       d[1].reportNum = TOUCH;
    TAP = 0;
    return 2;
  }
  memset(d, 0, sizeof(*d));
  d->timeStamp = ts;
  d->reportNum = TOUCH;
  return 1;
}
/* the optional hide-livearea kernel plugin */
/* Not installed = its weak imports are unresolved: on hardware calling one
 * crashed SceShell, so here every such call is counted and must stay 0. */
static int hide_installed, hide_on, hide_end, hide_shows, hide_stops;
static int hide_bad_calls;
static int hide_kver = 0x0102;         /* installed kernel plugin's version */
static int hide_fired, hide_created;   /* 1.2: watch fired; ms+1 of the first new process */
static uint64_t hide_fired_at;
static void proc_created(void) { if (hide_fired && !hide_created) hide_created = (int)(T - hide_fired_at) + 1; }
static int hide_watch_pid, hide_kernel_starts, hide_kernel_last;
static unsigned hide_watch_ms;
static unsigned hide_last_ms;
SceUID _vshKernelSearchModuleByName(const char *name, const void *buf) {
  (void)buf;
  return hide_installed && !strcmp(name, "RtlHideLiveArea") ? 0x10005 : (int)0x8002D082;
}
int rtlHideInit(void) { if (!hide_installed) { hide_bad_calls++; return -1; } return hide_kver; }
int rtlHideWatch(int pid, unsigned int ms) {
  if (!hide_installed || hide_kver < 0x0101) { hide_bad_calls++; return -1; }
  hide_watch_pid = pid; hide_watch_ms = ms;
  if (pid > 0) { hide_fired = 0; hide_created = 0; }
  return 0;
}
static int launch_req_fake;
int rtlHideLaunched(void) {
  if (!hide_installed || hide_kver < 0x010B) { hide_bad_calls++; return -1; }
  return launch_req_fake;
}
int rtlHideCreated(void) {
  if (!hide_installed || hide_kver < 0x0102) { hide_bad_calls++; return -1; }
  return hide_fired ? hide_created : -1;
}
int rtlHideShow(unsigned int ms, int pid) {
  (void)pid;
  if (!hide_installed) { hide_bad_calls++; return -1; }
  hide_on = 1; hide_shows++; hide_last_ms = ms; return 0;
}
static int mute_on, mute_calls;
static unsigned mute_ms;
int rtlHideMute(unsigned int ms) {
  if (!hide_installed || hide_kver < 0x0109) { hide_bad_calls++; return -1; }
  mute_calls++; mute_ms = ms; mute_on = ms != 0; return 0;
}
int rtlHideStop(void) {
  if (!hide_installed) { hide_bad_calls++; return -1; }
  if (hide_on) hide_stops++; hide_on = 0; return 0;
}
int rtlHideState(void) {
  if (!hide_installed) { hide_bad_calls++; return -1; }
  if (hide_on) return RTL_HIDE_ON;
  int e = hide_end; hide_end = 0; return e;
}
static void hide_ends(int why) { hide_on = 0; hide_end = why; }
static int menu_armed, menu_arms, menu_offs, menu_next, menu_shows; /* 1.5: the PS menu */
int rtlMenuArm(int pid) {
  if (!hide_installed || hide_kver < 0x0105) { hide_bad_calls++; return -1; }
  if (pid == RTL_MENU_OFF) { menu_offs++; menu_armed = 0; return 0; } /* 1.11: off, screens given back */
  menu_armed = pid; menu_arms++; return 0;
}
static int menu_patches;
int rtlMenuLayer(int which, int y, int rows, const void *px) {
  (void)y; (void)rows; (void)px;
  if (!hide_installed || hide_kver < 0x0107) { hide_bad_calls++; return -1; }
  menu_patches += which == RTL_MENU_LAYER_BUILTIN; /* one a game's art */
  return 0;
}
int rtlMenuInfo(int k) {
  (void)k;
  if (!hide_installed || hide_kver < 0x0108) { hide_bad_calls++; return -1; }
  return 0;
}
int rtlMenuPsLock(int on) {
  (void)on;
  if (!hide_installed || hide_kver < 0x010E) { hide_bad_calls++; return -1; }
  return 0;
}
int rtlMenuWait(unsigned int us) {
  if (!hide_installed || hide_kver < 0x010D) { hide_bad_calls++; return -1; }
  sceKernelDelayThread(us);
  return 0;
}
int rtlMenuPoll(void) {
  if (!hide_installed || hide_kver < 0x0105) { hide_bad_calls++; return -1; }
  int c = menu_next | (menu_shows ? RTL_MENU_SHOWING : 0);
  if (c & 0xFF) { if (c & 0xFF) hide_on = (c & 0xFF) == RTL_MENU_QUIT ? 1 : hide_on; menu_shows = 0; }
  menu_next = 0;
  return c;
}

SceUID sceKernelCreateThread(const char *n, SceKernelThreadEntry e, int p, SceSize s, SceUInt32 a, int c, const SceKernelThreadOptParam *o) {
  (void)n; (void)e; (void)p; (void)s; (void)a; (void)c; (void)o; return -1;
}
int sceKernelStartThread(SceUID t, SceSize a, void *b) { (void)t; (void)a; (void)b; return 0; }
int sceKernelDeleteThread(SceUID t) { (void)t; return 0; }
int sceKernelWaitThreadEnd(SceUID t, int *s, SceUInt *to) { (void)t; (void)s; (void)to; return 0; }

/* -------------------------------------------------------------- scenarios */

static void reset_with(const char *conf) {
  T = 100000;
  fr_name[0] = 0; fr_pid = 0;
  memset(procs, 0, sizeof(procs));
  BTN = 0; TOUCH = 0; TAP = 0; launches = 0; launched[0] = 0; launch_calls = 0; launch_fail = 0;
  memset(&in, 0, sizeof(in));
  last_flags = 0; launch_no_start = 0; fail_brings_game = 0; tai_read_at = 0;
  memset(&ab, 0, sizeof(ab));
  memset(&st, 0, sizeof(st));
  config_text = conf;
  tai_text = NULL;
  config_load(verbose);
  hide_on = hide_end = hide_shows = hide_stops = 0; hide_last_ms = 0;
  hide_watch_pid = 0; hide_watch_ms = 0; hide_kernel_starts = 0; hide_kernel_last = 0;
  hide_fired = 0; hide_created = 0; launch_req_fake = 0; nrequesters = 0;
  menu_armed = menu_arms = menu_offs = menu_next = menu_shows = 0; destroy_calls = 0; destroyed_pid = 0; menu_patches = 0;
  memset(&hide, 0, sizeof(hide));
  hide_init();
}
/* the replayed hardware timelines were recorded with a 3 s wait */
static void reset(void) { reset_with("launchers=RFCLAUDE1\nreturn_delay_ms=3000\n"); }
static void reset_default(void) { reset_with("launchers=RFCLAUDE1\n"); }

/* run the plugin's poll loop for `ms` of fake time */
static void run(unsigned ms) {
  uint64_t end = T + ms;
  while (T < end) {
    Front f;
    front_get(&f);
    Input inp;
    input_read(&inp);
    step(T, &f, &inp);
    T += 200;
  }
}

static void front(const char *name, int pid) {
  if (name) { snprintf(fr_name, 16, "%s", name); fr_pid = pid; proc_set(pid, name, 1); }
  else { fr_name[0] = 0; fr_pid = 0; }
}
static void die(int pid) {
  for (int i = 0; i < NP; i++) if (procs[i].pid == pid) procs[i].alive = 0;
  if (hide_installed && hide_watch_pid && pid == hide_watch_pid) { /* the kernel's event */
    hide_watch_pid = 0; hide_on = 1; hide_kernel_starts++; hide_kernel_last = pid;
    hide_fired = 1; hide_created = 0; hide_fired_at = T;
  }
  if (fr_pid == pid) front(NULL, 0);
}
/* the launcher (pid 10) starts `game` and exits; the game appears after gap */
static void launch_from(const char *launcher, const char *game, int pid, unsigned gap) {
  front(launcher, 10); run(2000); die(10); run(gap); front(game, pid);
}

static int fails, checks;
static void expect(const char *name, int want_launches, const char *want_title) {
  int ok = launches == want_launches && (!want_title || !strcmp(launched, want_title));
  printf("%s  %-66s launches=%d%s%s\n", ok ? "PASS" : "FAIL", name, launches,
         launches ? " " : "", launches ? launched : "");
  checks++;
  if (!ok) fails++;
}
static void expect_int(const char *name, int got, int want) {
  printf("%s  %-66s %d\n", got == want ? "PASS" : "FAIL", name, got);
  checks++;
  if (got != want) fails++;
}

/* B then D: AC III from RFCLAUDE1 (5 s gap), PS, close from LiveArea */
static void s_close(unsigned up_from, unsigned up_to, int in_game_up) {
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(20000);
  if (in_game_up) { BTN = SCE_CTRL_UP; run(1000); BTN = 0; }
  run(3000);
  front(NULL, 0); run(1000);                /* PS: suspended, still alive */
  if (up_to) { run(up_from); BTN = SCE_CTRL_UP; run(up_to - up_from); BTN = 0; }
  run(400);
  die(20); run(5000);                       /* closed from the page corner */
}

int main(int argc, char **argv) {
  (void)argv;
  verbose = argc > 1;

  /* ---- returns */
  reset(); s_close(0, 0, 0);
  expect("game from RFCLAUDE1 closed from LiveArea -> RFCLAUDE1 opens", 1, "RFCLAUDE1");

  reset(); s_close(0, 0, 1);
  expect("D-pad Up pressed inside the game -> still returns", 1, "RFCLAUDE1");

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); die(20); run(6000);
  expect("game ends while in front (quit or crash) -> opens", 1, "RFCLAUDE1");

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(2600);
  expect("no launch 2.6 s after the close (delay 3 s)", 0, NULL);
  run(800);
  expect("launch by 3.4 s after the close", 1, "RFCLAUDE1");

  reset();                                  /* RetroArch as seen on hardware with 1.0 */
  launch_from("RFCLAUDE1", "RETROVITA", 40, 1400); run(400); front(NULL, 0); run(200);
  die(40); run(1400); proc_set(41, "RETROVITA", 1); run(600);  /* B runs, not in front yet */
  front("RETROVITA", 41); run(20000);
  expect("RetroArch: A left front then died, B restarts -> no launch", 0, NULL);
  front(NULL, 0); run(5000); die(41); run(6000);
  expect("RetroArch: then closed from LiveArea -> opens once", 1, "RFCLAUDE1");

  reset();                                  /* RetroArch as seen with 1.0.2 and later */
  launch_from("RFCLAUDE1", "RETROVITA", 40, 1400); run(600);
  die(40); run(600); front("RETROVITA", 41); run(20000);
  front(NULL, 0); run(2400); die(41); run(6000);
  expect("RetroArch: A died in front, B restarts, closed -> opens once", 1, "RFCLAUDE1");

  reset_with("launchers=RFCLAUDE1\nreturn_delay_ms=0\n"); /* RetroArch, 1.1.0 on hardware: check stalled 1.3 s */
  launch_from("RFCLAUDE1", "RETROVITA", 40, 1400); run(400); front(NULL, 0); run(200);
  stall_pid = 40; stall_ms = 1300; die(40); run(1300 + 700);
  proc_set(41, "RETROVITA", 1); run(400); front("RETROVITA", 41); run(20000);
  expect("RetroArch: the gone-check stalls 1.3 s, B 0.7 s after -> no launch", 0, NULL);
  front(NULL, 0); run(5000); die(41); run(6000);
  expect("  then closed from LiveArea -> opens once", 1, "RFCLAUDE1");

  reset();                                  /* Adrenaline bubble */
  launch_from("RFCLAUDE1", "RETROLNCR", 50, 2200); run(23000);
  front(NULL, 0); run(8000); die(50); run(6000);
  expect("Adrenaline via RETROLNCR, closed -> opens", 1, "RFCLAUDE1");

  reset_with("launchers=RFCLAUDE1,RETROFDV0\n");
  launch_from("RETROFDV0", "PCSE00053", 20, 3000); run(10000); front(NULL, 0); run(3000); die(20); run(6000);
  expect("two launchers: game from RETROFDV0 -> RETROFDV0 opens", 1, "RETROFDV0");

  reset();                                  /* known limit */
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(5000);
  die(20); run(3600); front("PCSE00089", 30); run(6000);
  expect("KNOWN LIMIT: LiveArea game appears >3 s after ours closed -> opens", 1, "RFCLAUDE1");

  /* ---- 1.3.0: the wait, and input on LiveArea */
  reset_default(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(800);
  expect("default wait 1000: closed from LiveArea, nothing at 0.8 s", 0, NULL);
  run(600);
  expect("  opens by 1.4 s", 1, "RFCLAUDE1");

  reset_default(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); die(20); run(1300);
  expect("game ends in front (quit, crash): nothing at 1.3 s (min 1500)", 0, NULL);
  run(600);
  expect("  opens by 1.9 s", 1, "RFCLAUDE1");

  reset_with("launchers=RFCLAUDE1\nreturn_delay_ms=0\n");
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(200);
  expect("return_delay_ms=0: closed from LiveArea -> opens at once", 1, "RFCLAUDE1");

  reset_with("launchers=RFCLAUDE1\nreturn_delay_ms=0\n");  /* RetroArch restart, worst gap */
  launch_from("RFCLAUDE1", "RETROVITA", 40, 1400); run(600);
  die(40); run(1400); front("RETROVITA", 41); run(20000);
  expect("return_delay_ms=0: RetroArch restart 1.4 s gap -> no launch", 0, NULL);
  front(NULL, 0); run(5000); die(41); run(1000);
  expect("  then closed from LiveArea -> opens once", 1, "RFCLAUDE1");

  reset_default(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(600); TOUCH = 1; run(200); TOUCH = 0; run(3000);
  expect("touch on LiveArea while waiting -> stays on LiveArea", 0, NULL);

  reset_default(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(600); TAP = 1; run(3000);
  expect("quick tap between two polls while waiting -> stays on LiveArea", 0, NULL);

  reset_default(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(600); BTN = SCE_CTRL_CROSS; run(200); BTN = 0; run(3000);
  expect("button press on LiveArea while waiting -> stays on LiveArea", 0, NULL);

  reset_with("launchers=RFCLAUDE1\ninput_cancels=0\n");
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(600); TOUCH = 1; run(200); TOUCH = 0; run(3000);
  expect("input_cancels=0: touch while waiting -> opens", 1, "RFCLAUDE1");

  reset_default(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  TOUCH = 1; run(200); die(20); run(200); TOUCH = 0; run(3000);  /* page-corner swipe */
  expect("finger from the close still down -> not new, opens", 1, "RFCLAUDE1");

  reset_with("launchers=RFCLAUDE1\nreturn_delay_ms=3000\n");
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(200); TAP = 1; run(3000);
  expect("tap within 0.4 s of the close (grace) -> ignored, opens", 1, "RFCLAUDE1");

  reset_default();                          /* the side effect: quit, then a LiveArea game */
  front("RFCLAUDE1", 10); run(2000); die(10); run(1000); TAP = 1; run(1000); TAP = 1; run(1000);
  front("PCSE00053", 20); run(10000); front(NULL, 0); run(3000); die(20); run(3000);
  expect("launcher quit, taps on LiveArea, game started -> nothing", 0, NULL);

  reset_default();                          /* 1.1.0-dev19: volume up while the game loads */
  front("RFCLAUDE1", 10); run(2000); die(10); run(600); BTN = 0x00100000; run(300); BTN = 0; run(600);
  front("PCSE00053", 20); run(10000); front(NULL, 0); run(3000); die(20); run(3000);
  expect("volume key while the game loads -> still a launch, opens", 1, "RFCLAUDE1");
  reset_default();                          /* ... and the same with Cross: stays (the check works) */
  front("RFCLAUDE1", 10); run(2000); die(10); run(600); BTN = SCE_CTRL_CROSS; run(300); BTN = 0; run(600);
  front("PCSE00053", 20); run(10000); front(NULL, 0); run(3000); die(20); run(3000);
  expect("Cross while the game loads -> not a launch", 0, NULL);

  reset_default();                          /* Cross held from inside the launcher */
  BTN = SCE_CTRL_CROSS; front("RFCLAUDE1", 10); run(2000); die(10); run(600); BTN = 0; run(2000);
  front("PCSE00053", 20); run(10000); front(NULL, 0); run(3000); die(20); run(3000);
  expect("Cross held across the launcher's exit -> still a launch, opens", 1, "RFCLAUDE1");

  reset_with("launchers=RFCLAUDE1\ninput_cancels=0\n");
  front("RFCLAUDE1", 10); run(2000); die(10); run(1000); TAP = 1; run(2000);
  front("PCSE00053", 20); run(10000); front(NULL, 0); run(3000); die(20); run(3000);
  expect("input_cancels=0: taps after launcher exit -> still a launch", 1, "RFCLAUDE1");

  /* ---- the default config.txt */
  {
    static char sample[8192];
    FILE *fp = fopen("../config.sample.txt", "rb");
    size_t n = fp ? fread(sample, 1, sizeof(sample) - 1, fp) : 0;
    if (fp) fclose(fp);
    sample[n] = 0;
    expect_int("config.sample.txt is the default config the plugin writes", strcmp(sample, DEFAULT_CONFIG), 0);
    reset_with(DEFAULT_CONFIG);
    expect_int("  default: enabled", cfg.enabled, 1);
    expect_int("  default: no launchers", cfg.nlaunchers, 0);
    expect_int("  default: no autoboot", cfg.autoboot.id[0], 0);
    expect_int("  default: return_delay_ms 1000", (int)cfg.return_delay_ms, 1000);
    expect_int("  default: input_cancels 1", cfg.input_cancels, 1);
    expect_int("  default: skip_button UP", (int)cfg.skip_button, SCE_CTRL_UP);
    expect_int("  not in the file: skip_lookback_ms 5000", (int)cfg.skip_lookback_ms, 5000);
    expect_int("  not in the file: launch_window_ms 8000", (int)cfg.launch_window_ms, 8000);
    expect_int("  default config is under the 4 KB read buffer", (int)sizeof(DEFAULT_CONFIG) < 4096, 1);
  }

  /* ---- the return's open request */
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); die(20); run(6000);
  expect_int("return uses flags 0x20000", last_flags, 0x20000);
  expect_int("  one request", launch_calls, 1);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000);
  launch_no_start = 1; die(20); run(12000);
  expect_int("launcher slow to start -> still one request (no second)", launch_calls, 1);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000);
  launch_fail = 2; die(20); run(6000);
  expect("two error returns, then accepted -> opens", 1, "RFCLAUDE1");
  expect_int("  3 requests", launch_calls, 3);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000);
  launch_fail = 1000; fail_brings_game = 1; die(20); run(6000);
  expect_int("error, then a game comes to the front -> no more requests", launch_calls, 1);

  /* ---- no return */
  reset(); s_close(1400, 4100, 0);          /* Up released 0.4 s before the close */
  expect("Up held on LiveArea before the close -> skipped", 0, NULL);

  reset();                                  /* PS and resume only */
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000);
  front(NULL, 0); run(800); front("PCSE00053", 20); run(800); /* 0.8 s blip */
  front(NULL, 0); run(7000); front("PCSE00053", 20); run(10000);
  expect("PS, blip, resume -> nothing", 0, NULL);

  reset();                                  /* other game while ours is suspended */
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000);
  front(NULL, 0); run(5000);
  die(20); run(2200); front("PCSE00089", 30); run(10000);
  front(NULL, 0); run(2000); die(30); run(6000);
  expect("other game from LiveArea after closing ours -> nothing", 0, NULL);

  reset();                                  /* M5: fast close, then another game */
  launch_from("RFCLAUDE1", "TENS01080", 20, 1600); run(10000); front(NULL, 0); run(1000);
  die(20); run(2600); front("NFSU2VITA", 30); run(10000);
  front(NULL, 0); run(5000); die(30); run(6000);
  expect("fast page-corner close, other game from LiveArea -> nothing", 0, NULL);

  reset();                                  /* same title reopened from LiveArea */
  launch_from("RFCLAUDE1", "RETROVITA", 40, 2000); run(10000); front(NULL, 0); run(5000);
  die(40); run(2000); front("RETROVITA", 42); run(10000);
  expect("closed from LiveArea, same title started again -> nothing", 0, NULL);

  reset();                                  /* launcher suspended, game from LiveArea */
  front("RFCLAUDE1", 10); run(10000);
  front(NULL, 0); run(19000);               /* PS: RFCLAUDE1 suspended */
  die(10); run(2200); front("PCSE00089", 30); run(20000);
  front(NULL, 0); run(2000); die(30); run(6000);
  expect("launcher suspended, closed by system, LiveArea game -> nothing", 0, NULL);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 12000); run(10000);
  front(NULL, 0); run(3000); die(20); run(6000);
  expect("game appears 12 s after the launcher exits -> nothing", 0, NULL);

  reset(); front("RFCLAUDE1", 10); run(2000); die(10); run(20000);
  expect("launcher quits, nothing starts -> nothing", 0, NULL);

  reset();                                  /* launcher reopened by the user */
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(5000);
  die(20); run(2000); front("RFCLAUDE1", 11); run(6000);
  expect("launcher reopened by the user after the close -> nothing", 0, NULL);

  reset(); front("PCSE00053", 20); run(10000); front(NULL, 0); run(3000); die(20); run(6000);
  expect("game from LiveArea only -> nothing", 0, NULL);

  reset(); launch_from("RETROFLOW", "PCSE00053", 20, 3000); run(10000); front(NULL, 0); run(3000); die(20); run(6000);
  expect("launcher not in launchers= -> nothing", 0, NULL);

  /* ---- config parsing */
  reset_with("enabled=0\nlaunchers=RFCLAUDE1\n");
  expect_int("enabled=0 -> off", cfg.enabled, 0);

  reset_with("launchers=RFCLAUDE1,RETROFLOW,RETROFDV0,HXLC00001\n");
  expect_int("launchers=RFCLAUDE1,RETROFLOW,RETROFDV0,HXLC00001 -> 4", cfg.nlaunchers, 4);
  expect_int("  4th is HXLC00001", strcmp(cfg.launchers[3].id, "HXLC00001"), 0);

  reset_with("launchers = RFCLAUDE1 , RETROFLOW  # comment\r\nlaunchers=RETROFDV0\n");
  expect_int("spaces, comment, CRLF and a second launchers= line -> 3", cfg.nlaunchers, 3);

  reset_with("launchers=RFCLAUDE1,bad,TOOLONG123,retroflow,RETROFDV0\n");
  expect_int("invalid or lower-case IDs skipped -> 2", cfg.nlaunchers, 2);

  {
    static char big[1024];
    strcpy(big, "launchers=");
    for (int i = 0; i < 40; i++) sprintf(big + strlen(big), "%sTEST%05d", i ? "," : "", i);
    strcat(big, "\n");
    reset_with(big);
    expect_int("40 launchers -> capped at 32", cfg.nlaunchers, 32);
  }

  reset_with("auto=RFCLAUDE1\nlauncher=RETROFLOW\n");
  expect_int("old keys auto= and launcher= are ignored -> 0", cfg.nlaunchers, 0);

  reset_with("launchers=RFCLAUDE1\nskip_button=select\nreturn_delay_ms=100\n");
  expect_int("skip_button=select (any case)", (int)cfg.skip_button, SCE_CTRL_SELECT);
  expect_int("return_delay_ms=100 is kept (no floor in config)", (int)cfg.return_delay_ms, 100);

  /* ---- autoboot: AutoBoot's method (NPXS10079 in the list, 0xFFFFF) */
  g_log_ready = 0; /* as before START_DELAY_US: no file writes allowed */
  early_writes = 0;
  /* boot: nothing in front until NPXS10079 shows at ~10.6 s for ~1 s */
#define BOOT(conf, tai, buttons, npxs_at) do { \
    reset_with(conf); tai_text = tai; ab.t0 = T; \
    sceClibMemset(&boot, 0, sizeof(boot)); mute_on = mute_calls = 0; mute_ms = 0; \
    hide_shows = 0; hide_last_ms = 0; boot_quiet_start(); T += AB_FROM_MS; \
    BTN = buttons; \
    while (!ab.done && T - ab.t0 < 70000) { \
      if (npxs_at && T - ab.t0 >= (npxs_at) && T - ab.t0 < (npxs_at) + 1000) front("NPXS10079", 3); \
      else if (fr_pid == 3) front(NULL, 0); \
      Front f_; front_get(&f_); Input i_; input_read(&i_); autoboot_poll(T, &f_, i_.held); T += 100; } \
    BTN = 0; } while (0)
  BOOT("autoboot=RFCLAUDE1\n", NULL, 0, 10600);
  expect("autoboot: NPXS10079 seen -> opens once", 1, "RFCLAUDE1");
  expect_int("  exactly one open request", launch_calls, 1);
  expect_int("  flags 0xFFFFF (AutoBoot's)", last_flags, 0xFFFFF);
  expect_int("  tai config read before NPXS10079 appeared", tai_read_at && tai_read_at - ab.t0 < 10600, 1);
  expect_int("  decided within 1 s of NPXS10079", ab.done && T - ab.t0 < 11700, 1);

  reset_with("autoboot=RFCLAUDE1\n"); launch_fail = 3; tai_text = NULL;
  ab.t0 = T; T += AB_FROM_MS; front("NPXS10079", 3);
  { Front f_; front_get(&f_); autoboot_poll(T, &f_, 0); }
  expect("autoboot: 3 error returns, then accepted -> opens", 1, "RFCLAUDE1");
  expect_int("  4 requests (repeats only after errors)", launch_calls, 4);

  reset_with("autoboot=RFCLAUDE1\n"); launch_fail = 1000; tai_text = NULL;
  ab.t0 = T; T += AB_FROM_MS; front("NPXS10079", 3);
  { Front f_; front_get(&f_); autoboot_poll(T, &f_, 0); }
  expect_int("autoboot: always errors -> gives up after 50 requests", launch_calls, 50);

  BOOT("autoboot=RFCLAUDE1\n", NULL, SCE_CTRL_UP, 10600);
  expect("autoboot with the skip button held -> nothing", 0, NULL);

  BOOT("autoboot=RFCLAUDE1\nskip_button=SELECT\n", NULL, SCE_CTRL_UP, 10600);
  expect("autoboot, skip_button=SELECT, Up held -> opens", 1, "RFCLAUDE1");

  BOOT("autoboot=RFCLAUDE1\n", NULL, 0, 0);
  expect("autoboot: NPXS10079 never seen -> nothing", 0, NULL);
  expect_int("  gave up after 60 s", ab.done && T - ab.t0 >= 60000, 1);

  BOOT("autoboot=RFCLAUDE1\n", "*main\nur0:tai/AutoBoot.suprx\nur0:tai/return-to-launcher.suprx\n", 0, 10600);
  expect("autoboot with AutoBoot in the tai config -> nothing", 0, NULL);

  BOOT("autoboot=RFCLAUDE1\n", "*main\n# ur0:tai/AutoBoot.suprx\nur0:tai/return-to-launcher.suprx\n", 0, 10600);
  expect("autoboot with AutoBoot commented out -> opens", 1, "RFCLAUDE1");

  BOOT("autoboot=RFCLAUDE1\n", "*main\nur0:tai/pocketshelf_boot.suprx", 0, 10600);
  expect("autoboot with Pocket Shelf's boot plugin (last line) -> nothing", 0, NULL);

  BOOT("autoboot=\nlaunchers=RFCLAUDE1\n", NULL, 0, 10600);
  expect("autoboot= empty -> nothing", 0, NULL);

  BOOT("enabled=0\nautoboot=RFCLAUDE1\n", NULL, 0, 10600);
  expect("enabled=0 -> no autoboot", 0, NULL);

  expect_int("  quiet boot: nothing asked of a missing kernel plugin", mute_calls + hide_shows, 0);

  /* ---- quiet boot (kernel interface 1.9) */
  hide_installed = 1; hide_kver = 0x0109; hide_bad_calls = 0;
  reset_with("autoboot=RFCLAUDE1\n"); sceClibMemset(&boot, 0, sizeof(boot)); mute_on = 0;
  boot_quiet_start();
  expect_int("quiet boot: muted from the start", mute_on, 1);
  expect_int("  for at most RTL_MUTE_MAX_MS", mute_ms, RTL_MUTE_MAX_MS);
  BOOT("autoboot=RFCLAUDE1\n", NULL, 0, 10600);
  expect("quiet boot: opens", 1, "RFCLAUDE1");
  expect_int("  hidden at the open request", hide_shows, 1);
  expect_int("  up to RTL_HIDE_MAX_MS", hide_last_ms, RTL_HIDE_MAX_MS);
  expect_int("  the mute is left to the hide (not ended)", mute_calls, 1);
  BOOT("autoboot=RFCLAUDE1\n", NULL, SCE_CTRL_UP, 10600);
  expect("quiet boot, skip held -> nothing opened", 0, NULL);
  expect_int("  sound back", mute_on, 0);
  expect_int("  no hide", hide_shows, 0);
  BOOT("autoboot=RFCLAUDE1\n", "*main\nur0:tai/AutoBoot.suprx\n", 0, 10600);
  expect_int("quiet boot, another autoboot plugin -> sound back", mute_on, 0);
  expect_int("  no hide", hide_shows, 0);
  BOOT("autoboot=RFCLAUDE1\n", NULL, 0, 0);
  expect_int("quiet boot, NPXS10079 never seen -> sound back", mute_on, 0);
  BOOT("autoboot=\nlaunchers=RFCLAUDE1\n", NULL, 0, 10600);
  expect_int("no autoboot title -> no mute, no hide", mute_calls + hide_shows, 0);
  BOOT("autoboot=RFCLAUDE1\nhide_livearea=0\n", NULL, 0, 10600);
  expect_int("hide_livearea=0 -> no mute, no hide", mute_calls + hide_shows, 0);
  expect("  still opens", 1, "RFCLAUDE1");
  hide_kver = 0x0108;
  BOOT("autoboot=RFCLAUDE1\n", NULL, 0, 10600);
  expect_int("kernel 1.8: no mute call", mute_calls, 0);
  expect_int("  hidden at the open request", hide_shows, 1);
  expect_int("quiet boot: no calls the kernel plugin refuses", hide_bad_calls, 0);
  hide_installed = 0; hide_kver = 0x0102;

  expect_int("no file writes before the log is ready (start-up rule)", early_writes, 0);
  expect_int("  autoboot log lines kept in memory", g_pending_len > 0, 1);

  /* ---- hide LiveArea (optional kernel plugin) */
  hide_installed = 1;
  reset(); s_close(0, 0, 0);
  expect("hide: game closed -> opens", 1, "RFCLAUDE1");
  expect_int("  hidden at the launch, the close and again at the open", hide_shows, 3);
  expect_int("  open request hides for the full 10 s", hide_last_ms, RTL_HIDE_MAX_MS);
  expect_int("  still hidden after the open (until the launcher draws)", hide_on, 1);

  reset_with("launchers=RFCLAUDE1\nreturn_delay_ms=3000\nhide_livearea=0\n"); s_close(0, 0, 0);
  expect("hide_livearea=0 -> opens", 1, "RFCLAUDE1");
  expect_int("  nothing hidden", hide_shows, 0);

  reset(); s_close(200, 1500, 0);
  expect("hide: skip held while closing -> no open", 0, NULL);
  expect_int("  only the launch was hidden, not the close", hide_shows, 1);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(1000); hide_ends(RTL_HIDE_BY_PS); run(5000);
  expect("hide: PS pressed while hidden, before the open -> no open", 0, NULL);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(1000); TOUCH = 1; run(200); TOUCH = 0; run(5000);
  expect("hide: touch while hidden -> no open", 0, NULL);
  expect_int("  shown again", hide_on, 0);

  reset_with("launchers=RFCLAUDE1\nreturn_delay_ms=3000\ninput_cancels=0\n");
  launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(1000); TOUCH = 1; run(200); TOUCH = 0;
  expect_int("hide: input_cancels=0, touch while hidden -> shown again", hide_on, 0);
  run(5000);
  expect("  and still opens", 1, "RFCLAUDE1");

  reset();
  launch_from("RFCLAUDE1", "RETROVITA", 40, 1400); run(600);
  die(40); run(600);
  expect_int("hide: RetroArch closes in front -> hidden while waiting", hide_on, 1);
  front("RETROVITA", 41); run(2000);
  expect_int("  restarts -> shown again", hide_on, 0);
  expect("  no open", 0, NULL);

  /* 1.1: the kernel plugin hides the instant a watched process ends */
  reset(); front("RFCLAUDE1", 10); run(2000);
  expect_int("watch: launcher in front is watched", hide_watch_pid, 10);
  die(10);
  expect_int("  it exits (starting a game) -> hidden at once, before a poll", hide_on, 1);
  run(1400); front("PCSE00053", 20); run(400);
  expect_int("  the game appears -> still hidden (until it draws)", hide_on, 1);
  expect_int("  the game is now watched", hide_watch_pid, 20);
  run(10000); front(NULL, 0); run(2000); hide_on = 0;
  die(20);
  expect_int("  the game is closed -> hidden at once by the kernel", hide_kernel_last, 20);
  run(5000);
  expect("  and the launcher opens", 1, "RFCLAUDE1");

  reset(); front("RFCLAUDE1", 10); run(2000); die(10); run(2800);
  expect_int("1.2: launcher quits, no process -> still hidden at 2.8 s", hide_on, 1);
  run(600);
  expect_int("  shown again by 3.4 s", hide_on, 0);

  reset(); front("RFCLAUDE1", 10); run(2000); die(10); run(2500);
  proc_set(30, "PCSE00053", 1); run(400);              /* a process at 2.5 s */
  expect_int("1.2: a process 2.5 s after (slower than GoldenEye) -> still hidden", hide_on, 1);

  reset(); front("RFCLAUDE1", 10); run(2000); die(10); run(800);
  proc_set(30, "PCSE00053", 1); run(4000);            /* AC III: process early, front late */
  expect_int("1.2: a process starts 0.8 s after, game slow to front -> hidden at 4.8 s", hide_on, 1);
  front("PCSE00053", 30); run(400);
  expect_int("  game in front -> still hidden (until it draws)", hide_on, 1);

  /* 1.11 kernel: the launch request decides, not the clock */
  hide_kver = 0x010B; hide_bad_calls = 0;
  reset(); front("RFCLAUDE1", 10); run(2000); launch_req_fake = 1; die(10); run(4000);
  expect_int("1.11: launch request, no process yet at 4 s -> still hidden", hide_on, 1);
  proc_set(30, "PCSE00053", 1); run(4700); front("PCSE00053", 30); run(400);
  expect_int("  AC III in front 8.7 s after -> armed", st.state, ARMED);
  reset(); front("RFCLAUDE1", 10); run(2000); launch_req_fake = 1; die(10); run(20000);
  front("PCSE00053", 30); run(400);
  expect_int("1.11: launch request, game in front after 20 s -> still armed", st.state, ARMED);
  reset(); front("RFCLAUDE1", 10); run(2000); launch_req_fake = 1; die(10); run(20000);
  BTN = SCE_CTRL_CROSS; run(400); BTN = 0; run(400); front("PCSE00053", 30); run(400);
  expect_int("1.11: launch request, but a press on LiveArea first -> not armed", st.state, IDLE);
  /* a launcher seen asking this boot that exits without asking has quit */
  reset(); front("RFCLAUDE1", 10); run(2000); launch_req_fake = 1; die(10); run(1000);
  front("PCSE00053", 30); run(3000); die(30); front(NULL, 0); run(8000);
  front("RFCLAUDE1", 11); run(3000); launch_req_fake = 0; hide_on = 0; hide_stops = 0;
  die(11); front(NULL, 0); run(400);
  expect_int("1.11: known launcher exits without asking -> LiveArea at once", hide_on, 0);
  proc_set(31, "PCSE00053", 1); front("PCSE00053", 31); run(400);
  expect_int("  a game after that is not a launch", st.state, IDLE);
  reset(); front("RFCLAUDE1", 10); run(2000); die(10); run(2800);
  expect_int("1.11: unknown launcher, no request -> the 3 s rule (hidden at 2.8 s)", hide_on, 1);
  run(600);
  expect_int("  shown again by 3.4 s", hide_on, 0);
  expect_int("1.11: no calls the kernel plugin refuses", hide_bad_calls, 0);
  hide_kver = 0x0102;

  /* LiveArea's close request (hooked): hide before the process dies */
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); hide_on = 0;
  front(NULL, 0); run(1000);
  on_close_request(CLOSE_BY_PID, 20);
  expect_int("close request for the game -> hidden at once, still alive", hide_on, 1);
  run(400); die(20); run(5000);
  expect("  and the launcher opens", 1, "RFCLAUDE1");

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); hide_on = 0;
  front(NULL, 0); run(1000);
  on_close_request(CLOSE_BY_APPID_SHELL, 20 + 0x1000);
  expect_int("close request by app id -> hidden at once", hide_on, 1);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); hide_on = 0;
  front(NULL, 0); run(1000);
  on_close_request(CLOSE_BY_PID, 77);
  expect_int("close request for another app -> not hidden", hide_on, 0);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); hide_on = 0;
  front(NULL, 0); run(1000); BTN = SCE_CTRL_UP; run(600);
  on_close_request(CLOSE_BY_PID, 20);
  expect_int("close request with skip held -> not hidden", hide_on, 0);
  BTN = 0;

  reset(); front("RFCLAUDE1", 10); run(2000);
  on_close_request(CLOSE_BY_PID, 10);
  expect_int("close request while idle -> not hidden", hide_on, 0);

  hide_kver = 0x0101;
  reset(); front("RFCLAUDE1", 10); run(2000); die(10); run(5000);
  expect_int("kernel 1.1: launcher quits -> still hidden at 5 s", hide_on, 1);
  run(1600);
  expect_int("  shown again by 6.6 s", hide_on, 0);
  hide_kver = 0x0102;
  expect("  nothing opened", 0, NULL);

  reset(); front("RFCLAUDE1", 10); run(2000); front(NULL, 0); run(400);
  expect_int("watch: launcher suspended with PS -> not watched", hide_watch_pid, 0);
  die(10); run(400);
  expect_int("  then closed from LiveArea -> nothing hidden", hide_kernel_starts, 0);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); hide_on = 0;
  front(NULL, 0); run(1000); BTN = SCE_CTRL_UP; run(600);
  expect_int("watch: skip held on LiveArea -> the game isn't watched", hide_watch_pid, 0);
  die(20); run(400); BTN = 0; run(5000);
  expect_int("  closed -> not hidden", hide_on, 0);
  expect("  stays on LiveArea", 0, NULL);

  hide_kver = 0x0100;                       /* the 1.0 kernel plugin: no rtlHideWatch */
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000);
  expect_int("kernel plugin 1.0: launch still hidden (at the next poll)", hide_on, 1);
  run(10000); front(NULL, 0); run(2000); die(20); run(5000);
  expect("  returns", 1, "RFCLAUDE1");
  hide_kver = 0x0101;

  hide_installed = 0;
  reset(); s_close(0, 0, 0);
  on_close_request(CLOSE_BY_PID, 20); run(400);
  expect("hide not installed -> opens as before", 1, "RFCLAUDE1");
  expect_int("  nothing hidden", hide_shows, 0);
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 5000); run(10000); front(NULL, 0); run(3000);
  die(20); run(1000); TOUCH = 1; run(200); TOUCH = 0; run(5000);
  reset_with("launchers=RFCLAUDE1\nenabled=0\n"); run(3000);

  /* ---- 1.5: the PS menu (kernel plugin 0x0105) */
  hide_installed = 1; hide_kver = 0x0105;
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(2000);
  expect_int("PS menu: armed for the tracked game", menu_armed, 20);
  front(NULL, 0); menu_shows = 1; run(1000);              /* PS: our menu over LiveArea */
  menu_next = RTL_MENU_QUIT; run(400);
  expect_int("  quit: the game is closed once, by its app id", destroy_calls * 100 + destroyed_pid, 120);
  run(6000);
  expect("  quit: then the launcher opens once", 1, "RFCLAUDE1");
  expect_int("  quit: disarmed after", menu_armed, 0);

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(2000);
  front(NULL, 0); menu_shows = 1; run(1000);
  menu_next = RTL_MENU_RESUME; run(1000);
  expect("PS menu: resume opens the same game (it comes back)", 1, "PCSE00053");
  expect_int("  resume: still tracked and armed, nothing closed", menu_armed * 10 + destroy_calls, 200);
  run(20000); front(NULL, 0); run(3000); die(20); run(6000);
  expect("  resume: then closed from LiveArea -> launcher opens", 2, "RFCLAUDE1");

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(2000);
  front(NULL, 0); menu_next = RTL_MENU_LIVEAREA; run(8000);
  expect("PS menu: LiveArea chosen -> nothing opens while the game is suspended", 0, NULL);
  expect_int("  LiveArea: still armed", menu_armed, 20);
  die(20); run(6000);
  expect("  LiveArea chosen, then closed from LiveArea -> stays on LiveArea", 0, NULL);
  expect_int("  ... and no black screen for that close", hide_on, 0);
  launch_from("RFCLAUDE1", "PCSE00053", 22, 3000); run(10000); front(NULL, 0); run(3000); die(22); run(6000);
  expect("  the next game from the launcher returns as usual", 1, "RFCLAUDE1");

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(2000);
  front(NULL, 0); menu_next = RTL_MENU_LIVEAREA; run(2000);
  menu_next = RTL_MENU_RESUME; run(3000); front(NULL, 0); run(1000);
  menu_next = RTL_MENU_QUIT; run(6000);
  expect("PS menu: LiveArea, back in the game, then quit -> the launcher opens", 2, "RFCLAUDE1");

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(2000);
  front(NULL, 0); menu_next = RTL_MENU_LIVEAREA; run(2000); /* or the 30 s timeout */
  front("PCSE00053", 20); run(3000);                           /* back in from LiveArea */
  front(NULL, 0); menu_next = RTL_MENU_QUIT; run(6000);
  expect("PS menu: LiveArea, back in from LiveArea, quit -> the launcher opens", 1, "RFCLAUDE1");

  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(2000);
  front(NULL, 0); menu_next = RTL_MENU_LIVEAREA; run(2000);
  front("PCSE00053", 20); run(3000); front(NULL, 0); run(1000); die(20); run(6000);
  expect("PS menu: LiveArea, back in, then closed -> the launcher opens", 1, "RFCLAUDE1");

  reset(); run(1000);
  expect_int("PS menu: not armed with nothing tracked", menu_arms, 0);
  front("PCSE00053", 20); run(5000);
  expect_int("PS menu: not armed for a game started from LiveArea", menu_arms, 0);

  reset_with("launchers=RFCLAUDE1\nps_menu=0\n"); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("PS menu: ps_menu=0 -> never armed", menu_arms, 0);
  expect_int("PS menu: ps_menu=0 -> told off once", menu_offs, 1);
  expect_int("PS menu: kernel 1.5 -> no art calls", menu_patches, 0);
  hide_kver = 0x0106;
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("PS menu: kernel 1.6 (old art calls) -> no art calls", menu_patches, 0);
  hide_kver = 0x010F;
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("PS menu: kernel 0x010F (before themes) -> no art calls", menu_patches, 0);
  expect_int("  armed as usual", menu_arms > 0, 1);
  hide_kver = 0x0110;
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("PS menu 1.7: art made once for the tracked game", menu_patches, 1);
  front(NULL, 0); run(3000); die(20); run(6000);
  launch_from("RFCLAUDE1", "PCSE00053", 21, 3000); run(5000);
  expect_int("  the same title started again: drawn again (the theme may have changed)", menu_patches, 2);
  front(NULL, 0); run(3000); die(21); run(6000);
  launch_from("RFCLAUDE1", "PCSE00089", 22, 3000); run(5000);
  expect_int("  another title: new art", menu_patches, 3);
  /* 1.2.0: ps_menu=2, the minimal style; 1.3.0: themes */
  reset_with("launchers=RFCLAUDE1\nps_menu=2\n"); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("ps_menu=2 -> minimal", cfg.ps_menu, 2);
  expect_int("  armed as usual", menu_arms > 0, 1);
  expect_int("  art drawn in the minimal style", menu_art_style_drawn, 1);
  reset_with("launchers=RFCLAUDE1\nps_menu=1\n"); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("ps_menu=1 -> the usual art", menu_art_style_drawn, 0);
  expect_int("  no theme asked for", menu_art_theme[0], 0);
  expect_int("  the launcher's own is looked for", strcmp(menu_art_launcher, "RFCLAUDE1"), 0);
  reset_with("launchers=RFCLAUDE1\nps_menu_theme= My theme_2.0 \n"); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("ps_menu_theme -> asked for", strcmp(menu_art_theme, "My theme_2.0"), 0);
  expect_int("  after the launcher's own", strcmp(menu_art_launcher, "RFCLAUDE1"), 0);
  reset_with("launchers=RFCLAUDE1\nps_menu_theme=Blue\nlauncher_themes=0\n"); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("launcher_themes=0 -> the launcher's own is not looked for", menu_art_launcher[0], 0);
  expect_int("  the theme chosen is", strcmp(menu_art_theme, "Blue"), 0);
  reset_with("launchers=RFCLAUDE1\nps_menu_theme=../../app\n");
  expect_int("ps_menu_theme with a path in it -> none", cfg.ps_menu_theme[0], 0);
  reset_with("launchers=RFCLAUDE1\nps_menu_theme=0123456789012345678901234567890123456789\n");
  expect_int("ps_menu_theme too long -> none", cfg.ps_menu_theme[0], 0);
  reset_with("launchers=RFCLAUDE1\nps_menu=7\n");
  expect_int("ps_menu=7 (unknown) -> on, usual", cfg.ps_menu, 1);
  hide_kver = 0x0104;
  reset(); launch_from("RFCLAUDE1", "PCSE00053", 20, 3000); run(5000);
  expect_int("PS menu: kernel 1.4 -> no menu calls at all", menu_arms, 0);
  hide_kver = 0x0102; hide_installed = 0;

  expect_int("no call into a missing hide plugin, in any test (dev1 crash)", hide_bad_calls, 0);

  /* lockscreen.c: the setting, the builds, and the check before patching */
  reset_with("launchers=RFCLAUDE1\n");
  expect_int("lockscreen: default is system (left alone)", cfg.lockscreen, LS_SYSTEM);
  reset_with("launchers=RFCLAUDE1\nlockscreen=boot\n");
  expect_int("lockscreen=boot", cfg.lockscreen, LS_BOOT);
  reset_with("launchers=RFCLAUDE1\nlockscreen=NEVER\n");
  expect_int("lockscreen=NEVER (any case)", cfg.lockscreen, LS_NEVER);
  reset_with("launchers=RFCLAUDE1\nlockscreen=off\n");
  expect_int("lockscreen=off (unknown) -> system", cfg.lockscreen, LS_SYSTEM);
  {
    const LsBuild *b = ls_find(0x5549BF1F);
    expect_int("lockscreen: 3.65 known, boot 0x23556E", b ? (int)b->boot : -1, 0x23556E);
    expect_int("lockscreen: 3.65 wake 0x23626E", b ? (int)b->wake : -1, 0x23626E);
    expect_int("lockscreen: unknown SceShell -> not patched", ls_find(0x12345678) == NULL, 1);
    /* the bytes read from this Vita's 3.65 SceShell (decrypted, 2026-12-10) */
    static const unsigned char boot365[6] = {0x26, 0xf2, 0xc4, 0xea, 0x01, 0x28};
    static const unsigned char wake365[6] = {0x25, 0xf2, 0x44, 0xec, 0x01, 0x28};
    static const unsigned char patched[6] = {0x01, 0x20, 0x00, 0xbf, 0x01, 0x28};
    static const unsigned char other[6] = {0x26, 0xf2, 0xc4, 0xea, 0x00, 0x28};
    expect_int("lockscreen: 3.65 boot code looks right", ls_looks_right(boot365), 1);
    expect_int("lockscreen: 3.65 wake code looks right", ls_looks_right(wake365), 1);
    expect_int("lockscreen: already patched (NoLockScreen) -> left", ls_looks_right(patched), 0);
    expect_int("lockscreen: call not followed by cmp r0,#1 -> left", ls_looks_right(other), 0);
  }

  printf("%s: %d of %d failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
