# ReturnToLauncher plugin

A taiHEN user plugin for SceShell (`*main`). When you close a game that a launcher started, it opens that launcher again. Launchers need no changes. Games started from LiveArea are left alone, and it never starts anything you didn't ask for. It reads which app is in front and whether the game's process is still alive. Its only hooks are on LiveArea's requests to close an app (SceAppMgr imports in SceShell), which it passes on unchanged: they tell the black screen when to start.

Its version comes from the `VERSION` file at the top of the repo (shared with the app); it is in the log's first line and in `plugin.ver`.

## How it decides (measured on hardware)

- **A launch:** a title listed in `launchers=` ends its own process *while it is in front*, and a game appears within 8 s. That is what a launcher does when it starts a game and exits. Leaving the launcher with PS and then starting a game from LiveArea doesn't count, because then the launcher is closed while suspended. With `input_cancels=1`, a new touch or button press on LiveArea between the launcher exiting and the game appearing also means the game is yours, not the launcher's (so quitting a launcher and then starting a game from LiveArea doesn't count either).
- **The return:** once every process of that launch has closed and nothing else has appeared for `return_delay_ms` (default 1 s), the launcher opens. If the game ended by itself (in front, or within 1.5 s of leaving it: a quit, a crash or a restart) the wait is at least 1.5 s, so RetroArch's restart at launch is never taken as a close.
- **Never** after:
  - a game started from LiveArea;
  - another game started from LiveArea after closing ours;
  - the launcher being opened again first;
  - the skip button (default D-pad Up) held on LiveArea within 5 s before the close or during the wait;
  - with `input_cancels=1`, any new touch or button press on LiveArea during the wait.
  Presses inside a game never count, and input in the first 0.4 s after a close is ignored (the finger or button that closed it).
- **Restarts count as the same launch.** If a process dies in front or within 1.5 s of leaving it, and *the same title* starts again, the plugin keeps following it. RetroArch's first process dies 0.6 s after starting, then a second one appears. A *different* title counts only if the previous one died while in front, because a fast page-corner close can also happen within 1.5 s.
- **Opening the launcher:** one request (flags 0x20000), repeated only while the call returns an error (5 s at most). Never a second request once one was accepted.
- **Suspended is not closed.** The app list drops a suspended game, so the plugin checks the game's *process*, which stays alive while suspended.
- **Crashes:** a crash ends the process like a close does, so the launcher opens.
- **Known limits:**
  - Touch is read from the front panel only.
  - With `input_cancels=0`, quitting a launcher and starting a game from LiveArea within 8 s looks like a launch.

Tested on hardware (firmware 3.65): Vita games, RetroArch, Adrenaline (via RETROLNCR), skip button, LiveArea games, fast close then another game.

## The black screen (`return-to-launcher-hide-livearea.skprx`)

A kernel plugin under `*KERNEL` that, when asked, hides SceShell's (LiveArea's) layer of the screen and mutes SceShell's own sounds: apps draw on their own layer and play from their own process, so a game or the launcher shows and sounds as normal. The plugin asks it to hide:

- **when a launcher starts a game:** at the launcher's launch request (or, failing that, the instant its process ends), until the game draws its first frame. If the kernel plugin saw the launcher ask to launch an app, or a new process start, it is a launch: the game may take as long as it needs to appear (up to 60 s; a press or touch on LiveArea still cancels). A launcher that has asked before and exits without asking has quit: LiveArea comes back at once. For launchers that never ask (or older kernel plugins): if no new process starts within 3 s, the launcher was quitting and LiveArea comes back (6 s if no game appears at all);
- **when you close the game:** at LiveArea's close request, after the page-corner peel, through the wait, until the launcher draws;
- for 10 s at most each time.

**PS** ends it at once (and cancels a return that hasn't opened the launcher yet). With `return_delay_ms` above 0, a touch or press during the wait also ends it and keeps you on LiveArea; at `0` the launcher is already opening, so touches go to it. USB video capture (udcd_uvc) keeps its last picture during the black screen: the kernel plugin answers udcd_uvc's frame request with no frame rather than sending black. The skip button keeps you on LiveArea with no black screen. Without the kernel plugin, or with `hide_livearea=0`, everything works the same with LiveArea showing.

The plugin only calls the kernel plugin after checking it is loaded, and only calls functions its version has.

**Quiet start-up:** when an autoboot title is set, `module_start` asks the kernel plugin to mute LiveArea's sounds and theme music (no black screen, 30 s at most), and the open request starts the usual black screen until the title draws. The health warning comes before the plugin loads and is not touched. If the skip button is held, another autoboot plugin is found or NPXS10079 never appears, the sound comes back at once.

## The PS menu (`ps_menu=1`)

While a game your launcher started is in front, the plugin holds SceShell's own PS-button lock (`sceShellUtilLock`, the type video apps use, without the stop sign), and the kernel plugin opens the menu at a short PS press (under 0.5 s): it pauses the game and draws Resume game, Quit game and Go to LiveArea on the game's own frame, with the game's icon and name. No LiveArea, no cover, no memory from the game. It reads the keys itself (d-pad, left stick, touch; the system's confirm button chooses, the other resumes, △ quits, PS resumes; 30 s without input resumes). Holding PS is left to SceShell: the quick menu. The plugin draws the icon (`icon0.png`), the name (`param.sfo`, in the Vita's language) and the labels with the Vita's own fonts, once per game, and carries out the choice: Quit closes the game the way LiveArea does, so the usual return follows. Go to LiveArea lets go of the lock and presses PS for you (LiveArea's own sound plays; the game stays paused until LiveArea's zoom is over); the lock comes back when the game is in front again, and closing it from LiveArea stays on LiveArea.

**Adrenaline** holds a PS lock of its own and, in its PS Button Mode *LiveArea*, asks for its LiveArea itself (`sceAppMgrLaunchAppByName2` on its own title). In Adrenaline games (ScePspemu in the process) the kernel plugin holds that request while the menu is open: Go to LiveArea lets it through, Resume and Quit drop it. Its other modes, its own menu and its own Go To LiveArea Screen are untouched.

With its Graphics Filtering on *Original*, Sony's emulator shows the game's picture itself and keeps drawing it while the process is paused, so a menu drawn on it is wiped. There the held request first puts a screen of our own in its place (960 x 544, or 480 x 272 if memory is short) with a copy of the picture, and the menu goes on that; the game's picture is put back before the request carries on. A PS1 game's picture is 16-bit, which the display refuses from us: the emulator's last plain picture is put back, and it shows the PS1 one again itself. If any of this fails, LiveArea opens and the log says why.

**Fallbacks:** where SceShell refuses the lock, a short press shows the game's picture, blurred, at once, LiveArea comes and goes behind it, and the menu appears on the game's frame about 1 s later (timings: [docs/ps-menu-timings.md](../docs/ps-menu-timings.md)). With the lock held, a game that hasn't drawn yet (a loading picture), or whose frame isn't 960 x 544 or 480 x 272, gets LiveArea. A game that uses PS for its own menu (DSVita) gets this menu first; after Resume game its own menu works as usual.

## The lock screen (`lockscreen`)

`boot` or `never` patch SceShell in memory (`taiInjectData`) at `module_start`, before it shows the lock screen: the check for it returns "skip". It only patches SceShell builds it knows (by NID: 3.60, 3.65, 3.67–3.73 retail, and 3.60/3.65 test units), and only after checking the code there is the original call followed by `cmp r0, #1`; otherwise it logs why and leaves it. The offsets and the instruction come from TheFloW's NoLockScreen (GPL-3; no code copied).

## Settings: `ux0:data/ReturnToLauncher/config.txt`

If there is no config.txt, the plugin writes one: a short guide to each setting at the top, the settings with their defaults below (`config.sample.txt` is the same text). The defaults have no launchers and no autoboot, so it does nothing until you add one. The file is re-read every 30 s while no game is being watched; `autoboot` needs a reboot.

| Option | Default | What it does |
|---|---|---|
| `enabled` | `1` | `0` turns the plugin off |
| `launchers` | empty | Launchers to return to: up to 32 title IDs, comma separated. More `launchers=` lines add to the list |
| `autoboot` | empty | A title to open once at console start, the way AutoBoot does it: as soon as NPXS10079 appears in the app list (about 10–11 s after boot), one open request, repeated only while it returns an error (5 s at most). No autoboot if NPXS10079 hasn't appeared within 60 s, if the skip button is held from boot until then, or if another autoboot plugin is in the tai config (AutoBoot, Pocket Shelf, vita-auto-launcher, VitaDeck) |
| `skip_button` | `UP` | `UP DOWN LEFT RIGHT L R SELECT START TRIANGLE CIRCLE CROSS SQUARE NONE` |
| `input_cancels` | `1` | `1`: a new touch or press on LiveArea cancels a return, and marks a game started after a launcher quit as yours. `0`: only the skip button counts |
| `return_delay_ms` | `1000` | Wait after a game is closed from LiveArea (0–30000). At least 1500 when the game ended by itself |
| `hide_livearea` | `1` | Black screen instead of LiveArea while a game starts or closes, and the quiet start-up with autoboot, if the kernel plugin is installed |
| `ps_menu` | `1` | The PS menu in games your launcher started, if the kernel plugin is installed; `2`: minimal (one row, no icon or name; kernel plugin 1.2.0) |
| `ps_menu_theme` | empty | 1.3.0: a folder in `ux0:data/ReturnToLauncher/themes`; empty: as `ps_menu` says. See [themes](../docs/themes.md) |
| `launcher_themes` | `1` | 1.3.0: the launcher's own theme (a folder named after its title ID) comes first, if there is one; `0`: never |
| `lockscreen` | `system` | `system`, `boot` (skip it at start-up) or `never` (also on wake). Read at start-up only |
| `skip_lookback_ms` | `5000` | How long before the close the skip button still counts |
| `launch_window_ms` | `8000` | A game must appear this soon after the launcher exits (maximum 15000) |

`skip_lookback_ms` and `launch_window_ms` are not in the written file: they keep their defaults unless you add them by hand.

Example: `launchers=RETROFLOW,HXLC00001`

## Other files (`ux0:data/ReturnToLauncher/`)

| File | What it is |
|---|---|
| `log.txt`, `log.old.txt` | This boot's and the previous boot's decisions, 64 KB max |
| `plugin.ver` | The running version, so a launcher can show "plugin installed" |
| `off` | If present at boot, the plugin does nothing at all |

## Install

With the app, or by hand: see the [README](../README.md) at the top of the repo.

**Recovery:** create `ux0:data/ReturnToLauncher/off` and reboot; or hold **L** while powering on (taiHEN skips all plugins), then remove the line.

**Start-up rule:** `module_start` only does read-only checks (and the lock screen and quiet start-up calls, which write no files) and creates the thread. Nothing happens for 5 s; until 20 s there are only reads (buttons, touch, the app list, `config.txt`), and log lines wait in memory. All file writes start after that. File writes during `module_start` made vita-agent's loader fail on every boot (probe-1 and probe-2).

## Build and test

```
make            # build/return-to-launcher.suprx, version from ../VERSION (needs $VITASDK/bin on PATH)
make -C test    # replays the recorded timelines, config parsing and autoboot on the Mac (193 checks)
```

## Credits

Hardware findings from Pocket Shelf's return plugin (fthdgn, MIT) and VitaDeck's vdreturn (LuckyISlevin, MIT): launch flags, verify-and-retry, boot timing. Autoboot follows the method of Rinnegatamante's AutoBoot (NPXS10079 as the "shell is up" signal, flags 0xFFFFF). The lock screen offsets and patch come from TheFloW's NoLockScreen (VitaTweaks). No code was copied. Licence: MIT.
