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

### PS menu in games

Press PS in a game your launcher started: the game pauses and the menu opens on its picture. The game stays paused until you choose, or until the Vita goes to sleep: then you wake up in the game. PS again resumes, and holding PS still opens the quick menu. Turn it off with **PS menu in games**, or `ps_menu=0`. **Minimal** (`ps_menu=2`) shows the three choices in one row, with no game icon or name.

<p>
  <img src="docs/screenshots/ps_menu.jpg" width="49%" alt="The PS menu in a game">
  <img src="docs/screenshots/ps_menu_minimal.jpg" width="49%" alt="The minimal PS menu">
</p>

Its look can be changed with themes. These eight come with the app:

<table>
  <tr>
    <td align="center" width="25%"><a href="docs/screenshots/themes/blackout_row.jpg"><img src="docs/screenshots/themes/blackout_row.jpg" alt="The Blackout Row theme"></a><br>Blackout Row</td>
    <td align="center" width="25%"><a href="docs/screenshots/themes/blue_tiles.jpg"><img src="docs/screenshots/themes/blue_tiles.jpg" alt="The Blue Tiles theme"></a><br>Blue Tiles</td>
    <td align="center" width="25%"><a href="docs/screenshots/themes/classic_blue.jpg"><img src="docs/screenshots/themes/classic_blue.jpg" alt="The Classic Blue theme"></a><br>Classic Blue</td>
    <td align="center" width="25%"><a href="docs/screenshots/themes/glass_card.jpg"><img src="docs/screenshots/themes/glass_card.jpg" alt="The Glass Card theme"></a><br>Glass Card</td>
  </tr>
  <tr>
    <td align="center" width="25%"><a href="docs/screenshots/themes/midnight_sidebar.jpg"><img src="docs/screenshots/themes/midnight_sidebar.jpg" alt="The Midnight Sidebar theme"></a><br>Midnight Sidebar</td>
    <td align="center" width="25%"><a href="docs/screenshots/themes/midnight_sidebar_right.jpg"><img src="docs/screenshots/themes/midnight_sidebar_right.jpg" alt="The Midnight Sidebar Right theme"></a><br>Midnight Sidebar Right</td>
    <td align="center" width="25%"><a href="docs/screenshots/themes/plain_black.jpg"><img src="docs/screenshots/themes/plain_black.jpg" alt="The Plain Black theme"></a><br>Plain Black</td>
    <td align="center" width="25%"><a href="docs/screenshots/themes/slate_list.jpg"><img src="docs/screenshots/themes/slate_list.jpg" alt="The Slate List theme"></a><br>Slate List</td>
  </tr>
</table>

Choose one in the app's **Settings**, or make your own with the [theme designer](https://jimbob4000.github.io/Vita-Return-to-Launcher/designer/) in your browser, or by hand ([guide](docs/themes.md)). A launcher can also [bring its own](#for-launcher-developers).

Good to know about the menu:

- **Only once the game has loaded.** On a game's start-up image, PS opens LiveArea as before.
- **Games with their own PS-button menu** (DSVita, for example): choose **Resume game**, and the game's own menu works as usual.
- **Adrenaline (PSP, PS1):** set Adrenaline's *PS Button Mode* to LiveArea. In its *Menu* and *Standard* modes, PS stays Adrenaline's.
- **It takes no memory from the game.** It uses the kernel plugin's memory, only while it's open.

## Need to know

- **It isn't a LiveArea replacement.** LiveArea works as normal; the plugin only reopens your launcher after a game you started from it closes.
- **The launcher is restarted, not resumed.** It starts from the beginning, as if you'd opened it from its bubble.
- **The black screen** hides LiveArea and mutes its sounds while a game starts from your launcher and while the launcher reopens; games, apps and music are not affected. Press **PS** to see LiveArea at any time. Turn it off with **Hide LiveArea**, or `hide_livearea=0`. Video capture with [udcd_uvc](https://github.com/xerpi/vita-udcd-uvc) keeps its last picture during it.
- **Skipping the lock screen skips the passcode too.** It works on firmware 3.60–3.73. Remove TheFloW's NoLockScreen first, or this setting does nothing.
- **Use one launcher plugin at a time.** Remove plugins that also reopen a launcher, such as [vita-auto-launcher](https://github.com/rnikoopour/vita-auto-launcher), Pocket Shelf's return plugin or VitaDeck's vdreturn: two at once can freeze LiveArea. Start-up-only plugins like AutoBoot are fine.
- **AI notice:** The app and plugin were written by Claude (Anthropic) and tested on a real PS Vita.

How it all works, in more detail: [plugin/README.md](plugin/README.md).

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
| `ps_menu` | `1` | PS in a game your launcher started opens Resume / Quit / Go to LiveArea (needs the kernel plugin); `2`: the minimal style, one row with no game icon or name |
| `ps_menu_theme` | empty | The PS menu's look: a [theme](docs/themes.md)'s folder. Empty: as `ps_menu` says |
| `launcher_themes` | `1` | A launcher that brings its own theme uses it for the games it starts; `0`: your choice everywhere |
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

## For launcher developers

Your launcher can give the PS menu its own look in the games it starts:

1. **Make a theme** in the [theme designer](https://jimbob4000.github.io/Vita-Return-to-Launcher/designer/), or start from one of the [example themes](themes).
2. **Save it** in `ux0:data/ReturnToLauncher/themes/<your title ID>/`, such as `themes/MYLAUNCH1/`. It is used unless the person turned off **Use launcher themes**.
3. **Raise `version`** in `theme.ini` each time you change it. Have your launcher copy the theme when none is installed, or when the installed one's `version` is lower.

Themes need version 1.3.0 or newer: check `ux0:data/ReturnToLauncher/plugin.ver` first. The [guide](docs/themes.md#for-launcher-developers) has the steps in full, and how to add your own words in other languages.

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
- [PSVshell](https://github.com/Electry/PSVshell) by Electry: drawing an overlay straight onto the game's own picture from a kernel display hook, which is how the PS menu takes no memory from the game.
- [vita-udcd-uvc](https://github.com/xerpi/vita-udcd-uvc) by xerpi: how USB video capture reads the screen, so capture shows the PS menu and the black screen safely.

**Artwork**
- App icon: "rocket_launch" and "settings" from Google's [Material Symbols](https://fonts.google.com/icons), combined (Apache License 2.0).
- Text uses the Vita's own system fonts, in the app and in the PS menu. The kernel plugin's built-in English fallback screen, shown when the plugin can't draw its own, has its three labels drawn in Helvetica Neue Bold.

**Runs on** [taiHEN](https://github.com/yifanlu/taiHEN) and HENkaku by Team molecule.

**Written by** Claude, by Anthropic: the code for the plugin and the app, working with jimbob4000, who designed it and tested it on hardware.

## Licence

MIT: see [LICENSE](LICENSE). Third-party licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
