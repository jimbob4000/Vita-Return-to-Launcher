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

#define VERSION_BCD   0x010B
#define SHELL_LAYER   1
#define APP_LAYER     0
#define APP_SETTLE_US (500 * 1000)
#define PS_POLL_US    (20 * 1000)

static tai_hook_ref_t ref;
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
static void menu_black_prepare(void);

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

#ifdef RTL_MENU_PROBE
#include "menu_probe.c"
#endif
#include "menu.c"

#ifdef RTL_MENU_PROBE
/* the menu's own state, each 0.5 s while it is open (black-screen hunt, 1.11) */
static unsigned mp_tick;
static void mp_menu_report(void) {
  { /* who draws the app layer: title ID and parent (AC III loading, 1.11) */
    static SceUID app_said;
    SceUID ap = mp_app_pid;
    if (ap && ap != app_said) {
      app_said = ap;
      SceKernelProcessInfo pi;
      memset(&pi, 0, sizeof(pi));
      pi.size = sizeof(pi);
      int pr = ksceKernelGetProcessInfo(ap, &pi);
      mp_line("app layer now drawn by pid 0x%X, parent 0x%X (0x%X); armed game 0x%X", (unsigned)ap,
              (unsigned)pi.ppid, (unsigned)pr, (unsigned)menu_pid);
    }
  }
  static int was;
  static SceUInt64 t_last;
  SceUInt64 t = now_us();
  int o = menu_on;
  if (o != was) {
    was = o;
    mp_line("menu_on %d", o);
    t_last = 0;
  }
  if (!o || t - t_last < 500000)
    return;
  t_last = t;
  const uint32_t *f = menu_front, *a = menu_fb, *b = menu_fb2;
  int mid = (ML_H / 2) * ML_W + ML_W / 2, row = ml_row_top(0) * ML_W + ML_W / 2;
  mp_line("menu: frames swapped %u, LiveArea's passed %u, null %u, other size %u", mf_swapped, mf_passed, mf_null,
          mf_size);
  mf_swapped = mf_passed = mf_null = mf_size = 0;
  mp_line("menu: front %s, shown %d, black_ok %d, cover %d, linger %d, on %d; px mid %08X row0 %08X | fb %08X fb2 %08X",
          f == a ? "fb" : f == b ? "fb2" : "?", shell_shown, menu_black_ok, menu_cover_until != 0, menu_linger, on,
          f ? f[mid] : 0, f ? f[row] : 0, a ? a[mid] : 0, b ? b[mid] : 0);
}
#endif

static int hook_fn(int head, int index, const SceDisplayFrameBuf *p, int sync) {
  int mret;
#if defined(RTL_MENU_PROBE) && !defined(RTL_MENU_PROBE_LITE)
  if (mp_frame(head, index, p, sync, &mret))
    return mret;
#endif
  if (menu_frame(head, index, p, sync, &mret))
    return mret;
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
        return TAI_CONTINUE(int, ref, head, index, NULL, sync);
      }
    }
  }
  if (index == SHELL_LAYER && ksceKernelGetProcessId() == shell_pid) {
    shell_shown = 0;
#ifdef RTL_MENU_PROBE
    if (menu_on && p)
      mf_passed++;
#endif
#ifdef RTL_FLUSH_CHECK
    if (menu_on) {
      if (p)
        fc_pass++;
      else
        fc_null++;
    }
#endif
  }
  return TAI_CONTINUE(int, ref, head, index, p, sync);
}

#ifdef RTL_AUDIO_PROBE
/* Probe build only (make AUDIO_PROBE=1): how does SceShell play LiveArea's
 * sounds? Hooks the SceAudio syscalls (open, output) for every process,
 * passes them on unchanged and, for SceShell only, notes per port when
 * sound starts and stops. The ps thread writes it, with the hide's on/off
 * moments, to ux0:data/ReturnToLauncher/kaudio.txt. Nothing is muted. */
#include <psp2kern/io/fcntl.h>
#include <psp2kern/kernel/sysmem/data_transfers.h>
#define AK_FILE "ux0:data/ReturnToLauncher/kaudio.txt"
#define AK_PORTS 12
#define AK_OPENS 16
static tai_hook_ref_t ak_ref[2];
static SceUID ak_hook[2] = {-1, -1};
static struct {
  volatile int port, outputs;
  volatile SceUInt64 loud_since, last_loud; /* ms */
  int logged, said;
} ak[AK_PORTS];
static struct {
  volatile int pid, ret, type, len, freq, mode;
} ak_open_log[AK_OPENS];
static volatile unsigned ak_opens;
static char ak_buf[3072];
static unsigned ak_len, ak_written;

static void ak_line(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  if (ak_len < sizeof(ak_buf) - 120) {
    ak_len += snprintf(ak_buf + ak_len, sizeof(ak_buf) - ak_len, "[%8u] ", (unsigned)(now_us() / 1000));
    ak_len += vsnprintf(ak_buf + ak_len, sizeof(ak_buf) - ak_len, fmt, ap);
    if (ak_len < sizeof(ak_buf) - 1)
      ak_buf[ak_len++] = '\n';
  }
  va_end(ap);
}

static void ak_flush(void) {
  if (!ak_len || ak_written > 128 * 1024)
    return;
  SceUID fd = ksceIoOpen(AK_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  if (fd < 0)
    return; /* ux0 not up yet: keep it for later */
  ksceIoWrite(fd, ak_buf, ak_len);
  ksceIoClose(fd);
  ak_written += ak_len;
  ak_len = 0;
}

static int ak_slot(int port) {
  for (int i = 0; i < AK_PORTS; i++)
    if (ak[i].outputs && ak[i].port == port)
      return i;
  for (int i = 0; i < AK_PORTS; i++)
    if (!ak[i].outputs) {
      ak[i].port = port;
      return i;
    }
  return -1;
}

static int ak_open(int type, int len, int freq, int mode) {
  int r = TAI_CONTINUE(int, ak_ref[0], type, len, freq, mode);
  unsigned k = ak_opens % AK_OPENS;
  ak_open_log[k].pid = ksceKernelGetProcessId();
  ak_open_log[k].ret = r;
  ak_open_log[k].type = type;
  ak_open_log[k].len = len;
  ak_open_log[k].freq = freq;
  ak_open_log[k].mode = mode;
  ak_opens++;
  return r;
}

static int ak_output(int port, const void *buf) {
  SceUID sp = shell_pid;
  if (sp && ksceKernelGetProcessId() == sp) {
    int i = ak_slot(port);
    if (i >= 0) {
      ak[i].outputs++;
      short s[64];
      if (buf && ksceKernelCopyFromUser(s, buf, sizeof(s)) >= 0) {
        int loud = 0;
        for (int k = 0; k < 64 && !loud; k++)
          loud = s[k] > 64 || s[k] < -64;
        if (loud) {
          SceUInt64 t = now_us() / 1000;
          if (!ak[i].loud_since)
            ak[i].loud_since = t;
          ak[i].last_loud = t;
        }
      }
    }
  }
  return TAI_CONTINUE(int, ak_ref[1], port, buf);
}

static void ak_install(void) {
  ak_hook[0] = taiHookFunctionExportForKernel(KERNEL_PID, &ak_ref[0], "SceAudio", 0x438BB957, 0x5BC341E4, ak_open);
  ak_hook[1] = taiHookFunctionExportForKernel(KERNEL_PID, &ak_ref[1], "SceAudio", 0x438BB957, 0x02DB3F5F, ak_output);
  ak_line("kernel audio probe: open hook 0x%08X, output hook 0x%08X", (unsigned)ak_hook[0], (unsigned)ak_hook[1]);
}

static void ak_release(void) {
  for (int i = 0; i < 2; i++)
    if (ak_hook[i] >= 0)
      taiHookReleaseForKernel(ak_hook[i], ak_ref[i]);
}

/* From the ps thread, every 20 ms. */
static void ak_report(void) {
  static unsigned opens_seen, tick;
  static int was_on, shell_said;
  static SceUInt64 t_sum;
  SceUInt64 t = now_us() / 1000;
  if (shell_pid && !shell_said) {
    shell_said = 1;
    ak_line("SceShell pid 0x%X; launch hook 0x%X", (unsigned)shell_pid, (unsigned)lhook_uri);
  }
  if (launch_seen) {
    ak_line("launch request by the watched launcher -> hiding");
    launch_seen = 0;
  }
  while (opens_seen != ak_opens) {
    unsigned k = opens_seen % AK_OPENS;
    ak_line("open: pid 0x%X type %d len %d freq %d mode %d -> 0x%X", (unsigned)ak_open_log[k].pid,
            ak_open_log[k].type, ak_open_log[k].len, ak_open_log[k].freq, ak_open_log[k].mode,
            (unsigned)ak_open_log[k].ret);
    opens_seen++;
  }
  if (on != was_on) {
    was_on = on;
    if (on)
      ak_line("hide ON (closed pid 0x%X)", (unsigned)closed_pid);
    else
      ak_line("hide off (%s)", ended & RTL_HIDE_BY_APP ? "app" : ended & RTL_HIDE_BY_PS ? "PS"
                               : ended & RTL_HIDE_BY_TIME ? "time" : "stop");
  }
  for (int i = 0; i < AK_PORTS; i++) {
    if (ak[i].outputs && !ak[i].said) {
      ak[i].said = 1;
      ak_line("SceShell outputs on port 0x%X", (unsigned)ak[i].port);
    }
    if (ak[i].loud_since && !ak[i].logged) {
      ak[i].logged = 1;
      ak_line("port 0x%X: sound from %u", (unsigned)ak[i].port, (unsigned)ak[i].loud_since);
    } else if (ak[i].logged && t - ak[i].last_loud > 300) {
      ak_line("port 0x%X: sound ended %u (%u ms)", (unsigned)ak[i].port, (unsigned)ak[i].last_loud,
              (unsigned)(ak[i].last_loud - ak[i].loud_since));
      ak[i].loud_since = 0;
      ak[i].logged = 0;
    }
  }
  if (t - t_sum >= 10000 && shell_pid) {
    t_sum = t;
    int n = 0;
    for (int i = 0; i < AK_PORTS; i++)
      n += ak[i].outputs;
    ak_line("SceShell outputs so far: %d", n);
  }
  if (++tick % 50 == 0)
    ak_flush();
}
#endif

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
  if (r >= 0 && (type == 0 /* MAIN */ || type == 1 /* BGM */) && len > 0 && len <= 0x10000)
    mute_note(ksceKernelGetProcessId(), r, len * (mode ? 2 : 1) * 2);
  return r;
}

static int m_output(int port, const void *buf) {
  if ((on || menu_on || menu_pressing || mute_until) && buf) {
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
#ifdef RTL_AUDIO_PROBE
    ak_report();
#endif
#ifdef RTL_MENU_PROBE
#ifndef RTL_MENU_PROBE_LITE
    mp_report();
#else
    if (++mp_tick % 50 == 0)
      mp_flush();
#endif
    mp_menu_report();
#endif
    menu_poll();
    menu_black_prepare(); /* here, not in hooks or process-exit handlers */
#ifdef RTL_FLUSH_CHECK
    menu_flush_report();
#endif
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
 * The hook is on _sceAppMgrLaunchAppByUri (what RetroFlow uses), whose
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

static void launch_hooks_install(void) {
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
    pa = b == menu_fb ? menu_fb_pa : menu_fb2_pa;
  } else if (s == 1 && menu_black_ok) {
    b = menu_fb2;
    pa = menu_fb2_pa;
  }
  if (!b || !pa)
    return r;
  info->paddr = pa;
  info->framebuf.base = b;
  info->framebuf.pitch = ML_W;
  info->framebuf.width = ML_W;
  info->framebuf.height = ML_H;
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
  hook = taiHookFunctionExportForKernel(KERNEL_PID, &ref, "SceDisplay",
                                        0x9FED47AC,  /* SceDisplayForDriver */
                                        0x16466675,  /* ksceDisplaySetFrameBufInternal */
                                        hook_fn);
  if (hook >= 0) {
    mhook[0] = taiHookFunctionExportForKernel(KERNEL_PID, &mref[0], "SceAudio", 0x438BB957, 0x5BC341E4, m_open);
    mhook[1] = taiHookFunctionExportForKernel(KERNEL_PID, &mref[1], "SceAudio", 0x438BB957, 0x02DB3F5F, m_output);
    launch_hooks_install();
    menu_install();
    uvc_hook_try();
    proc_events = ksceKernelRegisterProcEventHandler("rtl_hide_livearea", &proc_handler, 0);
#if defined(RTL_MENU_PROBE) && !defined(RTL_MENU_PROBE_LITE)
    mp_install();
#endif
#if defined(RTL_AUDIO_PROBE) || (defined(RTL_MENU_PROBE) && !defined(RTL_MENU_PROBE_LITE))
#ifdef RTL_AUDIO_PROBE
    ak_install();
#endif
    ps_thread = ksceKernelCreateThread("rtl_hide_ps", ps_watch, 0x40, 0x4000, 0, 0, NULL);
#else
    ps_thread = ksceKernelCreateThread("rtl_hide_ps", ps_watch, 0x40, 0x1000, 0, 0, NULL);
#endif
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
#ifdef RTL_AUDIO_PROBE
  ak_release();
#endif
#if defined(RTL_MENU_PROBE) && !defined(RTL_MENU_PROBE_LITE)
  mp_release();
#endif
  if (ghook >= 0)
    taiHookReleaseForKernel(ghook, gref); /* it reports menu screens: before they go */
  menu_release();
  for (int i = 0; i < 2; i++)
    if (mhook[i] >= 0)
      taiHookReleaseForKernel(mhook[i], mref[i]);
  if (lhook_uri >= 0)
    taiHookReleaseForKernel(lhook_uri, rtl_lref_uri);
  if (hook >= 0)
    taiHookReleaseForKernel(hook, ref);
  return SCE_KERNEL_STOP_SUCCESS;
}
