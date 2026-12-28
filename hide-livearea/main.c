/*
 * return-to-launcher-hide-livearea.skprx: an optional taiHEN kernel plugin
 * (*KERNEL) for ReturnToLauncher. While the plugin is returning to a
 * launcher, it hides LiveArea, so the screen stays black instead.
 *
 * How (measured with a read-only probe, 2026-12-10): apps draw on display
 * layer 0 and LiveArea (SceShell) on layer 1, above them. SceShell removes its
 * own layer by setting a NULL frame on layer 1 whenever an app takes the
 * screen. While asked to hide, this plugin does exactly that for SceShell's
 * layer-1 frames: it passes NULL on instead of SceShell's frame. SceShell's
 * pixels are never touched, and no other process's frames are changed.
 *
 * It can also start by itself the instant a watched process ends
 * (rtlHideWatch, 1.1): the launcher that is starting a game, or the game
 * being closed, so LiveArea isn't seen before the plugin's next poll.
 *
 * Hiding ends when:
 *   - another app has drawn on layer 0 and then SceShell removes its own
 *     layer (as it does once the app is up), or 500 ms after that app's
 *     first frame, whichever comes first;
 *   - PS is pressed;
 *   - the time asked for runs out (never more than RTL_HIDE_MAX_MS);
 *   - the plugin calls rtlHideStop().
 *
 * Only SceShell (the first process to call rtlHideInit) can start or stop
 * hiding. The plugin does no file access and keeps no buffers.
 *
 * MIT License, part of Return to Launcher.
 */
#include <psp2kern/ctrl.h>
#include <psp2kern/display.h>
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/proc_event.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/sysmem/uid_puid.h>
#include <psp2kern/kernel/sysclib.h>
#include <psp2kern/kernel/sysmem/data_transfers.h>
#include <psp2kern/kernel/threadmgr.h>
#include <taihen.h>
#include <stdarg.h>

#include "hide_livearea.h"

#define VERSION_BCD   0x0110
#define SHELL_LAYER   1
#define APP_LAYER     0
#define APP_SETTLE_US (500 * 1000)
#define PS_POLL_US    (20 * 1000)

tai_hook_ref_t rtl_dref; /* the display hook (global: the trampoline below reads it) */
static SceUID hook = -1;
static SceUID ps_thread = -1;
static volatile int stopping;

static volatile SceUID shell_pid;  /* set once by rtlHideInit */
static volatile int on;
static volatile SceUID closed_pid; /* its late frames don't end the hide */
static volatile SceUInt64 until;   /* µs */
static volatile SceUInt64 app_seen; /* µs of the first new-app frame, 0 = none */
static volatile int ended;         /* RTL_HIDE_BY_* of the last end */
static volatile SceUID watch_pid, watch_guid; /* hide when this ends */
static volatile int launch_seen; /* the launch hook started a hide (probe log) */
static volatile int launch_req;  /* 1.11: the watched process asked to launch (rtlHideLaunched) */
static SceUID lhook_uri = -1;
static volatile unsigned watch_ms;
static SceUID proc_events = -1;
static volatile SceUInt64 fired_at;  /* µs the watch fired, 0 = not yet */
static volatile int created_ms;      /* first new process after it: ms + 1 */

static SceUInt64 now_us(void) {
  return (SceUInt64)ksceKernelGetSystemTimeWide();
}

/* 1.9: LiveArea's sound alone, muted until then (0: not): from the plugin's
 * start at boot when it will open a title (rtlHideMute). A hide takes over
 * from it: when that hide ends, LiveArea's sound is back. */
static volatile SceUInt64 mute_until;
/* 1.10: after Resume in the PS menu, LiveArea's resume sound can still be
 * playing when the game draws (the cover ends): muted a little longer. */
static volatile int tail_mute;
#define RESUME_TAIL_MUTE_US (1500 * 1000)

/* 1.10: what SceShell's layer really shows, for screen readers such as
 * udcd_uvc (USB video), which ask the display for the layer's picture and
 * would get LiveArea's: 0 LiveArea's own, 1 nothing (hidden), 2 our menu. */
static volatile int shell_shown;
static void uvc_hook_try(void);

static void start(unsigned ms, SceUID closed) {
  if (ms > RTL_HIDE_MAX_MS)
    ms = RTL_HIDE_MAX_MS;
  mute_until = 0;
  tail_mute = 0;
  closed_pid = closed;
  app_seen = 0;
  until = now_us() + (SceUInt64)ms * 1000;
  ended = 0;
  on = 1;
}

static void end(int why) {
  if (on) {
    if (tail_mute) {
      tail_mute = 0;
      mute_until = now_us() + RESUME_TAIL_MUTE_US; /* before on = 0: no gap */
    }
    on = 0;
    ended = why;
  }
}

#include "menu.c"


/* Which frame goes on: p, another one, or NULL (the layer emptied). Called
 * by the trampoline below, before the real function. */
const SceDisplayFrameBuf *rtl_frame_pick(int head, int index, const SceDisplayFrameBuf *p) {
  const SceDisplayFrameBuf *mp;
  if (menu_frame(head, index, p, &mp))
    return mp;
  if (on) {
    SceUID pid = ksceKernelGetProcessId();
    SceUInt64 t = now_us();
    if (t >= until) {
      end(RTL_HIDE_BY_TIME);
    } else if (index == APP_LAYER && p && pid != shell_pid && pid != closed_pid) {
      if (!app_seen)
        app_seen = t; /* the next app is drawing: end once SceShell steps aside */
      else if (t - app_seen >= APP_SETTLE_US)
        end(RTL_HIDE_BY_APP);
    } else if (index == SHELL_LAYER && pid == shell_pid) {
      if (!p) {
        if (app_seen)
          end(RTL_HIDE_BY_APP); /* SceShell removed its own layer */
      } else {
        shell_shown = 1;
        return NULL;
      }
    }
  }
  if (index == SHELL_LAYER && ksceKernelGetProcessId() == shell_pid) {
    shell_shown = 0;
  }
  return p;
}

/* The hook on ksceDisplaySetFrameBufInternal is a trampoline: it saves
 * r0-r3, asks rtl_frame_pick which frame goes on, puts that in r2 and jumps
 * on to the real function with the stack untouched. A C hook passed on only
 * four arguments, and something past them was lost: Adrenaline's settings
 * at the top of the quick menu (held PS) stayed blank with the plugin
 * loaded, from any game (1.14, found by a build without the hook). */
int rtl_frame_tramp(void);
__asm__(
    "  .syntax unified\n"
    "  .thumb\n"
    "  .text\n"
    "  .global rtl_frame_tramp\n"
    "  .type rtl_frame_tramp, %function\n"
    "  .thumb_func\n"
    "rtl_frame_tramp:\n"
    "  push {r0-r3, ip, lr}\n"       /* 24 bytes: the stack stays 8-byte aligned */
    "  bl rtl_frame_pick\n"          /* r0-r2 are still head, index, the frame */
    "  str r0, [sp, #8]\n"           /* the frame to pass on, as r2 */
    "  pop {r0-r3, ip, lr}\n"
    "  ldr ip, =rtl_dref\n"
    "  ldr ip, [ip]\n"               /* cur = the hook record */
    "  ldr ip, [ip]\n"               /* cur->next */
    "  cmp ip, #0\n"
    "  beq 1f\n"
    "  ldr ip, [ip, #4]\n"           /* next->func */
    "  bx ip\n"
    "1:\n"
    "  ldr ip, =rtl_dref\n"
    "  ldr ip, [ip]\n"
    "  ldr ip, [ip, #8]\n"           /* cur->old: the real function */
    "  bx ip\n"
    "  .ltorg\n");


/* ---- Muting LiveArea's sounds while hiding (1.3).
 * Measured on hardware: SceShell plays LiveArea's sounds (the launch
 * whoosh, the launcher opening) on one MAIN audio port it opens at boot,
 * and the theme music on BGM ports (1.9: muted too, it played through
 * the hides and the PS menu). While hiding, SceShell's MAIN and BGM port
 * buffers are zeroed just before they are played; apps play from their
 * own processes and are not touched. The port's size comes from its
 * open call: this plugin loads before SceShell opens it. */
#define MUTE_PORTS 32
static struct {
  volatile SceUID pid;
  volatile int port, bytes;
  volatile unsigned seq;
} mports[MUTE_PORTS];
static volatile unsigned mseq;
static tai_hook_ref_t mref[2];
static SceUID mhook[2] = {-1, -1};
static const char zeros[512];

static void mute_note(SceUID pid, int port, int bytes) {
  int pick = -1;
  unsigned oldest = ~0u;
  for (int i = 0; i < MUTE_PORTS; i++) {
    if (!mports[i].bytes || (mports[i].pid == pid && mports[i].port == port)) {
      pick = i;
      break;
    }
    if (mports[i].pid != shell_pid && mports[i].seq < oldest) {
      oldest = mports[i].seq;
      pick = i;
    }
  }
  if (pick < 0)
    return;
  mports[pick].bytes = 0;
  mports[pick].pid = pid;
  mports[pick].port = port;
  mports[pick].seq = ++mseq;
  mports[pick].bytes = bytes;
}

static void mute_forget(SceUID pid) {
  for (int i = 0; i < MUTE_PORTS; i++)
    if (mports[i].pid == pid)
      mports[i].bytes = 0;
}

static int m_open(int type, int len, int freq, int mode) {
  int r = TAI_CONTINUE(int, mref[0], type, len, freq, mode);
  if (r >= 0 && (type == 0 /* MAIN */ || type == 1 /* BGM */ || (type == 2 /* VOICE */ && ksceKernelGetProcessId() != shell_pid)) &&
      len > 0 && len <= 0x10000)
    mute_note(ksceKernelGetProcessId(), r, len * (mode ? 2 : 1) * 2);
  return r;
}

static int m_output(int port, const void *buf) {
  SceUID bm = ig_mute_pid;
  if (bm && buf && ksceKernelGetProcessId() == bm) { /* the game's sound, from the PS press until it carries on */
    for (int i = 0; i < MUTE_PORTS; i++) {
      int b = mports[i].bytes;
      if (b && mports[i].pid == bm && mports[i].port == port) {
        for (int o = 0; o < b; o += (int)sizeof(zeros))
          if (ksceKernelCopyToUser((char *)buf + o, zeros, b - o < (int)sizeof(zeros) ? (SceSize)(b - o) : sizeof(zeros)) < 0)
            break;
        break;
      }
    }
  }
  /* LiveArea's sounds through the whole PS press (its opening sound came at
   * the press), but not once Go to LiveArea is chosen (ig_state 6, 7): its
   * opening sound then confirms the choice, as PS does without the menu */
  if ((on || menu_on || menu_pressing || mute_until || (ig_state && ig_state != 6 && ig_state != 7)) && buf) {
    if (mute_until && !on && now_us() >= mute_until)
      mute_until = 0; /* the boot mute ran out */
    SceUID sp = shell_pid, me = ksceKernelGetProcessId();
    if (sp && me == sp) {
      for (int i = 0; i < MUTE_PORTS; i++) {
        int b = mports[i].bytes;
        if (b && mports[i].pid == sp && mports[i].port == port) {
          for (int o = 0; o < b; o += (int)sizeof(zeros))
            if (ksceKernelCopyToUser((char *)buf + o, zeros, b - o < (int)sizeof(zeros) ? (SceSize)(b - o)
                                                                                           : sizeof(zeros)) < 0)
              break;
          break;
        }
      }
    }
  }
  return TAI_CONTINUE(int, mref[1], port, buf);
}

static int uvc_tick;
static int ps_watch(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  while (!stopping) {
    if (on) {
      if (now_us() >= until) {
        end(RTL_HIDE_BY_TIME);
      } else {
        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        if (ksceCtrlPeekBufferPositive(0, &pad, 1) > 0 && (pad.buttons & SCE_CTRL_PSBUTTON))
          end(RTL_HIDE_BY_PS);
      }
    }
    menu_poll();
    if (++uvc_tick >= 250) { /* every 5 s: udcd_uvc may load later */
      uvc_tick = 0;
      uvc_hook_try();
    }
    ksceKernelDelayThread(PS_POLL_US);
  }
  return 0;
}

int rtlHideInit(void) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r;
  if (hook < 0) {
    r = hook;
  } else {
    SceUID pid = ksceKernelGetProcessId();
    if (!shell_pid)
      shell_pid = pid;
    r = shell_pid == pid ? VERSION_BCD : -1;
  }
  EXIT_SYSCALL(state);
  return r;
}

int rtlHideShow(unsigned int ms, int closed) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid && hook >= 0) {
    start(ms, closed);
    r = 0;
  }
  EXIT_SYSCALL(state);
  return r;
}

int rtlHideStop(void) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid) {
    end(RTL_HIDE_BY_STOP);
    r = 0;
  }
  EXIT_SYSCALL(state);
  return r;
}

/* A process ended: if it is the watched one, hide at once. */
static int proc_gone(SceUID pid, SceProcEventInvokeParam1 *a2, int a3) {
  (void)a2;
  (void)a3;
  mute_forget(pid);
  if (menu_is_game(pid))
    menu_pid = menu_guid = 0;
  SceUID w = watch_pid, g = watch_guid;
  if (w && shell_pid && (pid == w || (g > 0 && pid == g))) {
    watch_pid = watch_guid = 0;
    created_ms = 0;
    fired_at = now_us();
    start(watch_ms, pid);
  }
  return 0;
}

/* A process was created: note the first one after the watch fired. */
static int proc_created(SceUID pid, SceProcEventInvokeParam2 *a2, int a3) {
  (void)pid;
  (void)a2;
  (void)a3;
  SceUInt64 f = fired_at;
  if (f && !created_ms)
    created_ms = (int)((now_us() - f) / 1000) + 1;
  return 0;
}

/* ---- 1.4: a watched launcher asking to launch something starts the hide
 * at once. LiveArea starts its launch sound at that request, a moment
 * before the launcher exits (the exit is the fallback trigger). If no
 * launch follows, the launcher stays on screen: only LiveArea's layer is
 * hidden.
 *
 * The hook is on _sceAppMgrLaunchAppByUri (what RetroFlow uses; any launcher that calls it is seen), whose
 * arguments aren't documented: a C hook that forwards a guessed argument
 * list broke every launch on hardware. So the hook is a trampoline that
 * saves r0-r3, notes the request, restores them and jumps on to the real
 * function with the stack untouched: every argument arrives as it was. */
tai_hook_ref_t rtl_lref_uri;

static void launch_request(void) {
  SceUID w = watch_pid, g = watch_guid;
  if (!w || !shell_pid)
    return;
  SceUID me = ksceKernelGetProcessId();
  if (me != w && (g <= 0 || me != g))
    return;
  launch_seen = 1;
  launch_req = 1;
  watch_pid = watch_guid = 0;
  created_ms = 0;
  fired_at = now_us();
  start(watch_ms, me);
}

void rtl_launch_request_c(void) { launch_request(); }
int rtl_launch_tramp(void);
__asm__(
    "  .syntax unified\n"
    "  .thumb\n"
    "  .text\n"
    "  .global rtl_launch_tramp\n"
    "  .type rtl_launch_tramp, %function\n"
    "  .thumb_func\n"
    "rtl_launch_tramp:\n"
    "  push {r0-r3, ip, lr}\n"       /* 24 bytes: the stack stays 8-byte aligned */
    "  bl rtl_launch_request_c\n"
    "  pop {r0-r3, ip, lr}\n"
    "  ldr ip, =rtl_lref_uri\n"
    "  ldr ip, [ip]\n"               /* cur = the hook record */
    "  ldr ip, [ip]\n"               /* cur->next */
    "  cmp ip, #0\n"
    "  beq 1f\n"
    "  ldr ip, [ip, #4]\n"           /* next->func */
    "  bx ip\n"
    "1:\n"
    "  ldr ip, =rtl_lref_uri\n"
    "  ldr ip, [ip]\n"
    "  ldr ip, [ip, #8]\n"           /* cur->old: the real function */
    "  bx ip\n"
    "  .ltorg\n");

/* Adrenaline's LiveArea request (see ig_adr_waiting in menu.c): 1 = on to
 * the real function, 0 = dropped (0 returned). Runs in the game's thread. */
tai_hook_ref_t rtl_lref_name2;
static SceUID lhook_name2 = -1;
int rtl_name2_c(void) {
  SceUID me = ksceKernelGetProcessId();
  SceUInt64 t0 = now_us();
  /* only the game with our menu, at a PS press (Adrenaline's own "Go To
   * LiveArea Screen" item goes through), and one call at a time */
  if (!ig_pslock || !menu_pid || !menu_is_game(me) || on || t0 - ig_ps_seen_t > 300 * 1000 || ig_adr_waiting ||
      (ig_state && ig_state != 2))
    return 1;
  ig_adr_ans = 0;
  ig_adr_since = t0;
  ig_adr_waiting = 1;
  int r = 1;
  for (;;) {
    os_serve();
    int a = ig_adr_ans;
    if (a) {
      r = a == 1;
      break;
    }
    if (!menu_pid || !menu_is_game(me)) { /* the game is going */
      r = 0;
      break;
    }
    if (!ig_state && now_us() - t0 > 1000 * 1000) /* no menu came: LiveArea, as without it */
      break;
    ksceKernelDelayThread(10 * 1000);
  }
  os_back();
  ig_adr_last = r ? (ig_adr_ans == 1 ? 1 : 3) : (ig_adr_ans == 2 ? 2 : 4);
  ig_adr_n++;
  ig_adr_waiting = 0;
  return r;
}
int rtl_name2_tramp(void);
__asm__(
    "  .syntax unified\n"
    "  .thumb\n"
    "  .text\n"
    "  .global rtl_name2_tramp\n"
    "  .type rtl_name2_tramp, %function\n"
    "  .thumb_func\n"
    "rtl_name2_tramp:\n"
    "  push {r0-r3, ip, lr}\n"
    "  bl rtl_name2_c\n"
    "  cmp r0, #0\n"
    "  pop {r0-r3, ip, lr}\n"       /* the flags stay */
    "  bne 2f\n"
    "  movs r0, #0\n"               /* dropped: as if done */
    "  bx lr\n"
    "2:\n"
    "  ldr ip, =rtl_lref_name2\n"
    "  ldr ip, [ip]\n"
    "  ldr ip, [ip]\n"
    "  cmp ip, #0\n"
    "  beq 3f\n"
    "  ldr ip, [ip, #4]\n"
    "  bx ip\n"
    "3:\n"
    "  ldr ip, =rtl_lref_name2\n"
    "  ldr ip, [ip]\n"
    "  ldr ip, [ip, #8]\n"
    "  bx ip\n"
    "  .ltorg\n");

static void launch_hooks_install(void) {
  lhook_name2 = taiHookFunctionExportForKernel(KERNEL_PID, &rtl_lref_name2, "SceAppMgr", 0x8AF17416,
                                               0xAEF06983 /* _sceAppMgrLaunchAppByName2 */, rtl_name2_tramp);
  lhook_uri = taiHookFunctionExportForKernel(KERNEL_PID, &rtl_lref_uri, "SceAppMgr", 0x8AF17416,
                                             0x37CE3984 /* _sceAppMgrLaunchAppByUri */, rtl_launch_tramp);
}

static const SceProcEventHandler proc_handler = {
    .size = sizeof(SceProcEventHandler),
    .create = proc_created,
    .exit = proc_gone, /* ended by itself (a launcher starting a game) */
    .kill = proc_gone, /* closed from LiveArea */
};

int rtlHideWatch(int pid, unsigned int ms) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  SceUID me = ksceKernelGetProcessId();
  if (shell_pid && me == shell_pid && proc_events >= 0) {
    watch_pid = 0;
    watch_ms = ms;
    if (pid > 0) { /* a new watch; disarming keeps the last result */
      fired_at = 0;
      created_ms = 0;
      launch_req = 0;
    }
    SceUID g = pid > 0 ? kscePUIDtoGUID(me, pid) : 0;
    watch_guid = g > 0 ? g : 0;
    watch_pid = pid > 0 ? pid : 0;
    r = 0;
  }
  EXIT_SYSCALL(state);
  return r;
}

/* 1.11: 1 if the watched process asked to launch an app (its
 * _sceAppMgrLaunchAppByUri) since the watch was set, else 0. */
int rtlHideLaunched(void) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = launch_req;
  EXIT_SYSCALL(state);
  return r;
}

/* 1.9: mute LiveArea's sound (no black) for up to `ms` (at most
 * RTL_MUTE_MAX_MS); 0 ends it. */
int rtlHideMute(unsigned int ms) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = -1;
  if (shell_pid && ksceKernelGetProcessId() == shell_pid && mhook[1] >= 0) {
    if (ms > RTL_MUTE_MAX_MS)
      ms = RTL_MUTE_MAX_MS;
    mute_until = ms ? now_us() + (SceUInt64)ms * 1000 : 0;
    r = 0;
  }
  EXIT_SYSCALL(state);
  return r;
}

int rtlHideCreated(void) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = fired_at ? created_ms : -1;
  EXIT_SYSCALL(state);
  return r;
}

int rtlHideState(void) {
  uint32_t state;
  ENTER_SYSCALL(state);
  int r = on ? RTL_HIDE_ON : ended;
  if (!on)
    ended = 0;
  EXIT_SYSCALL(state);
  return r;
}

void _start() __attribute__((weak, alias("module_start")));

/* USB video capture (udcd_uvc reads layer 0, then 1 if no app is
 * drawing): for SceShell's layer, the picture really shown. Only udcd_uvc's
 * own calls are hooked (an import hook): 1.10 hooked the function itself,
 * which SceDisplay also uses, and the PS menu stopped reaching the screen. */
static tai_hook_ref_t gref;
#define RTL_UVC_NO_FRAME ((int)0x80029001) /* what SceDisplay answers for an empty layer (measured) */
static SceUID ghook = -1;
static int g_hook(SceUID pid, int head, int index, SceDisplayFrameBufInfo *info) {
  int r = TAI_CONTINUE(int, gref, pid, head, index, info);
  /* only "what is shown" (-1) asked from kernel code, as udcd_uvc does:
   * a process asking about its own frames gets them as they are */
  if (r < 0 || !info || index != SHELL_LAYER || pid != -1 || ksceKernelGetProcessId() != KERNEL_PID)
    return r;
  int s = shell_shown;
  void *b = NULL;
  uintptr_t pa = 0;
  if (s == 2) {
    b = menu_front;
    if (!b)
      return RTL_UVC_NO_FRAME; /* given back (menu.c, menu_screens_tidy) */
    pa = b == menu_fb ? menu_fb_pa : menu_fb2_pa;
  } else if (s == 1 || on || !info->paddr) {
    /* Hidden (or a hide on and LiveArea's old frame still there: 1.11-dev15
     * captured LiveArea while the screen was black), or no picture at all:
     * no frame, and udcd_uvc skips it (the capture keeps its last picture). Never address 0, which udcd_uvc
     * converts anyway and the Vita restarts (1.11-dev11, measured: a hide
     * leaves SceShell's layer empty until LiveArea draws again). Not our
     * black screen either: 1.11-dev12 gave it that, and AC III, starting
     * meanwhile, hung or restarted the Vita. */
    return RTL_UVC_NO_FRAME;
  }
  if (!b || !pa)
    return r;
  info->paddr = pa;
  info->framebuf.base = b;
  info->framebuf.pitch = (unsigned)menu_fb_pitch(); /* half size: udcd_uvc scales it like any frame */
  info->framebuf.width = (unsigned)menu_fb_w();
  info->framebuf.height = (unsigned)menu_fb_h();
  info->framebuf.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  return r;
}

static void uvc_hook_try(void) {
  if (ghook >= 0 || stopping)
    return;
  SceUID h = taiHookFunctionImportForKernel(KERNEL_PID, &gref, "udcd_uvc", 0x9FED47AC, /* SceDisplayForDriver */
                                            0x3BC165EF /* ksceDisplayGetProcFrameBufInternal */, g_hook);
  ghook = h >= 0 ? h : -1;
}

int module_start(SceSize argc, const void *args) {
  (void)argc;
  (void)args;
  hook = taiHookFunctionExportForKernel(KERNEL_PID, &rtl_dref, "SceDisplay",
                                        0x9FED47AC,  /* SceDisplayForDriver */
                                        0x16466675,  /* ksceDisplaySetFrameBufInternal */
                                        rtl_frame_tramp);
  if (hook >= 0) {
    mhook[0] = taiHookFunctionExportForKernel(KERNEL_PID, &mref[0], "SceAudio", 0x438BB957, 0x5BC341E4, m_open);
    mhook[1] = taiHookFunctionExportForKernel(KERNEL_PID, &mref[1], "SceAudio", 0x438BB957, 0x02DB3F5F, m_output);
    launch_hooks_install();
    menu_install();
    uvc_hook_try();
    proc_events = ksceKernelRegisterProcEventHandler("rtl_hide_livearea", &proc_handler, 0);
    ps_thread = ksceKernelCreateThread("rtl_hide_ps", ps_watch, 0x40, 0x1000, 0, 0, NULL);
    if (ps_thread >= 0)
      ksceKernelStartThread(ps_thread, 0, NULL);
  }
  return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
  (void)argc;
  (void)args;
  on = 0;
  stopping = 1;
  if (ps_thread >= 0) {
    ksceKernelWaitThreadEnd(ps_thread, NULL, NULL);
    ksceKernelDeleteThread(ps_thread);
  }
  watch_pid = watch_guid = 0;
  if (proc_events >= 0)
    ksceKernelUnregisterProcEventHandler(proc_events);
  if (ghook >= 0)
    taiHookReleaseForKernel(ghook, gref); /* it reports menu screens: before they go */
  menu_release();
  for (int i = 0; i < 2; i++)
    if (mhook[i] >= 0)
      taiHookReleaseForKernel(mhook[i], mref[i]);
  if (lhook_uri >= 0)
    taiHookReleaseForKernel(lhook_uri, rtl_lref_uri);
  if (lhook_name2 >= 0) {
    ig_adr_ans = 2; /* a waiting call carries on (dropped) */
    taiHookReleaseForKernel(lhook_name2, rtl_lref_name2);
  }
  if (hook >= 0)
    taiHookReleaseForKernel(hook, rtl_dref);
  return SCE_KERNEL_STOP_SUCCESS;
}
