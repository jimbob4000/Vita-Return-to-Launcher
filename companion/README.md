# Return to Launcher (companion app, RTLCONFIG)

A Vita app (title ID `RTLCONFIG`) to install, update and remove the ReturnToLauncher plugin and its kernel plugin, and change their settings: launchers and autoboot picked from a list of installed apps, the skip button, touch cancelling, the wait, the black screen, the PS menu and the lock screen.

## Build and test

```
./build.sh          # builds the plugin, the app and build-vita/ReturnToLauncher.vpk
make -C test        # host tests: tai config edits, config.txt rewrite, param.sfo names, app list rules, translations
```

## What it changes on the Vita

- `ux0:data/ReturnToLauncher/config.txt`: only the lines of the settings it shows; comments and other lines stay.
- The tai config taiHEN uses (`ux0:tai/config.txt` if present, else `ur0:tai/config.txt`): only its own lines, `ur0:tai/return-to-launcher.suprx` added after the last plugin line of `*main`, and `ur0:tai/return-to-launcher-hide-livearea.skprx` under `*KERNEL` (when the black screen or the PS menu is on), or removed. A backup (`config_rtl_backup.txt`) is written first; the file is refused if it looks unusual, and checked after writing.
- `ur0:tai/return-to-launcher.suprx` and `ur0:tai/return-to-launcher-hide-livearea.skprx`: the plugins bundled in the VPK. If they were installed by hand, the files their lines point to instead.

## Version and updates

The app and the plugin it carries have the same version, from `../VERSION` (`build.sh` also turns it into the Vita's `APP_VER`, e.g. 1.0.0 is `01.00`). Whether the installed plugin needs updating is decided by comparing the files, not the numbers; `plugin.ver` (written by the running plugin) gives the version shown. When the installed plugin differs and isn't newer, the app offers the update once when it opens.
- `ux0:app` is only read.

Test mode: if `ux0:data/ReturnToLauncher/companion_test` exists, the tai config and plugin file used are those in `ux0:data/ReturnToLauncher/taitest/`. In test mode SELECT on the main screen shows the app in the next language, to check every translation.

The texts are in `src/lang.c` (English) and `src/lang/` (one file per language, by the Vita's language number). A language file may leave a text out: English stands in. Each translation keeps the English text's `%s` / `%d` / `%u` in the same order; the host tests check this.

## Credits

- Icon: "rocket_launch" and "settings" from Google's Material Symbols, combined; Apache License 2.0.
- The app list follows RetroFlow's own scan rules (Vita games and PSP bubbles left out).
