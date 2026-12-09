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
- Hooks nothing: it only watches which app is in front.

Requires HENkaku/taiHEN. Tested on firmware 3.65.

## Need to know

- **It isn't a LiveArea replacement.** The Vita's LiveArea and home screen work as normal; the plugin only opens your launcher again after a game you started from it closes.
- **The launcher is restarted, not resumed.** Launchers close themselves to start a game, so there's nothing to go back to: the launcher starts again from the beginning, as if you'd opened it from its bubble. Anything it remembers, such as the last game you picked, depends on the launcher.
- **Use one launcher plugin at a time.** Remove other plugins that reopen a launcher after a game, such as [vita-auto-launcher](https://github.com/rnikoopour/vita-auto-launcher), Pocket Shelf's return plugin or VitaDeck's vdreturn: two plugins opening a launcher at once can freeze LiveArea. Start-up-only plugins like AutoBoot are fine; Open at startup turns itself off while one is installed.
- **AI notice:** The app and plugin were written by Claude (Anthropic) and tested on a real PS Vita.

## Install with the app (recommended)

1. Install `ReturnToLauncher-x.y.z.vpk` with VitaShell or any VPK installer.
2. Open **Return to Launcher** and choose **Install plugin**. It copies the plugin to `ur0:tai/return-to-launcher.suprx` and adds one line under `*main` in your tai config. A backup, `config_rtl_backup.txt`, is saved next to the tai config first.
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
3. Restart the Vita. About 20 s after start-up the plugin writes `ux0:data/ReturnToLauncher/config.txt` with the default settings and a short guide.
4. Set `launchers=` to your launchers' title IDs, e.g. `launchers=RETROFLOW,HXLC00001`.

**The settings file** (`ux0:data/ReturnToLauncher/config.txt`) is created automatically the first time the plugin runs. The top of the file explains each setting; your settings are at the bottom. Edit it with VitaShell's text editor, or copy it to a computer over FTP or USB. The plugin rereads it every 30 s, so there's no need to restart (except for `autoboot=`). If you delete it, the plugin writes a fresh one with the defaults at the next start.

The app also works with a plugin installed by hand: it finds the line under `*main` and uses the file it points to, and it edits the same settings file.

## Settings

| Setting | Default | What it does |
|---|---|---|
| `enabled` | `1` | `0` turns the plugin off |
| `launchers` | empty | Launchers to return to, comma-separated title IDs |
| `autoboot` | empty | An app to open once at start-up (not while AutoBoot or a similar plugin is installed) |
| `skip_button` | `UP` | Hold it on LiveArea when closing a game to stay there |
| `input_cancels` | `1` | A touch or button press on LiveArea also keeps you there |
| `return_delay_ms` | `1000` | Wait after you close a game before the launcher opens (0–30000) |

More detail: [plugin/README.md](plugin/README.md).

## Updating

- **With the app:** install the new VPK and open the app. If its plugin is newer than the installed one, it offers to update it (only the plugin file is replaced). Then restart the Vita.
- **By hand:** replace `return-to-launcher.suprx` and restart the Vita.

## Removing

- **With the app:** choose **Remove plugin**, which removes its line from the tai config (with a backup), then restart.
- **By hand:** delete the line under `*main` and restart.

If the Vita ever doesn't start properly, hold **L** while powering on to start without plugins, or create `ux0:data/ReturnToLauncher/off` to switch the plugin off at the next start.

## Versions

The plugin and the app share one version, set in the `VERSION` file (`MAJOR.MINOR.PATCH`; minor and patch stay 0–9 because the Vita's app version is `XX.YY`, so 1.2.3 is `01.23`). Releases are tagged `vX.Y.Z`; changes are listed in [CHANGELOG.md](CHANGELOG.md).

## Building

Needs [VitaSDK](https://vitasdk.org) with `$VITASDK` set.

```
./release.sh                  # tests, then dist/: the VPK, the plugin, config.sample.txt, licences
make -C plugin                # the plugin only: plugin/build/return-to-launcher.suprx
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
- [RetroFlow](https://github.com/jimbob4000/RetroFlow-Launcher): the rules for which apps the app lists.

**Artwork**
- App icon: "rocket_launch" and "settings" from Google's [Material Symbols](https://fonts.google.com/icons), combined (Apache License 2.0).
- Text uses the Vita's own system font.

**Runs on** [taiHEN](https://github.com/yifanlu/taiHEN) and HENkaku by Team molecule.

**Written by** Claude, by Anthropic: the code for the plugin and the app, working with jimbob4000, who designed it and tested it on hardware.

## Licence

MIT: see [LICENSE](LICENSE). Third-party licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
