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
"\n"
"enabled=1\n"
"launchers=\n"
"autoboot=\n"
"skip_button=UP\n"
"input_cancels=1\n"
"return_delay_ms=1000\n";
#endif
