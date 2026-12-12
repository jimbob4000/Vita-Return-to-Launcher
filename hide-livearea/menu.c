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
static const uint8_t *menu_row(int k, int y); /* L and F a row at a time (below) */
#define ML_L_ROW(L, y) ((void)(L), menu_row(0, (y)))
#define ML_F_ROW(F, y) ((void)(F), menu_row(1, (y)))
static int menu_strip;   /* 1: ml_compose writes into a strip of full-size rows (smaller screens) */
static int menu_strip_y; /* the strip's first row */
/* Off the screen (a highlight move): drawn into menu_to, a rectangle of the
 * screen stride wide whose top-left is screen pixel (ox, oy), then copied
 * onto the screen at once (one screen: drawn on it directly, the rows were
 * seen being redrawn, 1.11-dev25). */
static struct {
  uint32_t *p; /* NULL: the screen itself */
  int stride, ox, oy;
} menu_to;
static inline uint32_t *menu_dst_row(uint32_t *fb, int y);
#define ML_DST_ROW(fb, y) menu_dst_row((fb), (y))
#include "menu_layers.h"
static inline uint32_t *menu_dst_row(uint32_t *fb, int y) {
  if (menu_strip)
    return fb + (y - menu_strip_y) * ML_W;
  if (menu_to.p) /* x from ox on: the pointer may start before the rectangle, inside the same block */
    return menu_to.p + (y - menu_to.oy) * menu_to.stride - menu_to.ox;
  return fb + y * ML_W;
}
#include "menu/menu_layers_en.h"

/* 1.11-dev23: when 2 MB isn't free at the press (emulators: FAKE-08,
 * DaedalusX64, DS Vita often left none), a half-size screen the display
 * stretches to the full screen: drawn full size two rows at a time, each
 * 2 x 2 pixels averaged into one. */
#define MENU_HW 480
#define MENU_HP 512 /* its rows in memory: the display refused a pitch of 480 (0x80290001, 1.11-dev24); 64-pixel steps */
#define MENU_HH 272
/* 1.11-dev27: before half size, three-quarter size (720 x 408, one of the
 * display's own sizes): every 4 x 4 full-size pixels make 3 x 3, area
 * weighted. About 1.2 MB instead of 2 MB; sharper than half size. */
#define MENU_MW 720
#define MENU_MP 768 /* 64-pixel steps */
#define MENU_MH 408
enum { MENU_SIZE_FULL, MENU_SIZE_HALF, MENU_SIZE_MID };
/* The working memory (MENU_MEM_SIZE) shares the screen's block, right
 * after the picture: 1.11-dev23 asked for it apart (kernel root memory),
 * and in FAKE-08 and DaedalusX64 the screen was had but that wasn't.
 * 1.11-dev33 tries it apart once more, with the full-size screen alone
 * (menu_screens_get): in FAKE-08 the working memory alone was had there,
 * the off-screen area with it wasn't; failing that, the tiers below. */
#define MENU_FB_AREA (((ML_W * ML_H * 4) + 0xFFF) & ~0xFFF)
#define MENU_HALF_AREA (((MENU_HP * MENU_HH * 4) + 0xFFF) & ~0xFFF)
#define MENU_MID_AREA (((MENU_MP * MENU_MH * 4) + 0xFFF) & ~0xFFF)
/* ... and after it the off-screen area for a highlight move: the old row and
 * the new one, rows up to MENU_STAGE_W wide (wider: drawn on the screen) */
#define MENU_STAGE_W 640
#define MENU_STAGE_FULL (((2 * (ML_ROW_H + 8) * MENU_STAGE_W * 4) + 0xFFF) & ~0xFFF)
/* smaller screens: each band is widened to whole 2- or 4-pixel groups */
#define MENU_STAGE_HALF (((2 * ((ML_ROW_H + 8 + 2) / 2) * (MENU_STAGE_W / 2) * 4) + 0xFFF) & ~0xFFF)
#define MENU_STAGE_MID (((2 * ((ML_ROW_H + 8 + 6) * 3 / 4) * (MENU_STAGE_W * 3 / 4) * 4) + 0xFFF) & ~0xFFF)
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

/* 1.11: memory. Held all the time (menu_art_mem, about 176 KB): the
 * plugin's art, L and F compressed as they arrive, and the icon. Held only
 * from a PS press until the menu has closed (menu_mem, about 125 KB): where
 * each row of L and F starts, one row of each unpacked at a time, and the
 * background's working memory (1.11-dev20 unpacked L and F whole, 1.1 MB:
 * in FAKE-08 that no longer fitted beside the screen), in one block with
 * the screen (2 MB, else half size, 512 KB; video memory, else main memory
 * in one piece), given back once the display has stopped using it
 * (menu_screens_tidy). Measured: two screens
 * held from boot (1.11-dev18, 4 MB of video memory) broke AC III even
 * without capture (screens missing, then a crash; with the menu off it
 * played on); two at the press were refused (1.11-dev17), but one 2 MB
 * block was free at every press (1.11-dev18-fbprobe: FAKE-08 main memory,
 * AC III video memory). Measured 1.11-dev13: the
 * whole 1.2 MB held from boot left too little kernel memory for AC III
 * with udcd_uvc capturing (the game failed to load, C1-9322-6, or the Vita
 * restarted); without it, it loaded. If it can't be had at a press, the
 * press is LiveArea's, as without the menu. */
#define ART_L_MAX 0x10000 /* measured with the Mac preview: 19-29 KB, any language */
#define ART_F_MAX 0xC000  /* 12-16 KB */
#define ART_ICON 0
#define ART_RLE_L (ART_ICON + ML_ICON_BYTES)
#define ART_RLE_F (ART_RLE_L + ART_L_MAX)
#define ART_MEM_SIZE (((ART_RLE_F + ART_F_MAX) + 0xFFF) & ~0xFFF)
/* the menu's working memory, in one block */
#define MO_L 0                          /* one row of L, unpacked */
#define MO_F (MO_L + ML_W * 2)          /* one of F */
#define MO_LIDX (MO_F + ML_W * 2)       /* where each row starts in L's runs */
#define MO_FIDX (MO_LIDX + ML_L_H * 4)  /* ... and in F's */
#define MO_STRIP (MO_FIDX + ML_F_H * 4)  /* four full-size rows, for the smaller screens */
#define MO_GRID (MO_STRIP + ML_W * 4 * 4)
#define MO_GTMP (MO_GRID + ML_GW * ML_GH * 3)
#define MO_SUMS (MO_GTMP + ML_GW * ML_GH * 3)
#define MO_ROW (MO_SUMS + ML_GW * ML_GH * 3 * 2)
#define MO_SCRATCH (MO_ROW + MENU_SRC_MAX_W * 4) /* ml_compose's */
#define MO_END (MO_SCRATCH + ML_SCRATCH_BYTES)
#define MENU_MEM_SIZE ((MO_END + 0xFFF) & ~0xFFF)

/* One screen (1.11-dev19): menu_fb2 and menu_front are the same block, and
 * a highlight move draws into the screen shown (1.7-dev1 did too: the
 * highlight seemed to slide; rows are now drawn into memory first, then
 * copied). Two (1.8-1.11-dev18) needed memory a game can miss. */
static SceUID menu_fb_uid = -1, menu_fb2_uid = -1;
static void *menu_fb, *menu_fb2;
static void *volatile menu_front;
static uintptr_t menu_fb_pa, menu_fb2_pa; /* physical: for screen readers */
static volatile int menu_black_ok;        /* menu_fb2 is all black */
static volatile int menu_half;            /* the screen's size: MENU_SIZE_FULL, _HALF (480 x 272), _MID (720 x 408) */
static SceSize menu_fb_area;              /* the screen's size in its block */
static int pr_force_half;
static volatile int bt_cover;
static volatile int bt_kept;
static SceUID menu_evf = -1; /* set when a choice waits for the plugin (rtlMenuWait) */
static int (*gf_tget)(SceUInt32, SceUInt32 *);
static int (*gf_tset)(SceUInt32, SceUInt32);
static int (*gf_tregion)(SceUInt32, void *, SceUInt32, int);
static int gf_on; /* PROBE: the menu drawn on the paused game's own frame */
static int (*gf_tenable)(SceUInt32, int);
/* PROBE dev52: the touch driver's own callback (ksceTouchSetCtrlpCallback, SceTouchForDriver 0x628D9324):
 * called with each panel's sample before it is handed to any process, so it sees the finger whoever is
 * in front. Read only, while the menu is on the game's frame. Once set it stays until restart. */
static int (*cp_set)(void *);
static int cp_ret = 1, cp_ok;
static volatile int cp_calls, cp_seq, cp_n, cp_x, cp_y;
static volatile uint32_t cp_t;
static volatile uint32_t cp_raw[10]; /* PROBE dev54: bytes 0..39 of the last front sample */
static volatile int cp_calls0, cp_calls1; /* when the last front sample came (low 32 bits of the system time) */
static void cp_cb(int port, void *d) { /* in the touch driver: no waiting, no logging */
  cp_calls++;
  if (port == 0)
    cp_calls0++;
  else
    cp_calls1++;
  if (port != 0 || !d || !gf_on)
    return;
  const unsigned char *t = d;
  for (int i = 0; i < 10; i++)
    cp_raw[i] = ((const uint32_t *)d)[i];
  cp_n = (int)*(const uint32_t *)(t + 12);
  cp_x = *(const int16_t *)(t + 18);
  cp_y = *(const int16_t *)(t + 20);
  cp_t = (uint32_t)ksceKernelGetSystemTimeWide();
  cp_seq++;
} /* PROBE dev49: ksceTouchSetEnableFlag */
static int gf_treg = -1; /* the region read that gave touches */
static void pr_log(const char *fmt, ...);
static volatile int bt_drop_req, bt_drop_ret; /* PROBE: the cover taken off by SceShell itself (rtlShellService) */
static volatile SceUInt64 bt_drop_t;
static volatile int bt_ghost; /* PROBE dev44: the see-through cover still SceShell's frame: kept until SceShell sets its layer again */ /* PROBE: SceShell emptied its layer, the cover kept */
static volatile SceUID bt_mute_pid; /* PROBE: the game's sound zeroed (main.c, m_output) */
static int gf_choice;
static const char *gf_why = "?"; /* PROBE dev54: what picked the choice */
static void gf_set_focus(int f); /* PROBE: the bounce cover shows over LiveArea */ /* PROBE: the bounce cover takes the smallest screen */
static unsigned char *menu_work_base;     /* the working memory: in the screen's block, or a block of its own */
static SceUID menu_work_uid = -1;         /* that block of its own, from the kernel's memory (1.11-dev33) */
static uint32_t *menu_stage;              /* the off-screen area, NULL if the block has none */
static volatile int mi_frame_err;         /* the display's answer to our half-size screen, if an error */
static inline int menu_fb_w(void) { return menu_half == MENU_SIZE_HALF ? MENU_HW : menu_half ? MENU_MW : ML_W; }
static inline int menu_fb_pitch(void) { return menu_half == MENU_SIZE_HALF ? MENU_HP : menu_half ? MENU_MP : ML_W; }
static inline int menu_fb_h(void) { return menu_half == MENU_SIZE_HALF ? MENU_HH : menu_half ? MENU_MH : ML_H; }
/* full-size pixels in a group (each way), and the screen's pixels they make */
static inline int menu_sz_g(void) { return menu_half == MENU_SIZE_HALF ? 2 : menu_half ? 4 : 1; }
static inline int menu_sz_o(void) { return menu_half == MENU_SIZE_MID ? 3 : 1; }
/* SceShell's layer: whether its last frame was one of our screens (1) or
 * anything else (LiveArea's own, or none), since when (menu_layer_t), its
 * head; and when the screens were taken */
static volatile int menu_layer_ours, menu_head;
static volatile SceUInt64 menu_layer_t, menu_screens_t;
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
static unsigned char *menu_mem;      /* working memory: from a PS press until the menu closes */
static unsigned char *menu_art_mem;  /* the plugin's art, compressed, and the icon */
static SceUID menu_art_uid = -1;
static volatile unsigned mi_nomem;   /* PS presses left to LiveArea: no working memory */
static volatile int mi_err_work, mi_err_fb, mi_fb_kind; /* why (the last refusal); the screens' memory: 1 video, 2 main */
/* the plugin's L and F as it sends them, compressed like the built-in ones
 * (compressed as it arrives): a band at a time, top to bottom */
static struct {
  unsigned len, cap;
  int next_y, done, full;
  unsigned run;
  unsigned char a, g;
} menu_art[2];
static int menu_art_ok; /* both complete and the span given: use them, else the built-in screen */
static int menu_ready;
static int menu_err = -2; /* why not ready: -2 no memory, -3 bad image, -4 no input hooks */
static volatile SceUID menu_pid, menu_guid; /* armed game, 0 = off */
static volatile int game_drew;
static int menu_flipped;               /* the first screen swap after opening done */
#define MENU_FLIP_US (100 * 1000)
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
  if (index == SHELL_LAYER && pid == shell_pid) {
    menu_head = head;
    if (menu_layer_ours) { /* unless one of ours goes again, below */
      menu_layer_ours = 0;
      menu_layer_t = now_us();
    }
  }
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
  if (bt_cover && index == SHELL_LAYER && !p && pid == shell_pid && menu_ready && menu_fb) {
    /* PROBE: SceShell empties its layer as the game comes back (1.11-dev40: the game's
     * own frames showed there for ~0.1 s): the cover stays until the menu is drawn */
    static SceDisplayFrameBuf cf;
    memset(&cf, 0, sizeof(cf));
    cf.size = sizeof(cf);
    cf.base = menu_front;
    cf.pitch = (unsigned)menu_fb_pitch();
    cf.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    cf.width = (unsigned)menu_fb_w();
    cf.height = (unsigned)menu_fb_h();
    shell_shown = 2;
    menu_layer_ours = 1;
    menu_layer_t = now_us();
    bt_kept++;
    *ret = TAI_CONTINUE(int, ref, head, index, &cf, sync);
    return 1;
  }
  if (!(menu_on || menu_linger || bt_cover) || index != SHELL_LAYER || !p || pid != shell_pid || !menu_ready || !menu_fb)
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
  fbp->pitch = (unsigned)menu_fb_pitch();
  fbp->width = (unsigned)menu_fb_w(); /* half size: the display stretches it */
  fbp->height = (unsigned)menu_fb_h();
  fbp->pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  shell_shown = 2;
  if (!menu_layer_ours) {
    menu_layer_ours = 1;
    menu_layer_t = now_us();
  }
  *ret = TAI_CONTINUE(int, ref, head, index, fbp, sync);
  if (*ret < 0 && menu_half)
    mi_frame_err = *ret;
  return 1;
}

/* ---- blanking SceShell's input while the menu shows.
 * Measured: SceShell reads sceCtrlPeekBufferPositive(2) and
 * sceTouchPeek(Region). Each hook is a trampoline: unless blanking for
 * SceShell right now, it goes straight on to the real function with every
 * argument untouched. Only then does a C function call it and blank what it
 * returned (these take at most 4 arguments). */
static volatile int sh_tcalls, sh_treps;
static int (*sh_text)(SceUInt32, void *, SceUInt32, int); /* PROBE dev51: sceTouchPeekRegionExt (the system dialogs' read over a game) */
static volatile int sh_text_r = 99, sh_text_n, sh_text_reg = 0x81, sh_text_calls; /* PROBE dev50: SceShell's touch reads while the menu is on the game's frame */
int rtl_mask_now(void) {
  if (!menu_on && !menu_hold_until && !gf_on)
    return 0;
  return shell_pid && ksceKernelGetProcessId() == shell_pid;
}

static const unsigned char ctrl_blank[20] = {0, 0, 0, 0, 128, 128, 128, 128};

static void mask_out(int touch, int port, void *data, int n) {
  if (!data || n <= 0)
    return;
  if (gf_on) { /* PROBE dev50: the menu on the game's frame: what SceShell reads, nothing blanked */
    if (touch && port == 0 && sh_text) { /* PROBE dev51: the system's read, in SceShell's own call */
      int er = sh_text(0, data, 1, sh_text_reg);
      sh_text_calls++;
      if (er < 0 && sh_text_reg == 0x81 && sh_text_calls > 20)
        sh_text_reg = 0x80; /* the other guess, if 0x81 is refused */
      sh_text_r = er;
    }
    if (touch && port == 0) {
      unsigned char td[24];
      sh_tcalls++;
      if (ksceKernelCopyFromUser(td, (char *)data + (sh_text ? 0 : (n - 1) * 0x90), sizeof(td)) >= 0) {
        sh_touch_n = (int)*(uint32_t *)(td + 12);
        sh_touch_x = *(int16_t *)(td + 18);
        sh_touch_y = *(int16_t *)(td + 20);
        sh_touch_t = now_us();
        if (sh_touch_n > 0)
          sh_treps++;
        sh_text_n = sh_touch_n;
      }
      static const SceUInt32 zero;
      ksceKernelCopyToUser((char *)data + 12, &zero, sizeof(zero)); /* SceShell itself sees no touch */
    }
    return;
  }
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
}


/* L and F stay compressed (runs of run-1, a, g); the menu unpacks a row
 * when it draws it. Indexed at a press: for each row, the run its first
 * pixel is in (byte offset << 8) and how many of that run's pixels belong
 * to the rows before (< 256). 0 if the runs don't cover the layer exactly. */
static const unsigned char *menu_rle_src[2];
static unsigned menu_rle_n[2];
static int menu_row_have[2] = {-1, -1}; /* the row unpacked now */

static int menu_row_index(int k, const unsigned char *rle, unsigned n) {
  int rows = k ? ML_F_H : ML_L_H, r = 0;
  uint32_t *idx = (uint32_t *)(menu_mem + (k ? MO_FIDX : MO_LIDX));
  unsigned px = 0;
  for (unsigned i = 0; i + 2 < n; i += 3) {
    unsigned run = rle[i] + 1u;
    while (r < rows && (unsigned)r * ML_W < px + run) {
      idx[r] = (uint32_t)(i << 8) | ((unsigned)r * ML_W - px);
      r++;
    }
    px += run;
  }
  menu_rle_src[k] = rle;
  menu_rle_n[k] = n;
  menu_row_have[k] = -1;
  return r == rows && px == (unsigned)rows * ML_W;
}

static const uint8_t *menu_row(int k, int y) {
  unsigned char *out = menu_mem + (k ? MO_F : MO_L);
  int r = y - (k ? ML_F_Y0 : ML_L_Y0);
  if (r == menu_row_have[k])
    return out;
  uint32_t e = ((const uint32_t *)(menu_mem + (k ? MO_FIDX : MO_LIDX)))[r];
  const unsigned char *s = menu_rle_src[k];
  unsigned i = e >> 8, skip = e & 0xFF, o = 0, n = menu_rle_n[k];
  while (o < ML_W * 2 && i + 2 < n) {
    unsigned run = s[i] + 1u - skip;
    unsigned char a = s[i + 1], g = s[i + 2];
    skip = 0;
    while (run-- && o < ML_W * 2) {
      out[o++] = a;
      out[o++] = g;
    }
    i += 3;
  }
  while (o < ML_W * 2) /* short: transparent (the index checked it covers) */
    out[o++] = 0;
  menu_row_have[k] = r;
  return out;
}

/* the built-in screen: English rows, no icon or name */
static void menu_builtin(void) {
  menu_art_ok = 0;
  menu_icon_ok = 0;
  menu_x0 = 260;
  menu_x1 = 700;
  for (int k = 0; k < 2; k++) {
    menu_art[k].len = menu_art[k].run = 0;
    menu_art[k].done = menu_art[k].full = 0;
    menu_art[k].next_y = k ? ML_F_Y0 : ML_L_Y0;
  }
}

static int menu_art_flush(int k) {
  if (!menu_art[k].run)
    return 1;
  unsigned char *o = menu_art_mem + (k ? ART_RLE_F : ART_RLE_L) + menu_art[k].len;
  if (menu_art[k].len + 3 > menu_art[k].cap) {
    menu_art[k].full = 1;
    return 0;
  }
  o[0] = (unsigned char)(menu_art[k].run - 1);
  o[1] = menu_art[k].a;
  o[2] = menu_art[k].g;
  menu_art[k].len += 3;
  menu_art[k].run = 0;
  return 1;
}

/* Band y .. y + rows - 1 of L (k 0) or F (1), from the plugin: 0, or -2 out
 * of order, -4 unreadable, -6 too big compressed (the plugin then sends
 * the built-in screen again). */
static int menu_art_band(int k, int y, int rows, const unsigned char *px) {
  static unsigned char line[ML_W * 2];
  int b0 = k ? ML_F_Y0 : ML_L_Y0, bh = k ? ML_F_H : ML_L_H;
  if (y == b0) { /* a new layer */
    menu_art_ok = 0;
    menu_art[k].len = menu_art[k].run = 0;
    menu_art[k].done = menu_art[k].full = 0;
    menu_art[k].next_y = b0;
  }
  if (y != menu_art[k].next_y || menu_art[k].done)
    return -2;
  for (int r = 0; r < rows; r++) {
    if (ksceKernelCopyFromUser(line, px + (SceSize)r * ML_W * 2, sizeof(line)) < 0)
      return -4;
    for (int x = 0; x < ML_W; x++) {
      unsigned char a = line[x * 2], g = line[x * 2 + 1];
      if (menu_art[k].run && menu_art[k].run < 256 && a == menu_art[k].a && g == menu_art[k].g) {
        menu_art[k].run++;
        continue;
      }
      if (!menu_art_flush(k))
        return -6;
      menu_art[k].a = a;
      menu_art[k].g = g;
      menu_art[k].run = 1;
    }
  }
  menu_art[k].next_y = y + rows;
  if (menu_art[k].next_y == b0 + bh) {
    if (!menu_art_flush(k))
      return -6;
    menu_art[k].done = 1;
  }
  return 0;
}

/* The working memory, with where each row of L and F starts: at a PS
 * press, in the screen's block (menu_screens_get first). 0: none. */
static int menu_work_get(void) {
  if (menu_mem)
    return 1;
  if (!menu_fb || !menu_work_base) {
    mi_err_work = -1;
    return 0;
  }
  menu_mem = menu_work_base;
  int ok = menu_art_ok && menu_row_index(0, menu_art_mem + ART_RLE_L, menu_art[0].len) &&
           menu_row_index(1, menu_art_mem + ART_RLE_F, menu_art[1].len);
  if (!ok) { /* the built-in rows (their span too) */
    if (menu_art_ok) {
      menu_x0 = 260;
      menu_x1 = 700;
    }
    menu_row_index(0, menu_l_rle, sizeof(menu_l_rle));
    menu_row_index(1, menu_f_rle, sizeof(menu_f_rle));
  }
  return 1;
}

/* One screen: video memory, or else main memory in one physical piece
 * (what udcd_uvc's capture buffer uses; the display reads either). */
#define MENU_FB_MAIN_TYPE 0x10208006 /* kernel, physically contiguous, read-write */
static SceUID menu_fb_alloc(const char *name, SceSize size, int kind) {
  SceUID u = ksceKernelAllocMemBlock(name, SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_CDRAM_RW, (size + 0x3FFFF) & ~0x3FFFF,
                                     NULL); /* video memory: in 256 KiB steps */
  if (u >= 0) {
    mi_fb_kind |= 1 | kind;
    return u;
  }
  mi_err_fb = u;
  SceKernelAllocMemBlockKernelOpt opt;
  memset(&opt, 0, sizeof(opt));
  opt.size = sizeof(opt);
  opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_PHYCONT | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
  opt.alignment = size >= 0x40000 ? 0x40000 : 0x1000;
  u = ksceKernelAllocMemBlock(name, MENU_FB_MAIN_TYPE, size, &opt);
  if (u >= 0)
    mi_fb_kind |= 2 | kind;
  else
    mi_err_fb = u;
  return u;
}

/* The screen, at a PS press. 0: none. */
static int menu_screens_get(void) {
  if (menu_fb)
    return 1;
  mi_fb_kind = 0;
  mi_err_fb = 0;
  mi_frame_err = 0;
  /* 1.11-dev33: first the full-size screen alone (2040 KB in one piece),
   * with the working memory and the off-screen area in a block of the
   * kernel's own memory, not the one games share. Measured in FAKE-08:
   * 2048-2111 KB free in one piece, 2048 KB in all: the screen fits, the
   * screen with the rest in one block (about 2.5 MB) didn't. */
  if (!pr_force_half) {
    SceUID us = menu_fb_alloc("rtl_ps_menu", MENU_FB_AREA, 64);
    if (us >= 0) {
      SceSize st = MENU_STAGE_FULL;
      SceUID uw = ksceKernelAllocMemBlock("rtl_ps_menu_work", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW,
                                          MENU_MEM_SIZE + st, NULL);
      if (uw < 0) {
        st = 0; /* moves drawn on screen */
        uw = ksceKernelAllocMemBlock("rtl_ps_menu_work", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, MENU_MEM_SIZE, NULL);
      }
      void *bs = NULL, *bw = NULL;
      uintptr_t ps = 0;
      if (uw >= 0 && ksceKernelGetMemBlockBase(us, &bs) >= 0 && ksceKernelVAtoPA(bs, &ps) >= 0 &&
          ksceKernelGetMemBlockBase(uw, &bw) >= 0) {
        if (!st)
          mi_fb_kind |= 8;
        menu_fb_uid = us;
        menu_fb2_uid = -1;
        menu_work_uid = uw;
        menu_half = MENU_SIZE_FULL;
        menu_fb_area = MENU_FB_AREA;
        menu_work_base = bw;
        menu_stage = st ? (uint32_t *)((char *)bw + MENU_MEM_SIZE) : NULL;
        menu_fb_pa = menu_fb2_pa = ps;
        menu_black_ok = 0;
        menu_front = bs;
        menu_fb2 = bs;
        menu_fb = bs;
        menu_screens_t = now_us();
        return 1;
      }
      if (uw >= 0)
        ksceKernelFreeMemBlock(uw);
      ksceKernelFreeMemBlock(us);
      mi_fb_kind = 0;
    }
  }
  /* full size with the off-screen area, without it, then three-quarter
   * size and half size the same, each in one block */
  static const struct { SceSize area, stage; int half; } tier[6] = {
      {MENU_FB_AREA, MENU_STAGE_FULL, MENU_SIZE_FULL}, {MENU_FB_AREA, 0, MENU_SIZE_FULL},
      {MENU_MID_AREA, MENU_STAGE_MID, MENU_SIZE_MID},  {MENU_MID_AREA, 0, MENU_SIZE_MID},
      {MENU_HALF_AREA, MENU_STAGE_HALF, MENU_SIZE_HALF}, {MENU_HALF_AREA, 0, MENU_SIZE_HALF}};
  SceUID u1 = -1;
  int i;
  for (i = pr_force_half ? 5 : 0; i < 6 && u1 < 0; i++)
    u1 = menu_fb_alloc(tier[i].half ? "rtl_ps_menu_small" : "rtl_ps_menu", tier[i].area + MENU_MEM_SIZE + tier[i].stage,
                       (tier[i].half == MENU_SIZE_HALF ? 4 : tier[i].half == MENU_SIZE_MID ? 16 : 0) |
                           (tier[i].stage ? 0 : 8));
  if (u1 < 0)
    return 0;
  i--;
  int half = tier[i].half;
  void *b1 = NULL;
  uintptr_t p1 = 0;
  if (ksceKernelGetMemBlockBase(u1, &b1) < 0 || ksceKernelVAtoPA(b1, &p1) < 0) {
    ksceKernelFreeMemBlock(u1);
    return 0;
  }
  menu_fb_uid = u1;
  menu_fb2_uid = -1;
  menu_half = half;
  menu_fb_area = tier[i].area;
  menu_work_uid = -1;
  menu_work_base = (unsigned char *)b1 + tier[i].area;
  menu_stage = tier[i].stage ? (uint32_t *)((char *)b1 + tier[i].area + MENU_MEM_SIZE) : NULL;
  menu_fb_pa = menu_fb2_pa = p1;
  menu_black_ok = 0;
  menu_front = b1;
  menu_fb2 = b1;
  menu_fb = b1;
  menu_screens_t = now_us();
  return 1;
}

/* Gives the screen back once nothing can show it: the menu is closed and
 * SceShell's layer has had something else since our last frame (its own
 * frame, or none in a hide), 200 ms ago. */
#define MENU_SCREENS_FREE_US (200 * 1000)
static void menu_screens_tidy(void) {
  if (menu_linger && !on)
    menu_linger = 0; /* the game is back: also here, as the display hook
                      * only clears it on a LiveArea frame, and LiveArea
                      * doesn't draw while the game is in front (1.11-dev19
                      * kept the screen through play after a Resume, and AC
                      * III crashed) */
  if (!menu_fb || menu_on || menu_pressing || menu_linger || menu_cover_until || bt_cover)
    return;
  SceUInt64 t = now_us(), since = menu_layer_t;
  if (bt_ghost && menu_layer_ours)
    return; /* PROBE: still SceShell's frame (see-through): kept until SceShell sets its layer */
  if (menu_layer_ours) {
    if (t - since < MENU_SCREENS_FREE_US + 100 * 1000)
      return;
    TAI_CONTINUE(int, ref, menu_head, SHELL_LAYER, NULL, 1); /* LiveArea isn't drawing: empty its layer */
    shell_shown = 0;
    menu_layer_ours = 0;
    menu_layer_t = now_us();
    return; /* given back at a later poll */
  }
  if (since >= menu_screens_t && t - since < MENU_SCREENS_FREE_US)
    return; /* moved off ours just now: a few vblanks more */
  if (bt_ghost)
    pr_log("cover given back (SceShell set its layer again)\n");
  bt_ghost = 0;
  SceUID u1 = menu_fb_uid, uw = menu_work_uid;
  menu_mem = NULL; /* it was in this block, or in uw */
  menu_work_base = NULL;
  menu_work_uid = -1;
  menu_fb_area = 0;
  menu_stage = NULL;
  menu_fb = menu_fb2 = NULL;
  menu_front = NULL;
  menu_fb_pa = menu_fb2_pa = 0;
  menu_black_ok = 0;
  menu_fb_uid = menu_fb2_uid = -1;
  ksceKernelFreeMemBlock(u1);
  if (uw >= 0)
    ksceKernelFreeMemBlock(uw);
}

/* Gives it back once the menu is done with it: only the PS thread draws. */
static void menu_work_put(void) {
  menu_mem = NULL; /* part of the screen's block, given back with it */
}

/* The game's last frame, shrunk, blurred and darkened into the grid
 * (menu_layers.h): read from the game's memory a row at a time, 136 rows. */
static int menu_capture(void) {
  SceUID pid = app_last_pid;
  const char *base = (const char *)app_base;
  int pitch = app_pitch, fmt = app_fmt, w = app_w, h = app_h;
  if (!menu_copy_proc)
    return RTL_MENU_BG_NO_FUNC;
  if (!base || !pid || !menu_mem)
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
  if (!menu_mem)
    return;
  const uint8_t *grid = menu_bg == RTL_MENU_BG_OK ? menu_mem + MO_GRID : NULL;
  const uint32_t *icon = menu_icon_ok ? (const uint32_t *)(menu_art_mem + ART_ICON) : NULL;
  if (menu_half) { /* full-size rows a group at a time into the strip, then shrunk */
    uint32_t *strip = (uint32_t *)(menu_mem + MO_STRIP), *h = fb;
    int g = menu_sz_g(), o = menu_sz_o(), pitch = menu_fb_pitch();
    y0 &= ~(g - 1);
    y1 = (y1 + g - 1) & ~(g - 1);
    xa = xa < 0 ? 0 : xa & ~(g - 1);
    xb = xb > ML_W ? ML_W : (xb + g - 1) & ~(g - 1);
    menu_strip = 1;
    for (int y = y0; y < y1; y += g) {
      menu_strip_y = y;
      ml_compose(strip, NULL, y, y + g, xa, xb, grid, menu_mem + MO_L, menu_mem + MO_F, icon, menu_focus,
                 menu_mem + MO_SCRATCH);
      for (int r = 0; r < o; r++) {
        int oy = y / g * o + r;
        uint32_t *d = menu_to.p ? menu_to.p + (oy - menu_to.oy) * menu_to.stride - menu_to.ox : h + oy * pitch;
        if (g == 2)
          for (int x = xa; x < xb; x += 2) { /* 2 x 2 averaged */
            uint32_t a = strip[x], b = strip[x + 1], c = strip[ML_W + x], e = strip[ML_W + x + 1];
            uint32_t lo = ((a & 0x00FF00FF) + (b & 0x00FF00FF) + (c & 0x00FF00FF) + (e & 0x00FF00FF) + 0x00020002) >> 2;
            uint32_t hi = (((a >> 8) & 0x00FF00FF) + ((b >> 8) & 0x00FF00FF) + ((c >> 8) & 0x00FF00FF) +
                           ((e >> 8) & 0x00FF00FF) + 0x00020002) >> 2;
            d[x >> 1] = (lo & 0x00FF00FF) | ((hi & 0x00FF00FF) << 8);
          }
        else { /* 4 x 4 into 3 x 3: weights 3 1 / 2 2 / 1 3 each way, sum 16 */
          const uint32_t *s0 = strip + (r == 0 ? 0 : r == 1 ? 1 : 2) * ML_W, *s1 = s0 + ML_W;
          uint32_t w0 = r == 0 ? 3 : r == 1 ? 2 : 1, w1 = 4 - w0;
          for (int x = xa; x < xb; x += 4) {
            uint32_t vl[4], vh[4];
            for (int k = 0; k < 4; k++) {
              uint32_t a = s0[x + k], b = s1[x + k];
              vl[k] = w0 * (a & 0x00FF00FF) + w1 * (b & 0x00FF00FF);
              vh[k] = w0 * ((a >> 8) & 0x00FF00FF) + w1 * ((b >> 8) & 0x00FF00FF);
            }
            uint32_t *q = d + x / 4 * 3;
            uint32_t l0 = (3 * vl[0] + vl[1] + 0x00080008) >> 4, h0 = (3 * vh[0] + vh[1] + 0x00080008) >> 4;
            uint32_t l1 = (2 * vl[1] + 2 * vl[2] + 0x00080008) >> 4, h1 = (2 * vh[1] + 2 * vh[2] + 0x00080008) >> 4;
            uint32_t l2 = (vl[2] + 3 * vl[3] + 0x00080008) >> 4, h2 = (vh[2] + 3 * vh[3] + 0x00080008) >> 4;
            q[0] = (l0 & 0x00FF00FF) | ((h0 & 0x00FF00FF) << 8);
            q[1] = (l1 & 0x00FF00FF) | ((h1 & 0x00FF00FF) << 8);
            q[2] = (l2 & 0x00FF00FF) | ((h2 & 0x00FF00FF) << 8);
          }
        }
      }
    }
    menu_strip = 0;
    if (!menu_to.p)
      menu_flush(h + y0 / g * o * pitch, (unsigned)((y1 - y0) / g * o * pitch * 4));
    return; /* one screen: no second */
  }
  ml_compose(fb, fb2, y0, y1, xa, xb, grid, menu_mem + MO_L, menu_mem + MO_F, icon, menu_focus,
             menu_mem + MO_SCRATCH);
  if (menu_to.p)
    return; /* copied onto the screen and flushed by the caller */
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
  menu_paint2(menu_fb, menu_fb2 != menu_fb ? menu_fb2 : NULL, 0, ML_H, 0, ML_W);
  menu_sync_y0 = -1;
  mi_compose_us = (unsigned)(now_us() - t0);
}

/* The hidden screen catches up with the rows the last move changed (one
 * poll later: by then the display has taken the other). */
static void menu_sync(void) {
  if (menu_sync_y0 < 0 || menu_fb2 == menu_fb) { /* one screen: nothing behind */
    menu_sync_y0 = -1;
    return;
  }
  menu_paint(menu_back(), menu_sync_y0, menu_sync_y1);
  menu_sync_y0 = -1;
}

static void menu_set_focus(int f) {
  if (f < 0 || f >= ML_ROWS || f == menu_focus)
    return;
  if (gf_on) {
    gf_set_focus(f);
    return;
  }
  SceUInt64 t0 = now_us();
  menu_sync();
  int a = ml_row_top(menu_focus) - 4, b = ml_row_top(f) - 4, h = ML_ROW_H + 8;
  menu_focus = f;
  int g = menu_sz_g(), o = menu_sz_o();
  int xa = (menu_x0 - 4) & ~(g > 2 ? g - 1 : 1), xb = (menu_x1 + 4 + (g > 2 ? g - 1 : 1)) & ~(g > 2 ? g - 1 : 1);
  if (xa < 0)
    xa = 0;
  if (xb > ML_W)
    xb = ML_W;
  if (menu_stage && menu_fb2 == menu_fb && xb - xa <= MENU_STAGE_W) {
    /* both rows off the screen, then copied on at once: the change is instant.
     * Each band in whole groups of full-size pixels (smaller screens). */
    int ow = (xb - xa) / g * o, pitch = menu_fb_pitch();
    int ys[2] = {a & ~(g - 1), b & ~(g - 1)}, ye[2] = {(a + h + g - 1) & ~(g - 1), (b + h + g - 1) & ~(g - 1)};
    int oh[2] = {(ye[0] - ys[0]) / g * o, (ye[1] - ys[1]) / g * o};
    uint32_t *st[2] = {menu_stage, menu_stage + ow * oh[0]}, *scr = menu_fb;
    for (int k = 0; k < 2; k++) {
      menu_to.p = st[k];
      menu_to.stride = ow;
      menu_to.ox = xa / g * o;
      menu_to.oy = ys[k] / g * o;
      menu_paint2(menu_fb, NULL, ys[k], ye[k], xa, xb); /* k 0: the old row, plain; 1: the new one */
    }
    menu_to.p = NULL;
    for (int k = 0; k < 2; k++)
      for (int r = 0; r < oh[k]; r++)
        memcpy(scr + (ys[k] / g * o + r) * pitch + xa / g * o, st[k] + r * ow, (SceSize)ow * 4);
    for (int k = 0; k < 2; k++)
      menu_flush(scr + (ys[k] / g * o) * pitch, (unsigned)(oh[k] * pitch * 4));
    mi_move_us = (unsigned)(now_us() - t0);
    return;
  }
  void *back = menu_back();
  menu_paint(back, a, a + h); /* the old row, plain */
  menu_paint(back, b, b + h); /* the new one, highlighted */
  menu_front = back;          /* the next frame shows it whole */
  menu_sync_y0 = a < b ? a : b;
  menu_sync_y1 = (a < b ? b : a) + h;
  mi_move_us = (unsigned)(now_us() - t0);
}

/* menu_fb2 all black: the picture USB capture gets while SceShell's layer
 * is hidden (main.c, g_hook). */
static void menu_black_fill(void) {
  if (!menu_fb2)
    return;
  uint32_t *px = menu_fb2;
  int n = menu_fb_pitch() * menu_fb_h(); /* half size: about a quarter */
  for (int i = 0; i < n; i++)
    px[i] = 0xFF000000;
  menu_flush(menu_fb2, (unsigned)n * 4);
  menu_black_ok = 1;
}

static void menu_choose(int c) {
  if (gf_on) { /* the menu on the game's frame: bt_step carries it out */
    gf_choice = c;
    return;
  }
  SceUID g = menu_pid;
  menu_hold_until = now_us() + MENU_HOLD_MAX_US;
  if (c == RTL_MENU_QUIT) {
    /* Black ready before the hide: during it the game is closing and
     * SceShell's layer is hidden, so neither layer has a picture and USB
     * capture would read address 0 (1.11-dev9, udcd_uvc: the Vita
     * restarted on Quit). The menu showing goes black too. */
    menu_black_fill();
    start(RTL_HIDE_MAX_MS, g); /* black from now until the launcher is back */
  }
  else if (c == RTL_MENU_RESUME) {
    start(MENU_RESUME_COVER_MS, 0); /* until the game draws again */
    tail_mute = 1;                  /* and LiveArea's resume sound after that */
    menu_linger = 1;               /* showing the menu meanwhile, not black */
  }
  menu_on = 0;
  menu_choice = c;
  if (menu_evf >= 0)
    ksceKernelSetEventFlag(menu_evf, 1);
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
  if (gf_on) { /* PROBE dev50 */
    static int lc = -1, lr = -1, lg;
    int c = sh_tcalls, r = sh_treps;
    if ((c != lc && (lc < 0 || c / 50 != lc / 50)) || r != lr) {
      if (lg < 40) {
        pr_log("  SceShell touch reads %d, with a finger %d (last: reports %d x %d y %d); system read (region %X) %08X\n", c, r,
               sh_touch_n, sh_touch_x, sh_touch_y, (unsigned)sh_text_reg, (unsigned)sh_text_r);
        lg++;
      }
      lc = c;
      lr = r;
    }
  }
  static int cp_lg, cp_lc;
  if (gf_on && cp_ok) { /* PROBE dev52: the driver's sample */
    /* dev52: no sample comes once the finger is off the panel: none for 50 ms is a lift */
    n = (uint32_t)now_us() - cp_t > 50 * 1000 ? 0 : cp_n;
    x = cp_x;
    y = cp_y;
    { /* PROBE dev54: the raw sample, logged when anything but the time changes */
      static uint32_t last[8];
      static int rl;
      uint32_t r[8];
      for (int i = 0; i < 8; i++)
        r[i] = cp_raw[i + 2];
      if (memcmp(r, last, sizeof(r)) && rl < 80) {
        pr_log("  raw: front calls %d back %d, age %u ms: %08X %08X | %08X %08X %08X %08X %08X %08X\n", cp_calls0, cp_calls1,
               ((uint32_t)now_us() - cp_t) / 1000, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
        memcpy(last, r, sizeof(r));
        rl++;
      }
    }
    if ((n > 0) != cp_lc && cp_lg < 40) {
      pr_log("  touch driver: calls %d, reports %d, x %d y %d\n", cp_calls, n, x, y);
      cp_lc = n > 0;
      cp_lg++;
    }
  } else if (now_us() - sh_touch_t < 100 * 1000 && (!gf_on || sh_touch_n > 0)) {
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
    if (gf_on && n <= 0 && gf_tregion) { /* PROBE: the plain read gave nothing on the game's frame (dev45): the region reads */
      static unsigned char tr[0x90];
      static const int rgs[4] = {0x81, 0x80, 0x01, 0x00};
      for (int ri = gf_treg >= 0 ? gf_treg : 0; ri < (gf_treg >= 0 ? gf_treg + 1 : 4); ri++) {
        int rg = ri;
        memset(tr, 0, sizeof(tr));
        int rr = gf_tregion(0, tr, 1, rgs[ri]);
        int rn = rr > 0 ? (int)*(uint32_t *)(tr + 12) : 0;
        static int lr[4] = {99, 99, 99, 99}, ln[4] = {-1, -1, -1, -1}, lg;
        if ((rr != lr[rg] || rn != ln[rg]) && lg < 40) {
          pr_log("  touch region %X: %d, reports %d, x %d y %d\n", (unsigned)rgs[rg], rr, rn, *(int16_t *)(tr + 18), *(int16_t *)(tr + 20));
          lr[rg] = rr;
          ln[rg] = rn;
          lg++;
        }
        if (rn > 0) {
          gf_treg = rg;
          n = rn;
          x = *(int16_t *)(tr + 18);
          y = *(int16_t *)(tr + 20);
          break;
        }
      }
    }
    if (gf_on) { /* PROBE: what the panel gives on the game's frame */
      static int last_r = 99, last_n = -1, logged;
      if ((mi_peek != last_r || n != last_n) && logged < 40) {
        pr_log("  touch: peek %d, reports %d, x %d y %d\n", mi_peek, n, x, y);
        last_r = mi_peek;
        last_n = n;
        logged++;
      }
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
    if (down_row >= 0 && last_row == down_row) {
      gf_why = "a tap";
      menu_choose(menu_row_choice[down_row]);
    }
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


/* ==== PROBE (test build 1.13-dev55-tapfix): PS goes to LiveArea; a dimmed
 * half-size copy of the game's picture covers it; the game is brought
 * straight back, paused, and drawn on. ==== */
#include <psp2kern/io/fcntl.h>
static void pr_log(const char *fmt, ...) {
  char b[256];
  va_list a;
  va_start(a, fmt);
  int n = vsnprintf(b, sizeof(b), fmt, a);
  va_end(a);
  if (n <= 0) return;
  if (n > (int)sizeof(b) - 1) n = sizeof(b) - 1;
  SceUID fd = ksceIoOpen("ux0:data/ReturnToLauncher/kprobe.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  if (fd < 0) return;
  ksceIoWrite(fd, b, n);
  ksceIoClose(fd);
}
static int (*gf_emul)(unsigned int, unsigned char, unsigned int, unsigned int, unsigned int);
static SceUID bt_pid;
static int (*ig_suspend)(SceUID, int);
static int (*ig_resume)(SceUID);
static int (*ig_copy_to)(SceUID, void *, const void *, SceSize);
static void ig_lookup(void) {
  uintptr_t f = 0;
  if (!ig_suspend && (module_get_export_func(KERNEL_PID, "SceProcessmgr", 0xEB1F8EF7, 0x93B8E785, &f) >= 0 ||
                      module_get_export_func(KERNEL_PID, "SceProcessmgr", 0x7A69DE86, 0x6AECE4CD, &f) >= 0))
    ig_suspend = (int (*)(SceUID, int))f;
  f = 0;
  if (!ig_resume && (module_get_export_func(KERNEL_PID, "SceProcessmgr", 0xEB1F8EF7, 0x6894499C, &f) >= 0 ||
                     module_get_export_func(KERNEL_PID, "SceProcessmgr", 0x7A69DE86, 0x080CDC59, &f) >= 0))
    ig_resume = (int (*)(SceUID))f;
  f = 0;
  if (!ig_copy_to && module_get_export_func(KERNEL_PID, "SceSysmem", 0x6F25E18A, 0x6B825479, &f) >= 0)
    ig_copy_to = (int (*)(SceUID, void *, const void *, SceSize))f;
  f = 0;
  f = 0;
  if (!gf_tget && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x174D0333, &f) >= 0 && f)
    gf_tget = (int (*)(SceUInt32, SceUInt32 *))f;
  f = 0;
  if (!gf_tregion && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x9B3F7207, &f) >= 0 && f)
    gf_tregion = (int (*)(SceUInt32, void *, SceUInt32, int))f;
  f = 0;
  if (!cp_set && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x628D9324, &f) >= 0 && f)
    cp_set = (int (*)(void *))f;
  f = 0;
  if (!gf_tenable && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x328E38B0, &f) >= 0 && f)
    gf_tenable = (int (*)(SceUInt32, int))f;
  f = 0;
  if (!gf_tset && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x1247257A, &f) >= 0 && f)
    gf_tset = (int (*)(SceUInt32, SceUInt32))f;
  f = 0;
  if (!gf_emul && module_get_export_func(KERNEL_PID, "SceCtrl", 0x7823A5D1, 0x1E750326, &f) >= 0)
    gf_emul = (int (*)(unsigned int, unsigned char, unsigned int, unsigned int, unsigned int))f;
}
/* the test picture: the game's own frame darkened, a white box with a
 * black border in the middle */


/* ---- PROBE 1.11-dev39: the menu drawn on the paused game's own frame.
 * Working memory in a block of the kernel's own memory, only while the
 * menu shows; rows composed off the screen there, then copied onto the
 * game's frame (ksceKernelCopyToUserProc). */
static SceUID gf_uid = -1;
static unsigned char *gf_mem;
static uint32_t *gf_stage;
static SceSize gf_stage_bytes;
static char *gf_base;
static int gf_pitch;
static int gf_sc = 1; /* 2: the game's frame is 480 x 272 (Adrenaline at times): the menu shrunk 2 x 2 */
static unsigned gf_err;
static int gf_bg = -1;
static int gf_alloc(void) {
  SceSize st = MENU_STAGE_FULL;
  SceUID u = ksceKernelAllocMemBlock("rtl_ps_menu_game", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, MENU_MEM_SIZE + st, NULL);
  if (u < 0) {
    st = 0;
    u = ksceKernelAllocMemBlock("rtl_ps_menu_game", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, MENU_MEM_SIZE, NULL);
  }
  void *b = NULL;
  if (u < 0 || ksceKernelGetMemBlockBase(u, &b) < 0) {
    if (u >= 0)
      ksceKernelFreeMemBlock(u);
    gf_err = (unsigned)u;
    return 0;
  }
  gf_uid = u;
  gf_mem = b;
  gf_stage = st ? (uint32_t *)(gf_mem + MENU_MEM_SIZE) : NULL;
  gf_stage_bytes = st;
  return 1;
}
static void gf_free(void) {
  gf_on = 0;
  if (menu_mem == gf_mem)
    menu_mem = NULL;
  if (gf_uid >= 0)
    ksceKernelFreeMemBlock(gf_uid);
  gf_uid = -1;
  gf_mem = NULL;
  gf_stage = NULL;
}
/* the rows of L and F (the plugin's, else the built-in ones) */
static void gf_rows(void) {
  menu_mem = gf_mem;
  int ok = menu_art_ok && menu_row_index(0, menu_art_mem + ART_RLE_L, menu_art[0].len) &&
           menu_row_index(1, menu_art_mem + ART_RLE_F, menu_art[1].len);
  if (!ok) {
    if (menu_art_ok) {
      menu_x0 = 260;
      menu_x1 = 700;
    }
    menu_row_index(0, menu_l_rle, sizeof(menu_l_rle));
    menu_row_index(1, menu_f_rle, sizeof(menu_f_rle));
  }
}
static void gf_compose(uint32_t *buf, int y0, int y1, int xa, int xb) {
  menu_mem = gf_mem;
  const uint8_t *grid = menu_bg == RTL_MENU_BG_OK ? gf_mem + MO_GRID : NULL;
  const uint32_t *icon = menu_icon_ok ? (const uint32_t *)(menu_art_mem + ART_ICON) : NULL;
  menu_to.p = buf;
  menu_to.stride = xb - xa;
  menu_to.ox = xa;
  menu_to.oy = y0;
  ml_compose(buf, NULL, y0, y1, xa, xb, grid, gf_mem + MO_L, gf_mem + MO_F, icon, menu_focus, gf_mem + MO_SCRATCH);
  menu_to.p = NULL;
}
static void gf_copy(const uint32_t *buf, int y0, int y1, int xa, int xb) {
  int w = xb - xa;
  if (gf_sc == 2) { /* rows in pairs, x even: each 2 x 2 averaged in place into the pair's first row */
    for (int y = y0; y + 1 < y1; y += 2) {
      uint32_t *r0 = (uint32_t *)buf + (y - y0) * w, *r1 = r0 + w;
      for (int x = 0; x + 1 < w; x += 2) {
        uint32_t a = r0[x], b = r0[x + 1], c = r1[x], e = r1[x + 1];
        uint32_t lo = ((a & 0x00FF00FF) + (b & 0x00FF00FF) + (c & 0x00FF00FF) + (e & 0x00FF00FF) + 0x00020002) >> 2;
        uint32_t hi = (((a >> 8) & 0x00FF00FF) + ((b >> 8) & 0x00FF00FF) + ((c >> 8) & 0x00FF00FF) +
                       ((e >> 8) & 0x00FF00FF) + 0x00020002) >> 2;
        r0[x >> 1] = (lo & 0x00FF00FF) | ((hi & 0x00FF00FF) << 8);
      }
      int er = ig_copy_to(bt_pid, gf_base + (SceSize)(y >> 1) * gf_pitch * 4 + (SceSize)(xa >> 1) * 4, r0, (SceSize)(w >> 1) * 4);
      if (er < 0 && !gf_err)
        gf_err = (unsigned)er;
    }
    return;
  }
  for (int y = y0; y < y1; y++) {
    int e = ig_copy_to(bt_pid, gf_base + (SceSize)y * gf_pitch * 4 + (SceSize)xa * 4, buf + (y - y0) * w, (SceSize)w * 4);
    if (e < 0 && !gf_err)
      gf_err = (unsigned)e;
  }
}
static void gf_paint(int y0, int y1, int xa, int xb) {
  if (y0 < 0)
    y0 = 0;
  if (y1 > ML_H)
    y1 = ML_H;
  if (xa < 0)
    xa = 0;
  if (xb > ML_W)
    xb = ML_W;
  if (gf_sc == 2) { /* whole 2 x 2 blocks */
    y0 &= ~1;
    y1 = (y1 + 1) & ~1;
    xa &= ~1;
    xb = (xb + 1) & ~1;
  }
  if (y0 >= y1 || xa >= xb)
    return;
  int w = xb - xa;
  uint32_t *buf = gf_stage ? gf_stage : (uint32_t *)(gf_mem + MO_STRIP);
  int cap = (int)((gf_stage ? gf_stage_bytes : (SceSize)ML_W * 4 * 4) / ((SceSize)w * 4));
  if (gf_sc == 2)
    cap &= ~1;
  for (int y = y0; y < y1; y += cap) {
    int ye = y + cap < y1 ? y + cap : y1;
    gf_compose(buf, y, ye, xa, xb);
    gf_copy(buf, y, ye, xa, xb);
  }
}
static unsigned gf_move_us;
static void gf_set_focus(int f) {
  if (f < 0 || f >= ML_ROWS || f == menu_focus)
    return;
  SceUInt64 t0 = now_us();
  int a = ml_row_top(menu_focus) - 4, b = ml_row_top(f) - 4, h = ML_ROW_H + 8;
  if (gf_sc == 2) { /* whole 2 x 2 blocks */
    a &= ~1;
    b &= ~1;
    h = (h + 2) & ~1;
  }
  menu_focus = f;
  int xa = (menu_x0 - 4) & ~1, xb = (menu_x1 + 5) & ~1;
  if (xa < 0)
    xa = 0;
  if (xb > ML_W)
    xb = ML_W;
  int w = xb - xa;
  if (gf_stage && (SceSize)2 * h * w * 4 <= gf_stage_bytes && a >= 0 && b >= 0 && a + h <= ML_H && b + h <= ML_H) {
    /* both rows composed first, then copied on together: the change is instant */
    gf_compose(gf_stage, a, a + h, xa, xb);
    gf_compose(gf_stage + h * w, b, b + h, xa, xb);
    gf_copy(gf_stage, a, a + h, xa, xb);
    gf_copy(gf_stage + h * w, b, b + h, xa, xb);
  } else {
    gf_paint(a, a + h, xa, xb);
    gf_paint(b, b + h, xa, xb);
  }
  gf_move_us = (unsigned)(now_us() - t0);
}
/* the menu over the paused game: 1 = drawn */
static int gf_open(char *base, int pitch, unsigned *cap_us, unsigned *comp_us, int *bg) {
  gf_err = 0;
  if (!ig_copy_to || !base || app_fmt != 0)
    return -1;
  if (app_w == ML_W && app_h == ML_H && pitch >= ML_W)
    gf_sc = 1;
  else if (app_w == ML_W / 2 && app_h == ML_H / 2 && pitch >= ML_W / 2)
    gf_sc = 2;
  else
    return -1;
  if (!gf_mem && !gf_alloc())
    return -2;
  gf_base = base;
  gf_pitch = pitch;
  gf_rows();
  SceUInt64 t0 = now_us();
  menu_mem = gf_mem;
  if (gf_bg == RTL_MENU_BG_OK) { /* made at the press: the same as the cover showed */
    menu_bg = gf_bg;
  } else {
    menu_bg = menu_capture();
  }
  ml_bg_reset();
  *bg = menu_bg;
  SceUInt64 t1 = now_us();
  menu_focus = 0;
  gf_on = 1;
  gf_choice = 0;
  gf_paint(0, ML_H, 0, ML_W);
  SceUInt64 t2 = now_us();
  *cap_us = (unsigned)(t1 - t0);
  *comp_us = (unsigned)(t2 - t1);
  return 1;
}
static volatile SceUInt64 bt_skip_until; /* our own PS press (LiveArea): not a bounce */

static int bt_state;
static SceUInt64 bt_t, bt_t1, bt_treq;
/* at the press: the cover from the game's frame, then Resume asked of the plugin */
static void bt_start(void) {
  ig_lookup();
  SceUInt64 t0 = now_us();
  SceUID pid = app_last_pid;
  const char *base = (const char *)app_base;
  int pitch = app_pitch, w = app_w, h = app_h, fmt = app_fmt;
  /* the cover: in the kernel's own memory (one physical piece), not the
   * games' pool: it stays SceShell's frame, see-through, until SceShell sets
   * its layer again (the next LiveArea), often through play (dev44) */
  if (!menu_fb) {
    SceKernelAllocMemBlockKernelOpt opt;
    memset(&opt, 0, sizeof(opt));
    opt.size = sizeof(opt);
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_PHYCONT | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
    opt.alignment = 0x1000;
    SceUID u = ksceKernelAllocMemBlock("rtl_ps_cover", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, MENU_HALF_AREA, &opt);
    void *b = NULL;
    uintptr_t pa = 0;
    if (u < 0 || ksceKernelGetMemBlockBase(u, &b) < 0 || ksceKernelVAtoPA(b, &pa) < 0) {
      if (u >= 0)
        ksceKernelFreeMemBlock(u);
      pr_log("bounce: no memory for the cover (%08X): LiveArea as usual\n", (unsigned)u);
      return;
    }
    mi_fb_kind = 4 | 8 | 128; /* half, no stage, kernel memory */
    menu_fb_uid = u;
    menu_fb2_uid = -1;
    menu_work_uid = -1;
    menu_half = MENU_SIZE_HALF;
    menu_fb_area = MENU_HALF_AREA;
    menu_work_base = NULL;
    menu_stage = NULL;
    menu_fb_pa = menu_fb2_pa = pa;
    menu_black_ok = 0;
    menu_front = b;
    menu_fb2 = b;
    menu_fb = b;
    menu_screens_t = now_us();
  }
  bt_ghost = 0;
  /* the cover: the menu's own background (the game's frame, blurred and
   * darkened), half size; the menu itself, sharp, on the game's frame once
   * it is paused. Composed in the kernel's (cached) memory, kept for the menu. */
  unsigned err = 0;
  int pic = 0;
  gf_bg = -1;
  if (!gf_alloc()) {
    pr_log("bounce: no working memory (%08X): LiveArea as usual\n", gf_err);
    return; /* the screen goes back at the next tidy */
  }
  menu_mem = gf_mem;
  gf_bg = menu_capture();
  ml_bg_reset();
  {
    uint32_t *strip = (uint32_t *)(gf_mem + MO_STRIP), *fb = menu_fb;
    const uint8_t *grid = gf_bg == RTL_MENU_BG_OK ? gf_mem + MO_GRID : NULL;
    menu_strip = 1;
    for (int y = 0; y < ML_H; y += 2) {
      menu_strip_y = y;
      ml_compose(strip, NULL, y, y + 2, 0, ML_W, grid, NULL, NULL, NULL, -1, gf_mem + MO_SCRATCH);
      uint32_t *d = fb + (y >> 1) * MENU_HP;
      for (int x = 0; x < ML_W; x += 2) {
        uint32_t a = strip[x], b = strip[x + 1], c = strip[ML_W + x], e = strip[ML_W + x + 1];
        uint32_t lo = ((a & 0x00FF00FF) + (b & 0x00FF00FF) + (c & 0x00FF00FF) + (e & 0x00FF00FF) + 0x00020002) >> 2;
        uint32_t hi = (((a >> 8) & 0x00FF00FF) + ((b >> 8) & 0x00FF00FF) + ((c >> 8) & 0x00FF00FF) +
                       ((e >> 8) & 0x00FF00FF) + 0x00020002) >> 2;
        d[x >> 1] = (lo & 0x00FF00FF) | ((hi & 0x00FF00FF) << 8);
      }
    }
    menu_strip = 0;
    menu_flush(fb, MENU_HP * MENU_HH * 4);
    pic = grid != NULL;
  }
  (void)base; (void)pitch; (void)w; (void)h; (void)fmt;
  menu_front = menu_fb;
  bt_cover = 1; /* over LiveArea from its first frame */
  bt_mute_pid = pid; /* the game's sound off from the press until it carries on */
  menu_hold_until = now_us() + MENU_HOLD_MAX_US;
  bt_state = 1;
  bt_kept = 0;
  bt_t = now_us();
  bt_pid = pid;
  pr_log("bounce: press; cover (background only) %s (background %d, kind %u, error %08X) in %u ms; waiting for LiveArea\n",
         pic ? "yes" : "no (grey)", gf_bg, (unsigned)mi_fb_kind, err, (unsigned)((bt_t - t0) / 1000));
}
/* every poll while a bounce is under way: 1 = handled */
static int bt_step(int b, int rise, const SceCtrlData *pad) {
  SceUInt64 t = now_us();
  if (bt_state == 1) { /* LiveArea taking over: ask for the game back only once it has (1.11-dev37 asked at
                         * once; the open landed while the game was still in front and did nothing) */
    if (shell_drew_t > bt_t && t - shell_drew_t < 100 * 1000 && t - app_last_t > 50 * 1000) {
      menu_choose(RTL_MENU_RESUME);
      bt_treq = now_us();
      bt_state = 4;
      pr_log("  LiveArea in front %u ms after the press; Resume asked\n", (unsigned)((bt_treq - bt_t) / 1000));
    } else if (t - bt_t > 3 * 1000000ull) {
      pr_log("  LiveArea didn't take over in 3 s (it drew %d): cover off\n", shell_drew_t > bt_t);
      gf_free();
      bt_mute_pid = 0;
      bt_cover = 0;
      bt_state = 0;
    }
    return 1;
  }
  if (bt_state == 4) {
    /* the game drew after the request: it is back */
    if (app_last_t > bt_treq + 30 * 1000 && menu_is_game(app_last_pid)) {
      SceUInt64 tb = now_us();
      int rs = ig_suspend ? ig_suspend(bt_pid, 0x1C) : -1;
      ksceKernelDelayThread(20 * 1000); /* its last frame handed over is the one shown */
      unsigned cap_us = 0, comp_us = 0;
      int bg = -1, r = rs >= 0 ? gf_open((char *)app_base, app_pitch, &cap_us, &comp_us, &bg) : -3;
      /* the cover off: made see-through (alpha 0). Neither our call nor
       * SceShell's own can empty its layer once the game is in front (dev41-43);
       * the display blends that layer by alpha (dev43) */
      SceUInt64 tq = now_us();
      bt_cover = 0;
      menu_linger = 0;
      if (menu_fb) {
        uint32_t *c = menu_fb;
        for (int i = 0; i < MENU_HP * MENU_HH; i++)
          c[i] = 0x00000000;
        menu_flush(c, MENU_HP * MENU_HH * 4);
        bt_ghost = 1;
      }
      pr_log("  cover made see-through in %u ms\n", (unsigned)((now_us() - tq) / 1000));
      pr_log("  game back %u ms after the press (%u after the request); paused %08X; menu %d (frame %dx%d fmt %X pitch %d, "
             "scale %d, memory %s%s, background %d) read %u ms, drawn %u ms, error %08X; cover kept %d times\n",
             (unsigned)((tb - bt_t) / 1000), (unsigned)((tb - bt_treq) / 1000), (unsigned)rs, r, app_w, app_h,
             (unsigned)app_fmt, app_pitch, gf_sc, gf_mem ? "yes" : "NO", gf_stage ? " with stage" : "", bg,
             cap_us / 1000, comp_us / 1000, gf_err, bt_kept);
      if (r < 0) {
        gf_free();
        if (rs >= 0 && gf_emul) { /* no menu on this frame: LiveArea, as without the menu */
          pr_log("  no menu on this frame: LiveArea instead\n");
          bt_state = 6;
          return 1;
        }
        if (rs >= 0 && ig_resume)
          ig_resume(bt_pid);
        bt_mute_pid = 0;
        bt_state = 0;
        return 1;
      }
      if (gf_tget) {
        SceUInt32 sm = 99;
        int ge = gf_tget(0, &sm);
        int se = 1;
        if (ge >= 0 && sm == 0 && gf_tset)
          se = gf_tset(0, 1);
        pr_log("  touch sampling: %08X state %u%s %08X\n", (unsigned)ge, (unsigned)sm, sm == 0 ? ", turned on" : "", (unsigned)se);
      }
      if (cp_set && cp_ret > 0) {
        cp_ret = cp_set((void *)cp_cb);
        cp_ok = cp_ret >= 0;
        if (cp_ret > 0)
          cp_ret = 0;
        pr_log("  touch driver callback set %08X\n", (unsigned)cp_ret);
      }
      if (gf_tenable) { /* PROBE dev49: the touch enable flag, front and back */
        int e0 = gf_tenable(0, 1), e1 = gf_tenable(1, 1);
        pr_log("  touch enable flag set: front %08X back %08X\n", (unsigned)e0, (unsigned)e1);
      }
      bt_state = 2;
      bt_t1 = now_us();
      menu_active_t = bt_t1;
      menu_touch(0);
      return 1;
    }
    if (t - bt_treq > 6 * 1000000ull) {
      pr_log("  the game didn't come back in 6 s: cover off\n");
      gf_free();
      bt_mute_pid = 0;
      bt_cover = 0;
      menu_linger = 0;
      bt_state = 0;
    }
    return 1;
  }
  if (bt_state == 2) { /* the menu on the paused game */
    menu_screens_tidy(); /* the cover stays while SceShell's layer shows it (bt_ghost) */
    if (shell_drew_t > bt_t1) { /* LiveArea came (PS): the game must not stay paused by us */
      gf_free();
      int rr = ig_resume ? ig_resume(bt_pid) : -1;
      bt_mute_pid = 0;
      pr_log("  LiveArea came while the menu showed: our pause ended %08X\n", (unsigned)rr);
      bt_state = 0;
      return 1;
    }
    if (!menu_pid || menu_pid != bt_pid) { /* the game ended */
      gf_free();
      bt_mute_pid = 0;
      pr_log("  the game ended while the menu showed\n");
      bt_state = 0;
      return 1;
    }
    if (t - bt_t1 >= MENU_IGNORE_US) {
      static int stick_dir;
      static SceUInt64 stick_next;
      int ly = (pad->lx || pad->ly || pad->rx || pad->ry) ? pad->ly : 128;
      int sd = ly < 128 - MENU_STICK_ON ? -1 : ly > 128 + MENU_STICK_ON ? 1 : 0, mv = 0;
      if (sd && sd != stick_dir) {
        stick_dir = sd;
        mv = sd;
        stick_next = t + MENU_STICK_DELAY_US;
      } else if (sd && t >= stick_next) {
        mv = sd;
        stick_next = t + MENU_STICK_REPEAT_US;
      } else if (ly > 128 - MENU_STICK_OFF && ly < 128 + MENU_STICK_OFF) {
        stick_dir = 0;
      }
      if ((rise & 0x0001FFFF) || mv)
        menu_active_t = t;
      if ((rise & SCE_CTRL_UP) || mv < 0)
        menu_set_focus(menu_focus - 1);
      else if ((rise & SCE_CTRL_DOWN) || mv > 0)
        menu_set_focus(menu_focus + 1);
      else if (rise & menu_key_ok)
        gf_why = "the confirm key", menu_choose(menu_row_choice[menu_focus]);
      else if (rise & menu_key_back)
        gf_why = "the back key", menu_choose(RTL_MENU_RESUME);
      else if (rise & SCE_CTRL_TRIANGLE)
        gf_why = "triangle", menu_choose(RTL_MENU_QUIT);
      if (!gf_choice)
        menu_touch(1);
      if (gf_move_us) {
        pr_log("  move drawn in %u ms (error %08X)\n", gf_move_us / 1000, gf_err);
        gf_move_us = 0;
      }
    }
    if (!gf_choice && t > menu_active_t && t - menu_active_t >= MENU_TIMEOUT_US)
      gf_why = "30 s idle", gf_choice = RTL_MENU_RESUME;
    if (!gf_choice)
      return 1;
    int c = gf_choice;
    pr_log("  chose %s after %u ms (by %s)\n", c == RTL_MENU_RESUME ? "Resume" : c == RTL_MENU_QUIT ? "Quit" : "LiveArea",
           (unsigned)((t - bt_t1) / 1000), gf_why);
    gf_why = "?";
    gf_free();
    bt_t1 = now_us();
    if (c == RTL_MENU_QUIT) {
      /* our pause ended first: a paused Adrenaline game (PS1, PSP) never closed
       * (dev47: still there 4 s after, resuming then failed 80029004). The
       * game stays muted until it is gone. */
      int rq = ig_resume ? ig_resume(bt_pid) : -1;
      menu_choose(RTL_MENU_QUIT); /* black, the plugin closes the game */
      pr_log("  Quit: our pause ended first %08X\n", (unsigned)rq);
      bt_state = 5;
    } else if (c == RTL_MENU_LIVEAREA) {
      bt_state = 6;
    } else {
      bt_state = 3;
    }
    return 1;
  }
  if (bt_state == 3) { /* Resume: once the keys are up, the game carries on */
    if (b & 0x0001FFFF)
      return 1;
    SceUInt64 tlast = app_last_t, t4 = now_us();
    int rr = ig_resume ? ig_resume(bt_pid) : -1;
    bt_mute_pid = 0;
    int drew = -1;
    for (int i = 0; i < 50; i++) {
      if (app_last_t != tlast) {
        drew = (int)((now_us() - t4) / 1000);
        break;
      }
      ksceKernelDelayThread(20 * 1000);
    }
    pr_log("  resume %08X; the game drew again after %d ms\n", (unsigned)rr, drew);
    bt_state = 0;
    return 1;
  }
  if (bt_state == 5) { /* Quit: the game should go */
    if (!menu_pid || menu_pid != bt_pid) {
      pr_log("  the game closed %u ms after Quit\n", (unsigned)((t - bt_t1) / 1000));
      bt_mute_pid = 0;
      bt_state = 0;
    } else if (t - bt_t1 > 4 * 1000000ull) {
      pr_log("  the game still there 4 s after Quit\n");
      bt_mute_pid = 0;
      bt_state = 0;
    }
    return 1;
  }
  if (bt_state == 6) { /* LiveArea: once the keys are up, a PS press of our own */
    if (b & 0x0001FFFF)
      return 1;
    bt_skip_until = now_us() + 1500 * 1000;
    int re = gf_emul ? gf_emul(0, 0, 0, SCE_CTRL_PSBUTTON, 10) : -1;
    bt_t1 = now_us();
    pr_log("  LiveArea: PS pressed for us %08X\n", (unsigned)re);
    bt_state = re >= 0 ? 7 : 3;
    return 1;
  }
  if (bt_state == 7) { /* waiting for LiveArea */
    if (shell_drew_t > bt_t1 || t - bt_t1 > 2 * 1000000ull) {
      int came = shell_drew_t > bt_t1;
      if (came) { /* told now, not at the choice: the game was still in front then, and the plugin took
                   * that as "back in from LiveArea", so closing it opened the launcher (dev45) */
        menu_choice = RTL_MENU_LIVEAREA;
        if (menu_evf >= 0)
          ksceKernelSetEventFlag(menu_evf, 1);
      }
      int rr = ig_resume ? ig_resume(bt_pid) : -1;
      bt_mute_pid = 0;
      pr_log("  %s %u ms after; our pause ended %08X\n", came ? "LiveArea came" : "LiveArea DIDN'T come",
             (unsigned)((t - bt_t1) / 1000), (unsigned)rr);
      bt_state = 0;
    }
    return 1;
  }
  (void)rise;
  return 0;
}

/* From the ps thread, every 20 ms. */
static void menu_poll(void) {
  static int prev;
  static SceUInt64 ps_down;
  if (!menu_ready || (!menu_pid && !menu_on && !menu_hold_until)) {
    if (bt_state) { /* PROBE: the game ended (or disarmed) mid-bounce */
      pr_log("  the game ended or was disarmed (state %d)%s\n", bt_state, bt_state == 5 ? ": Quit done" : "");
      gf_free();
      bt_mute_pid = 0;
      bt_cover = 0;
      bt_state = 0;
    }
    prev = 0;
    ps_down = 0;
    menu_pressing = 0;
    menu_work_put();
    menu_screens_tidy();
    return;
  }
  SceCtrlData pad;
  memset(&pad, 0, sizeof(pad));
  int b = ksceCtrlPeekBufferPositive(0, &pad, 1) > 0 ? (int)pad.buttons : 0;
  int rise = b & ~prev, fall = prev & ~b;
  prev = b;
  SceUInt64 t = now_us();
  if (!bt_state && !menu_on && menu_touch_peek) { /* PROBE dev49: does the kernel's read see a finger in play? */
    static unsigned char tp[0x90];
    static int pl_n, pl_logged;
    for (int port = 0; port < 2; port++) {
      memset(tp, 0, sizeof(tp));
      int pr = menu_touch_peek((SceUInt32)port, tp, 1);
      int pn = pr > 0 ? (int)*(uint32_t *)(tp + 12) : 0;
      int key = port * 2 + (pn > 0);
      if (port == 0 ? (pn > 0) != (pl_n & 1) : 0) {
        if (pl_logged < 30) {
          pr_log("play touch (game %s): front peek %d, reports %d, x %d y %d\n", menu_is_game(app_last_pid) ? "in front" : "not in front",
                 pr, pn, *(int16_t *)(tp + 18), *(int16_t *)(tp + 20));
          pl_logged++;
        }
        pl_n = (pl_n & ~1) | (pn > 0);
      }
      if (port == 1 && (pn > 0) != ((pl_n >> 1) & 1)) {
        if (pl_logged < 30) {
          pr_log("play touch: back peek %d, reports %d\n", pr, pn);
          pl_logged++;
        }
        pl_n = (pl_n & ~2) | ((pn > 0) << 1);
      }
      (void)key;
    }
  }
  if (bt_step(b, rise, &pad)) /* PROBE */
    return;

  if (menu_hold_until && (!(b & 0x0001FFFF) || t >= menu_hold_until))
    menu_hold_until = 0; /* every key is up: LiveArea may read them again */

  if (!menu_on) {
    if (!ps_down) { /* not open, no press under way */
      menu_work_put();
      menu_screens_tidy();
    }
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
      if (ps_down || t < bt_skip_until) { /* PROBE: the bounce instead of the menu (not on our own press) */
        int go = ps_down && t >= bt_skip_until;
        ps_down = 0;
        if (go)
          bt_start();
        return;
      }
      /* the screen first: 2 MB in one piece, the harder to find (1.11-dev19
       * took the working memory first, and in FAKE-08 the screen then no
       * longer fitted in main memory) */
      mi_err_work = 0; /* this press's reasons only */
      if (ps_down && (!menu_screens_get() || !menu_work_get())) {
        ps_down = 0; /* no memory now: LiveArea, as without the menu */
        mi_nomem++;
      }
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
      if (ps_down && t - ps_down < MENU_SHORT_PRESS_US && menu_pid && !on && menu_mem && menu_fb) {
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
  if (t > menu_active_t && t - menu_active_t >= MENU_TIMEOUT_US) { /* untouched this long (1.8-dev3 counted from opening) */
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
    if (menu_fb && menu_fb2 == menu_fb) /* one screen: its lines out of the cache again */
      menu_flush(menu_fb, (unsigned)(menu_fb_pitch() * menu_fb_h() * 4));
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

static void menu_install(void) {
  if (menu_evf < 0)
    menu_evf = ksceKernelCreateEventFlag("rtl_menu_choice", 0x1000 /* several waiters */, 0, NULL);
  menu_art_uid = ksceKernelAllocMemBlock("rtl_ps_menu_art", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, ART_MEM_SIZE,
                                         NULL);
  void *mb = NULL;
  if (menu_art_uid < 0 || ksceKernelGetMemBlockBase(menu_art_uid, &mb) < 0)
    return;
  menu_art_mem = mb;
  menu_art[0].cap = ART_L_MAX;
  menu_art[1].cap = ART_F_MAX;
  menu_builtin();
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
  if (menu_evf >= 0) {
    ksceKernelDeleteEventFlag(menu_evf);
    menu_evf = -1;
  }
  menu_ready = 0;
  menu_on = 0;
  menu_hold_until = 0;
  for (int i = 0; i < MASK_N; i++)
    if (mask_hook[i] >= 0)
      taiHookReleaseForKernel(mask_hook[i], *mask_refs[i]);
  menu_work_put();
  if (menu_art_uid >= 0)
    ksceKernelFreeMemBlock(menu_art_uid);
  menu_fb = menu_fb2 = NULL;
  menu_front = NULL;
  if (menu_fb2_uid >= 0)
    ksceKernelFreeMemBlock(menu_fb2_uid);
  if (menu_fb_uid >= 0)
    ksceKernelFreeMemBlock(menu_fb_uid);
  if (menu_work_uid >= 0)
    ksceKernelFreeMemBlock(menu_work_uid);
}

int rtlMenuArm(int pid) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  SceUID me = ksceKernelGetProcessId();
  if (shell_pid && me == shell_pid) {
    if (pid == RTL_MENU_OFF) { /* turned off (1.11-dev18 gave its screens back then; now none are held) */
      menu_pid = menu_guid = 0;
      menu_on = 0;
    } else if (pid > 0) {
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
  if (shell_pid && ksceKernelGetProcessId() == shell_pid && menu_art_mem) {
    unsigned char *dst = NULL;
    SceSize len = 0;
    r = 0;
    if (menu_on || menu_mem) {
      r = -5; /* the menu is using them */
    } else if (which == RTL_MENU_LAYER_L || which == RTL_MENU_LAYER_F) {
      int b0 = which == RTL_MENU_LAYER_L ? ML_L_Y0 : ML_F_Y0, bh = which == RTL_MENU_LAYER_L ? ML_L_H : ML_F_H;
      if (!px || rows <= 0 || y < b0 || y + rows > b0 + bh)
        r = -2;
      else
        r = menu_art_band(which == RTL_MENU_LAYER_F, y, rows, px);
    } else if (which == RTL_MENU_LAYER_ICON) {
      if (!px)
        r = -2;
      else {
        dst = menu_art_mem + ART_ICON;
        len = ML_ICON_BYTES;
      }
    } else if (which == RTL_MENU_LAYER_BUILTIN) {
      menu_builtin();
    } else if (which == RTL_MENU_LAYER_SPAN) {
      if (y < 0 || rows > ML_W || y >= rows || !menu_art[0].done || !menu_art[1].done)
        r = -2;
      else {
        menu_x0 = y;
        menu_x1 = rows;
        menu_art_ok = 1;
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

/* 0x010D (PROBE): the plugin's worker sleeps here instead of a plain delay,
 * woken at once when a choice waits (the Resume of a PS press came up to
 * 200 ms late, 1.11-dev44). 1: a choice waits. */
int rtlMenuWait(unsigned int us) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid) {
    SceUInt to = us > 500 * 1000 ? 500 * 1000 : us;
    if (!menu_choice && menu_evf >= 0) {
      unsigned int out = 0;
      ksceKernelWaitEventFlag(menu_evf, 1, SCE_EVENT_WAITOR | SCE_EVENT_WAITCLEAR, &out, &to);
    } else if (!menu_choice) {
      ksceKernelDelayThread(to);
    }
    r = menu_choice ? 1 : 0;
  }
  EXIT_SYSCALL(state);
  return r;
}

/* 0x010C (PROBE): a SceShell thread of the plugin waits here, up to 100 ms
 * a call, and empties SceShell's layer when asked: only a call from
 * SceShell's own process changes what its layer shows. */
int rtlShellService(void) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid) {
    r = 0;
    for (int i = 0; i < 20 && !bt_drop_req; i++)
      ksceKernelDelayThread(5 * 1000);
    if (bt_drop_req) {
      bt_drop_ret = TAI_CONTINUE(int, ref, menu_head, SHELL_LAYER, NULL, 0); /* at once (dev42 asked for the next frame: no change seen) */
      shell_shown = 0;
      menu_layer_ours = 0;
      menu_layer_t = now_us();
      bt_drop_t = now_us();
      bt_drop_req = 0;
      r = 1;
    }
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
    case 10: r = (int)mi_nomem; break;
    case 11: r = (int)(menu_art[0].len | menu_art[1].len << 16); break;
    case 12: r = mi_err_work; break;
    case 13: r = mi_err_fb; break;
    case 14: r = mi_fb_kind; break;
    case 15: r = menu_fb != NULL; break;
    case 16: r = mi_frame_err; break;
    default: break;
    }
  }
  EXIT_SYSCALL(state);
  return r;
}
