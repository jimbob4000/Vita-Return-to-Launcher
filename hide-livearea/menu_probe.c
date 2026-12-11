/* Probe build only (make MENU_PROBE=1), included by main.c: can a menu of
 * ours replace LiveArea after PS in a game? Logs to
 * ux0:data/ReturnToLauncher/kmenu.txt:
 *   1. LiveArea's (SceShell's) frames: size, format, rate, when they start
 *      and stop around a PS press.
 *   2. How SceShell reads buttons and touch: every SceCtrl and SceTouch user
 *      read is counted per function for SceShell (hooked with trampolines that
 *      pass every argument on untouched; nothing is changed).
 *   3. A test frame, only when asked with a button combo, for 3 s:
 *      R + PS: SceShell's frames are swapped for a frame of ours (mode A),
 *      L + PS: our frame is painted into SceShell's own frames (mode B),
 *      with the time it takes. Nothing else is drawn or blocked. */
#include <psp2kern/io/fcntl.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/processmgr.h>

#define MP_FILE "ux0:data/ReturnToLauncher/kmenu.txt"
#define MP_W 960
#define MP_H 544
#define MP_FB_SIZE 0x200000 /* 960 x 544 x 4 rounded up to 256 KiB */
#define MP_TEST_US (3000 * 1000)
#define MP_WINDOW_MS 12000

static char mp_buf[6144];
static unsigned mp_len, mp_written;

static void mp_line(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  if (mp_len < sizeof(mp_buf) - 160) {
    mp_len += snprintf(mp_buf + mp_len, sizeof(mp_buf) - mp_len, "[%8u] ", (unsigned)(now_us() / 1000));
    mp_len += vsnprintf(mp_buf + mp_len, sizeof(mp_buf) - mp_len, fmt, ap);
    if (mp_len < sizeof(mp_buf) - 1)
      mp_buf[mp_len++] = '\n';
  }
  va_end(ap);
}

static void mp_flush(void) {
  if (!mp_len || mp_written > 2048 * 1024)
    return;
  SceUID fd = ksceIoOpen(MP_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  if (fd < 0)
    return; /* ux0 not up yet: keep it for later */
  ksceIoWrite(fd, mp_buf, mp_len);
  ksceIoClose(fd);
  mp_written += mp_len;
  mp_len = 0;
}

/* ---- 2. input reads, counted for SceShell */
#define MP_NIN 20
static const struct {
  unsigned lib, nid;
  const char *name;
} mp_in[MP_NIN] = {
    {0xD197E3C7, 0x104ED1A7, "CtrlPeekNeg"},     {0xD197E3C7, 0x81A89660, "CtrlPeekNeg2"},
    {0xD197E3C7, 0xA9C3CED6, "CtrlPeekPos"},     {0xD197E3C7, 0x15F81E8C, "CtrlPeekPos2"},
    {0xD197E3C7, 0xA59454D3, "CtrlPeekPosExt"},  {0xD197E3C7, 0x860BF292, "CtrlPeekPosExt2"},
    {0xD197E3C7, 0x15F96FB0, "CtrlReadNeg"},     {0xD197E3C7, 0x27A0C5FB, "CtrlReadNeg2"},
    {0xD197E3C7, 0x67E7AB83, "CtrlReadPos"},     {0xD197E3C7, 0xC4226A3E, "CtrlReadPos2"},
    {0xD197E3C7, 0xE2D99296, "CtrlReadPosExt"},  {0xD197E3C7, 0xA7178860, "CtrlReadPosExt2"},
    {0x3E4F4A81, 0xFF082DF0, "TouchPeek"},       {0x3E4F4A81, 0x3AD3D0A1, "TouchPeek2"},
    {0x3E4F4A81, 0x04440622, "TouchPeekRegion"}, {0x3E4F4A81, 0x2CF6D7E2, "TouchPeekRegionExt"},
    {0x3E4F4A81, 0x169A1D58, "TouchRead"},       {0x3E4F4A81, 0x39401BEA, "TouchRead2"},
    {0x3E4F4A81, 0x93B5635B, "TouchReadRegion"}, {0x3E4F4A81, 0x9F0ACAF9, "TouchReadRegionExt"},
};
static SceUID mp_in_hook[MP_NIN];
static volatile unsigned mp_calls[MP_NIN];

void mp_count(int n) {
  if (shell_pid && ksceKernelGetProcessId() == shell_pid)
    mp_calls[n]++;
}

/* One trampoline per function, as for the launch hook: r0-r3 saved, counted,
 * restored, then on to the next hook or the real function. */
#define MP_TRAMP(n)                                                                              \
  tai_hook_ref_t mp_ref##n;                                                                      \
  int mp_tramp##n(void);                                                                         \
  __asm__("  .syntax unified\n  .thumb\n  .text\n  .global mp_tramp" #n "\n"                     \
          "  .type mp_tramp" #n ", %function\n  .thumb_func\nmp_tramp" #n ":\n"                  \
          "  push {r0-r3, ip, lr}\n  movs r0, #" #n "\n  bl mp_count\n  pop {r0-r3, ip, lr}\n"   \
          "  ldr ip, =mp_ref" #n "\n  ldr ip, [ip]\n  ldr ip, [ip]\n  cmp ip, #0\n  beq 1f\n"   \
          "  ldr ip, [ip, #4]\n  bx ip\n1:\n  ldr ip, =mp_ref" #n "\n  ldr ip, [ip]\n"          \
          "  ldr ip, [ip, #8]\n  bx ip\n  .ltorg\n");
MP_TRAMP(0) MP_TRAMP(1) MP_TRAMP(2) MP_TRAMP(3) MP_TRAMP(4) MP_TRAMP(5) MP_TRAMP(6)
MP_TRAMP(7) MP_TRAMP(8) MP_TRAMP(9) MP_TRAMP(10) MP_TRAMP(11) MP_TRAMP(12) MP_TRAMP(13)
MP_TRAMP(14) MP_TRAMP(15) MP_TRAMP(16) MP_TRAMP(17) MP_TRAMP(18) MP_TRAMP(19)
static tai_hook_ref_t *const mp_refs[MP_NIN] = {
    &mp_ref0,  &mp_ref1,  &mp_ref2,  &mp_ref3,  &mp_ref4,  &mp_ref5,  &mp_ref6,
    &mp_ref7,  &mp_ref8,  &mp_ref9,  &mp_ref10, &mp_ref11, &mp_ref12, &mp_ref13,
    &mp_ref14, &mp_ref15, &mp_ref16, &mp_ref17, &mp_ref18, &mp_ref19};
static int (*const mp_tramps[MP_NIN])(void) = {
    mp_tramp0,  mp_tramp1,  mp_tramp2,  mp_tramp3,  mp_tramp4,  mp_tramp5,  mp_tramp6,
    mp_tramp7,  mp_tramp8,  mp_tramp9,  mp_tramp10, mp_tramp11, mp_tramp12, mp_tramp13,
    mp_tramp14, mp_tramp15, mp_tramp16, mp_tramp17, mp_tramp18, mp_tramp19};

/* ---- 1. frames */
static volatile unsigned mp_shell_frames, mp_shell_nulls, mp_app_frames, mp_other_frames;
static volatile SceUID mp_app_pid;
static volatile unsigned mp_w, mp_h, mp_pitch, mp_fmt, mp_head;
static volatile int mp_fmt_new;
static void *volatile mp_bases[4];

/* ---- 3. the test frame */
static SceUID mp_fb_uid = -1;
static void *mp_fb;
static volatile int mp_mode;           /* 0 none, 'A' or 'B' */
static volatile SceUInt64 mp_mode_until;
static volatile unsigned mp_t_frames, mp_t_errs, mp_t_us_sum, mp_t_us_max, mp_t_skipped;
static volatile int mp_t_first_ret = 1;
static uint32_t mp_row_black[MP_W], mp_row_box[MP_W];

#define MP_BOX_X0 280
#define MP_BOX_X1 680
#define MP_BOX_Y0 212
#define MP_BOX_Y1 332

static void mp_rows_init(void) {
  for (int x = 0; x < MP_W; x++) {
    mp_row_black[x] = 0xFF000000;
    mp_row_box[x] = x >= MP_BOX_X0 && x < MP_BOX_X1 ? 0xFFFFFFFF : 0xFF000000;
  }
}

static void mp_fb_fill(void) {
  if (!mp_fb)
    return;
  uint32_t *px = mp_fb;
  for (int y = 0; y < MP_H; y++)
    memcpy(px + y * MP_W, y >= MP_BOX_Y0 && y < MP_BOX_Y1 ? mp_row_box : mp_row_black, sizeof(mp_row_box));
}

/* Called first in hook_fn for every frame. Returns 1 when it has handled the
 * frame itself (the result is in *ret). */
static int mp_frame(int head, int index, const SceDisplayFrameBuf *p, int sync, int *ret) {
  SceUID pid = ksceKernelGetProcessId();
  if (index == SHELL_LAYER && pid == shell_pid && shell_pid) {
    if (!p) {
      mp_shell_nulls++;
      return 0;
    }
    mp_shell_frames++;
    if (p->width != mp_w || p->height != mp_h || p->pitch != mp_pitch || p->pixelformat != mp_fmt ||
        (unsigned)head != mp_head) {
      mp_w = p->width;
      mp_h = p->height;
      mp_pitch = p->pitch;
      mp_fmt = p->pixelformat;
      mp_head = head;
      mp_fmt_new = 1;
    }
    for (int i = 0; i < 4; i++) {
      if (mp_bases[i] == p->base)
        break;
      if (!mp_bases[i]) {
        mp_bases[i] = p->base;
        break;
      }
    }
    int mode = mp_mode;
    if (!mode)
      return 0;
    if (now_us() >= mp_mode_until) {
      mp_mode = 0;
      return 0;
    }
    if (p->width != MP_W || p->height != MP_H || p->pixelformat != SCE_DISPLAY_PIXELFORMAT_A8B8G8R8 ||
        p->pitch < MP_W) {
      mp_t_skipped++;
      return 0;
    }
    SceUInt64 t0 = now_us();
    if (mode == 'A') {
      if (!mp_fb || mp_t_errs >= 3) {
        mp_t_skipped++;
        return 0;
      }
      SceDisplayFrameBuf fb = *p;
      fb.base = mp_fb;
      fb.pitch = MP_W;
      *ret = TAI_CONTINUE(int, ref, head, index, &fb, sync);
      if (mp_t_first_ret == 1)
        mp_t_first_ret = *ret;
      if (*ret < 0)
        mp_t_errs++;
      mp_t_frames++;
      return 1;
    }
    /* mode B: paint into SceShell's own frame, then pass it on */
    char *dst = (char *)p->base;
    for (int y = 0; y < MP_H; y++)
      if (ksceKernelCopyToUser(dst + y * p->pitch * 4,
                               y >= MP_BOX_Y0 && y < MP_BOX_Y1 ? mp_row_box : mp_row_black,
                               sizeof(mp_row_box)) < 0) {
        mp_t_errs++;
        break;
      }
    unsigned us = (unsigned)(now_us() - t0);
    mp_t_us_sum += us;
    if (us > mp_t_us_max)
      mp_t_us_max = us;
    mp_t_frames++;
    return 0;
  }
  if (index == APP_LAYER && p) {
    mp_app_frames++;
    mp_app_pid = pid;
  } else if (p) {
    mp_other_frames++;
  }
  return 0;
}

static void mp_install(void) {
  mp_rows_init();
  int n = 0;
  for (int i = 0; i < MP_NIN; i++) {
    mp_in_hook[i] = taiHookFunctionExportForKernel(KERNEL_PID, mp_refs[i],
                                                   mp_in[i].lib == 0x3E4F4A81 ? "SceTouch" : "SceCtrl",
                                                   mp_in[i].lib, mp_in[i].nid, mp_tramps[i]);
    if (mp_in_hook[i] >= 0)
      n++;
    else
      mp_line("input hook %s failed 0x%08X", mp_in[i].name, (unsigned)mp_in_hook[i]);
  }
  mp_fb_uid = ksceKernelAllocMemBlock("rtl_menu_probe_fb", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_CDRAM_RW, MP_FB_SIZE, NULL);
  if (mp_fb_uid >= 0 && ksceKernelGetMemBlockBase(mp_fb_uid, &mp_fb) >= 0)
    mp_fb_fill();
  else
    mp_fb = NULL;
  mp_line("menu probe: %d of %d input hooks; test frame 0x%08X at %p", n, MP_NIN, (unsigned)mp_fb_uid, mp_fb);
}

static void mp_release(void) {
  mp_mode = 0;
  for (int i = 0; i < MP_NIN; i++)
    if (mp_in_hook[i] >= 0)
      taiHookReleaseForKernel(mp_in_hook[i], *mp_refs[i]);
  if (mp_fb_uid >= 0)
    ksceKernelFreeMemBlock(mp_fb_uid);
}

static void mp_input_line(const char *what, const unsigned *now, unsigned *last) {
  char s[300];
  int len = 0, any = 0;
  s[0] = 0;
  for (int i = 0; i < MP_NIN; i++) {
    unsigned d = now[i] - last[i];
    if (d && len < (int)sizeof(s) - 30) {
      len += snprintf(s + len, sizeof(s) - len, " %s=%u", mp_in[i].name, d);
      any = 1;
    }
    last[i] = now[i];
  }
  mp_line("%s SceShell input:%s", what, any ? s : " none");
}

/* From the ps thread, every 20 ms. */
static void mp_report(void) {
  static unsigned tick, last_calls[MP_NIN], f_shell, f_null, f_app, f_other;
  static int shell_said, ps_was, was_on, mode_was;
  static SceUInt64 window_until, t_sec, t_sum;
  static int shell_run;
  SceUInt64 t = now_us() / 1000;
  unsigned calls[MP_NIN];
  for (int i = 0; i < MP_NIN; i++)
    calls[i] = mp_calls[i];

  if (shell_pid && !shell_said) {
    shell_said = 1;
    mp_line("SceShell pid 0x%X", (unsigned)shell_pid);
  }
  if (mp_fmt_new) {
    mp_fmt_new = 0;
    mp_line("SceShell frame: head %u %ux%u pitch %u format 0x%08X", mp_head, mp_w, mp_h, mp_pitch, mp_fmt);
  }
  if (on != was_on) {
    was_on = on;
    mp_line("black screen %s", on ? "ON" : "off");
  }

  SceCtrlData pad;
  memset(&pad, 0, sizeof(pad));
  int held = ksceCtrlPeekBufferPositive(0, &pad, 1) > 0 ? (int)pad.buttons : 0;
  int ps = !!(held & SCE_CTRL_PSBUTTON);
  if (ps && !ps_was) {
    mp_line("PS pressed (buttons 0x%08X), app layer last drawn by pid 0x%X", (unsigned)held, (unsigned)mp_app_pid);
    window_until = t + MP_WINDOW_MS;
    t_sec = 0;
    if (!mp_mode && (held & (SCE_CTRL_RTRIGGER | SCE_CTRL_LTRIGGER))) {
      mp_t_frames = mp_t_errs = mp_t_us_sum = mp_t_us_max = mp_t_skipped = 0;
      mp_t_first_ret = 1;
      mp_mode_until = now_us() + MP_TEST_US;
      mp_mode = held & SCE_CTRL_RTRIGGER ? 'A' : 'B';
      mp_line("test frame %c for 3 s", mp_mode);
    }
  }
  ps_was = ps;

  if (mode_was && !mp_mode) {
    if (mode_was == 'A')
      mp_line("test A done: %u frames swapped, first result 0x%08X, %u errors, %u skipped", mp_t_frames,
              (unsigned)mp_t_first_ret, mp_t_errs, mp_t_skipped);
    else
      mp_line("test B done: %u frames painted, %u us average, %u us max, %u errors, %u skipped", mp_t_frames,
              mp_t_frames ? mp_t_us_sum / mp_t_frames : 0, mp_t_us_max, mp_t_errs, mp_t_skipped);
  }
  mode_was = mp_mode;

  /* SceShell's frames starting and stopping (none for 200 ms = stopped) */
  static unsigned prev_shell, idle;
  unsigned sf = mp_shell_frames;
  if (sf != prev_shell) {
    if (!shell_run)
      mp_line("SceShell frames start");
    shell_run = 1;
    idle = 0;
  } else if (shell_run && ++idle > 10) {
    mp_line("SceShell frames stop");
    shell_run = 0;
  }
  prev_shell = sf;

  if (t < window_until) {
    if (!t_sec)
      t_sec = t;
    if (t - t_sec >= 500) {
      char what[96];
      snprintf(what, sizeof(what), "0.5 s: shell %u frames, %u null, app %u, other %u;", mp_shell_frames - f_shell,
               mp_shell_nulls - f_null, mp_app_frames - f_app, mp_other_frames - f_other);
      mp_input_line(what, calls, last_calls);
      f_shell = mp_shell_frames;
      f_null = mp_shell_nulls;
      f_app = mp_app_frames;
      f_other = mp_other_frames;
      t_sec = t;
    }
  } else if (t - t_sum >= 30000 && shell_pid) {
    t_sum = t;
    char what[96];
    snprintf(what, sizeof(what), "30 s: shell %u frames, %u null, app %u;", mp_shell_frames - f_shell,
             mp_shell_nulls - f_null, mp_app_frames - f_app);
    mp_input_line(what, calls, last_calls);
    f_shell = mp_shell_frames;
    f_null = mp_shell_nulls;
    f_app = mp_app_frames;
    f_other = mp_other_frames;
    for (int i = 0; i < 4; i++)
      if (mp_bases[i])
        mp_line("SceShell frame base %d: %p", i, mp_bases[i]);
  }
  if (++tick % 50 == 0)
    mp_flush();
}
