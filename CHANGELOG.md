# Changelog

One version covers the plugin and the app; it is set in `VERSION`.

## 1.3.1

- **Fixed:** with Adrenaline's *Graphics Filtering* on *Original*, PS opened LiveArea instead of the PS menu, in both PSP and PS1 games. The menu now opens there on a screen of its own, with the game's picture behind it, and the game's picture comes back when you resume. With a filter on, nothing changes.
- If the PS menu can't open and LiveArea shows instead, the log says why.
- Update both plugins (**Update plugin** in the app does), then restart.

## 1.3.0

- **PS menu themes:** a theme is a folder in `ux0:data/ReturnToLauncher/themes` with a `theme.ini` and, if it likes, icons for the buttons. It sets the background, a panel behind the menu, lines, the heading, the game's icon, the buttons (place, size, stacking, corners, and how they look highlighted or not), their icons and text, and the button hints. Choose one in the app (Cross on **PS menu in games** opens a list with a picture of each) or with `ps_menu_theme=<folder>`. It is read each time a game starts: no restart to try a change.
- **Launchers can bring their own:** a theme folder named after the launcher's title ID is used for the games it starts; other launchers use the theme you chose. **Use launcher themes** (`launcher_themes=0`) turns this off. `version` in `theme.ini` lets a launcher tell when its theme is older.
- **A theme's own words** can be given for each language (`text_fr=`); without one, the built-in text shows.
- **Full and Minimal** are now two built-in themes and look the same as before. A theme that can't be used gives way to them; the log says why.
- Eight example themes come with the app: Blackout Row, Blue Tiles, Classic Blue, Glass Card, Midnight Sidebar, Midnight Sidebar Right, Plain Black and Slate List. Update plugin copies them, and updates them later unless you changed them. The guide is `docs/themes.md`.
- **Theme designer** ([in your browser](https://jimbob4000.github.io/Vita-Return-to-Launcher/designer/)): every setting, with the menu drawn by the plugin's own code as you change it, in all 20 languages; drag parts to move them; download and open themes as zips. Its source is `docs/designer` and `designer/`.
- **Gradients:** a button's colour, and the outline of a button or the panel, can go through two to four colours at any angle (`color_2`, `color_angle`, `border_color_2`, `border_angle` and so on).
- `blur=0` in a theme shows the game's picture sharp, not blurred. If a game can't spare the memory for it, the blurred one shows.
- The game stays paused for as long as the PS menu is open; it no longer carries on by itself after 30 seconds.
- **Fixed:** the power button with the PS menu open left the Vita awake with a black screen. The menu now closes and the Vita sleeps; after waking you are back in the game.
- **Fixed:** the left stick moves the highlight in the PS menu over a game; only the D-pad and touch did.
- The app lists themes by the name they show.
- Both plugins must be updated: with an older kernel plugin the PS menu shows in plain English.

## 1.2.1

- **Fix:** the PS menu no longer closes when a Shell overlay such as VitaTuner's FPS HUD draws. The HUD is hidden while the menu is open and returns when it closes.
- **Fix:** choosing LiveArea no longer loses its stay-on-LiveArea behavior because of a stale foreground reading during the transition. The plugin now waits until the game is observed off screen before treating a later return as a new foreground transition.

## 1.2.0

- **Minimal PS menu:** a new choice for **PS menu in games**: Minimal (`ps_menu=2`). The three choices side by side in one row between two lines, with button hints below, in the spirit of the PSP; no game icon or name. Left and right (d-pad or stick) move along the row; up and down still work. Hints in the Vita's language, with the system's confirm button. Needs the 1.2.0 kernel plugin; with an older one, or labels too long for one row, the usual menu shows.
- **PS menu:** left and right now move the highlight in the usual menu too.

## 1.1.0

- **Black screen** instead of LiveArea, with LiveArea's sounds muted, while a game starts from your launcher and from closing it until the launcher is back, from a new kernel plugin, `return-to-launcher-hide-livearea.skprx`. PS shows LiveArea at any time. On by default; `hide_livearea=0`, or Hide LiveArea in the app, turns it off.
- **App:** installs, updates and removes the kernel plugin with the plugin (its line goes under `*KERNEL`, with a backup). Updating from 1.0.0 adds it. New setting: Hide LiveArea.
- **App in your language:** the app's texts follow the Vita's language (the same 20 as the PS menu). Languages the app's usual font can show keep it; the others use the Vita's other system fonts, Korean, Chinese and Cyrillic included. English stands in for any text a language lacks.
- **App settings** are ordered by what they act on (after a game closes, in games, the lock screen), and a setting that does nothing as set (plugin off, or no launchers chosen) is greyed with the reason.
- **Plugin:** hooks LiveArea's close requests (passing them on unchanged) to start the black screen right after the page-corner peel.
- **PS menu:** PS in a game your launcher started opens a menu at once: Resume game, Quit game or Go to LiveArea, drawn on the paused game's own picture with its icon and name, with no LiveArea in between. While the game is in front the plugin holds the system's own PS-button lock (the one video apps use, without the stop sign); holding PS still opens the quick menu. D-pad, left stick or touch to pick; the system's confirm button (✕, or ○ on Japanese Vitas) chooses, the other resumes, △ quits, PS again resumes; after 30 s without input the game carries on. Labels in the Vita's language. Go to LiveArea opens LiveArea with its usual sound, and closing the game from there stays on LiveArea; Quit closes it so your launcher comes back. `ps_menu=0`, or PS menu in games in the app, turns it off.
- **PS menu memory:** the menu takes no memory from the game: it is drawn on the game's own frame, with the kernel plugin's own memory, only while it's open. Games showing a 480 x 272 picture (Adrenaline at times) get the menu at that size. A game still on its loading picture, or one whose picture it can't draw on, gets LiveArea; where the system refuses the lock, PS shows the game's picture blurred at once and the menu about a second later (timings: `docs/ps-menu-timings.md`).
- **Adrenaline (PSP, PS1):** with Adrenaline's PS Button Mode set to LiveArea, the menu opens at Adrenaline's own request for LiveArea, which waits until you choose: Go to LiveArea lets it through. Its Menu and Standard modes, its own menu, its Go To LiveArea Screen and its settings in the quick menu are left alone.
- **Quiet start-up:** with an autoboot app, LiveArea's sounds and theme music are muted from when the plugin loads, and the screen is black from the open request until the app draws: no start-up hiss, LiveArea page or launch sound. The health warning still shows.
- **Lock screen:** new setting `lockscreen`: `system` (as the Vita does), `boot` (skipped at start-up) or `never` (skipped at start-up and on wake). Skipping it skips the passcode too. Replaces NoLockScreen, which must be removed for it to work; the app warns if it is installed.
- **Video capture and streaming:** USB video capture with [udcd_uvc](https://github.com/xerpi/vita-udcd-uvc) now shows what the Vita's screen shows (the PS menu, or its last picture during the black screen) instead of LiveArea. Quitting a game from the PS menu and starting the next one work while it captures.
- **Slow games:** a game that takes a long time to start (Assassin's Creed III Liberation: about 9 s) is still followed. The plugin goes by the launcher's own launch request, seen by the kernel plugin, instead of fixed waits. This works for any launcher that starts games with the system's launch-by-URI call (RetroFlow does); a launcher that starts them another way keeps the timed rules from 1.0.0.
- **Theme music** is muted with LiveArea's other sounds during the black screen and the PS menu.
- **Fix:** a volume key pressed while a game starts no longer counts as a press on LiveArea, which kept you on LiveArea and left the PS menu off for that game.
- **Fix:** the wait after a game closes is now timed from when the plugin saw it close. A check that stalled while RetroArch's first process ended could cut the wait short and open the launcher during RetroArch's restart, so LiveArea asked to close RetroArch.

## 1.0.0

First release.

- **Plugin** (`return-to-launcher.suprx`): reopens the launcher after a game it started closes; optional autoboot of one title at start-up; a skip button, and touch or button presses on LiveArea, keep you on LiveArea; settings in `ux0:data/ReturnToLauncher/config.txt`, written with defaults and a short guide on first start.
- **App** (Return to Launcher, `RTLCONFIG`): installs, updates and removes the plugin (only its own line in the tai config, with a backup); picks launchers and the autoboot title from the installed apps; changes the other settings; shows the plugin's log.
