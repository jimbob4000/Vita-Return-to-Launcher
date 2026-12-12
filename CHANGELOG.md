# Changelog

One version covers the plugin and the app; it is set in `VERSION`.

## 1.1.0

- **Black screen** instead of LiveArea, with LiveArea's sounds muted, while a game starts from your launcher and from closing it until the launcher is back, from a new kernel plugin, `return-to-launcher-hide-livearea.skprx`. PS shows LiveArea at any time. On by default; `hide_livearea=0`, or Hide LiveArea in the app, turns it off.
- **App:** installs, updates and removes the kernel plugin with the plugin (its line goes under `*KERNEL`, with a backup). Updating from 1.0.0 adds it. New setting: Hide LiveArea.
- **Plugin:** hooks LiveArea's close requests (passing them on unchanged) to start the black screen right after the page-corner peel.
- **PS menu:** PS in a game your launcher started shows Resume game / Quit game / Go to LiveArea over the game's own picture, with its icon and name, instead of LiveArea. D-pad, left stick or touch to pick; the system's confirm button (✕, or ○ on Japanese Vitas) chooses, the other resumes, △ quits. Labels in the Vita's language. It also works while a game still shows its loading picture; Resume lets it carry on loading. After 30 s without input it goes to LiveArea. `ps_menu=0`, or PS menu in games in the app, turns it off.
- **PS menu memory:** games keep their memory. The menu holds about 176 KB while a game runs, and takes its screen (about 2.5 MB) only when PS is pressed, giving it back about 2 s after the menu closes. Where a game leaves less free, as emulators often do, it takes the screen alone (about 2 MB) and puts its working memory in the kernel's own memory, so FAKE-08 gets the full-size menu; with less still, it uses a smaller screen the display stretches (softer text): three-quarter size, then half size; where even that isn't free, PS shows LiveArea as before. An earlier test build that kept 5 MB reserved made Assassin's Creed III Liberation lose its intro screens.
- **PS menu on the game's own picture (test build, work in progress):** PS covers the screen with the game's blurred picture straight away (about 70 ms), LiveArea comes and goes behind it, and the menu is drawn sharp, at full size, on the paused game's own frame (about 0.8–1 s after the press), so it needs no screen memory from the game. Game and LiveArea sounds are muted meanwhile. Touch works (read from the touch driver). Adrenaline games that show a 480 x 272 frame get the menu at that size. Quit resumes the game before closing it (a paused Adrenaline game never closed). Go to LiveArea then closing the game stays on LiveArea. Timings: `docs/ps-menu-timings.md`. This build still writes probe lines to `ux0:data/ReturnToLauncher/kprobe.txt`.
- **Fix:** a touch on the PS menu no longer counts as 30 s idle (the idle time went negative), which closed the menu with Resume at the first touch.
- **Quiet start-up:** with an autoboot app, LiveArea's sounds and theme music are muted from when the plugin loads, and the screen is black from the open request until the app draws: no start-up hiss, LiveArea page or launch sound. The health warning still shows.
- **Lock screen:** new setting `lockscreen`: `system` (as the Vita does), `boot` (skipped at start-up) or `never` (skipped at start-up and on wake). Skipping it skips the passcode too. Replaces NoLockScreen, which must be removed for it to work; the app warns if it is installed.
- **Video capture and streaming:** USB video capture with [udcd_uvc](https://github.com/xerpi/vita-udcd-uvc) now shows what the Vita's screen shows (the PS menu, or its last picture during the black screen) instead of LiveArea. Quitting a game from the PS menu, and starting the next one, no longer restarts the Vita while it captures.
- **Slow games:** a game that takes a long time to start (Assassin's Creed III Liberation: about 9 s) is still followed. The plugin goes by the launcher's own launch request, seen by the kernel plugin, instead of fixed waits. This works for any launcher that starts games with the system's launch-by-URI call (RetroFlow does); a launcher that starts them another way keeps the timed rules from 1.0.0.
- **Theme music** is muted with LiveArea's other sounds during the black screen and the PS menu.
- **Fix:** a volume key pressed while a game starts no longer counts as a press on LiveArea, which kept you on LiveArea and left the PS menu off for that game.
- **Fix:** the wait after a game closes is now timed from when the plugin saw it close. A check that stalled while RetroArch's first process ended could cut the wait short and open the launcher during RetroArch's restart, so LiveArea asked to close RetroArch.

## 1.0.0

First release.

- **Plugin** (`return-to-launcher.suprx`): reopens the launcher after a game it started closes; optional autoboot of one title at start-up; a skip button, and touch or button presses on LiveArea, keep you on LiveArea; settings in `ux0:data/ReturnToLauncher/config.txt`, written with defaults and a short guide on first start.
- **App** (Return to Launcher, `RTLCONFIG`): installs, updates and removes the plugin (only its own line in the tai config, with a backup); picks launchers and the autoboot title from the installed apps; changes the other settings; shows the plugin's log.
