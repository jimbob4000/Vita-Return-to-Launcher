/* Shared by the plugin and the companion app: the config.txt written when
 * there is none (the same as config.sample.txt; the replay test checks that). */
#ifndef RTL_DEFAULT_CONFIG_H
#define RTL_DEFAULT_CONFIG_H
static const char DEFAULT_CONFIG[] =
"# ReturnToLauncher  (ux0:data/ReturnToLauncher/config.txt)\n"
"# Changes apply within 30 s; autoboot after a reboot.\n"
"# Delete this file to restore the defaults.\n"
"#\n"
"# enabled           1 = on, 0 = off\n"
"# launchers         launcher title IDs, comma separated (e.g. RETROFLOW,HXLC00001)\n"
"# autoboot          title to open when the Vita starts; empty = off\n"
"# skip_button       hold while closing a game to stay on LiveArea\n"
"#                   (UP DOWN LEFT RIGHT L R SELECT START TRIANGLE CIRCLE CROSS SQUARE NONE)\n"
"# input_cancels     1 = a touch or press on LiveArea also stays on LiveArea\n"
"# return_delay_ms   wait (ms) after you close a game, before the launcher opens\n"
"# hide_livearea     1 = black screen instead of LiveArea while a game starts or\n"
"#                   closes (needs return-to-launcher-hide-livearea.skprx)\n"
"# ps_menu           1 = PS in a game your launcher started shows Resume / Quit /\n"
"#                   LiveArea instead of LiveArea (needs the same plugin)\n"
"#                   2 = the same, minimal: one row, no game icon or name\n"
"# lockscreen        system = as the Vita does, boot = skip it when the Vita\n"
"#                   starts, never = skip it at start and on wake. Skipping it\n"
"#                   skips the passcode too. Applies after a restart.\n"
"\n"
"enabled=1\n"
"launchers=\n"
"autoboot=\n"
"skip_button=UP\n"
"input_cancels=1\n"
"return_delay_ms=1000\n"
"hide_livearea=1\n"
"ps_menu=1\n"
"lockscreen=system\n";
#endif
