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
 * darkened) under layers the plugin draws: see menu_layers.h for what they
 * are and their format. rtlMenuLayer(which, y, rows, px), since 0x0110
 * (1.3.0, themes), in this order:
 *   RTL_MENU_LAYER_BUILTIN the built-in screen again (English, no icon)
 *   RTL_MENU_LAYER_ICON    the game's icon, y x y (at most 128 x 128)
 *                          premultiplied A8B8G8R8
 *   RTL_MENU_LAYER_L2, _F2 screen rows y .. y + rows - 1 of layer L, then
 *                          of F: ML_W premultiplied A8B8G8R8 each, from the
 *                          top down, all ML_H
 *   RTL_MENU_LAYER_SCENE   px: an MlScene, rows its size: the art is whole,
 *                          use it
 * 0, or < 0: -2 bad arguments, or out of order, -4 copy failed, -5 the menu
 * is showing, -6 L and F too big to keep (they are kept packed: about 100
 * KB in all).
 * Four arguments at most: a call from user space passes only r0-r3 (a
 * fifth came through as garbage in 1.6-dev1/dev2).
 * 0 _L, 1 _F, 4 _SPAN and 5 _ITEMS were the same before 0x0110, in grey and
 * with a fixed layout: refused now.
 * While the menu shows: up/down, left/right or a touch move the highlight,
 * ✕ or a tap picks the highlighted item (Resume game, Quit game, Go to
 * LiveArea), ○ resumes, △ quits, PS goes to LiveArea. rtlMenuPoll() also
 * reports how the last background came out: (r >> 16) & 0xF is
 * RTL_MENU_BG_*, and (r >> 20) & 0xFF the game frame's pixel format's top
 * byte. */
int rtlMenuLayer(int which, int y, int rows, const void *px);
#define RTL_MENU_LAYER_VER     0x0107
#define RTL_MENU_THEME_VER     0x0110
#define RTL_MENU_LAYER_ICON    2
#define RTL_MENU_LAYER_BUILTIN 3
#define RTL_MENU_LAYER_SCENE   6
#define RTL_MENU_LAYER_L2      7
#define RTL_MENU_LAYER_F2      8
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
 * want of memory, 11 the art kept, packed: its bytes, 12 / 13 the
 * last refusal for the working memory / a screen, 14 the screens' memory
 * at the last press (1 video, 2 main; + 4 half size, + 16 three-quarter size, + 64 working memory apart, + 8 no off-screen
 * area for highlight moves), 15 1 while the
 * screen is held, 16 the display's error for a half-size screen (0 none).
 * 1.3.0: 19 menus whose theme asked for a sharp background, 20 how the last
 * came out (& 15: 1 sharp, 2 no memory, 3 not readable; >> 4 & 0xFFF: KB
 * kept, >> 16: copied on in so many parts, 0 a few rows at a time), 21
 * microseconds to draw it, 22 of them from the first
 * copy onto the screen to the last, 23 reading the frame, 24 pieces of
 * memory for it, of 17 (& 0xFF in the off-screen area, >> 8 in blocks of
 * their own), 25 the sticks' mode found when a menu opened (0 off, 1, 2 on,
 * -1 no menu yet, -2 not to be had, or the error), 26
 * menus closed because the Vita was going to sleep, 27 sleeps the game
 * called off and we asked for (& 0xFFFF; >> 16: that still didn't come),
 * 28 the calls for it found (3: both).
 * 1.3.1: 29 presses under the PS lock that got LiveArea instead of the menu,
 * the last one: 30 why (IG_NO_FRAME and on, menu.c), 31 the picture's
 * format, 32 its width | height << 16, 33 pitch, 34 microseconds since the
 * game handed one over, 35 the call's answer; 36 menus opened on an older
 * frame, the one the display said was shown, 37 whether it was the last one
 * seen, 38 its age; 39 menus opened on our own screen (Adrenaline's Original
 * filter), 40 the game's picture then, width | height << 16, 41 its age,
 * 42 pictures put back, 43 the display's answer to the last, 44 our screen,
 * width | height << 16, 45 its memory (0 kernel, 1 video, 2 main) | tries
 * << 8 | 1 << 16 if the picture wasn't readable, 46 the picture's pitch,
 * 47 its format. */
int rtlMenuInfo(int k);
#define RTL_MENU_INFO_VER 0x0108

#endif
