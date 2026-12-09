# Changelog

One version covers the plugin and the app; it is set in `VERSION`.

## 1.0.0

First release.

- **Plugin** (`return-to-launcher.suprx`): reopens the launcher after a game it started closes; optional autoboot of one title at start-up; a skip button, and touch or button presses on LiveArea, keep you on LiveArea; settings in `ux0:data/ReturnToLauncher/config.txt`, written with defaults and a short guide on first start.
- **App** (Return to Launcher, `RTLCONFIG`): installs, updates and removes the plugin (only its own line in the tai config, with a backup); picks launchers and the autoboot title from the installed apps; changes the other settings; shows the plugin's log.
