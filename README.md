# Return to Launcher

A taiHEN plugin for the PS Vita to automatically re-open homebrew launcher apps once a game has been closed. Multiple launchers can be used at once and one app can be launched when the Vita boots up.

## Plugin and companion app

A companion app, **Return to Launcher**, installs the plugin and lets you pick your launchers from the apps on your Vita.

You can also install the standalone plugin by hand and edit its settings file yourself.

<p>
  <img src="docs/screenshots/app_main.jpg" width="49%" alt="Return to Launcher: main screen">
  <img src="docs/screenshots/app_settings.jpg" width="49%" alt="Return to Launcher: settings">
</p>

## Features

- Reopens your launcher after a game is closed.
- You can select multiple launchers, and return to the one that started the game.
- Stay on LiveArea by interacting with it before the launcher reopens: hold the skip button (D-pad Up by default), or touch or press anything on LiveArea.
- Autoboot a launcher app when the Vita starts up.
- Black screen instead of LiveArea, with LiveArea's sounds and theme music muted, while a game starts from your launcher, and from closing the game until the launcher is back on screen.
- A PS menu in games your launcher started: Resume game, Quit game or Go to LiveArea, straight away on the paused game's own picture.
- A quiet start-up into your autoboot app: no LiveArea page or start-up sounds.
- Skip the lock screen at start-up, or always.

Requires HENkaku/taiHEN. Tested on firmware 3.65.

<p>
  <img src="docs/screenshots/ps_menu.jpg" width="49%" alt="The PS menu in a game">
</p>

## Need to know

- **It isn't a LiveArea replacement.** The Vita's LiveArea and home screen work as normal; the plugin only opens your launcher again after a game you started from it closes.
- **The launcher is restarted, not resumed.** Launchers close themselves to start a game, so there's nothing to go back to: the launcher starts again from the beginning, as if you'd opened it from its bubble. Anything it remembers, such as the last game you picked, depends on the launcher.
- **The black screen and the PS menu** come from a small kernel plugin, `return-to-launcher-hide-livearea.skprx`, which hides LiveArea's layer of the screen and mutes LiveArea's own sounds while it does: games, apps and music play as normal. Press **PS** to see LiveArea at any time. A touch during the black screen doesn't cancel the return when `return_delay_ms` is `0`, because the launcher is already opening; with a wait above 0, a touch or press during the wait still keeps you on LiveArea. Turn it off with **Hide LiveArea** in the app's settings, or `hide_livearea=0`.
- **The PS menu** only appears in games your launcher started; elsewhere PS works as normal. While such a game is in front, the plugin holds the system's own PS-button lock (the one video apps use, without the stop sign), so a short PS press opens the menu at once on the paused game's picture, with no LiveArea in between. PS again resumes, and holding PS still opens the quick menu. Go to LiveArea opens LiveArea with its usual sound; closing the game from there stays on LiveArea. After 30 s without input the game carries on. Turn it off with **PS menu in games**, or `ps_menu=0`.
- **The PS menu takes no memory from the game:** it is drawn on the game's own picture, using the kernel plugin's memory only while it's open. Games showing a 480 x 272 picture (Adrenaline at times) get the menu at that size, a little softer.
- **The PS menu needs the game to be loaded.** It is drawn on the game's own picture, so PS while a game is still on its start-up (loading) image, or in a game whose picture it can't draw on, opens LiveArea as before.
- **Games with their own PS-button menu** (DSVita, for example): PS opens this menu first. Choose **Resume game**, and the game's own menu works as usual.
- **Adrenaline games (PSP, PS1):** with Adrenaline's *PS Button Mode* set to LiveArea, the menu opens instead, and Go to LiveArea takes you there. In its *Menu* and *Standard* modes, PS stays Adrenaline's. Adrenaline's own menu and its settings in the quick menu work as normal.
- **Video capture:** with [udcd_uvc](https://github.com/xerpi/vita-udcd-uvc), the capture shows the PS menu as the Vita does, and keeps its last picture during the black screen.
- **Skipping the lock screen skips the passcode too.** It changes LiveArea in memory, only on firmware it knows (3.60–3.73), after checking the code it replaces. Remove TheFloW's NoLockScreen first: with both installed, NoLockScreen wins and this setting does nothing.
- **Use one launcher plugin at a time.** Remove other plugins that reopen a launcher after a game, such as [vita-auto-launcher](https://github.com/rnikoopour/vita-auto-launcher), Pocket Shelf's return plugin or VitaDeck's vdreturn: two plugins opening a launcher at once can freeze LiveArea. Start-up-only plugins like AutoBoot are fine; Open at startup turns itself off while one is installed.
- **AI notice:** The app and plugin were written by Claude (Anthropic) and tested on a real PS Vita.

## Install with the app (recommended)

1. Install `ReturnToLauncher-x.y.z.vpk` with VitaShell or any VPK installer.
2. Open **Return to Launcher** and choose **Install plugin**. It copies the plugin to `ur0:tai/return-to-launcher.suprx` and the kernel plugin (black screen and PS menu) to `ur0:tai/return-to-launcher-hide-livearea.skprx`, and adds one line for each in your tai config: under `*main` and under `*KERNEL`. A backup, `config_rtl_backup.txt`, is saved next to the tai config first.
3. Choose your **Launchers**, and an app for **Open at startup** if you want one.
4. Restart the Vita.

In the app's lists, Cross selects, Triangle resets to the default and Circle saves. Vita games and PSP bubbles aren't listed, since they aren't launchers.

## Or install and manage the plugin without the app

1. Copy `return-to-launcher.suprx` to `ur0:tai/` (another folder works, but keep the file name).
2. In your tai config (`ux0:tai/config.txt` if you have one, otherwise `ur0:tai/config.txt`), add the line under `*main`:
   ```
   *main
   ur0:tai/return-to-launcher.suprx
   ```
   For the black screen and the PS menu, also copy `return-to-launcher-hide-livearea.skprx` to `ur0:tai/` and add it under `*KERNEL` (anywhere in that section):
   ```
   *KERNEL
   ur0:tai/return-to-launcher-hide-livearea.skprx
   ```
   The plugin works without it; LiveArea then shows while games start and close, and PS works as normal.
3. Restart the Vita. About 20 s after start-up the plugin writes `ux0:data/ReturnToLauncher/config.txt` with the default settings and a short guide.
4. Set `launchers=` to your launchers' title IDs, e.g. `launchers=RETROFLOW,HXLC00001`.

**The settings file** (`ux0:data/ReturnToLauncher/config.txt`) is created automatically the first time the plugin runs. The top of the file explains each setting; your settings are at the bottom. Edit it with VitaShell's text editor, or copy it to a computer over FTP or USB. The plugin rereads it every 30 s, so there's no need to restart (except for `autoboot=`). If you delete it, the plugin writes a fresh one with the defaults at the next start.

The app also works with a plugin installed by hand: it finds the lines under `*main` and `*KERNEL` and uses the files they point to, and it edits the same settings file.

## Settings

| Setting | Default | What it does |
|---|---|---|
| `enabled` | `1` | `0` turns the plugin off |
| `launchers` | empty | Launchers to return to, comma-separated title IDs |
| `autoboot` | empty | An app to open once at start-up (not while AutoBoot or a similar plugin is installed) |
| `skip_button` | `UP` | Hold it on LiveArea when closing a game to stay there |
| `input_cancels` | `1` | A touch or button press on LiveArea also keeps you there |
| `return_delay_ms` | `1000` | Wait after you close a game before the launcher opens (0–30000) |
| `hide_livearea` | `1` | Black screen instead of LiveArea while a game starts or closes, and a quiet start-up with autoboot (needs the kernel plugin) |
| `ps_menu` | `1` | PS in a game your launcher started opens Resume / Quit / Go to LiveArea (needs the kernel plugin) |
| `lockscreen` | `system` | `boot`: skip the lock screen at start-up; `never`: also on wake. Applies after a restart |

More detail: [plugin/README.md](plugin/README.md).

## Updating

- **With the app:** install the new VPK and open the app. If its plugin is newer than the installed one, it offers to update it: the plugin files are replaced, and coming from 1.0.0 the kernel plugin's line is added under `*KERNEL` (with a backup). Then restart the Vita.
- **By hand:** replace `return-to-launcher.suprx` (and `return-to-launcher-hide-livearea.skprx`, added as above) and restart the Vita.

## Removing

- **With the app:** choose **Remove plugin**, which removes both lines from the tai config (with a backup), then restart.
- **By hand:** delete the line under `*main` (and the one under `*KERNEL`) and restart.

If the Vita ever doesn't start properly, hold **L** while powering on to start without plugins, or create `ux0:data/ReturnToLauncher/off` to switch the plugin off at the next start.

## Versions

The plugin and the app share one version, set in the `VERSION` file (`MAJOR.MINOR.PATCH`; minor and patch stay 0–9 because the Vita's app version is `XX.YY`, so 1.2.3 is `01.23`). Releases are tagged `vX.Y.Z`; changes are listed in [CHANGELOG.md](CHANGELOG.md).

## Building

Needs [VitaSDK](https://vitasdk.org) with `$VITASDK` set.

```
./release.sh                  # tests, then dist/: the VPK, both plugins, config.sample.txt, licences
make -C plugin                # the plugin only: plugin/build/return-to-launcher.suprx
make -C hide-livearea         # the kernel plugin: hide-livearea/build/return-to-launcher-hide-livearea.skprx
companion/build.sh            # the app: companion/build-vita/ReturnToLauncher.vpk
make -C plugin/test           # plugin replay tests (macOS or Linux)
make -C companion/test        # app tests: tai config edits, settings, app list
```

## Credits

**Libraries**
- [vita2d](https://github.com/xerpi/libvita2d) by xerpi (MIT): drawing in the app.
- [VitaSDK](https://vitasdk.org): toolchain, system headers and stubs.

**Ideas and research** (no code copied)
- [Pocket Shelf](https://github.com/fthdgn-gh/pocket-shelf)'s return plugin by fthdgn and [VitaDeck](https://github.com/LuckyISlevin/VitaDeck)'s vdreturn by LuckyISlevin: launch flags, retrying a launch, start-up timing.
- [AutoBoot](https://github.com/Rinnegatamante/AutoBoot) by Rinnegatamante: the method used to open an app at start-up.
- [vita-auto-launcher](https://github.com/rnikoopour/vita-auto-launcher) by rnikoopour: the idea of a black screen while games start and close.
- [NoLockScreen](https://github.com/TheOfficialFloW/VitaTweaks) by TheFloW: where LiveArea checks for the lock screen, and the instruction that skips it (see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).
- [RetroFlow](https://github.com/jimbob4000/RetroFlow-Launcher): the rules for which apps the app lists.

**Artwork**
- App icon: "rocket_launch" and "settings" from Google's [Material Symbols](https://fonts.google.com/icons), combined (Apache License 2.0).
- Text uses the Vita's own system fonts, in the app and in the PS menu.

**Runs on** [taiHEN](https://github.com/yifanlu/taiHEN) and HENkaku by Team molecule.

**Written by** Claude, by Anthropic: the code for the plugin and the app, working with jimbob4000, who designed it and tested it on hardware.

## Licence

MIT: see [LICENSE](LICENSE). Third-party licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
