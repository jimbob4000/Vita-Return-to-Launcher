/* return-to-launcher-hide-livearea.skprx: calls for the ReturnToLauncher
 * plugin (SceShell). All are syscalls; without the kernel plugin installed
 * the plugin links them weakly and they fail harmlessly. */
#ifndef RTL_HIDE_LIVEAREA_H
#define RTL_HIDE_LIVEAREA_H

#define RTL_HIDE_MAX_MS 10000 /* any longer request is cut to this */

/* 0x0109: mute LiveArea's sound and music, nothing hidden, for up to `ms`
 * (at most RTL_MUTE_MAX_MS); 0 ends it. A hide started later takes over
 * and ends it. For the plugin's start at boot, when it will open a title. */
int rtlHideMute(unsigned int ms);
#define RTL_MUTE_MAX_MS 30000
#define RTL_HIDE_MUTE_VER 0x0109

/* 0x010B: 1 if the process being watched (rtlHideWatch) asked to launch an
 * app since the watch was set: the launcher is starting a game, not quitting. */
int rtlHideLaunched(void);
#define RTL_HIDE_LAUNCH_VER 0x010B
/* 0x010D: the worker's sleep, woken at once when a menu choice waits
 * (0x010C was a test build only). */
#define RTL_MENU_WAIT_VER 0x010D
int rtlMenuWait(unsigned int us);
/* 0x010E: the plugin holds SceShell's PS-button lock (sceShellUtilLock) while
 * the tracked game is in front: rtlMenuPsLock(1) when it has it, (0) when it
 * let go. With it a short PS press opens the menu straight on the game's
 * frame, no LiveArea; a long press is still the quick menu. Go to LiveArea
 * answers RTL_MENU_UNLOCK first: let go, then call rtlMenuPsLock(0). */
#define RTL_MENU_PSLOCK_VER 0x010E
int rtlMenuPsLock(int on);
#define RTL_MENU_UNLOCK 4
/* 0x010A: screen readers (ksceDisplayGetProcFrameBufInternal, e.g. udcd_uvc)
 * get what SceShell's layer really shows: black while hidden, the PS menu. */

/* rtlHideState() bits */
#define RTL_HIDE_ON       0x01 /* LiveArea is hidden now */
#define RTL_HIDE_BY_APP   0x10 /* ended: another app took the screen */
#define RTL_HIDE_BY_PS    0x20 /* ended: PS was pressed */
#define RTL_HIDE_BY_TIME  0x40 /* ended: timed out */
#define RTL_HIDE_BY_STOP  0x80 /* ended: rtlHideStop() */

/* SceShell calls this once. Returns the kernel plugin's version
 * (0x0100 for 1.0, 0x0101 for 1.1, 0x0102 for 1.2, 0x0103 for 1.3: it
 * also mutes LiveArea's sounds while hiding; 0x0104 for 1.4: a watched
 * launcher's launch request starts the hide; 0x0105: the PS menu, below) or < 0.
 * Only call a function below if
 * the version that introduced it is running: an unresolved import crashes. */
int rtlHideInit(void);
/* Hide LiveArea for up to `ms` (at most RTL_HIDE_MAX_MS) from now. Frames
 * from process `closed_pid` (the game that just closed) don't end it; 0 = none.
 * Calling again restarts the time. */
int rtlHideShow(unsigned int ms, int closed_pid);
int rtlHideStop(void);
/* 1.1: hide for `ms` the moment process `pid` ends (exits or is closed),
 * without waiting for the plugin to notice. One process at a time; 0 = none.
 * Fires once. */
int rtlHideWatch(int pid, unsigned int ms);
#define RTL_HIDE_WATCH_VER 0x0101
/* 1.2: after the watched process ended, how soon a new process was created:
 * its ms + 1 (> 0), 0 = none yet, < 0 = the watch hasn't fired. Tells a
 * launcher starting a game (a new process follows) from one just quitting. */
int rtlHideCreated(void);
#define RTL_HIDE_CREATED_VER 0x0102
/* RTL_HIDE_ON, or how the last hide ended; reading clears the end bits. */
int rtlHideState(void);

/* 0x0105: the PS menu. rtlMenuArm(pid) arms it for a game (0 = off): a
 * short PS press while that game is on screen shows our menu in place of
 * LiveArea. Returns 0, or < 0 if the menu can't work: -2 no memory for its
 * screen, -3 a bad screen image, -4 - 16 x (input hooks that took) too few
 * input hooks. rtlMenuPoll() returns the choice made since the last call
 * (RTL_MENU_RESUME, _QUIT, _LIVEAREA or 0), plus RTL_MENU_SHOWING while it
 * shows. On quit the black screen is already on. 1.11: rtlMenuArm(RTL_MENU_OFF)
 * is off, as 0 (the menu's screen is only taken at a press and given back
 * after it). */
int rtlMenuArm(int pid);
#define RTL_MENU_OFF (-1)
int rtlMenuPoll(void);
#define RTL_MENU_VER      0x0105
#define RTL_MENU_RESUME   1
#define RTL_MENU_QUIT     2
#define RTL_MENU_LIVEAREA 3
#define RTL_MENU_SHOWING  0x100

/* 0x0107: the menu's art. The screen is the game's last frame (blurred,
 * darkened) under layers the plugin draws: see menu_layers.h for the layout
 * and formats. rtlMenuLayer(which, y, rows, px):
 *   RTL_MENU_LAYER_L / _F  screen rows y .. y + rows - 1 of layer L (name,
 *                          rows) or F (rows highlighted): ML_W x 2 bytes
 *                          a pixel (alpha, premultiplied grey)
 *   RTL_MENU_LAYER_ICON    128 x 128 premultiplied A8B8G8R8 (y, rows unused)
 *   RTL_MENU_LAYER_BUILTIN the built-in screen again (English, no icon)
 *   RTL_MENU_LAYER_SPAN    the rows span x = y .. rows (for touch)
 * 0, or < 0: -2 bad arguments (L and F: also out of order), -4 copy
 * failed, -5 the menu is showing, -6 L or F too big to keep (1.11: kept
 * compressed; the built-in screen stays).
 * Four arguments at most: a call from user space passes only r0-r3 (a
 * fifth came through as garbage in 1.6-dev1/dev2).
 * While the menu shows: up/down or a touch move the highlight, ✕ or a tap
 * picks the highlighted row (Resume game, Quit game, Go to LiveArea), ○
 * resumes, △ quits, PS goes to LiveArea. rtlMenuPoll() also reports how the
 * last background came out: (r >> 16) & 0xF is RTL_MENU_BG_*, and
 * (r >> 20) & 0xFF the game frame's pixel format's top byte. */
int rtlMenuLayer(int which, int y, int rows, const void *px);
#define RTL_MENU_LAYER_VER     0x0107
#define RTL_MENU_LAYER_L       0
#define RTL_MENU_LAYER_F       1
#define RTL_MENU_LAYER_ICON    2
#define RTL_MENU_LAYER_BUILTIN 3
#define RTL_MENU_LAYER_SPAN    4
/* 0x010F (1.2.0): the minimal style. RTL_MENU_LAYER_ITEMS, y = 1: the
 * items side by side in one row (menu_layers.h, ml_style 1), px = int[3][2],
 * each item's box x0, x1. Sent after L and F, before SPAN (SPAN: the lines'
 * span). RTL_MENU_LAYER_BUILTIN goes back to style 0. Left/right move too. */
#define RTL_MENU_STYLE_VER     0x010F
#define RTL_MENU_LAYER_ITEMS   5
#define RTL_MENU_BG_NONE      0 /* not shown yet */
#define RTL_MENU_BG_OK        1 /* the game's picture */
#define RTL_MENU_BG_FORMAT    2 /* black: a pixel format it can't read */
#define RTL_MENU_BG_SIZE      3 /* black: a frame size it won't read */
#define RTL_MENU_BG_READ      4 /* black: the game's memory could not be read */
#define RTL_MENU_BG_NO_FRAME  5 /* black: no frame seen */
#define RTL_MENU_BG_NO_FUNC   6 /* black: no way to read it on this firmware */

/* 0x0108: rtlMenuInfo(k), for the plugin's log: 0 readers found (1 touch
 * panel, 2 game memory), 1 touch samples taken from LiveArea's reads, 2-4
 * the last touch (count, x, y), 5 the panel's own answer, 6-8 microseconds
 * to read the game's picture, to draw the menu, to move the highlight; 9
 * the stick's up-down seen: lowest | highest << 8 | source << 16 (1
 * LiveArea's reads, 2 our own). 1.11: 10 PS presses left to LiveArea for
 * want of memory, 11 the art kept: L's bytes | F's << 16, 12 / 13 the
 * last refusal for the working memory / a screen, 14 the screens' memory
 * at the last press (1 video, 2 main; + 4 half size, + 16 three-quarter size, + 64 working memory apart, + 8 no off-screen
 * area for highlight moves), 15 1 while the
 * screen is held, 16 the display's error for a half-size screen (0 none). */
int rtlMenuInfo(int k);
#define RTL_MENU_INFO_VER 0x0108

#endif
