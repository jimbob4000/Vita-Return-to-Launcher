/* ---- the PS menu, included by main.c (1.5; 1.7: the game's picture
 * behind it, a highlight moved with the d-pad, touch).
 *
 * When the plugin has armed it for a game (rtlMenuArm: a game the launcher
 * started) and PS is pressed briefly while that game is on screen, LiveArea
 * comes to the front as usual, but its frames are swapped for a screen of
 * ours (measured: the display takes our frame with no error and LiveArea
 * keeps running at 60 fps underneath). The screen (menu_layers.h): the
 * game's last frame, blurred and darkened, under the game's icon and name
 * and three rows: Resume game, Quit game, Go to LiveArea. The plugin draws
 * the icon, name and rows (rtlMenuLayer); until it has, a built-in English
 * screen shows. While it shows:
 *   up / down or a touch: move the highlight; ✕ or a tap: the highlighted
 *   row; ○: resume; △: quit; PS (on release) or 30 s: LiveArea.
 * SceShell's button and touch reads are blanked meanwhile (and until every
 * button is released after a choice), so LiveArea underneath acts on none of
 * them. Games' reads are never touched. The plugin collects the choice with
 * rtlMenuPoll and carries out resume and quit; quit starts the black screen
 * here at once, and resume covers LiveArea until the game draws again.
 *
 * A long PS press (the quick menu) and anything outside an armed game leave
 * LiveArea alone. */
#include <psp2kern/registrymgr.h>
#include "menu_layers.h"
#include "menu/menu_layers_en.h"

#define MENU_FB_SIZE 0x200000           /* 960 x 544 x 4, in 256 KiB steps */
#define MENU_SHORT_PRESS_US (600 * 1000) /* longer: the quick menu */
#define MENU_GAME_FRONT_US (400 * 1000)  /* the game drew this recently */
#define MENU_SHELL_IDLE_US (400 * 1000)  /* LiveArea hasn't drawn for this long */
#define MENU_IGNORE_US (300 * 1000)      /* input this soon after it shows */
#define MENU_TIMEOUT_US (30 * 1000 * 1000)
#define MENU_HOLD_MAX_US (2 * 1000 * 1000) /* blanking until release, at most */
#define MENU_RESUME_COVER_MS 3000
#define MENU_STICK_ON 64          /* of 128 from the centre: a move */
#define MENU_STICK_OFF 32         /* back within this: re-armed */
#define MENU_STICK_DELAY_US (450 * 1000)
#define MENU_STICK_REPEAT_US (220 * 1000)
#define MENU_DRAW_COVER_MS 600 /* black from PS release until the menu is drawn */
#define MENU_SRC_MAX_W 1920 /* game frames wider than this: no picture */

/* the layers and the background's working memory, in one block */
#define MO_L 0
#define MO_F (MO_L + ML_L_BYTES)
#define MO_ICON (MO_F + ML_F_BYTES)
#define MO_GRID (MO_ICON + ML_ICON_BYTES)
#define MO_GTMP (MO_GRID + ML_GW * ML_GH * 3)
#define MO_SUMS (MO_GTMP + ML_GW * ML_GH * 3)
#define MO_ROW (MO_SUMS + ML_GW * ML_GH * 3 * 2)
#define MO_SCRATCH (MO_ROW + MENU_SRC_MAX_W * 4) /* ml_compose's */
#define MO_END (MO_SCRATCH + ML_SCRATCH_BYTES)
#define MENU_MEM_SIZE ((MO_END + 0xFFF) & ~0xFFF)

/* Two screens: the one shown (menu_front) is never drawn into; a change is
 * drawn into the other, then they swap (1.7-dev1 drew into the shown one:
 * the highlight seemed to slide). */
static SceUID menu_fb_uid = -1, menu_fb2_uid = -1, menu_mem_uid = -1;
static void *menu_fb, *menu_fb2;
static void *volatile menu_front;
static uintptr_t menu_fb_pa, menu_fb2_pa; /* physical: for screen readers */
static volatile int menu_black_ok;        /* menu_fb2 is all black */
static int menu_sync_y0 = -1, menu_sync_y1; /* rows the hidden screen still lacks */
/* rtlMenuInfo: what touch and timing looked like (1.7-dev2: the log) */
static volatile int mi_touch_samples, mi_touch_n, mi_touch_x, mi_touch_y, mi_peek;
static volatile unsigned mi_capture_us, mi_compose_us, mi_move_us;
/* the front panel as LiveArea itself last read it (mask_out) */
static volatile int sh_touch_n, sh_touch_x, sh_touch_y;
static volatile SceUInt64 sh_touch_t;
/* the left stick's up-down, as LiveArea read it (port 0), and our own read */
static volatile int sh_ly = -1;
static volatile SceUInt64 sh_ly_t;
static volatile int mi_ly_min = 255, mi_ly_max = 0, mi_ly_src; /* 1 LiveArea's, 2 ours */
static unsigned char *menu_mem;
static int menu_ready;
static int menu_err = -2; /* why not ready: -2 no memory, -3 bad image, -4 no input hooks */
static volatile SceUID menu_pid, menu_guid; /* armed game, 0 = off */
static volatile int game_drew;
static int menu_flipped;               /* the first screen swap after opening done */
#define MENU_FLIP_US (100 * 1000)
#ifdef RTL_FLUSH_CHECK
static volatile unsigned fc_swaps, fc_errs, fc_pass, fc_null;
static volatile int fc_err, fc_head, fc_sync, fc_pa_done, fc_pa_ret, fc_pid;
static volatile uintptr_t fc_pa_shell;
#endif
#ifdef RTL_MENU_PROBE
static volatile unsigned mf_swapped, mf_passed, mf_null, mf_size;
#endif               /* the armed game has drawn a frame */
static volatile SceUInt64 menu_cover_until; /* LiveArea hidden until then (0: not) */
static volatile int menu_on;
/* After Resume: the menu stays on screen, as it was, until the game draws
 * again (the resume cover ends), not black (1.8-dev5: ~0.45 s of black). */
static volatile int menu_linger;                /* our screen replaces LiveArea's */
static volatile SceUInt64 menu_since;
static volatile SceUInt64 menu_active_t; /* the last input: the timeout counts from it */
static volatile int menu_pressing;          /* a short PS press may be starting it: mute */
static volatile int menu_choice;             /* for the plugin; 0 = none */
static volatile SceUInt64 menu_hold_until;   /* blank until all keys are up */
static volatile SceUID app_last_pid;         /* last app-layer frame */
static volatile SceUInt64 app_last_t;
static volatile SceUInt64 shell_drew_t;      /* last SceShell frame (LiveArea in front) */
static volatile const void *app_base;        /* ... and where it was, its format and size */
static volatile int app_pitch, app_fmt, app_w, app_h;
static int menu_focus;                       /* the highlighted row */
static int menu_x0 = 260, menu_x1 = 700;     /* the rows' span (touch) */
static int menu_icon_ok;                     /* the plugin gave an icon */
static int menu_bg;                          /* RTL_MENU_BG_*: the last picture */
static const int menu_row_choice[ML_ROWS] = {RTL_MENU_RESUME, RTL_MENU_QUIT, RTL_MENU_LIVEAREA};

/* looked up at run time (taiHEN's module utils), so nothing can stop the
 * plugin loading on a firmware whose tables differ: without one, that part
 * is left out (no picture, no touch) */
int module_get_export_func(SceUID pid, const char *modname, uint32_t libnid, uint32_t funcnid, uintptr_t *func);
static int (*menu_copy_proc)(SceUID pid, void *dst, const void *src, SceSize len); /* ksceKernelCopyFromUserProc */
static int (*menu_touch_peek)(SceUInt32 port, void *data, SceUInt32 n);          /* ksceTouchPeek */

static int menu_is_game(SceUID pid) {
  SceUID p = menu_pid, g = menu_guid;
  return pid && ((p && pid == p) || (g > 0 && pid == g));
}

/* From the display hook, every frame: 1 = handled (result in *ret). */
static int menu_frame(int head, int index, const SceDisplayFrameBuf *p, int sync, int *ret) {
  SceUID pid = ksceKernelGetProcessId();
  if (index == APP_LAYER && p && pid != shell_pid) {
    app_base = p->base;
    app_pitch = (int)p->pitch;
    app_fmt = (int)p->pixelformat;
    app_w = (int)p->width;
    app_h = (int)p->height;
    app_last_pid = pid;
    app_last_t = now_us();
    if (!game_drew && menu_is_game(pid))
      game_drew = 1;
    return 0;
  }
  if (index == SHELL_LAYER && p && pid == shell_pid)
    shell_drew_t = now_us(); /* measured: none while a game is in front */
  if (menu_cover_until && index == SHELL_LAYER && p && pid == shell_pid) {
    if (now_us() < menu_cover_until) { /* LiveArea, while the menu is drawn: black instead */
      shell_shown = 1;
      *ret = TAI_CONTINUE(int, ref, head, index, NULL, sync);
      return 1;
    }
    menu_cover_until = 0;
  }
  if (menu_linger && !on)
    menu_linger = 0; /* the game is back (or the cover timed out) */
#ifdef RTL_MENU_PROBE
  if (menu_on && index == SHELL_LAYER && pid == shell_pid) {
    if (!p)
      mf_null++;
    else if (p->width != ML_W || p->height != ML_H)
      mf_size++;
  }
#endif
  if (!(menu_on || menu_linger) || index != SHELL_LAYER || !p || pid != shell_pid || !menu_ready)
    return 0;
  if (p->width != ML_W || p->height != ML_H)
    return 0; /* not the screen size it was drawn for: LiveArea as is */
  /* Not on the stack: with SceShell's "next frame" sync the display may
   * read this after we return (1.11: the menu showed black or bits of
   * LiveArea, depending only on how the build laid out this function's
   * stack). One per screen, so a swap never changes the one in use. */
  static SceDisplayFrameBuf fbs[2];
  SceDisplayFrameBuf *fbp = &fbs[menu_front == menu_fb2];
  *fbp = *p;
  fbp->base = menu_front;
  fbp->pitch = ML_W;
  fbp->pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  shell_shown = 2;
#ifdef RTL_MENU_PROBE
  mf_swapped++;
#endif
  *ret = TAI_CONTINUE(int, ref, head, index, fbp, sync);
#ifdef RTL_FLUSH_CHECK
  if (!fc_pa_done) { /* the menu's address as SceShell's process sees it */
    fc_pa_done = 1;
    uintptr_t pa = 0;
    fc_pa_ret = ksceKernelVAtoPA(menu_front, &pa);
    fc_pa_shell = pa;
    fc_pid = pid;
  }
  fc_swaps++;
  if (*ret < 0) {
    fc_errs++;
    fc_err = *ret;
  }
  fc_head = head;
  fc_sync = sync;
#endif
  return 1;
}

/* ---- blanking SceShell's input while the menu shows.
 * Measured: SceShell reads sceCtrlPeekBufferPositive(2) and
 * sceTouchPeek(Region). Each hook is a trampoline: unless blanking for
 * SceShell right now, it goes straight on to the real function with every
 * argument untouched. Only then does a C function call it and blank what it
 * returned (these take at most 4 arguments). */
int rtl_mask_now(void) {
  if (!menu_on && !menu_hold_until)
    return 0;
  return shell_pid && ksceKernelGetProcessId() == shell_pid;
}

static const unsigned char ctrl_blank[20] = {0, 0, 0, 0, 128, 128, 128, 128};

static void mask_out(int touch, int port, void *data, int n) {
  if (!data || n <= 0)
    return;
  if (touch && port == 0 && menu_on) { /* the front panel, as LiveArea read it: for our touch */
    unsigned char td[24];
    if (ksceKernelCopyFromUser(td, (char *)data + (n - 1) * 0x90, sizeof(td)) >= 0) {
      sh_touch_n = (int)*(uint32_t *)(td + 12);
      sh_touch_x = *(int16_t *)(td + 18);
      sh_touch_y = *(int16_t *)(td + 20);
      sh_touch_t = now_us();
      mi_touch_samples++;
    }
  }
  if (!touch && port == 0 && menu_on) { /* the stick, as LiveArea read it */
    unsigned char cd[16];
    if (ksceKernelCopyFromUser(cd, (char *)data + (n - 1) * sizeof(SceCtrlData), sizeof(cd)) >= 0) {
      sh_ly = cd[13]; /* SceCtrlData: buttons at 8, lx ly rx ry at 12.. */
      sh_ly_t = now_us();
    }
  }
  if (n > 64)
    n = 64;
  for (int i = 0; i < n; i++) {
    if (touch) {
      static const SceUInt32 zero;
      ksceKernelCopyToUser((char *)data + i * 0x90 + 12 /* SceTouchData: reportNum */, &zero, sizeof(zero));
    } else {
      ksceKernelCopyToUser((char *)data + i * sizeof(SceCtrlData) + 8, ctrl_blank, sizeof(ctrl_blank));
    }
  }
}

#define MASK_N 8
static const struct {
  unsigned lib, nid;
  int touch;
} mask_fn[MASK_N] = {
    {0xD197E3C7, 0xA9C3CED6, 0}, /* sceCtrlPeekBufferPositive */
    {0xD197E3C7, 0x15F81E8C, 0}, /* sceCtrlPeekBufferPositive2 */
    {0xD197E3C7, 0x67E7AB83, 0}, /* sceCtrlReadBufferPositive */
    {0xD197E3C7, 0xC4226A3E, 0}, /* sceCtrlReadBufferPositive2 */
    {0x3E4F4A81, 0xFF082DF0, 1}, /* sceTouchPeek */
    {0x3E4F4A81, 0x04440622, 1}, /* sceTouchPeekRegion */
    {0x3E4F4A81, 0x169A1D58, 1}, /* sceTouchRead */
    {0x3E4F4A81, 0x93B5635B, 1}, /* sceTouchReadRegion */
};
static SceUID mask_hook[MASK_N] = {-1, -1, -1, -1, -1, -1, -1, -1};

#define MASK_TRAMP(n)                                                                            \
  tai_hook_ref_t rtl_mref##n;                                                                    \
  int rtl_mask_c##n(int a, int b, int c, int d) {                                                \
    int r = TAI_CONTINUE(int, rtl_mref##n, a, b, c, d);                                          \
    mask_out(mask_fn[n].touch, a, (void *)b, r);                                                    \
    return r;                                                                                    \
  }                                                                                              \
  int rtl_mask_tramp##n(void);                                                                   \
  __asm__("  .syntax unified\n  .thumb\n  .text\n  .global rtl_mask_tramp" #n "\n"               \
          "  .type rtl_mask_tramp" #n ", %function\n  .thumb_func\nrtl_mask_tramp" #n ":\n"      \
          "  push {r0-r3, ip, lr}\n  bl rtl_mask_now\n  str r0, [sp, #16]\n"                     \
          "  pop {r0-r3, ip, lr}\n  cmp ip, #0\n  bne 2f\n"                                      \
          "  ldr ip, =rtl_mref" #n "\n  ldr ip, [ip]\n  ldr ip, [ip]\n  cmp ip, #0\n  beq 1f\n"  \
          "  ldr ip, [ip, #4]\n  bx ip\n1:\n  ldr ip, =rtl_mref" #n "\n  ldr ip, [ip]\n"         \
          "  ldr ip, [ip, #8]\n  bx ip\n2:\n  b.w rtl_mask_c" #n "\n  .ltorg\n");
MASK_TRAMP(0) MASK_TRAMP(1) MASK_TRAMP(2) MASK_TRAMP(3)
MASK_TRAMP(4) MASK_TRAMP(5) MASK_TRAMP(6) MASK_TRAMP(7)
static tai_hook_ref_t *const mask_refs[MASK_N] = {&rtl_mref0, &rtl_mref1, &rtl_mref2, &rtl_mref3,
                                                  &rtl_mref4, &rtl_mref5, &rtl_mref6, &rtl_mref7};
static int (*const mask_tramps[MASK_N])(void) = {rtl_mask_tramp0, rtl_mask_tramp1, rtl_mask_tramp2,
                                                 rtl_mask_tramp3, rtl_mask_tramp4, rtl_mask_tramp5,
                                                 rtl_mask_tramp6, rtl_mask_tramp7};

/* The display reads memory, not the CPU cache: what is written into the
 * menu's screen is pushed out (1.6-dev1 pasted art that never showed).
 * Looked up at run time (taiHEN's module utils) so nothing can stop the
 * plugin loading on a firmware whose tables differ. */
static void (*menu_dclean)(void *, unsigned int);
static int menu_dclean_tried;

static int menu_dclean_calls;
static void menu_flush(void *p, unsigned len) {
  if (!menu_dclean_tried) {
    menu_dclean_tried = 1;
    uintptr_t f = 0;
    if (module_get_export_func(KERNEL_PID, "SceSysmem", 0x40ECDB0E, 0x103872A5, &f) >= 0 && f)
      menu_dclean = (void (*)(void *, unsigned int))f; /* SceCpuForDriver: ksceKernelDcacheCleanRange */
  }
  if (!menu_dclean)
    return;
  uintptr_t a = (uintptr_t)p & ~(uintptr_t)0x3F, e = ((uintptr_t)p + len + 0x3F) & ~(uintptr_t)0x3F;
  menu_dclean((void *)a, (unsigned int)(e - a));
  menu_dclean_calls++;
}

#ifdef RTL_FLUSH_CHECK
#include <psp2kern/io/fcntl.h>
/* once, after the menu first opens: was the cache clean found and used?
 * (1.11 test: the menu stays invisible in normal builds) */
static int menu_dclean_said;
static SceUInt64 fc_open_t;
static void menu_flush_report(void) {
  if (menu_dclean_said || !menu_on) {
    fc_open_t = 0;
    return;
  }
  if (!fc_open_t)
    fc_open_t = now_us();
  if (now_us() - fc_open_t < 2000000)
    return; /* 2 s after the menu opened */
  menu_dclean_said = 1;
  const volatile uint32_t *f = menu_front;
  char b[320];
  int n = snprintf(b, sizeof(b),
                   "check 2: clean %s, called %d; fb %p pa 0x%08X, fb2 %p pa 0x%08X; front %s; in 2 s %u frames swapped, "
                   "%u errors (last 0x%08X), head %d sync %d; LiveArea's own %u (null %u); px mid %08X; "
                   "in SceShell (pid 0x%X) front VA -> PA 0x%08X (0x%08X)\n",
                   menu_dclean ? "found" : "NOT FOUND", menu_dclean_calls, menu_fb, (unsigned)menu_fb_pa, menu_fb2,
                   (unsigned)menu_fb2_pa, f == menu_fb ? "fb" : f == menu_fb2 ? "fb2" : "?", fc_swaps, fc_errs,
                   (unsigned)fc_err, fc_head, fc_sync, fc_pass, fc_null, f ? f[(ML_H / 2) * ML_W + ML_W / 2] : 0, (unsigned)fc_pid, (unsigned)fc_pa_shell,
                   (unsigned)fc_pa_ret);
  SceUID fd = ksceIoOpen("ux0:data/ReturnToLauncher/kflush.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  if (fd >= 0) {
    ksceIoWrite(fd, b, n);
    ksceIoClose(fd);
  }
}
#endif

static int menu_unrle(const unsigned char *rle, unsigned n, unsigned char *out, unsigned bytes) {
  unsigned o = 0;
  for (unsigned i = 0; i + 2 < n; i += 3) {
    unsigned run = rle[i] + 1u;
    if (o + run * 2 > bytes)
      return 0;
    while (run--) {
      out[o++] = rle[i + 1];
      out[o++] = rle[i + 2];
    }
  }
  return o == bytes;
}

/* the built-in screen: English rows, no icon or name */
static int menu_builtin(void) {
  menu_icon_ok = 0;
  menu_x0 = 260;
  menu_x1 = 700;
  return menu_unrle(menu_l_rle, sizeof(menu_l_rle), menu_mem + MO_L, ML_L_BYTES) &&
         menu_unrle(menu_f_rle, sizeof(menu_f_rle), menu_mem + MO_F, ML_F_BYTES);
}

/* The game's last frame, shrunk, blurred and darkened into the grid
 * (menu_layers.h): read from the game's memory a row at a time, 136 rows. */
static int menu_capture(void) {
  SceUID pid = app_last_pid;
  const char *base = (const char *)app_base;
  int pitch = app_pitch, fmt = app_fmt, w = app_w, h = app_h;
  if (!menu_copy_proc)
    return RTL_MENU_BG_NO_FUNC;
  if (!base || !pid)
    return RTL_MENU_BG_NO_FRAME;
  if (fmt != SCE_DISPLAY_PIXELFORMAT_A8B8G8R8 && fmt != (int)SCE_DISPLAY_PIXELFORMAT_A2B10G10R10)
    return RTL_MENU_BG_FORMAT;
  if (w < 16 || h < 16 || w > MENU_SRC_MAX_W || h > 1088 || pitch < w)
    return RTL_MENU_BG_SIZE;
  uint16_t *sums = (uint16_t *)(menu_mem + MO_SUMS);
  uint32_t *row = (uint32_t *)(menu_mem + MO_ROW);
  memset(sums, 0, ML_GW * ML_GH * 3 * 2);
  for (int gy = 0; gy < ML_GH; gy++)
    for (int k = 0; k < 2; k++) {
      int sy = ml_src_row(gy, k, h);
      if (menu_copy_proc(pid, row, base + (SceSize)sy * (SceSize)pitch * 4, (SceSize)w * 4) < 0)
        return RTL_MENU_BG_READ;
      ml_grid_add(sums, gy, row, w, fmt != SCE_DISPLAY_PIXELFORMAT_A8B8G8R8);
    }
  ml_grid_finish(sums, menu_mem + MO_GRID, menu_mem + MO_GTMP);
  return RTL_MENU_BG_OK;
}

static void menu_paint2(void *fb, void *fb2, int y0, int y1, int xa, int xb) {
  if (y0 < 0)
    y0 = 0;
  if (y1 > ML_H)
    y1 = ML_H;
  if (y0 >= y1)
    return;
  ml_compose(fb, fb2, y0, y1, xa, xb, menu_bg == RTL_MENU_BG_OK ? menu_mem + MO_GRID : NULL, menu_mem + MO_L,
             menu_mem + MO_F, menu_icon_ok ? (const uint32_t *)(menu_mem + MO_ICON) : NULL, menu_focus,
             menu_mem + MO_SCRATCH);
  menu_flush((uint32_t *)fb + y0 * ML_W, (unsigned)((y1 - y0) * ML_W * 4));
  if (fb2)
    menu_flush((uint32_t *)fb2 + y0 * ML_W, (unsigned)((y1 - y0) * ML_W * 4));
}

/* a highlight move: only the rows' width changes */
static void menu_paint(void *fb, int y0, int y1) { menu_paint2(fb, NULL, y0, y1, menu_x0 - 4, menu_x1 + 4); }

static void *menu_back(void) { return menu_front == menu_fb ? menu_fb2 : menu_fb; }

/* The whole screen, in both: before it shows. */
static void menu_paint_all(void) {
  SceUInt64 t0 = now_us();
  menu_front = menu_fb;
  menu_paint2(menu_fb, menu_fb2, 0, ML_H, 0, ML_W); /* both screens at once: no reading back */
  menu_sync_y0 = -1;
  mi_compose_us = (unsigned)(now_us() - t0);
}

/* The hidden screen catches up with the rows the last move changed (one
 * poll later: by then the display has taken the other). */
static void menu_sync(void) {
  if (menu_sync_y0 < 0)
    return;
  menu_paint(menu_back(), menu_sync_y0, menu_sync_y1);
  menu_sync_y0 = -1;
}

static void menu_set_focus(int f) {
  if (f < 0 || f >= ML_ROWS || f == menu_focus)
    return;
  SceUInt64 t0 = now_us();
  menu_sync();
  int a = ml_row_top(menu_focus) - 4, b = ml_row_top(f) - 4, h = ML_ROW_H + 8;
  menu_focus = f;
  void *back = menu_back();
  menu_paint(back, a, a + h); /* the old row, plain */
  menu_paint(back, b, b + h); /* the new one, highlighted */
  menu_front = back;          /* the next frame shows it whole */
  menu_sync_y0 = a < b ? a : b;
  menu_sync_y1 = (a < b ? b : a) + h;
  mi_move_us = (unsigned)(now_us() - t0);
}

static void menu_choose(int c) {
  SceUID g = menu_pid;
  menu_hold_until = now_us() + MENU_HOLD_MAX_US;
  if (c == RTL_MENU_QUIT)
    start(RTL_HIDE_MAX_MS, g); /* black from now until the launcher is back */
  else if (c == RTL_MENU_RESUME) {
    start(MENU_RESUME_COVER_MS, 0); /* until the game draws again */
    tail_mute = 1;                  /* and LiveArea's resume sound after that */
    menu_linger = 1;               /* showing the menu meanwhile, not black */
  }
  menu_on = 0;
  menu_choice = c;
}

/* Touch: a press on a row highlights it, lifting on the same row picks it.
 * Only presses that start after the menu is up count. */
static void menu_touch(int live) {
  static int prev_n, down_row = -1, last_row = -1;
  /* LiveArea reads the panel every frame (measured), and its reads pass
   * through our blanking: what it read (1.7-dev1 asked the panel itself,
   * ksceTouchPeek, and got nothing). The panel directly if LiveArea's
   * reads have stopped. */
  int n = 0, x = 0, y = 0;
  if (now_us() - sh_touch_t < 100 * 1000) {
    n = sh_touch_n;
    x = sh_touch_x;
    y = sh_touch_y;
  } else if (menu_touch_peek) {
    static unsigned char td[0x90]; /* SceTouchData */
    memset(td, 0, sizeof(td));
    mi_peek = menu_touch_peek(0 /* front */, td, 1);
    if (mi_peek > 0) {
      n = (int)*(uint32_t *)(td + 12);
      x = *(int16_t *)(td + 18);
      y = *(int16_t *)(td + 20);
    }
  }
  int row = -1;
  if (n > 0) /* a finger on the panel: still in use */
    menu_active_t = now_us();
  if (n > 0) { /* the first touch: x, y in 0..1919, 0..1087 */
    mi_touch_n = n;
    mi_touch_x = x;
    mi_touch_y = y;
    row = ml_hit(x / 2, y / 2, menu_x0, menu_x1);
  }
  if (!live) {
    prev_n = n > 0 ? -1 : 0; /* a finger already down: wait for it to lift */
    down_row = last_row = -1;
    return;
  }
  if (prev_n < 0) {
    if (n <= 0)
      prev_n = 0;
    return;
  }
  if (n > 0 && prev_n == 0) {
    down_row = last_row = row;
    menu_set_focus(row);
  } else if (n > 0) {
    last_row = row;
  } else if (prev_n > 0) {
    if (down_row >= 0 && last_row == down_row)
      menu_choose(menu_row_choice[down_row]);
    down_row = last_row = -1;
  }
  prev_n = n > 0 ? 1 : 0;
}

/* The system's confirm button (Settings, or the region: ○ on Japanese
 * Vitas): it picks the highlighted row, the other one resumes. */
static unsigned menu_key_ok = SCE_CTRL_CROSS, menu_key_back = SCE_CTRL_CIRCLE;

static void menu_read_buttons(void) {
  int a = 1;
  if (ksceRegMgrGetKeyInt("/CONFIG/SYSTEM", "button_assign", &a) < 0)
    a = 1;
  menu_key_ok = a == 0 ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS;
  menu_key_back = a == 0 ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE;
}

/* From the ps thread, every 20 ms. */
static void menu_poll(void) {
  static int prev;
  static SceUInt64 ps_down;
  if (!menu_ready || (!menu_pid && !menu_on && !menu_hold_until)) {
    prev = 0;
    ps_down = 0;
    menu_pressing = 0;
    return;
  }
  SceCtrlData pad;
  memset(&pad, 0, sizeof(pad));
  int b = ksceCtrlPeekBufferPositive(0, &pad, 1) > 0 ? (int)pad.buttons : 0;
  int rise = b & ~prev, fall = prev & ~b;
  prev = b;
  SceUInt64 t = now_us();

  if (menu_hold_until && (!(b & 0x0001FFFF) || t >= menu_hold_until))
    menu_hold_until = 0; /* every key is up: LiveArea may read them again */

  if (!menu_on) {
    /* LiveArea starts its sound at the press: mute from the press. A long
     * press is the quick menu: unmute before it appears. The game's frame
     * is read now, while it is surely still there (about 20-40 ms). */
    if (rise & SCE_CTRL_PSBUTTON) {
      /* the game is in front: it drew just now, or it drew last and LiveArea
       * isn't drawing (LiveArea draws every frame while in front, measured;
       * a still loading screen, AC III: one game frame, then none for 10 s) */
      /* or it hasn't drawn yet: still starting, and what shows is LiveArea's
       * picture of it (AC III's still loading image, measured: no game frame
       * for 15 s; the last app frame was the launcher's) */
      int game_last = menu_is_game(app_last_pid);
      int front = (game_last && (t - app_last_t < MENU_GAME_FRONT_US || t - shell_drew_t >= MENU_SHELL_IDLE_US)) ||
                  (menu_pid && !game_drew);
      ps_down = menu_pid && !on && front ? t : 0;
#ifdef RTL_MENU_PROBE
      mp_line("PS: game %d, game drew %u ms ago, LiveArea drew %u ms ago, armed %d, hide %d -> %s",
              game_last + 2 * !game_drew, (unsigned)((t - app_last_t) / 1000), (unsigned)((t - shell_drew_t) / 1000),
              menu_pid != 0, on, ps_down ? "menu" : "LiveArea");
#endif
      menu_pressing = ps_down != 0;
      if (ps_down) { /* the game's frame, while it is surely there; the rest at release */
        SceUInt64 t0 = now_us();
        menu_bg = game_last ? menu_capture() : RTL_MENU_BG_NO_FRAME; /* not the launcher's old frame */
        ml_bg_reset();
        mi_capture_us = (unsigned)(now_us() - t0);
      }
    }
    if (ps_down && t - ps_down >= MENU_SHORT_PRESS_US)
      menu_pressing = 0;
    if (fall & SCE_CTRL_PSBUTTON) {
      if (ps_down && t - ps_down < MENU_SHORT_PRESS_US && menu_pid && !on) {
        menu_focus = 0;
        menu_cover_until = now_us() + MENU_DRAW_COVER_MS * 1000ull; /* black, not LiveArea, while drawn */
        menu_black_ok = 0;
        menu_paint_all(); /* sound is muted by now (since the press) */
        menu_since = now_us();
        menu_active_t = menu_since;
        menu_choice = 0;
        menu_touch(0);
        menu_linger = 0;
        menu_flipped = 0;
        menu_on = 1;
        menu_cover_until = 0;
      }
      ps_down = 0;
      menu_pressing = 0;
    }
    return;
  }
  if (!menu_pid) {
    menu_on = 0; /* disarmed or the game ended */
    return;
  }
  if (t - menu_active_t >= MENU_TIMEOUT_US) { /* untouched this long (1.8-dev3 counted from opening) */
    menu_choose(RTL_MENU_LIVEAREA);
    return;
  }
  if (menu_is_game(app_last_pid) && app_last_t > menu_since + MENU_IGNORE_US &&
      t - shell_drew_t >= MENU_SHELL_IDLE_US) {
    /* the game is drawing again and LiveArea (under the menu) isn't: something
     * else resumed it. A loading game can draw a while after PS (AC III:
     * the menu was closed at once, LiveArea showed) while LiveArea also draws. */
    menu_on = 0;
    return;
  }
  menu_sync();
  if (!menu_flipped && t - menu_since >= MENU_FLIP_US) {
    /* Show the other screen once (both hold the same picture): measured
     * 1.11, the first one shown stayed black until a D-pad move switched
     * screens, then the menu appeared. */
    menu_flipped = 1;
    menu_front = menu_back();
  }
  if (t - menu_since < MENU_IGNORE_US) {
    menu_touch(0);
    return;
  }
  /* The left stick: past MENU_STICK_ON from the centre moves once, again
   * every MENU_STICK_REPEAT_US while held; back within MENU_STICK_OFF re-arms.
   * LiveArea's own read if it is reading (ours may not have the stick on). */
  static int stick_dir;
  static SceUInt64 stick_next;
  /* ours only if it reads like a stick (all zeros: no stick data, not "up") */
  int sh_ok = sh_ly >= 0 && t - sh_ly_t < 100 * 1000, own_ok = pad.lx || pad.ly || pad.rx || pad.ry;
  int ly = sh_ok ? sh_ly : own_ok ? pad.ly : 128;
  mi_ly_src = sh_ok ? 1 : own_ok ? 2 : 0;
  if (ly < mi_ly_min)
    mi_ly_min = ly;
  if (ly > mi_ly_max)
    mi_ly_max = ly;
  int sd = ly < 128 - MENU_STICK_ON ? -1 : ly > 128 + MENU_STICK_ON ? 1 : 0;
  int stick_move = 0;
  if (sd && sd != stick_dir) {
    stick_dir = sd;
    stick_move = sd;
    stick_next = t + MENU_STICK_DELAY_US;
  } else if (sd && t >= stick_next) {
    stick_move = sd;
    stick_next = t + MENU_STICK_REPEAT_US;
  } else if (ly > 128 - MENU_STICK_OFF && ly < 128 + MENU_STICK_OFF) {
    stick_dir = 0;
  }
  if ((rise & 0x0001FFFF) || stick_move)
    menu_active_t = t; /* any key or the stick: still in use */
  if ((rise & SCE_CTRL_UP) || stick_move < 0)
    menu_set_focus(menu_focus - 1);
  else if ((rise & SCE_CTRL_DOWN) || stick_move > 0)
    menu_set_focus(menu_focus + 1);
  else if (rise & menu_key_ok)
    menu_choose(menu_row_choice[menu_focus]);
  else if (rise & menu_key_back)
    menu_choose(RTL_MENU_RESUME);
  else if (rise & SCE_CTRL_TRIANGLE)
    menu_choose(RTL_MENU_QUIT);
  else if (fall & SCE_CTRL_PSBUTTON)
    menu_choose(RTL_MENU_LIVEAREA);
  if (menu_on)
    menu_touch(1);
}

/* menu_fb2 cleared to black, the picture screen readers get while
 * SceShell's layer is hidden: from the PS thread, whenever the menu isn't
 * using the screens and no hide is on (ready before the next hide). */
static void menu_black_prepare(void) {
  if (menu_black_ok || on || menu_on || menu_pressing || menu_linger || menu_cover_until || !menu_fb2 ||
      !menu_fb2_pa)
    return;
  uint32_t *px = menu_fb2;
  for (int i = 0; i < ML_W * ML_H; i++)
    px[i] = 0xFF000000;
  menu_flush(menu_fb2, ML_W * ML_H * 4);
  menu_black_ok = 1;
}

static void menu_install(void) {
  menu_fb_uid = ksceKernelAllocMemBlock("rtl_ps_menu", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_CDRAM_RW, MENU_FB_SIZE, NULL);
  if (menu_fb_uid < 0 || ksceKernelGetMemBlockBase(menu_fb_uid, &menu_fb) < 0)
    return; /* no screen: the menu stays off */
  menu_fb2_uid = ksceKernelAllocMemBlock("rtl_ps_menu2", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_CDRAM_RW, MENU_FB_SIZE, NULL);
  if (menu_fb2_uid < 0 || ksceKernelGetMemBlockBase(menu_fb2_uid, &menu_fb2) < 0)
    return;
  menu_front = menu_fb;
  if (ksceKernelVAtoPA(menu_fb, &menu_fb_pa) < 0 || ksceKernelVAtoPA(menu_fb2, &menu_fb2_pa) < 0)
    menu_fb_pa = menu_fb2_pa = 0;
  menu_mem_uid = ksceKernelAllocMemBlock("rtl_ps_menu_layers", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW,
                                         MENU_MEM_SIZE, NULL);
  void *mb = NULL;
  if (menu_mem_uid < 0 || ksceKernelGetMemBlockBase(menu_mem_uid, &mb) < 0)
    return;
  menu_mem = mb;
  if (!menu_builtin()) {
    menu_err = -3;
    return;
  }
  uintptr_t f = 0;
  if (module_get_export_func(KERNEL_PID, "SceSysmem", 0x6F25E18A, 0x605275F8, &f) >= 0 && f)
    menu_copy_proc = (int (*)(SceUID, void *, const void *, SceSize))f;
  f = 0;
  if (module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0xBAD1960B, &f) >= 0 && f)
    menu_touch_peek = (int (*)(SceUInt32, void *, SceUInt32))f;
  int n = 0;
  for (int i = 0; i < MASK_N; i++) {
    mask_hook[i] = taiHookFunctionExportForKernel(KERNEL_PID, mask_refs[i],
                                                  mask_fn[i].touch ? "SceTouch" : "SceCtrl",
                                                  mask_fn[i].lib, mask_fn[i].nid, mask_tramps[i]);
    n += mask_hook[i] >= 0;
  }
  /* without the two LiveArea reads (measured) the menu would let keys through */
  menu_ready = mask_hook[1] >= 0 && mask_hook[5] >= 0;
  menu_err = menu_ready ? 0 : -4 - (n << 4); /* -4, and how many hooks took */
}

static void menu_release(void) {
  menu_ready = 0;
  menu_on = 0;
  menu_hold_until = 0;
  for (int i = 0; i < MASK_N; i++)
    if (mask_hook[i] >= 0)
      taiHookReleaseForKernel(mask_hook[i], *mask_refs[i]);
  if (menu_mem_uid >= 0)
    ksceKernelFreeMemBlock(menu_mem_uid);
  if (menu_fb2_uid >= 0)
    ksceKernelFreeMemBlock(menu_fb2_uid);
  if (menu_fb_uid >= 0)
    ksceKernelFreeMemBlock(menu_fb_uid);
}

int rtlMenuArm(int pid) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  SceUID me = ksceKernelGetProcessId();
  if (shell_pid && me == shell_pid) {
    if (pid > 0) {
      SceUID g = kscePUIDtoGUID(me, pid);
      menu_guid = g > 0 ? g : 0;
      if (pid != menu_pid)
        game_drew = 0;
      menu_pid = pid;
      menu_read_buttons();
    } else {
      menu_pid = menu_guid = 0;
      menu_on = 0;
    }
    r = menu_ready ? 0 : menu_err;
  }
  EXIT_SYSCALL(state);
  return r;
}

/* 1.7: the plugin's art (hide_livearea.h): RTL_MENU_LAYER_L / _F (screen
 * rows y .. y + rows - 1, ML_W x 2 bytes each), _ICON (128 x 128 x 4),
 * _BUILTIN (the built-in screen again), _SPAN (rows from x = y to rows).
 * Four arguments at most: a call from user space passes only r0-r3. */
int rtlMenuLayer(int which, int y, int rows, const void *px) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid && menu_mem) {
    unsigned char *dst = NULL;
    SceSize len = 0;
    r = 0;
    if (menu_on) {
      r = -5;
    } else if (which == RTL_MENU_LAYER_L || which == RTL_MENU_LAYER_F) {
      int b0 = which == RTL_MENU_LAYER_L ? ML_L_Y0 : ML_F_Y0, bh = which == RTL_MENU_LAYER_L ? ML_L_H : ML_F_H;
      if (!px || rows <= 0 || y < b0 || y + rows > b0 + bh)
        r = -2;
      else {
        dst = menu_mem + (which == RTL_MENU_LAYER_L ? MO_L : MO_F) + (y - b0) * ML_W * 2;
        len = (SceSize)rows * ML_W * 2;
      }
    } else if (which == RTL_MENU_LAYER_ICON) {
      if (!px)
        r = -2;
      else {
        dst = menu_mem + MO_ICON;
        len = ML_ICON_BYTES;
      }
    } else if (which == RTL_MENU_LAYER_BUILTIN) {
      r = menu_builtin() ? 0 : -3;
    } else if (which == RTL_MENU_LAYER_SPAN) {
      if (y < 0 || rows > ML_W || y >= rows)
        r = -2;
      else {
        menu_x0 = y;
        menu_x1 = rows;
      }
    } else {
      r = -2;
    }
    if (dst && ksceKernelCopyFromUser(dst, px, len) < 0)
      r = -4;
    else if (dst && which == RTL_MENU_LAYER_ICON)
      menu_icon_ok = 1;
  }
  EXIT_SYSCALL(state);
  return r;
}

/* the choice | RTL_MENU_SHOWING | the last picture's RTL_MENU_BG_* << 16
 * | the game frame's pixel format's top byte << 20 */
int rtlMenuPoll(void) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid) {
    r = menu_choice | (menu_on ? RTL_MENU_SHOWING : 0) | ((menu_bg & 0xF) << 16) |
        ((((unsigned)app_fmt >> 24) & 0xFF) << 20);
    menu_choice = 0;
  }
  EXIT_SYSCALL(state);
  return r;
}

/* 1.8 (0x0108): what touch and timing looked like, for the log:
 * RTL_MENU_INFO_* (hide_livearea.h). */
int rtlMenuInfo(int k) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid) {
    switch (k) {
    case 0: r = (menu_touch_peek ? 1 : 0) | (menu_copy_proc ? 2 : 0); break;
    case 1: r = mi_touch_samples; break;
    case 2: r = mi_touch_n; break;
    case 3: r = mi_touch_x; break;
    case 4: r = mi_touch_y; break;
    case 5: r = mi_peek; break;
    case 6: r = (int)mi_capture_us; break;
    case 7: r = (int)mi_compose_us; break;
    case 8: r = (int)mi_move_us; break;
    case 9: r = mi_ly_min | mi_ly_max << 8 | mi_ly_src << 16; break;
    default: break;
    }
  }
  EXIT_SYSCALL(state);
  return r;
}
