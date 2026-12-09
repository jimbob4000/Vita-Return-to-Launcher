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

static void proc_set(int pid, const char *name, int alive) {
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
int sceAppMgrGetNameById(SceUID pid, char *name) {
  T += 1; /* each system call takes time, as on hardware (caught the 1.0 delay bug) */
  for (int i = 0; i < NP; i++)
    if (procs[i].pid == pid && procs[i].alive) { strcpy(name, procs[i].name); return 0; }
  return 0x80802002;
}
int sceAppMgrGetIdByName(SceUID *pid, const char *name) {
  for (int i = 0; i < NP; i++)
    if (procs[i].alive && !strcmp(procs[i].name, name)) { *pid = procs[i].pid; return 0; }
  return 0x80802012;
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
    reset_with(conf); tai_text = tai; ab.t0 = T; T += AB_FROM_MS; \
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

  expect_int("no file writes before the log is ready (start-up rule)", early_writes, 0);
  expect_int("  autoboot log lines kept in memory", g_pending_len > 0, 1);

  printf("%s: %d of %d failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
