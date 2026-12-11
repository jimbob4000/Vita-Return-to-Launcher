# return-to-launcher-hide-livearea.skprx

The kernel plugin behind ReturnToLauncher's black screen, PS menu and quiet start-up. It goes under `*KERNEL` in the tai config and does nothing on its own: the ReturnToLauncher plugin (in SceShell) asks it, and only SceShell may ask.

- **How it hides:** it hooks `ksceDisplaySetFrameBufInternal` and, while hiding, passes SceShell's layer (index 1) on as empty, so only apps' frames are shown.
- **Sound:** while hiding, it also zeroes SceShell's sound buffers on its MAIN audio ports (LiveArea's launch and app-opening sounds) and BGM ports (the theme music) just before they play. Apps' sounds come from their own processes and are not touched. It hooks the SceAudio open and output syscalls for this.
- **Mute only:** `rtlHideMute` mutes SceShell's sound with nothing hidden, for up to 30 s; the plugin uses it from start-up until it opens the autoboot title. A hide started later takes over.
- **Launch requests:** when the process being watched (a launcher) calls `_sceAppMgrLaunchAppByUri`, hiding starts right then, before LiveArea starts its launch sound, and `rtlHideLaunched` reports it to the plugin: proof that the launcher is starting something, not quitting. The hook is a small assembly trampoline that passes every argument on untouched (the call's arguments are not documented).
- **When it stops:** when an app other than the one being closed draws (after 0.5 s, so the closing game's last frames don't count), on **PS**, after the time asked for (10 s at most), or when the plugin asks.
- **Watching a process:** the plugin can name one process; when it ends (exit or kill) hiding starts at once, without waiting for the plugin's next check. It also notes whether a new process was created after that, which tells a launcher starting a game from one quitting.
- **The PS menu:** when the plugin has armed it for a game, a short PS press in that game, or while it is still starting and has not drawn yet, shows the menu instead of LiveArea. It copies the game's last frame (if it has drawn one), draws a blurred copy with the rows into two screens of its own (the icon, name and labels come from the plugin, in the Vita's language; English rows are built in), and reads the keys from LiveArea's own input reads, which it hides from LiveArea meanwhile. The confirm button follows the system setting (`/CONFIG/SYSTEM/button_assign`). The plugin reads the choice and acts on it. A moment after the menu opens it switches once to its second screen (the same picture): the first one shown could stay black until a screen change (1.11). The frame description handed to the display is static, not on the stack.

- **USB video capture:** if udcd_uvc is loaded, it hooks udcd_uvc's own calls to `ksceDisplayGetProcFrameBufInternal` (an import hook, so nothing else is affected), so that SceShell's layer reads as what is really shown: a black picture (one of the menu's screens, cleared when a hide starts) or the PS menu.

Exports (library `RtlHideLiveArea`, syscalls): `rtlHideInit` (returns the interface version: 0x010B), `rtlHideShow`, `rtlHideStop`, `rtlHideState`, `rtlHideWatch` (0x0101+), `rtlHideCreated` (0x0102+), `rtlMenuArm`, `rtlMenuPoll` (0x0105+), `rtlMenuLayer` (0x0106+), `rtlMenuInfo` (0x0108+), `rtlHideMute` (0x0109+), `rtlHideLaunched` (0x010B+). See `hide_livearea.h`.

Built with `-mgeneral-regs-only` and almost no static data (the menu's buffers are one allocated block): a build with floating-point code and large static tables restarted the Vita when a game started.

Build: `make` (also builds the weak stub library the plugin links against). `menu/make_menu.py` regenerates the built-in English rows.
