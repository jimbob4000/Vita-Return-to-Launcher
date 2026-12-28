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
 *   row; ○: resume; △: quit; PS (on release) or 30 s: LiveArea
 *   (on the paused game's own frame: PS resumes, and no time limit).
 * SceShell's button and touch reads are blanked meanwhile (and until every
 * button is released after a choice), so LiveArea underneath acts on none of
 * them. Games' reads are never touched. The plugin collects the choice with
 * rtlMenuPoll and carries out resume and quit; quit starts the black screen
 * here at once, and resume covers LiveArea until the game draws again.
 *
 * A long PS press (the quick menu) and anything outside an armed game leave
 * LiveArea alone. */
#include <psp2kern/registrymgr.h>
static const uint32_t *menu_row(int k, int y); /* L and F a row at a time (below) */
#define ML_ROW(layer, k, y) ((void)(layer), menu_row((k), (y)))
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
static int gf_sharp_row(int y, int xa, int xb, uint32_t *o); /* the game's own picture (gf_open) */
#define ML_SHARP_ROW(y, xa, xb, o) gf_sharp_row((y), (xa), (xb), (o))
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
/* ... and the off-screen area for a highlight move: the old item and the
 * new one, up to MENU_STAGE_PX pixels in all (two rows of 640 x 76; more:
 * drawn on the screen) */
#define MENU_STAGE_PX (2 * 76 * 640)
#define MENU_STAGE_FULL (((MENU_STAGE_PX * 4) + 0xFFF) & ~0xFFF)
#define MENU_SHORT_PRESS_US (600 * 1000) /* longer: the quick menu */
#define MENU_GAME_FRONT_US (400 * 1000)  /* the game drew this recently */
#define MENU_SHELL_IDLE_US (400 * 1000)  /* LiveArea hasn't drawn for this long */
#define MENU_IGNORE_US (300 * 1000)      /* input this soon after it shows */
#define MENU_TIMEOUT_US (30 * 1000 * 1000) /* only the menu over LiveArea: then LiveArea */
#define MENU_HOLD_MAX_US (2 * 1000 * 1000) /* blanking until release, at most */
#define MENU_RESUME_COVER_MS 3000
#define MENU_STICK_ON 64          /* of 128 from the centre: a move */
#define MENU_STICK_OFF 32         /* back within this: re-armed */
#define MENU_STICK_DELAY_US (450 * 1000)
#define MENU_STICK_REPEAT_US (220 * 1000)
#define MENU_DRAW_COVER_MS 600 /* black from PS release until the menu is drawn */
#define MENU_SRC_MAX_W 1920 /* game frames wider than this: no picture */

/* 1.11: memory. Held all the time (menu_art_mem, 176 KB): the plugin's
 * art, each row of L and F compressed as it arrives (1.3.0: in colour, the
 * whole screen, and no more memory than before: a row the same as the one
 * above is kept once), and the icon. Held only from a PS press until the
 * menu has closed (gf_mem): one row of each unpacked at a time, the
 * background's working memory and the off-screen area. Measured 1.11-dev13:
 * 1.2 MB held from boot left too little kernel memory for AC III with
 * udcd_uvc capturing (the game failed to load, C1-9322-6, or the Vita
 * restarted); without it, it loaded. If the working memory can't be had at
 * a press, the press is LiveArea's, as without the menu. */
#define ART_ICON 0
#define ART_OFF (ART_ICON + ML_ICON_BYTES)      /* where each row of L and F starts */
#define ART_LINE (ART_OFF + 2 * ML_H * 4)       /* a row on its way in */
#define ART_ROWS (ART_LINE + ML_W * 4)
#define ART_MEM_SIZE 0x2C000
#define ART_ROWS_MAX (ART_MEM_SIZE - ART_ROWS)  /* 104 KB; measured with the Mac test: 40 KB for the usual menu */
/* the menu's working memory, in one block */
#define MO_L 0                          /* one row of L, unpacked */
#define MO_F (MO_L + ML_W * 4)          /* one of F */
#define MO_STRIP (MO_F + ML_W * 4)      /* four full-size rows, for the smaller screens */
#define MO_GRID (MO_STRIP + ML_W * 4 * 4)
#define MO_GTMP (MO_GRID + ML_GW * ML_GH * 3)
#define MO_SUMS (MO_GTMP + ML_GW * ML_GH * 3)
#define MO_ROW MO_STRIP /* a row of the game's frame: read before anything is composed in the strip */
#define MO_SCRATCH (MO_SUMS + ML_GW * ML_GH * 3 * 2) /* ml_compose's */
_Static_assert(MENU_SRC_MAX_W * 4 <= ML_W * 4 * 4, "MO_ROW in MO_STRIP");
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
static volatile int ig_cover;  /* the cover over LiveArea, from the PS press until the game is paused */
static volatile int ig_ghost;  /* the cover, see-through, still SceShell's frame: kept until SceShell sets its layer again */
static volatile SceUID ig_mute_pid; /* the game whose sound is zeroed (main.c, m_output) */
static SceUID menu_evf = -1; /* set when a choice waits for the plugin (rtlMenuWait) */
static int gf_on, gf_choice; /* the menu drawn on the paused game's own frame; the choice made there */
static void gf_set_focus(int f);
/* Touch while the menu is on the paused game: the touch driver's callback
 * (ksceTouchSetCtrlpCallback), called with each panel's sample before it is
 * handed to the panel's owner. Every read (ksceTouchPeek, its region form,
 * SceShell's own reads, the system dialogs' region 0x81) is filtered by the
 * owner, the paused game, and gives nothing. Read only. */
static int (*tp_get)(SceUInt32, SceUInt32 *);  /* ksceTouchGetSamplingState */
static int (*tp_set)(SceUInt32, SceUInt32);    /* ksceTouchSetSamplingState */
static int (*tp_cb_set)(void *);               /* ksceTouchSetCtrlpCallback */
static int tp_cb_ok;
static volatile int tp_n, tp_x, tp_y;
static volatile uint32_t tp_t; /* when the last front sample came (low 32 bits of the system time) */
static void tp_cb(int port, void *d) { /* in the touch driver: no waiting */
  if (port != 0 || !d || !gf_on)
    return;
  const unsigned char *t = d; /* SceTouchData: reportNum at 12, report[0].x, y at 18, 20 */
  tp_n = (int)*(const uint32_t *)(t + 12);
  tp_x = *(const int16_t *)(t + 18);
  tp_y = *(const int16_t *)(t + 20);
  tp_t = (uint32_t)ksceKernelGetSystemTimeWide();
}
static unsigned char *menu_work_base;     /* the working memory: in the screen's block, or a block of its own */
static SceUID menu_work_uid = -1;         /* that block of its own, from the kernel's memory (1.11-dev33) */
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
/* rtlMenuInfo: what touch and timing looked like (1.7-dev2: the log) */
static volatile int mi_touch_samples, mi_touch_n, mi_touch_x, mi_touch_y, mi_peek;
static volatile unsigned mi_capture_us, mi_compose_us, mi_move_us;
/* the front panel as LiveArea itself last read it (mask_out) */
static volatile int sh_touch_n, sh_touch_x, sh_touch_y;
static volatile SceUInt64 sh_touch_t;
/* the left stick's up-down, as LiveArea read it (port 0), and our own read */
/* 1.2.0: the stick's further axis from the centre, as one value (left or
 * up: below 128): items are side by side in the minimal style */
static int menu_axis(int lx, int ly) {
  int dx = lx - 128, dy = ly - 128;
  return (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? lx : ly;
}
static volatile int sh_ly = -1, sh_lx = 128; /* 1.2.0: left-right too */
static volatile SceUInt64 sh_ly_t;
static volatile int mi_ly_min = 255, mi_ly_max = 0, mi_ly_src; /* 1 LiveArea's, 2 ours */
static unsigned char *menu_mem;      /* working memory: from a PS press until the menu closes */
static unsigned char *menu_art_mem;  /* the plugin's art, compressed, and the icon */
static SceUID menu_art_uid = -1;
static volatile unsigned mi_nomem;   /* PS presses left to LiveArea: no working memory */
static volatile int mi_err_work, mi_err_fb, mi_fb_kind; /* why (the last refusal); the screens' memory: 1 video, 2 main */
/* the plugin's L and F as it sends them (RTL_MENU_LAYER_L2, _F2), packed
 * row by row (menu_layers.h), L then F, top to bottom */
static MlStore menu_store;
static int menu_next_row;  /* the next row of 2 * ML_H expected */
static int menu_art_ok;    /* both whole and the scene given: use them, else the built-in screen */
static MlScene menu_scene; /* the plugin's */
static const MlScene *menu_sc = &menu_en_scene; /* in use: the plugin's or the built-in one */
static int menu_ready;
static int menu_err = -2; /* why not ready: -2 no memory, -3 bad image, -4 no input hooks */
static volatile SceUID menu_pid, menu_guid; /* armed game, 0 = off */
static volatile int game_drew;
static volatile int ig_state; /* PS-menu path; read by the display hook */
static volatile int ig_direct; /* menu opened under SceShell's PS lock */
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
static int menu_icon_ok;                     /* the plugin gave an icon (its size: menu_icon_s) */
static int menu_icon_s;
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

/* ---- Our own screen in the game's place (1.3.1): Adrenaline with its
 * Graphics Filtering on Original. The PSP side redraws the one picture on
 * the screen itself, also while the game's process is paused, so a menu
 * drawn on it was gone at once (1.3.1-dev2); a PS1 game's picture is its own
 * size (317 x 255 seen). So a screen of ours, with a copy of the picture,
 * takes its place before the pause, and the menu goes on that: full size
 * (2 MB, from the memory games share; the kernel's own has little more in
 * all), else half size.
 * Layers are per process: the game's own thread, held in rtl_name2_c, makes
 * the display calls, with ksceDisplaySetFrameBuf. The internal call our
 * hook is on, repeated from there, answered 0 and changed nothing (dev4). */
static uint32_t *volatile os_fb;
static SceUID os_uid = -1;
static SceUID os_pid; /* the game it was for */
static SceSize os_area;
static int os_w, os_h, os_pitch;
static volatile int os_req, os_res; /* 1: show it, please; 2: being done; 0: done, os_res the answer */
static volatile int os_on;          /* shown: the game's picture is still to be put back */
static volatile SceUInt64 os_t;     /* put back then */
static SceDisplayFrameBuf os_game;  /* the game's picture */
/* What is put back: that picture or, for a PS1 game's, the last plain 480 x
 * 272 one the game's process handed over. The display refuses the PS1 one
 * from us (16-bit: 0x80290003), and Sony's emulator shows it itself, as it
 * does after LiveArea (1.3.1-dev6). Not on a stack: the display may read it
 * later. */
static SceDisplayFrameBuf os_ret;
#define OS_FMT_15 0x50000000 /* a1b5g5r5 */
static volatile int mi_os_n, mi_os_wh, mi_os_age, mi_os_back_n, mi_os_back, mi_os_kind, mi_os_tries, mi_os_plain;
static int os_in(const void *p) {
  uintptr_t a = (uintptr_t)p, b = (uintptr_t)os_fb;
  return b && a >= b && a < b + os_area;
}

/* From the display hook, every frame: 1 = handled (result in *ret). */
/* 1: the frame SceShell asked for is replaced by *out (NULL empties its layer) */
static int menu_frame(int head, int index, const SceDisplayFrameBuf *p, const SceDisplayFrameBuf **out) {
  SceUID pid = ksceKernelGetProcessId();
  if (index == APP_LAYER && p && os_fb && p->base == (void *)os_fb)
    return 0; /* our own screen in the game's place (os_serve) */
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
  if (ig_direct && ig_state == 2 && index == SHELL_LAYER && pid == shell_pid) {
    /* The direct menu is painted into the game's frame. Hide Shell's layer
     * above it too, so ScePaf HUDs such as VitaTuner's FPS text don't cover
     * the menu. The next Shell frame is passed through as soon as it closes. */
    shell_shown = 1;
    *out = NULL;
    return 1;
  }
  if (menu_cover_until && index == SHELL_LAYER && p && pid == shell_pid) {
    if (now_us() < menu_cover_until) { /* LiveArea, while the menu is drawn: black instead */
      shell_shown = 1;
      *out = NULL;
      return 1;
    }
    menu_cover_until = 0;
  }
  if (menu_linger && !on)
    menu_linger = 0; /* the game is back (or the cover timed out) */
  if (ig_cover && index == SHELL_LAYER && !p && pid == shell_pid && menu_ready && menu_fb) {
    /* SceShell empties its layer as the game comes back (the game's own
     * frames showed there for ~0.1 s): the cover stays until the menu is drawn */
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
    *out = &cf;
    return 1;
  }
  if (!(menu_on || menu_linger || ig_cover) || index != SHELL_LAYER || !p || pid != shell_pid || !menu_ready || !menu_fb)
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
  *out = fbp;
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
      sh_lx = cd[12];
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


/* L and F stay packed; the menu unpacks a row when it draws it. */
static const uint8_t *menu_rows_data;
static const uint32_t *menu_rows_off;
static unsigned menu_rows_len;
static int menu_row_have[2] = {-1, -1}; /* the row unpacked now */

static const uint32_t *menu_row(int k, int y) {
  uint32_t *out = (uint32_t *)(menu_mem + (k ? MO_F : MO_L));
  if (y != menu_row_have[k]) {
    uint32_t o = menu_rows_off[k * ML_H + y];
    ml_unpack_row(menu_rows_data + o, menu_rows_len - o, out);
    menu_row_have[k] = y;
  }
  return out;
}

/* At a press, in new working memory: the plugin's art, or the built-in. */
static void menu_rows_use(void) {
  menu_row_have[0] = menu_row_have[1] = -1;
  if (menu_art_ok) {
    menu_rows_data = menu_store.data;
    menu_rows_off = menu_store.off;
    menu_rows_len = menu_store.len;
    menu_sc = &menu_scene;
  } else {
    menu_rows_data = menu_en_rows;
    menu_rows_off = menu_en_off;
    menu_rows_len = sizeof(menu_en_rows);
    menu_sc = &menu_en_scene;
  }
}
/* the icon to draw, or NULL */
static const uint32_t *menu_icon(void) {
  return menu_icon_ok && menu_sc->icon[2] && menu_icon_s == menu_sc->icon[2]
             ? (const uint32_t *)(menu_art_mem + ART_ICON)
             : NULL;
}

/* the built-in screen: English rows, no icon or name */
static void menu_builtin(void) {
  menu_art_ok = 0;
  menu_icon_ok = 0;
  menu_next_row = 0;
}

/* Rows y .. y + rows - 1 of L (k 0) or F (1), from the plugin: 0, or -2 out
 * of order, -4 unreadable, -6 too big packed (the plugin then draws
 * something simpler). */
static int menu_art_band(int k, int y, int rows, const unsigned char *px) {
  uint32_t *line = (uint32_t *)(menu_art_mem + ART_LINE);
  if (!k && y == 0) { /* new art */
    menu_art_ok = 0;
    menu_next_row = 0;
    menu_store.data = menu_art_mem + ART_ROWS;
    menu_store.off = (uint32_t *)(menu_art_mem + ART_OFF);
    menu_store.cap = ART_ROWS_MAX;
    menu_store.len = menu_store.last = 0;
  }
  if (menu_art_ok || k * ML_H + y != menu_next_row)
    return -2;
  for (int r = 0; r < rows; r++) {
    if (ksceKernelCopyFromUser(line, px + (SceSize)r * ML_W * 4, ML_W * 4) < 0)
      return -4;
    if (ml_store_row(&menu_store, menu_next_row, line) < 0) {
      menu_next_row = -1; /* only new art now */
      return -6;
    }
    menu_next_row++;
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
  menu_rows_use();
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
  /* 1.11-dev33: first the full-size screen alone (2040 KB in one piece),
   * with the working memory and the off-screen area in a block of the
   * kernel's own memory, not the one games share. Measured in FAKE-08:
   * 2048-2111 KB free in one piece, 2048 KB in all: the screen fits, the
   * screen with the rest in one block (about 2.5 MB) didn't. */
  {
    SceUID us = menu_fb_alloc("rtl_ps_menu", MENU_FB_AREA, 64);
    if (us >= 0) {
      SceUID uw = ksceKernelAllocMemBlock("rtl_ps_menu_work", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, MENU_MEM_SIZE, NULL);
      void *bs = NULL, *bw = NULL;
      uintptr_t ps = 0;
      if (uw >= 0 && ksceKernelGetMemBlockBase(us, &bs) >= 0 && ksceKernelVAtoPA(bs, &ps) >= 0 &&
          ksceKernelGetMemBlockBase(uw, &bw) >= 0) {
        mi_fb_kind |= 8; /* moves drawn on screen */
        menu_fb_uid = us;
        menu_fb2_uid = -1;
        menu_work_uid = uw;
        menu_half = MENU_SIZE_FULL;
        menu_fb_area = MENU_FB_AREA;
        menu_work_base = bw;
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
  /* full size, then three-quarter and half size, each in one block with the
   * working memory */
  static const struct { SceSize area; int half; } tier[3] = {
      {MENU_FB_AREA, MENU_SIZE_FULL}, {MENU_MID_AREA, MENU_SIZE_MID}, {MENU_HALF_AREA, MENU_SIZE_HALF}};
  SceUID u1 = -1;
  int i;
  for (i = 0; i < 3 && u1 < 0; i++)
    u1 = menu_fb_alloc(tier[i].half ? "rtl_ps_menu_small" : "rtl_ps_menu", tier[i].area + MENU_MEM_SIZE,
                       (tier[i].half == MENU_SIZE_HALF ? 4 : tier[i].half == MENU_SIZE_MID ? 16 : 0) | 8);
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
  if (!menu_fb || menu_on || menu_pressing || menu_linger || menu_cover_until || ig_cover)
    return;
  SceUInt64 t = now_us(), since = menu_layer_t;
  if (ig_ghost && menu_layer_ours)
    return; /* still SceShell's frame (see-through): kept until SceShell sets its layer */
  if (menu_layer_ours) {
    if (t - since < MENU_SCREENS_FREE_US + 100 * 1000)
      return;
    TAI_CONTINUE(int, rtl_dref, menu_head, SHELL_LAYER, NULL, 1); /* LiveArea isn't drawing: empty its layer */
    shell_shown = 0;
    menu_layer_ours = 0;
    menu_layer_t = now_us();
    return; /* given back at a later poll */
  }
  if (since >= menu_screens_t && t - since < MENU_SCREENS_FREE_US)
    return; /* moved off ours just now: a few vblanks more */
  ig_ghost = 0;
  SceUID u1 = menu_fb_uid, uw = menu_work_uid;
  menu_mem = NULL; /* it was in this block, or in uw */
  menu_work_base = NULL;
  menu_work_uid = -1;
  menu_fb_area = 0;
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
  ml_grid_finish(sums, menu_mem + MO_GRID, menu_mem + MO_GTMP, menu_art_ok ? &menu_scene : &menu_en_scene);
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
  const uint32_t *icon = menu_icon();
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
      ml_compose(strip, NULL, y, y + g, xa, xb, grid, (const uint32_t *)(menu_mem + MO_L), (const uint32_t *)(menu_mem + MO_F), icon, menu_focus,
                 menu_sc, menu_mem + MO_SCRATCH);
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
  ml_compose(fb, fb2, y0, y1, xa, xb, grid, (const uint32_t *)(menu_mem + MO_L), (const uint32_t *)(menu_mem + MO_F), icon, menu_focus,
             menu_sc, menu_mem + MO_SCRATCH);
  if (menu_to.p)
    return; /* copied onto the screen and flushed by the caller */
  menu_flush((uint32_t *)fb + y0 * ML_W, (unsigned)((y1 - y0) * ML_W * 4));
  if (fb2)
    menu_flush((uint32_t *)fb2 + y0 * ML_W, (unsigned)((y1 - y0) * ML_W * 4));
}

static void *menu_back(void) { return menu_front == menu_fb ? menu_fb2 : menu_fb; }

/* The whole screen, in both: before it shows. */
static void menu_paint_all(void) {
  SceUInt64 t0 = now_us();
  menu_front = menu_fb;
  menu_paint2(menu_fb, menu_fb2 != menu_fb ? menu_fb2 : NULL, 0, ML_H, 0, ML_W);
  mi_compose_us = (unsigned)(now_us() - t0);
}

static void menu_set_focus(int f) {
  if (f < 0 || f >= ML_ROWS || f == menu_focus)
    return;
  if (gf_on) {
    gf_set_focus(f);
    return;
  }
  SceUInt64 t0 = now_us();
  const int *a = menu_sc->box[menu_focus], *b = menu_sc->box[f];
  menu_focus = f;
  menu_paint2(menu_fb, NULL, a[1], a[3], a[0], a[2]); /* the old item, plain */
  menu_paint2(menu_fb, NULL, b[1], b[3], b[0], b[2]); /* the new one, highlighted */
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
  if (gf_on) { /* the menu on the game's frame: ig_step carries it out */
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
  if (gf_on) { /* the menu on the paused game: the driver's samples; none for 50 ms is no finger */
    n = tp_cb_ok && (uint32_t)now_us() - tp_t <= 50 * 1000 ? tp_n : 0;
    x = tp_x;
    y = tp_y;
  } else if (now_us() - sh_touch_t < 100 * 1000) {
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
    row = ml_hit(menu_sc, x / 2, y / 2);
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


/* ==== The PS menu on the game's own frame (1.1.0).
 * At the press a half-size, blurred and darkened copy of the game's picture
 * covers the screen as SceShell's frame (the cover). LiveArea takes over
 * behind it; once it draws, the plugin is asked for the game back. When the
 * game draws again it is paused and the menu is drawn, sharp, on its own
 * frame; the cover is made see-through (alpha 0), since SceShell's layer
 * can't be emptied while the game is in front but the display blends it by
 * alpha. The menu needs no screen memory from the game. ==== */
static int (*ig_emul)(unsigned int, unsigned char, unsigned int, unsigned int, unsigned int); /* ksceCtrlSetButtonEmulation */
static int (*ig_suspend)(SceUID, int);
static int (*ig_resume)(SceUID);
static int (*ig_copy_to)(SceUID, void *, const void *, SceSize); /* ksceKernelCopyToUserProc */
static int (*ig_rtc)(SceUInt64 *);         /* ksceRtcGetCurrentTick */
static int (*ig_ask_sleep)(void);          /* kscePowerRequestSuspend */
static int (*ig_shown)(SceUID, int, int, SceDisplayFrameBufInfo *); /* ksceDisplayGetProcFrameBufInternal */
static SceUID ig_pid; /* the paused game */
/* the two copies below also take our own screen's addresses */
static int (*os_copy_from)(SceUID, void *, const void *, SceSize);
static int (*os_copy_to)(SceUID, void *, const void *, SceSize);
static int os_from(SceUID pid, void *d, const void *s, SceSize n) {
  if (!os_in(s))
    return os_copy_from(pid, d, s, n);
  memcpy(d, s, n);
  return 0;
}
static int os_to(SceUID pid, void *d, const void *s, SceSize n) {
  if (!os_in(d))
    return os_copy_to(pid, d, s, n);
  memcpy(d, s, n);
  menu_flush(d, n);
  return 0;
}
static int (*os_set)(const SceDisplayFrameBuf *, int); /* ksceDisplaySetFrameBuf */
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
    os_copy_to = (int (*)(SceUID, void *, const void *, SceSize))f, ig_copy_to = os_to; /* os_to calls it */
  f = 0;
  if (!tp_get && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x174D0333, &f) >= 0 && f)
    tp_get = (int (*)(SceUInt32, SceUInt32 *))f;
  f = 0;
  if (!tp_set && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x1247257A, &f) >= 0 && f)
    tp_set = (int (*)(SceUInt32, SceUInt32))f;
  f = 0;
  if (!tp_cb_set && module_get_export_func(KERNEL_PID, "SceTouch", 0xA4A7DAFC, 0x628D9324, &f) >= 0 && f)
    tp_cb_set = (int (*)(void *))f;
  f = 0;
  if (!ig_rtc && module_get_export_func(KERNEL_PID, "SceRtc", 0x0351D827, 0xDEC408D4, &f) >= 0 && f)
    ig_rtc = (int (*)(SceUInt64 *))f;
  f = 0;
  if (!ig_ask_sleep && module_get_export_func(KERNEL_PID, "ScePower", 0x1590166F, 0xAC32C9CC, &f) >= 0 && f)
    ig_ask_sleep = (int (*)(void))f;
  f = 0;
  if (!ig_shown && module_get_export_func(KERNEL_PID, "SceDisplay", 0x9FED47AC, 0x3BC165EF, &f) >= 0 && f)
    ig_shown = (int (*)(SceUID, int, int, SceDisplayFrameBufInfo *))f;
  f = 0;
  if (!os_set && module_get_export_func(KERNEL_PID, "SceDisplay", 0x9FED47AC, 0x289D82FE, &f) >= 0 && f)
    os_set = (int (*)(const SceDisplayFrameBuf *, int))f;
  f = 0;
  if (!ig_emul && module_get_export_func(KERNEL_PID, "SceCtrl", 0x7823A5D1, 0x1E750326, &f) >= 0)
    ig_emul = (int (*)(unsigned int, unsigned char, unsigned int, unsigned int, unsigned int))f;
}

/* Working memory in a block of the kernel's own memory, only from the press
 * until the menu closes; rows composed off the screen there, then copied onto
 * the game's frame. */
static SceUID gf_uid = -1;
static unsigned char *gf_mem;
static uint32_t *gf_stage;
static SceSize gf_stage_bytes;
static char *gf_base;
static int gf_pitch;
static int gf_sc = 1; /* 2: the game's frame is 480 x 272 (Adrenaline at times): the menu shrunk 2 x 2 */
static int gf_bg = -1; /* the background made at the press */
/* A sharp background (the theme's blur=0): the menu is drawn on the game's
 * own frame, so each row of it is read just before the menu covers it. What
 * a highlight move redraws, the three items' boxes, is copied first, in a
 * block of its own until the menu closes. No room for it, or not readable:
 * the blurred background, as with blur=2.
 * Read and drawn a few rows at a time, the menu was seen to come down the
 * screen (about 150 ms, 1.3.0-dev10): the frame is read whole into memory
 * had only for that, the menu put together there, and copied on at once.
 * 2 MB in one block was refused in DaedalusX64 (dev11: the menu came in two
 * halves; about 2.1 MB is free there, the menu's other memory included). So:
 * three bytes a pixel, 1.5 MB, in GF_PIECES blocks, the first ones in the
 * off-screen area. Fewer to be had: in so many parts; none: as before. */
#define GF_KEEP_MAX (1024 * 1024)
enum { GF_GRID, GF_FRAME, GF_KEPT, GF_WHOLE };
#define GF_CALL_ROWS 4 /* rows copied in one call: MO_STRIP */
#define GF_PIECES 17   /* 32 rows each (16 at half size) */
_Static_assert(ML_H / 2 % GF_PIECES == 0 && ML_H / 2 / GF_PIECES % GF_CALL_ROWS == 0, "whole pieces");
static int gf_from; /* where gf_sharp_row reads */
static SceUID gf_keep_uid = -1;
static uint8_t *gf_keep[ML_ROWS]; /* three bytes a pixel, each row GF_ROW3 bytes */
#define GF_ROW3(w) (((w) * 3 + 3) & ~3)
static int gf_keep_box[ML_ROWS][4]; /* in the frame's own pixels */
static volatile int mi_sharp_n, mi_sharp; /* for the plugin's log: menus asking for it; the last one: 1 sharp, 2 no memory, 3 not readable */
static volatile unsigned mi_sharp_us, mi_sharp_kb, mi_sharp_on_us; /* on: from the first copy onto the screen to the last */
static volatile int mi_sharp_parts; /* copied on in so many parts; 0: a few rows at a time */
static volatile unsigned mi_sharp_read_us;
static volatile int mi_sharp_mem; /* pieces in the off-screen area, | << 8 in blocks of their own */
/* the frame's rows gf_whole_y to gf_whole_y + gf_whole_n - 1, ML_W (or half)
 * wide, gf_piece_rows in each piece */
static uint8_t *gf_piece[GF_PIECES];
static SceUID gf_piece_uid[GF_PIECES];
static int gf_pieces, gf_piece_rows, gf_whole_y, gf_whole_n;
static uint8_t *gf_whole_row(int y) {
  y -= gf_whole_y;
  return gf_piece[y / gf_piece_rows] + (y % gf_piece_rows) * GF_ROW3(ML_W >> (gf_sc == 2));
}
/* n pixels to three bytes each and back; d, s: a row's start (4-aligned) */
static void gf_pack(uint8_t *d, const uint32_t *s, int n) {
  uint32_t *w = (uint32_t *)d;
  for (; n >= 4; n -= 4, s += 4, w += 3) {
    uint32_t a = s[0], b = s[1], c = s[2], e = s[3];
    w[0] = (a & 0xFFFFFF) | b << 24;
    w[1] = (b >> 8 & 0xFFFF) | c << 16;
    w[2] = (c >> 16 & 0xFF) | e << 8;
  }
  for (d = (uint8_t *)w; n > 0; n--, s++, d += 3) {
    d[0] = (uint8_t)*s;
    d[1] = (uint8_t)(*s >> 8);
    d[2] = (uint8_t)(*s >> 16);
  }
}
static void gf_unpack(uint32_t *d, const uint8_t *s, int from, int n) { /* from pixel `from` on */
  for (s += from * 3; n > 0 && from & 3; n--, from++, s += 3)
    *d++ = 0xFF000000u | (uint32_t)s[2] << 16 | (uint32_t)s[1] << 8 | s[0];
  const uint32_t *w = (const uint32_t *)s;
  for (; n >= 4; n -= 4, d += 4, w += 3) {
    uint32_t a = w[0], b = w[1], c = w[2];
    d[0] = 0xFF000000u | a;
    d[1] = 0xFF000000u | a >> 24 | b << 8;
    d[2] = 0xFF000000u | b >> 16 | c << 16;
    d[3] = 0xFF000000u | c >> 8;
  }
  for (s = (const uint8_t *)w; n > 0; n--, s += 3)
    *d++ = 0xFF000000u | (uint32_t)s[2] << 16 | (uint32_t)s[1] << 8 | s[0];
}
static int gf_sharp_row(int y, int xa, int xb, uint32_t *o) {
  int s = gf_sc == 2, x0 = xa >> s, x1 = (xb + s) >> s, n = x1 - x0;
  y >>= s;
  if (gf_from == GF_FRAME) {
    if (menu_copy_proc(ig_pid, o + xa, gf_base + ((SceSize)y * gf_pitch + x0) * 4, (SceSize)n * 4) < 0)
      return 0;
  } else if (gf_from == GF_WHOLE) {
    if (y < gf_whole_y || y >= gf_whole_y + gf_whole_n)
      return 0;
    gf_unpack(o + xa, gf_whole_row(y), x0, n);
  } else if (gf_from == GF_KEPT) {
    int i = 0;
    while (i < ML_ROWS && (x0 < gf_keep_box[i][0] || x1 > gf_keep_box[i][2] || y < gf_keep_box[i][1] || y >= gf_keep_box[i][3]))
      i++;
    if (i == ML_ROWS)
      return 0;
    const int *b = gf_keep_box[i];
    gf_unpack(o + xa, gf_keep[i] + (y - b[1]) * GF_ROW3(b[2] - b[0]), x0 - b[0], n);
  } else {
    return 0;
  }
  if (s) /* half size: each pixel twice, from the right */
    for (int x = xb - 1; x > xa; x--)
      o[x] = o[xa + (x >> 1) - x0];
  return 1;
}
static void gf_whole_free(void) {
  while (gf_pieces > 0)
    if (gf_piece_uid[--gf_pieces] >= 0)
      ksceKernelFreeMemBlock(gf_piece_uid[gf_pieces]);
  gf_whole_n = 0;
}
/* memory for the whole frame, or for as much of it as there is */
static void gf_whole_get(void) {
  int s = gf_sc == 2;
  gf_whole_free();
  gf_piece_rows = (ML_H >> s) / GF_PIECES;
  SceSize size = (SceSize)gf_piece_rows * GF_ROW3(ML_W >> s);
  /* the off-screen area: only highlight moves use it */
  for (SceSize at = 0; gf_stage && at + size <= gf_stage_bytes && gf_pieces < GF_PIECES; at += size) {
    gf_piece_uid[gf_pieces] = -1;
    gf_piece[gf_pieces++] = (uint8_t *)gf_stage + at;
  }
  mi_sharp_mem = gf_pieces;
  while (gf_pieces < GF_PIECES) {
    void *p = NULL;
    SceUID u = ksceKernelAllocMemBlock("rtl_ps_menu_whole", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, (size + 0xFFF) & ~0xFFF, NULL);
    if (u < 0)
      break;
    if (ksceKernelGetMemBlockBase(u, &p) < 0) {
      ksceKernelFreeMemBlock(u);
      break;
    }
    gf_piece_uid[gf_pieces] = u;
    gf_piece[gf_pieces++] = p;
    mi_sharp_mem += 1 << 8;
  }
}
/* the frame's rows into the pieces (on 0), or the pieces onto the frame (1) */
static int gf_whole_move(int on) {
  int w = ML_W >> (gf_sc == 2), step = gf_pitch == w ? GF_CALL_ROWS : 1;
  uint32_t *st = (uint32_t *)(gf_mem + MO_STRIP);
  for (int y = gf_whole_y; y < gf_whole_y + gf_whole_n; y += step) {
    char *at = gf_base + (SceSize)y * gf_pitch * 4;
    if (!on && menu_copy_proc(ig_pid, st, at, (SceSize)(step * w) * 4) < 0)
      return 0;
    for (int i = 0; i < step; i++)
      on ? gf_unpack(st + i * w, gf_whole_row(y + i), 0, w) : gf_pack(gf_whole_row(y + i), st + i * w, w);
    if (on)
      ig_copy_to(ig_pid, at, st, (SceSize)(step * w) * 4);
  }
  return 1;
}
static int gf_whole_read(int y) {
  int left = (ML_H >> (gf_sc == 2)) - y, cap = gf_pieces * gf_piece_rows;
  SceUInt64 t0 = now_us();
  gf_whole_y = y;
  gf_whole_n = left < cap ? left : cap;
  if (!gf_whole_move(0))
    gf_whole_n = 0;
  mi_sharp_read_us += (unsigned)(now_us() - t0);
  return gf_whole_n > 0;
}
static void gf_sharp_free(void) {
  gf_whole_free();
  gf_from = GF_GRID;
  if (gf_keep_uid >= 0)
    ksceKernelFreeMemBlock(gf_keep_uid);
  gf_keep_uid = -1;
}
/* before anything is drawn on the frame */
static void gf_sharp_get(void) {
  gf_sharp_free();
  if (!ml_sharp(menu_sc) || menu_bg != RTL_MENU_BG_OK || !menu_copy_proc)
    return;
  int s = gf_sc == 2;
  SceSize size = 0;
  for (int i = 0; i < ML_ROWS; i++) { /* whole 2 x 2 blocks, as gf_set_focus draws them */
    const int *f = menu_sc->box[i];
    int *b = gf_keep_box[i];
    b[0] = (f[0] & ~1) >> s;
    b[1] = f[1] >> s;
    b[2] = ((f[2] + 1) & ~1) >> s;
    b[3] = (f[3] + s) >> s;
    size += (SceSize)(GF_ROW3(b[2] - b[0]) * (b[3] - b[1]));
  }
  mi_sharp = 2;
  mi_sharp_parts = 0;
  mi_sharp_on_us = 0;
  mi_sharp_read_us = 0;
  size = (size + 0xFFF) & ~0xFFF;
  mi_sharp_kb = size / 1024;
  void *p = NULL;
  if (size <= GF_KEEP_MAX)
    gf_keep_uid = ksceKernelAllocMemBlock("rtl_ps_menu_behind", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, size, NULL);
  if (gf_keep_uid < 0 || ksceKernelGetMemBlockBase(gf_keep_uid, &p) < 0) {
    gf_sharp_free();
    return;
  }
  gf_whole_get();
  if (gf_pieces && !gf_whole_read(0))
    gf_whole_free();
  uint8_t *d = p;
  uint32_t *row = (uint32_t *)(gf_mem + MO_STRIP);
  for (int i = 0; i < ML_ROWS; i++) {
    const int *b = gf_keep_box[i];
    int w = b[2] - b[0];
    gf_keep[i] = d;
    for (int y = b[1]; y < b[3]; y++, d += GF_ROW3(w)) {
      if (y < gf_whole_n) {
        gf_unpack(row, gf_whole_row(y), b[0], w);
      } else if (menu_copy_proc(ig_pid, row, gf_base + ((SceSize)y * gf_pitch + b[0]) * 4, (SceSize)w * 4) < 0) {
        gf_sharp_free();
        mi_sharp = 3;
        return;
      }
      gf_pack(d, row, w);
    }
  }
  mi_sharp = 1;
  gf_from = GF_FRAME;
}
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
  gf_sharp_free();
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
  menu_rows_use();
}
static void gf_compose(uint32_t *buf, int y0, int y1, int xa, int xb) {
  menu_mem = gf_mem;
  const uint8_t *grid = menu_bg == RTL_MENU_BG_OK ? gf_mem + MO_GRID : NULL;
  const uint32_t *icon = menu_icon();
  menu_to.p = buf;
  menu_to.stride = xb - xa;
  menu_to.ox = xa;
  menu_to.oy = y0;
  ml_compose(buf, NULL, y0, y1, xa, xb, grid, (const uint32_t *)(gf_mem + MO_L), (const uint32_t *)(gf_mem + MO_F), icon,
             menu_focus, menu_sc, gf_mem + MO_SCRATCH);
  menu_to.p = NULL;
}
/* one 2 x 2 block's average (a8b8g8r8, rounded) */
static inline uint32_t gf_avg4(uint32_t a, uint32_t b, uint32_t c, uint32_t e) {
  uint32_t lo = ((a & 0x00FF00FF) + (b & 0x00FF00FF) + (c & 0x00FF00FF) + (e & 0x00FF00FF) + 0x00020002) >> 2;
  uint32_t hi = (((a >> 8) & 0x00FF00FF) + ((b >> 8) & 0x00FF00FF) + ((c >> 8) & 0x00FF00FF) + ((e >> 8) & 0x00FF00FF) +
                 0x00020002) >> 2;
  return (lo & 0x00FF00FF) | ((hi & 0x00FF00FF) << 8);
}
static void gf_copy(uint32_t *buf, int y0, int y1, int xa, int xb) {
  int w = xb - xa;
  if (gf_sc == 2) { /* rows in pairs, x even: each 2 x 2 averaged in place into the pair's first row */
    for (int y = y0; y + 1 < y1; y += 2) {
      uint32_t *r0 = buf + (y - y0) * w, *r1 = r0 + w;
      for (int x = 0; x + 1 < w; x += 2)
        r0[x >> 1] = gf_avg4(r0[x], r0[x + 1], r1[x], r1[x + 1]);
      ig_copy_to(ig_pid, gf_base + (SceSize)(y >> 1) * gf_pitch * 4 + (SceSize)(xa >> 1) * 4, r0, (SceSize)(w >> 1) * 4);
    }
    return;
  }
  for (int y = y0; y < y1; y++)
    ig_copy_to(ig_pid, gf_base + (SceSize)y * gf_pitch * 4 + (SceSize)xa * 4, buf + (y - y0) * w, (SceSize)w * 4);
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
/* The whole menu, put together in the pieces. 0: not drawn, or only its
 * first parts (*done rows of the screen). */
static int gf_paint_whole(int *done) {
  int s = gf_sc == 2, h = ML_H >> s;
  SceUInt64 t0 = 0;
  *done = 0;
  mi_sharp_parts = 0;
  for (int y = 0; y < h; y += gf_whole_n) {
    if (y && !gf_whole_read(y))
      return 0;
    gf_from = GF_WHOLE;
    uint32_t *st = (uint32_t *)(gf_mem + MO_STRIP);
    for (int p = y; p < y + gf_whole_n; p++) { /* in place: a row is read before it is written */
      gf_compose(st, p << s, (p + 1) << s, 0, ML_W);
      for (int x = 0; s && x < ML_W; x += 2)
        st[x >> 1] = gf_avg4(st[x], st[x + 1], st[ML_W + x], st[ML_W + x + 1]);
      gf_pack(gf_whole_row(p), st, ML_W >> s);
    }
    if (!t0)
      t0 = now_us();
    gf_whole_move(1);
    mi_sharp_on_us = (unsigned)(now_us() - t0);
    mi_sharp_parts++;
    *done = (y + gf_whole_n) << s;
  }
  return 1;
}
static void gf_set_focus(int f) {
  if (f < 0 || f >= ML_ROWS || f == menu_focus)
    return;
  /* the old item and the new one: each its own box, whole 2 x 2 blocks if
   * the menu is shrunk onto a small frame */
  int b[2][4], w[2], n[2];
  for (int k = 0; k < 2; k++) {
    const int *s = menu_sc->box[k ? f : menu_focus];
    b[k][0] = s[0] & ~1;
    b[k][1] = gf_sc == 2 ? s[1] & ~1 : s[1];
    b[k][2] = (s[2] + 1) & ~1;
    b[k][3] = gf_sc == 2 ? (s[3] + 1) & ~1 : s[3];
    w[k] = b[k][2] - b[k][0];
    n[k] = w[k] * (b[k][3] - b[k][1]);
  }
  menu_focus = f;
  if (gf_stage && (SceSize)(n[0] + n[1]) * 4 <= gf_stage_bytes) {
    /* both composed first, then copied on together: the change is instant */
    uint32_t *st[2] = {gf_stage, gf_stage + n[0]};
    for (int k = 0; k < 2; k++)
      gf_compose(st[k], b[k][1], b[k][3], b[k][0], b[k][2]);
    for (int k = 0; k < 2; k++)
      gf_copy(st[k], b[k][1], b[k][3], b[k][0], b[k][2]);
  } else {
    for (int k = 0; k < 2; k++)
      gf_paint(b[k][1], b[k][3], b[k][0], b[k][2]);
  }
}
/* the menu over the paused game: 1 = drawn (960 x 544, or 480 x 272 at half size) */
static int gf_open(char *base, int pitch) {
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
  menu_mem = gf_mem;
  menu_bg = gf_bg == RTL_MENU_BG_OK ? gf_bg : menu_capture(); /* made at the press: the same as the cover showed */
  ml_bg_reset();
  menu_focus = 0;
  gf_on = 1;
  gf_choice = 0;
  SceUInt64 t0 = now_us();
  gf_sharp_get();
  int done = 0;
  if (!gf_whole_n || !gf_paint_whole(&done)) {
    if (gf_from == GF_WHOLE)
      gf_from = GF_FRAME;
    gf_paint(done, ML_H, 0, ML_W);
  }
  gf_whole_free();
  if (gf_from != GF_GRID)
    gf_from = GF_KEPT; /* the frame is the menu now */
  if (ml_sharp(menu_sc)) {
    mi_sharp_us = (unsigned)(now_us() - t0);
    mi_sharp_n++;
  }
  return 1;
}

/* The press, step by step (ig_state): 1 waiting for LiveArea, 4 waiting for
 * the game, 2 the menu, 3 Resume, 5 Quit, 6/7 Go to LiveArea. With the PS
 * lock (ig_direct_start) a press goes straight to 2. */
#define IG_ZOOM_US (600 * 1000) /* LiveArea's opening zoom, with a margin */
static volatile SceUInt64 ig_skip_until; /* our own PS press (Go to LiveArea): not a menu press */
static SceUInt64 ig_t, ig_t1, ig_treq;
/* 0x010E: the plugin holds SceShell's PS lock for the armed game: a short
 * PS press opens the menu straight on the game's frame (ig_direct), with
 * no cover and no LiveArea */
static volatile int ig_pslock;
#define IG_SLEEP_MUTE_US (3 * 1000 * 1000)
static SceUInt64 ig_sleep_t;    /* the menu closed because the Vita goes to sleep: muted since */
static volatile int mi_sleeps;  /* so many times */
/* Left alone, the Vita starts to sleep, but a game that keeps it awake calls
 * that off as soon as it runs again (FAKE-08: back in front 0.2 s later, 1.3.0
 * dev15). Then we ask for the sleep: a game can't call that off. */
#define IG_IDLE_US (45 * 1000 * 1000)      /* no input this long: not the power button (1 minute is the Vita's shortest) */
#define IG_CALLED_OFF_US (1200 * 1000)     /* back in front within this, by the clock that runs on in sleep: it never slept */
static SceUInt64 ig_sleep_rtc;             /* 0: the power button, or not to be had */
static int ig_sleep_asked;
static volatile int mi_sleep_asked, mi_sleep_failed;
static SceUInt64 ig_rtc_now(void) {
  SceUInt64 r = 0;
  return ig_rtc && ig_rtc(&r) >= 0 ? r : 0;
}
static SceUInt64 ig_unlock_t;
static SceUInt64 ig_la_t; /* when LiveArea first drew after Go to LiveArea */
static void ig_direct_start(void);
static SceUInt64 ig_psl_down; /* PS went down, locked: the menu at a short release */
/* Adrenaline (PSP and PS1 games) holds a PS lock of its own and, at a short
 * press, asks for its LiveArea itself (_sceAppMgrLaunchAppByName2 on its own
 * title, the same in TheOfficialFloW's, isage's and AdrBubbleBooter's
 * builds). It raced our menu: LiveArea came over it now and then. The call
 * now waits in rtl_name2_c until the menu is answered: Go to LiveArea lets it
 * through (our own PS press would be blocked by Adrenaline's lock), Resume
 * and Quit drop it. */
static volatile int ig_adr_waiting; /* a call is waiting */
static volatile int ig_adr_ans;     /* its answer: 0 none yet, 1 let it through, 2 drop it */
static SceUInt64 ig_adr_since;
static SceUInt64 ig_ps_seen_t;      /* PS last seen held */
static volatile int ig_adr_n, ig_adr_last; /* for the plugin's log: calls held, the last one's answer */
/* 1 if pid is an Adrenaline game (Sony's PSP emulator, ScePspemu, runs it).
 * There our menu opens only at Adrenaline's own LiveArea request (PS Button
 * Mode "LiveArea"): its other modes, its own menu and the quick menu's PS
 * presses stay Adrenaline's. */
static int ig_is_adr(SceUID pid) {
  static SceUID last_pid;
  static int last;
  if (!pid)
    return 0;
  if (pid != last_pid) {
    tai_module_info_t mi;
    memset(&mi, 0, sizeof(mi));
    mi.size = sizeof(mi);
    last = taiGetModuleInfoForKernel(pid, "ScePspemu", &mi) >= 0;
    last_pid = pid;
  }
  return last;
}
static void ig_end(void) {
  if (ig_adr_waiting && !ig_adr_ans)
    ig_adr_ans = 2;
  ig_psl_down = 0;
  ig_direct = 0;
  ig_unlock_t = 0;
  ig_la_t = 0;
  gf_free();
  ig_mute_pid = 0;
  ig_cover = 0;
  menu_linger = 0;
  ig_state = 0;
}
/* at the press: the cover from the game's frame, then wait for LiveArea */
static void ig_start(void) {
  ig_lookup();
  SceUID pid = app_last_pid;
  /* the cover: in the kernel's own memory (one physical piece), not the
   * games' pool: it stays SceShell's frame, see-through, until SceShell sets
   * its layer again (the next LiveArea), often through play */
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
      return; /* no cover: PS shows LiveArea as usual */
    }
    mi_fb_kind = 4 | 8 | 128; /* half, no stage, kernel memory */
    menu_fb_uid = u;
    menu_fb2_uid = -1;
    menu_work_uid = -1;
    menu_half = MENU_SIZE_HALF;
    menu_fb_area = MENU_HALF_AREA;
    menu_work_base = NULL;
      menu_fb_pa = menu_fb2_pa = pa;
    menu_black_ok = 0;
    menu_front = b;
    menu_fb2 = b;
    menu_fb = b;
    menu_screens_t = now_us();
  }
  ig_ghost = 0;
  gf_bg = -1;
  if (!gf_alloc())
    return; /* PS shows LiveArea as usual; the cover goes back at the next tidy */
  /* the cover: the menu's own background (the game's frame, blurred and
   * darkened), half size, composed in the kernel's (cached) memory */
  menu_mem = gf_mem;
  gf_bg = menu_capture();
  ml_bg_reset();
  uint32_t *strip = (uint32_t *)(gf_mem + MO_STRIP), *fb = menu_fb;
  const uint8_t *grid = gf_bg == RTL_MENU_BG_OK ? gf_mem + MO_GRID : NULL;
  menu_strip = 1;
  for (int y = 0; y < ML_H; y += 2) {
    menu_strip_y = y;
    ml_compose(strip, NULL, y, y + 2, 0, ML_W, grid, NULL, NULL, NULL, -1, menu_art_ok ? &menu_scene : &menu_en_scene,
               gf_mem + MO_SCRATCH);
    uint32_t *d = fb + (y >> 1) * MENU_HP;
    for (int x = 0; x < ML_W; x += 2)
      d[x >> 1] = gf_avg4(strip[x], strip[x + 1], strip[ML_W + x], strip[ML_W + x + 1]);
  }
  menu_strip = 0;
  menu_flush(fb, MENU_HP * MENU_HH * 4);
  menu_front = menu_fb;
  ig_cover = 1;       /* over LiveArea from its first frame */
  ig_mute_pid = pid;  /* the game's sound off from the press until it carries on */
  menu_hold_until = now_us() + MENU_HOLD_MAX_US;
  ig_state = 1;
  ig_t = now_us();
  ig_pid = pid;
}
/* the menu is on the paused game's frame: input from now on */
static void ig_menu_up(void) {
  /* touch: the driver's own samples (every other read is filtered by
   * the panel's owner, the paused game); sampling on if it was off */
  if (tp_get) {
    SceUInt32 sm = 1;
    if (tp_get(0, &sm) >= 0 && sm == 0 && tp_set)
      tp_set(0, 1);
  }
  if (tp_cb_set && !tp_cb_ok)
    tp_cb_ok = tp_cb_set((void *)tp_cb) >= 0; /* stays until restart: it only reads */
  ig_state = 2;
  ig_t1 = now_us();
  menu_active_t = ig_t1;
  menu_touch(0);
}
/* PS locked (0x010E): at a short press, pause the game and draw the menu on
 * the frame it shows now. No game frame to draw on (still loading, or a size
 * we can't draw): LiveArea, as without the menu.
 * Adrenaline with its Graphics Filtering on Original: Sony's emulator shows
 * the picture itself and hands frames over rarely (measured: 0.35 to 25 s
 * apart), so the last one we saw is old and may not be the one shown. The
 * display is asked which one is. */
/* for the plugin's log: presses with the lock that got LiveArea for want of a
 * frame to draw on; the last one: why, and the game's frame then */
enum { IG_NO_FRAME = 1, IG_OLD_FRAME, IG_NOT_PAUSED, IG_FRAME_KIND, IG_NO_MEMORY, IG_NOT_SHOWN, IG_NO_WAY_BACK, IG_NO_SCREEN };
static volatile int mi_nf_n, mi_nf_why, mi_nf_fmt, mi_nf_w, mi_nf_h, mi_nf_pitch, mi_nf_age, mi_nf_paused;
static volatile int mi_shown_n, mi_shown_same, mi_shown_age, mi_shown_r; /* menus opened on a frame asked for */
/* the app layer's frame on the screen now */
static int os_ask(SceDisplayFrameBufInfo *fi) {
  memset(fi, 0, sizeof(*fi));
  fi->size = sizeof(*fi);
  fi->framebuf.size = sizeof(fi->framebuf);
  return ig_shown ? ig_shown(-1, 0, APP_LAYER, fi) : -1;
}
/* ... the paused game's, into app_*: 1 = found */
static int ig_frame_shown(void) {
  SceDisplayFrameBufInfo fi;
  int r = os_ask(&fi);
  mi_shown_r = r < 0 ? r : (int)fi.pid;
  if (r < 0 || !menu_is_game(fi.pid) || !fi.framebuf.base)
    return 0;
  mi_shown_same = app_base == fi.framebuf.base;
  app_base = fi.framebuf.base;
  app_pitch = (int)fi.framebuf.pitch;
  app_fmt = (int)fi.framebuf.pixelformat;
  app_w = (int)fi.framebuf.width;
  app_h = (int)fi.framebuf.height;
  return 1;
}
static int os_ours(void) {
  SceDisplayFrameBufInfo fi;
  return os_ask(&fi) >= 0 && fi.framebuf.base == (void *)os_fb;
}
/* in the game's held thread: our screen on, when asked */
static void os_serve(void) {
  static SceDisplayFrameBuf fb;
  if (os_req != 1)
    return;
  os_req = 2;
  mi_os_back = 0;
  memset(&fb, 0, sizeof(fb));
  fb.size = sizeof(fb);
  fb.base = os_fb;
  fb.pitch = (unsigned)os_pitch;
  fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  fb.width = (unsigned)os_w;
  fb.height = (unsigned)os_h;
  int r = os_set(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
  if (r >= 0)
    os_on = 1;
  os_res = r;
  os_req = 0;
}
/* ... and the game's picture back, before its call carries on */
static void os_back(void) {
  if (!os_on)
    return;
  mi_os_back = os_set(&os_ret, SCE_DISPLAY_SETBUF_NEXTFRAME);
  app_base = os_ret.base;
  app_pitch = (int)os_ret.pitch;
  app_fmt = (int)os_ret.pixelformat;
  app_w = (int)os_ret.width;
  app_h = (int)os_ret.height;
  mi_os_back_n++;
  os_t = now_us();
  os_on = 0;
}
static void os_drop(void) {
  os_fb = NULL;
  if (os_uid >= 0)
    ksceKernelFreeMemBlock(os_uid);
  os_uid = -1;
}
/* every poll: the screen's memory back, once it is off for sure */
static void os_tidy(void) {
  static SceUInt64 gone;
  if (!os_fb)
    return;
  if (menu_is_game(os_pid))
    gone = 0;
  else if (!gone)
    gone = now_us();
  if (gone ? now_us() - gone < 2 * 1000 * 1000 /* the game ended: its thread too */
           : ig_state || ig_adr_waiting || os_on || mi_os_back < 0 || now_us() - os_t < 200 * 1000)
    return;
  if (gone) {
    os_on = os_req = 0;
    mi_os_back = 0;
    if (!menu_pid)
      ig_adr_waiting = 0;
  }
  gone = 0;
  os_drop();
}
static int os_get(int half) {
  SceUID u;
  if (half) {
    SceKernelAllocMemBlockKernelOpt opt;
    memset(&opt, 0, sizeof(opt));
    opt.size = sizeof(opt);
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_PHYCONT | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
    opt.alignment = 0x1000;
    u = ksceKernelAllocMemBlock("rtl_ps_screen", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_ROOT_RW, MENU_HALF_AREA, &opt);
    mi_os_kind = 0;
  } else {
    int was = mi_fb_kind;
    mi_fb_kind = 0;
    u = menu_fb_alloc("rtl_ps_screen", MENU_FB_AREA, 0);
    mi_os_kind = mi_fb_kind & 3;
    mi_fb_kind = was;
  }
  void *b = NULL;
  if (u < 0)
    return u;
  int r = ksceKernelGetMemBlockBase(u, &b);
  if (r < 0) {
    ksceKernelFreeMemBlock(u);
    return r;
  }
  os_w = half ? ML_W / 2 : ML_W;
  os_h = half ? MENU_HH : ML_H;
  os_pitch = half ? MENU_HP : ML_W;
  os_area = half ? MENU_HALF_AREA : MENU_FB_AREA;
  os_t = now_us();
  os_uid = u;
  os_pid = ig_pid;
  os_fb = b;
  return 0;
}
/* the game's picture onto our screen, stretched to it, or a PS1 game's to
 * 4:3 in the middle, as the emulator shows it by default; put together in
 * the working memory (video memory is slow to read) */
static int os_copy(SceUID pid) {
  int w = (int)os_game.width, h = (int)os_game.height, last = -1;
  int W = w == ML_W / 2 && h == ML_H / 2 ? os_w : (os_h * 4 / 3) & ~1, side = (os_w - W) / 2;
  int bpp = os_game.pixelformat == SCE_DISPLAY_PIXELFORMAT_A8B8G8R8 ? 4 : (unsigned)os_game.pixelformat == OS_FMT_15 ? 2 : 0;
  if (!bpp || w < 16 || h < 16 || w > 1024 || h > 1088 || (int)os_game.pitch < w)
    return -1;
  uint32_t *d = (uint32_t *)(gf_mem + MO_STRIP);
  for (int y = 0; y < os_h; y++) {
    int sy = y * h / os_h;
    if (sy != last) {
      int r = os_copy_from(pid, d, (const char *)os_game.base + (SceSize)sy * os_game.pitch * bpp, (SceSize)(w * bpp));
      if (r < 0)
        return r;
      if (bpp == 2)
        for (int x = w - 1; x >= 0; x--) { /* in place, from the right */
          uint16_t v;
          memcpy(&v, (char *)d + x * 2, 2);
          uint32_t c = (v & 0x1F) | (uint32_t)(v >> 5 & 0x1F) << 8 | (uint32_t)(v >> 10 & 0x1F) << 16;
          d[x] = 0xFF000000 | c << 3 | (c >> 2 & 0x070707);
        }
      if (w < W)
        for (int x = W - 1; x > 0; x--)
          d[x] = d[x * w / W];
      else if (w > W)
        for (int x = 1; x < W; x++)
          d[x] = d[x * w / W];
      last = sy;
    }
    uint32_t *o = os_fb + y * os_pitch;
    for (int x = 0; x < side; x++)
      o[x] = o[side + W + x] = 0xFF000000;
    memcpy(o + side, d, (SceSize)W * 4);
  }
  menu_flush(os_fb, os_area);
  return 0;
}
/* ... or, a picture we can't read, black behind the menu */
static void os_paint(SceUID pid) {
  mi_os_plain = os_copy(pid) < 0;
  if (!mi_os_plain)
    return;
  for (SceSize i = 0; i < os_area / 4; i++)
    os_fb[i] = 0xFF000000;
  menu_flush(os_fb, os_area);
}
/* Our screen on and the game paused: 0, or why not. The game may draw once
 * more before the pause: shown again. */
static int os_hold(SceUID pid, int *ans) {
  for (int k = 1; k <= 3; k++) {
    mi_os_tries = k;
    os_res = -1;
    os_req = 1;
    for (int i = 0; os_req && (i < 50 || os_req == 2) && menu_pid; i++)
      ksceKernelDelayThread(2 * 1000);
    os_req = 0; /* not taken: the held call is gone */
    *ans = os_res;
    if (os_res < 0)
      return IG_NO_SCREEN;
    int rs = ig_suspend ? ig_suspend(pid, 0x1C) : -1;
    if (rs < 0) {
      *ans = rs;
      return IG_NOT_PAUSED;
    }
    ksceKernelDelayThread(40 * 1000); /* on the screen from the next refresh */
    if (os_ours())
      return 0;
    if (ig_resume)
      ig_resume(pid);
  }
  return IG_NO_SCREEN;
}
/* the menu on our own screen: 1 = open, 0 = not needed (the game's frame
 * will do), -1 = not to be had (*why, *ans) */
static int os_start(SceUID pid, int age, int *why, int *ans) {
  SceDisplayFrameBufInfo fi;
  if (os_ask(&fi) < 0 || !menu_is_game(fi.pid) || !fi.framebuf.base ||
      (fi.framebuf.width == ML_W && fi.framebuf.height == ML_H))
    return 0;
  ig_pid = pid;
  ig_mute_pid = pid;
  gf_bg = -1;
  if (os_on || mi_os_back < 0) { /* the last one never went */
    *why = IG_NO_SCREEN;
    return -1;
  }
  os_game = fi.framebuf;
  os_game.size = sizeof(os_game);
  os_ret = os_game;
  int w = (int)os_game.width, h = (int)os_game.height;
  if (w != ML_W / 2 || h != ML_H / 2 || os_game.pixelformat != SCE_DISPLAY_PIXELFORMAT_A8B8G8R8) {
    *why = IG_NO_WAY_BACK;
    if (app_w != ML_W / 2 || app_h != ML_H / 2 || app_fmt != SCE_DISPLAY_PIXELFORMAT_A8B8G8R8 || !app_base ||
        os_in((const void *)app_base))
      return -1;
    os_ret.base = (void *)app_base;
    os_ret.pitch = (unsigned)app_pitch;
    os_ret.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    os_ret.width = ML_W / 2;
    os_ret.height = ML_H / 2;
  }
  *why = IG_FRAME_KIND;
  if (!os_set || !os_copy_from)
    return -1;
  *why = IG_NO_MEMORY;
  if (!gf_mem && !gf_alloc())
    return -1;
  if (!os_fb && os_get(0) < 0 && (*ans = os_get(1)) < 0) {
    gf_free();
    return -1;
  }
  os_paint(pid);
  *why = os_hold(pid, ans);
  if (*why == IG_NO_SCREEN && *ans < 0 && !os_on && os_w == ML_W) { /* full size refused */
    os_drop();
    if (os_get(1) >= 0) {
      os_paint(pid);
      *why = os_hold(pid, ans);
    }
  }
  if (!*why) {
    app_base = os_fb;
    app_pitch = os_pitch;
    app_fmt = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    app_w = os_w;
    app_h = os_h;
    int r = gf_open((char *)os_fb, os_pitch);
    if (r >= 0) {
      mi_os_wh = w | h << 16;
      mi_os_age = age;
      mi_os_n++;
      ig_menu_up();
      return 1;
    }
    *why = r == -2 ? IG_NO_MEMORY : IG_FRAME_KIND;
    if (ig_resume)
      ig_resume(pid);
  }
  gf_free();
  return -1;
}
static void ig_direct_start(void) {
  ig_lookup();
  SceUID pid = app_last_pid;
  ig_psl_down = 0;
  ig_direct = 1;
  SceUInt64 age = now_us() - app_last_t;
  int why = !menu_pid || !menu_is_game(pid) ? IG_NO_FRAME : IG_OLD_FRAME, paused = 0;
  int old = age > 200 * 1000, own = 0;
  if (ig_adr_waiting && menu_pid && menu_is_game(pid)) {
    own = os_start(pid, age > 0x7FFFFFFF ? 0x7FFFFFFF : (int)age, &why, &paused);
    if (own > 0)
      return;
  }
  if (!own && menu_pid && menu_is_game(pid) && (!old || ig_is_adr(pid))) {
    ig_pid = pid;
    ig_mute_pid = pid;
    gf_bg = -1;
    int rs = ig_suspend ? ig_suspend(pid, 0x1C) : -1;
    ksceKernelDelayThread(20 * 1000); /* its last frame handed over is the one shown */
    int found = rs >= 0 && (!old || ig_frame_shown());
    int r = found ? gf_open((char *)app_base, app_pitch) : 0;
    if (found && r >= 0) {
      if (old) {
        mi_shown_age = age > 0x7FFFFFFF ? 0x7FFFFFFF : (int)age;
        mi_shown_n++;
      }
      ig_menu_up();
      return;
    }
    why = rs < 0 ? IG_NOT_PAUSED : !found ? IG_NOT_SHOWN : r == -2 ? IG_NO_MEMORY : IG_FRAME_KIND;
    paused = rs >= 0 && !found ? mi_shown_r : rs;
    gf_free();
    if (rs >= 0 && ig_resume)
      ig_resume(pid);
  }
  mi_nf_why = why;
  mi_nf_fmt = own ? (int)os_game.pixelformat : app_fmt; /* the picture on the screen, not the last one seen */
  mi_nf_w = own ? (int)os_game.width : app_w;
  mi_nf_h = own ? (int)os_game.height : app_h;
  mi_nf_pitch = own ? (int)os_game.pitch : app_pitch;
  mi_nf_age = age > 0x7FFFFFFF ? 0x7FFFFFFF : (int)age;
  mi_nf_paused = paused;
  mi_nf_n++;
  ig_pid = 0; /* nothing paused */
  ig_state = 6;
}
/* every poll while a press is under way: 1 = handled */
static int ig_step(int b, int rise, const SceCtrlData *pad) {
  SceUInt64 t = now_us();
  if (ig_state == 1) { /* LiveArea taking over: ask for the game back only once it has (asked at
                        * once, the open landed while the game was still in front and did nothing) */
    if (shell_drew_t > ig_t && t - shell_drew_t < 100 * 1000 && t - app_last_t > 50 * 1000) {
      menu_choose(RTL_MENU_RESUME);
      ig_treq = now_us();
      ig_state = 4;
    } else if (t - ig_t > 3 * 1000000ull) {
      ig_end(); /* LiveArea didn't take over */
    }
    return 1;
  }
  if (ig_state == 4) {
    /* the game drew after the request: it is back */
    if (app_last_t > ig_treq + 30 * 1000 && menu_is_game(app_last_pid)) {
      int rs = ig_suspend ? ig_suspend(ig_pid, 0x1C) : -1;
      ksceKernelDelayThread(20 * 1000); /* its last frame handed over is the one shown */
      int r = rs >= 0 ? gf_open((char *)app_base, app_pitch) : -3;
      /* the cover off: made see-through (alpha 0). Neither our call nor
       * SceShell's own can empty its layer once the game is in front; the
       * display blends that layer by alpha */
      ig_cover = 0;
      menu_linger = 0;
      if (menu_fb) {
        uint32_t *c = menu_fb;
        for (int i = 0; i < MENU_HP * MENU_HH; i++)
          c[i] = 0x00000000;
        menu_flush(c, MENU_HP * MENU_HH * 4);
        ig_ghost = 1;
      }
      if (r < 0) {
        gf_free();
        if (rs >= 0 && ig_emul) { /* no menu on this frame: LiveArea, as without the menu */
          ig_state = 6;
          return 1;
        }
        if (rs >= 0 && ig_resume)
          ig_resume(ig_pid);
        ig_end();
        return 1;
      }
      ig_menu_up();
      return 1;
    }
    if (t - ig_treq > 6 * 1000000ull)
      ig_end(); /* the game didn't come back */
    return 1;
  }
  if (ig_state == 2) { /* the menu on the paused game */
    menu_screens_tidy(); /* the cover stays while SceShell's layer shows it (ig_ghost) */
    /* With SceShell's PS lock, the menu is already open directly on the
     * game's frame. Shell can still draw pages over that frame (for example
     * VitaTuner's FPS HUD); that is not LiveArea taking over. Only the
     * fallback path waits for LiveArea after the original PS press. */
    if (!ig_direct && shell_drew_t > ig_t1) { /* LiveArea came (PS): the game must not stay paused by us */
      if (ig_resume)
        ig_resume(ig_pid);
      ig_end();
      return 1;
    }
    if (!menu_pid || menu_pid != ig_pid) { /* the game ended */
      ig_end();
      return 1;
    }
    /* The plugin let go of the PS lock: the game is no longer in front, the
     * Vita is going to sleep (power button). It waits for the game, which
     * can't answer while we pause it: the screen went black and nothing but
     * our Resume (PS) brought it back. So the game carries on, still without
     * sound until it is in front again. */
    if (ig_direct && !ig_pslock) {
      SceUID pid = ig_pid;
      gf_free();
      if (ig_resume)
        ig_resume(pid);
      ig_end();
      ig_mute_pid = pid;
      ig_sleep_t = t;
      ig_sleep_rtc = t > menu_active_t && t - menu_active_t >= IG_IDLE_US ? ig_rtc_now() : 0;
      ig_sleep_asked = 0;
      mi_sleeps++;
      return 1;
    }
    if (t - ig_t1 >= MENU_IGNORE_US) {
      static int stick_dir;
      static SceUInt64 stick_next;
      int own_ok = pad->lx || pad->ly || pad->rx || pad->ry;
      int ly = own_ok ? menu_axis(pad->lx, pad->ly) : 128;
      mi_ly_src = own_ok ? 2 : 0;
      if (ly < mi_ly_min)
        mi_ly_min = ly;
      if (ly > mi_ly_max)
        mi_ly_max = ly;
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
      if ((b & (0x0001FFFF | SCE_CTRL_POWER)) || mv)
        menu_active_t = t;
      if ((rise & (SCE_CTRL_UP | SCE_CTRL_LEFT)) || mv < 0)
        menu_set_focus(menu_focus - 1);
      else if ((rise & (SCE_CTRL_DOWN | SCE_CTRL_RIGHT)) || mv > 0)
        menu_set_focus(menu_focus + 1);
      else if (rise & menu_key_ok)
        menu_choose(menu_row_choice[menu_focus]);
      else if (rise & menu_key_back)
        menu_choose(RTL_MENU_RESUME);
      else if (rise & SCE_CTRL_TRIANGLE)
        menu_choose(RTL_MENU_QUIT);
      else if (ig_direct && (rise & SCE_CTRL_PSBUTTON)) /* PS again: back to the game */
        menu_choose(RTL_MENU_RESUME);
      if (!gf_choice)
        menu_touch(1);
    }
    if (!gf_choice) /* no time limit: people leave the game paused here (to 1.2.1 it carried on after 30 s) */
      return 1;
    int c = gf_choice;
    gf_free();
    ig_t1 = now_us();
    if (c == RTL_MENU_QUIT) {
      if (ig_adr_waiting && !ig_adr_ans)
        ig_adr_ans = 2; /* Adrenaline's call dropped before it carries on */
      /* our pause ends first: a paused Adrenaline game (PS1, PSP) never
       * closed, and kept the Vita from powering off. The game stays muted
       * until it is gone. */
      if (ig_resume)
        ig_resume(ig_pid);
      menu_choose(RTL_MENU_QUIT); /* black, the plugin closes the game */
      ig_state = 5;
    } else if (c == RTL_MENU_LIVEAREA) {
      ig_state = 6;
    } else {
      ig_state = 3;
    }
    return 1;
  }
  if (ig_state == 3) { /* Resume: once the keys are up, the game carries on */
    if (b & 0x0001FFFF)
      return 1;
    if (ig_resume)
      ig_resume(ig_pid);
    ig_end();
    return 1;
  }
  if (ig_state == 5) { /* Quit: the game should go */
    if (!menu_pid || menu_pid != ig_pid || t - ig_t1 > 4 * 1000000ull)
      ig_end();
    return 1;
  }
  if (ig_state == 6) { /* Go to LiveArea: once the keys are up, a PS press of our own */
    if (b & 0x0001FFFF)
      return 1;
    if (ig_adr_waiting && !ig_adr_ans) { /* Adrenaline's own call opens LiveArea (once running again) */
      ig_adr_ans = 1;
      if (ig_resume && ig_pid)
        ig_resume(ig_pid);
      ig_pid = 0;
      ig_skip_until = now_us() + 1500 * 1000;
      ig_t1 = now_us();
      ig_state = 7;
      return 1;
    }
    if (ig_direct && ig_pslock) { /* the plugin lets go of the PS lock first, else our press is blocked too */
      if (!ig_unlock_t) {
        ig_unlock_t = t;
        menu_choice = RTL_MENU_UNLOCK;
        if (menu_evf >= 0)
          ksceKernelSetEventFlag(menu_evf, 1);
      }
      if (t - ig_unlock_t < 1000 * 1000)
        return 1;
    }
    ig_unlock_t = 0;
    ig_skip_until = now_us() + 1500 * 1000;
    int re = ig_emul ? ig_emul(0, 0, 0, SCE_CTRL_PSBUTTON, 10) : -1;
    ig_t1 = now_us();
    ig_state = re >= 0 ? 7 : 3;
    return 1;
  }
  if (ig_state == 7) { /* waiting for LiveArea */
    if (!ig_la_t && shell_drew_t > ig_t1) {
      ig_la_t = t; /* told now, not at the choice: the game was still in front then, and the
                 * plugin took that as "back in from LiveArea", so closing it opened the launcher */
      menu_choice = RTL_MENU_LIVEAREA;
      if (menu_evf >= 0)
        ksceKernelSetEventFlag(menu_evf, 1);
    }
    /* our pause ends once LiveArea's opening zoom is over (about 0.3 s): ended
     * at its first frame, the game ran and redrew during the zoom, which then
     * stalled and showed black patches (video, 1.14-dev2) */
    if ((ig_la_t && t - ig_la_t >= IG_ZOOM_US) || (!ig_la_t && t - ig_t1 > 2 * 1000000ull)) {
      if (ig_resume && ig_pid)
        ig_resume(ig_pid);
      ig_end();
    }
    return 1;
  }
  return 0;
}

/* The sticks are only in our own read with an analog mode set; without, the
 * menu on the game's frame never saw the left one (1.1.0 to 1.2.1: only
 * LiveArea's read had it). Only while a menu is open, then as it was. */
static volatile int mi_stick_mode = -1; /* the mode found, or the error */
static void menu_stick_mode(int want) {
  /* looked up, not linked: a missing one must not stop the plugin loading */
  static int (*get)(int *), (*mode_set)(int); /* ksceCtrlGetSamplingMode, ksceCtrlSetSamplingMode */
  static int set;
  uintptr_t f = 0;
  if (want == set)
    return;
  set = want;
  if (!want) {
    if (mi_stick_mode == SCE_CTRL_MODE_DIGITAL)
      mode_set(SCE_CTRL_MODE_DIGITAL);
    return;
  }
  if (!get && module_get_export_func(KERNEL_PID, "SceCtrl", 0x7823A5D1, 0x145B13BC, &f) >= 0)
    get = (int (*)(int *))f;
  if (!mode_set && module_get_export_func(KERNEL_PID, "SceCtrl", 0x7823A5D1, 0x80F5E418, &f) >= 0)
    mode_set = (int (*)(int))f;
  if (!get || !mode_set) {
    mi_stick_mode = -2;
    return;
  }
  int m = 0, e = get(&m);
  if (e >= 0 && m == SCE_CTRL_MODE_DIGITAL)
    e = mode_set(SCE_CTRL_MODE_ANALOG);
  mi_stick_mode = e < 0 ? e : m;
}

/* after a menu closed for the Vita's sleep: the sound again, or the sleep
 * the game called off */
static void menu_sleep_step(void) {
  if (!ig_sleep_t)
    return;
  SceUInt64 t = now_us();
  if (ig_state || !menu_pid) { /* a new press has the sound, or the game ended */
    ig_sleep_t = 0;
    if (!ig_state)
      ig_mute_pid = 0;
    return;
  }
  if (ig_sleep_asked) { /* the game leaves the front: it is going to sleep */
    if (ig_pslock && t - ig_sleep_t < IG_SLEEP_MUTE_US)
      return;
    ig_sleep_asked = 0;
    if (ig_pslock) { /* it didn't: paused again, not left running */
      ig_sleep_t = 0;
      ig_mute_pid = 0;
      mi_sleep_failed++;
      if (menu_is_game(app_last_pid) && t - app_last_t <= 100 * 1000)
        ig_direct_start();
      return;
    }
    ig_sleep_t = t;
    ig_sleep_rtc = 0;
    return;
  }
  if (ig_pslock && ig_sleep_rtc && ig_ask_sleep) {
    SceUInt64 r = ig_rtc_now();
    if (r >= ig_sleep_rtc && r - ig_sleep_rtc < IG_CALLED_OFF_US) {
      ig_sleep_rtc = 0;
      ig_sleep_asked = 1;
      ig_sleep_t = t;
      mi_sleep_asked++;
      ig_ask_sleep();
      return;
    }
  }
  if (ig_pslock || t - ig_sleep_t >= IG_SLEEP_MUTE_US) {
    ig_sleep_t = 0;
    ig_mute_pid = 0;
  }
}

/* From the ps thread, every 20 ms. */
static void menu_poll(void) {
  os_tidy();
  menu_stick_mode(ig_state == 2 || menu_on);
  menu_sleep_step();
  static int prev;
  static SceUInt64 ps_down;
  if (!menu_ready || (!menu_pid && !menu_on && !menu_hold_until)) {
    if (ig_state) /* the game ended (or disarmed) mid-press */
      ig_end();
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
  if (b & SCE_CTRL_PSBUTTON)
    ig_ps_seen_t = t;
  if (ig_step(b, rise, &pad))
    return;

  /* Adrenaline asked for its LiveArea at a PS press: our menu instead */
  if (ig_adr_waiting && !ig_adr_ans && !ig_state && menu_pid && !on) {
    ig_direct_start();
    return;
  }

  /* PS locked by the plugin (0x010E): SceShell ignores a short press, we
   * open the menu when it ends. Held 500 ms it's the quick menu (the lock
   * leaves that to SceShell): nothing from us. */
  if (ig_pslock && menu_pid && !on) {
    if ((rise & SCE_CTRL_PSBUTTON) && t >= ig_skip_until) {
      ig_psl_down = t;
      return;
    }
    if (ig_psl_down) {
      if (!(b & SCE_CTRL_PSBUTTON)) {
        int go = t - ig_psl_down < 500 * 1000;
        ig_psl_down = 0;
        if (go && !ig_is_adr(menu_pid)) /* Adrenaline: at its own request (above) */
          ig_direct_start();
      } else if (t - ig_psl_down >= 500 * 1000) {
        ig_psl_down = 0; /* the quick menu */
      }
      return;
    }
  }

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
      if (ps_down || t < ig_skip_until) { /* the menu on the game's frame (not on our own press) */
        /* locked: SceShell ignored it, LiveArea won't come. Adrenaline: only
         * at its own request (a cover raced its LiveArea, half drawn) */
        int go = ps_down && t >= ig_skip_until && !ig_pslock && !ig_is_adr(menu_pid);
        ps_down = 0;
        if (go)
          ig_start();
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
  int ly = sh_ok ? menu_axis(sh_lx, sh_ly) : own_ok ? menu_axis(pad.lx, pad.ly) : 128;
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
  if ((rise & (SCE_CTRL_UP | SCE_CTRL_LEFT)) || stick_move < 0)
    menu_set_focus(menu_focus - 1);
  else if ((rise & (SCE_CTRL_DOWN | SCE_CTRL_RIGHT)) || stick_move > 0)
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
  menu_builtin();
  uintptr_t f = 0;
  if (module_get_export_func(KERNEL_PID, "SceSysmem", 0x6F25E18A, 0x605275F8, &f) >= 0 && f)
    os_copy_from = (int (*)(SceUID, void *, const void *, SceSize))f, menu_copy_proc = os_from;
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

/* 1.7: the plugin's art (hide_livearea.h): RTL_MENU_LAYER_L2 / _F2 (screen
 * rows y .. y + rows - 1, ML_W x 4 bytes each), _ICON (y x y x 4), _SCENE
 * (an MlScene: the art is whole, use it), _BUILTIN (the built-in screen
 * again). The ones before 1.3.0 are refused: a plugin older than this one
 * then shows the built-in screen.
 * Four arguments at most: a call from user space passes only r0-r3. */
int rtlMenuLayer(int which, int y, int rows, const void *px) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid && menu_art_mem) {
    r = 0;
    if (menu_on || menu_mem) {
      r = -5; /* the menu is using them */
    } else if (which == RTL_MENU_LAYER_L2 || which == RTL_MENU_LAYER_F2) {
      if (!px || rows <= 0 || rows > ML_H || y < 0 || y > ML_H - rows)
        r = -2;
      else
        r = menu_art_band(which == RTL_MENU_LAYER_F2, y, rows, px);
    } else if (which == RTL_MENU_LAYER_ICON) {
      if (!px || y < 1 || y > ML_ICON_S)
        r = -2;
      else if (ksceKernelCopyFromUser(menu_art_mem + ART_ICON, px, (SceSize)(y * y * 4)) < 0)
        r = -4;
      menu_icon_s = y;
      menu_icon_ok = r == 0;
    } else if (which == RTL_MENU_LAYER_BUILTIN) {
      menu_builtin();
    } else if (which == RTL_MENU_LAYER_SCENE) {
      MlScene sc;
      if (!px || rows != (int)sizeof(sc) || menu_next_row != 2 * ML_H)
        r = -2;
      else if (ksceKernelCopyFromUser(&sc, px, sizeof(sc)) < 0)
        r = -4;
      else if (!ml_scene_ok(&sc))
        r = -2;
      else {
        menu_scene = sc;
        menu_art_ok = 1;
      }
    } else {
      r = -2;
    }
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

/* 0x010E: 1 while the plugin holds SceShell's PS lock for the armed game */
int rtlMenuPsLock(int lk) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid) {
    ig_pslock = lk ? 1 : 0;
    r = 0;
  }
  EXIT_SYSCALL(state);
  return r;
}

/* 0x010D: the plugin's worker sleeps here instead of a plain delay,
 * woken at once when a choice waits (the Resume of a PS press came up to
 * 200 ms late). 1: a choice waits. */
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
    case 11: r = menu_art_ok ? (int)menu_store.len : 0; break;
    case 12: r = mi_err_work; break;
    case 13: r = mi_err_fb; break;
    case 14: r = mi_fb_kind; break;
    case 15: r = menu_fb != NULL; break;
    case 16: r = 0; break; /* was the display's answer to the half-size screen: the frame trampoline doesn't see it */
    case 17: r = ig_adr_n; break;
    case 18: r = ig_adr_last; break;
    case 19: r = mi_sharp_n; break;
    case 20: r = mi_sharp | (int)mi_sharp_kb << 4 | mi_sharp_parts << 16; break;
    case 21: r = (int)mi_sharp_us; break;
    case 22: r = (int)mi_sharp_on_us; break;
    case 23: r = (int)mi_sharp_read_us; break;
    case 24: r = mi_sharp_mem; break;
    case 25: r = mi_stick_mode; break;
    case 26: r = mi_sleeps; break;
    case 27: r = (mi_sleep_asked & 0xFFFF) | mi_sleep_failed << 16; break;
    case 28: r = (ig_rtc ? 1 : 0) | (ig_ask_sleep ? 2 : 0); break;
    case 29: r = mi_nf_n; break;
    case 30: r = mi_nf_why; break;
    case 31: r = mi_nf_fmt; break;
    case 32: r = mi_nf_w | mi_nf_h << 16; break;
    case 33: r = mi_nf_pitch; break;
    case 34: r = mi_nf_age; break;
    case 35: r = mi_nf_paused; break;
    case 36: r = mi_shown_n; break;
    case 37: r = mi_shown_same; break;
    case 38: r = mi_shown_age; break;
    case 39: r = mi_os_n; break;
    case 40: r = mi_os_wh; break;
    case 41: r = mi_os_age; break;
    case 42: r = mi_os_back_n; break;
    case 43: r = mi_os_back; break;
    case 44: r = os_w | os_h << 16; break;
    case 45: r = mi_os_kind | mi_os_tries << 8 | mi_os_plain << 16; break;
    case 46: r = (int)os_game.pitch; break;
    case 47: r = (int)os_game.pixelformat; break;
    default:
      break;
    }
  }
  EXIT_SYSCALL(state);
  return r;
}
