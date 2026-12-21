/* Host tests for the companion app's pure parts: tai config edits, config.txt
 * rewrite, param.sfo names and the app-list rules. Run: make -C test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/taicfg.h"
#include "../src/settings.h"
#include "../src/themes.h"
#include "../src/applist.h"
#include "../src/version.h"
#include "../src/lang.h"
#include "../../plugin/default_config.h"

static int fails, total;

static void check(const char *what, int ok) {
  total++;
  if (!ok)
    fails++;
  printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
}

static char out[TAI_MAX_SIZE + 256];
static size_t outn;

/* install, then check the result equals want */
static void inst(const char *what, const char *in, int want_code, const char *want) {
  outn = 0;
  int r = tai_install(in, strlen(in), out, sizeof(out), &outn);
  int ok = r == want_code;
  if (ok && want)
    ok = outn == strlen(want) && memcmp(out, want, outn) == 0;
  if (ok && r == TAI_OK)
    ok = tai_same_except_ours(in, strlen(in), out, outn);
  check(what, ok);
  if (!ok)
    printf("      code %d, got:\n%.*s---\n", r, (int)outn, out);
}

static void rem(const char *what, const char *in, int want_code, const char *want) {
  outn = 0;
  int r = tai_remove(in, strlen(in), out, sizeof(out), &outn);
  int ok = r == want_code;
  if (ok && want)
    ok = outn == strlen(want) && memcmp(out, want, outn) == 0;
  check(what, ok);
  if (!ok)
    printf("      code %d, got:\n%.*s---\n", r, (int)outn, out);
}

static const char *L = TAI_LINE;

static void tai_tests(void) {
  char want[4096], in[4096];

  /* a typical config */
  const char *cfg =
      "# taiHEN config\n*KERNEL\nur0:tai/henkaku.skprx\n\n*main\nur0:tai/henkaku.suprx\n"
      "ur0:tai/shellbat.suprx\n\n*NPXS10015\nur0:tai/henkaku.suprx\n";
  snprintf(want, sizeof(want),
           "# taiHEN config\n*KERNEL\nur0:tai/henkaku.skprx\n\n*main\nur0:tai/henkaku.suprx\n"
           "ur0:tai/shellbat.suprx\n%s\n\n*NPXS10015\nur0:tai/henkaku.suprx\n", L);
  inst("install: added at the end of *main, before its blank line", cfg, TAI_OK, want);
  rem("remove: back to the original", want, TAI_OK, cfg);

  /* *main last, no trailing newline */
  inst("install: *main last, no newline at the end", "*main\nur0:tai/a.suprx", TAI_OK,
       "*main\nur0:tai/a.suprx\nur0:tai/return-to-launcher.suprx\n");
  /* *main last, empty */
  inst("install: empty *main at the end", "*KERNEL\nx.skprx\n*main\n", TAI_OK,
       "*KERNEL\nx.skprx\n*main\nur0:tai/return-to-launcher.suprx\n");
  inst("install: *main header without newline", "*main", TAI_OK,
       "*main\nur0:tai/return-to-launcher.suprx\n");
  /* CRLF */
  inst("install: CRLF file gets a CRLF line", "*main\r\nur0:tai/a.suprx\r\n\r\n*KERNEL\r\n", TAI_OK,
       "*main\r\nur0:tai/a.suprx\r\nur0:tai/return-to-launcher.suprx\r\n\r\n*KERNEL\r\n");
  /* comments at the end of *main often describe the next section: before them */
  inst("install: after the last plugin line, before trailing comments", "*main\na.suprx\n# off: b.suprx\n\n*X\n", TAI_OK,
       "*main\na.suprx\nur0:tai/return-to-launcher.suprx\n# off: b.suprx\n\n*X\n");
  inst("install: *main with only comments -> after the header", "*main\n# nothing yet\n*X\n", TAI_OK,
       "*main\nur0:tai/return-to-launcher.suprx\n# nothing yet\n*X\n");
  /* spaces around *main */
  inst("install: '  *main  ' with spaces", "  *main  \na.suprx\n", TAI_OK,
       "  *main  \na.suprx\nur0:tai/return-to-launcher.suprx\n");

  /* refusals */
  inst("install: no *main -> refused", "*KERNEL\nx.skprx\n", TAI_NO_MAIN, NULL);
  inst("install: two *main -> refused", "*main\na\n*X\nb\n*main\nc\n", TAI_TWO_MAIN, NULL);
  inst("install: '*mainx' is not *main", "*mainx\na\n", TAI_NO_MAIN, NULL);
  inst("install: '*MAIN' is not *main (taiHEN is case-sensitive)", "*MAIN\na\n", TAI_NO_MAIN, NULL);
  inst("install: already there -> nothing to do", "*main\nur0:tai/return-to-launcher.suprx\n", TAI_ALREADY, NULL);
  inst("install: already there, other case and ux0 path", "*main\n  UX0:TAI/Return-To-Launcher.suprx \n",
       TAI_ALREADY, NULL);
  inst("install: listed in another section -> refused", "*main\na\n*NPXS10015\nur0:tai/return-to-launcher.suprx\n",
       TAI_ELSEWHERE, NULL);
  memcpy(in, "*main\na\0b\n", 10);
  outn = 0;
  check("install: NUL byte -> refused", tai_install(in, 10, out, sizeof(out), &outn) == TAI_NOT_TEXT);
  {
    static char big[TAI_MAX_SIZE + 10];
    memset(big, '#', sizeof(big));
    memcpy(big, "*main\n", 6);
    check("install: over 64 KB -> refused", tai_install(big, sizeof(big), out, sizeof(out), &outn) == TAI_TOO_BIG);
  }
  check("install: output too small -> refused", tai_install("*main\n", 6, out, 10, &outn) == TAI_NO_ROOM);

  /* commented lines are not ours */
  inst("install: a commented-out line stays, ours is added",
       "*main\n# ur0:tai/return-to-launcher.suprx\n", TAI_OK,
       "*main\nur0:tai/return-to-launcher.suprx\n# ur0:tai/return-to-launcher.suprx\n");
  inst("install: a different plugin with a similar name is not ours",
       "*main\nur0:tai/not-return-to-launcher.suprx\n", TAI_OK, NULL);

  /* remove */
  rem("remove: not there", "*main\na\n", TAI_NOT_PRESENT, NULL);
  rem("remove: keeps the comment line above it",
      "*main\n# ReturnToLauncher, added 2026-12-09\nur0:tai/return-to-launcher.suprx\nb\n", TAI_OK,
      "*main\n# ReturnToLauncher, added 2026-12-09\nb\n");
  rem("remove: every active copy, in any section",
      "*main\nur0:tai/return-to-launcher.suprx\n*X\nux0:tai/return-to-launcher.suprx\n", TAI_OK, "*main\n*X\n");
  rem("remove: leaves commented copies", "*main\n#ur0:tai/return-to-launcher.suprx\nur0:tai/return-to-launcher.suprx\n",
      TAI_OK, "*main\n#ur0:tai/return-to-launcher.suprx\n");
  rem("remove: CRLF", "*main\r\na\r\nur0:tai/return-to-launcher.suprx\r\nb\r\n", TAI_OK, "*main\r\na\r\nb\r\n");
  rem("remove: last line without newline", "*main\na\nur0:tai/return-to-launcher.suprx", TAI_OK, "*main\na\n");

  /* the after-write check */
  check("same_except_ours: another line changed -> 0",
        !tai_same_except_ours("*main\na\n", 8, "*main\nb\nur0:tai/return-to-launcher.suprx\n", 41));
  check("same_except_ours: only ours added -> 1",
        tai_same_except_ours("*main\na\n", 8, "*main\na\nur0:tai/return-to-launcher.suprx\n", 41));
  check("same_except_ours: a line lost -> 0", !tai_same_except_ours("*main\na\nb\n", 10, "*main\na\n", 8));

  int a, m;
  const char *two = "*main\nur0:tai/return-to-launcher.suprx\n*X\nur0:tai/return-to-launcher.suprx\n";
  tai_count(two, strlen(two), &a, &m);
  check("count: 2 active, 1 under *main", a == 2 && m == 1);

  { /* the hide-livearea kernel plugin, under *KERNEL */
    const char *k = "*KERNEL\nur0:tai/a.skprx\n# note\n*main\nur0:tai/return-to-launcher.suprx\n";
    char ko[512], kb[512];
    size_t kn, kbn;
    int ka, ks;
    check("kernel: installed under *KERNEL, after its last plugin line",
          tai_install_p(&TAI_KPLUGIN, k, strlen(k), ko, sizeof(ko) - 1, &kn) == TAI_OK &&
          (ko[kn] = 0, strcmp(ko, "*KERNEL\nur0:tai/a.skprx\nur0:tai/return-to-launcher-hide-livearea.skprx\n"
                                 "# note\n*main\nur0:tai/return-to-launcher.suprx\n") == 0));
    tai_count_p(&TAI_KPLUGIN, ko, kn, &ka, &ks);
    check("kernel: counted once, in *KERNEL", ka == 1 && ks == 1);
    tai_count(ko, kn, &ka, &ks);
    check("kernel: not counted as the *main plugin", ka == 1 && ks == 1);
    check("kernel: only our lines differ", tai_same_except_ours(k, strlen(k), ko, kn));
    check("kernel: second install -> already", tai_install_p(&TAI_KPLUGIN, ko, kn, kb, sizeof(kb), &kbn) == TAI_ALREADY);
    check("kernel: remove takes only its line",
          tai_remove_p(&TAI_KPLUGIN, ko, kn, kb, sizeof(kb), &kbn) == TAI_OK && kbn == strlen(k) && !memcmp(kb, k, kbn));
    check("kernel: remove the *main plugin leaves the kernel line",
          tai_remove(ko, kn, kb, sizeof(kb) - 1, &kbn) == TAI_OK &&
          (kb[kbn] = 0, strstr(kb, "hide-livearea.skprx") && !strstr(kb, "return-to-launcher.suprx")));
    check("kernel: no *KERNEL -> refused", tai_install_p(&TAI_KPLUGIN, "*main\n", 6, kb, sizeof(kb), &kbn) == TAI_NO_KERNEL);
    check("kernel: two *KERNEL -> refused",
          tai_install_p(&TAI_KPLUGIN, "*KERNEL\n*KERNEL\n", 16, kb, sizeof(kb), &kbn) == TAI_TWO_KERNEL);
    const char *wrong = "*KERNEL\n*main\nur0:tai/return-to-launcher-hide-livearea.skprx\n";
    check("kernel: its line under *main -> refused (elsewhere)",
          tai_install_p(&TAI_KPLUGIN, wrong, strlen(wrong), kb, sizeof(kb), &kbn) == TAI_ELSEWHERE);
    const char *hand = "*KERNEL\nux0:plugins/Return-To-Launcher-Hide-LiveArea.skprx\n";
    char path[128];
    check("kernel: a hand-added line on ux0 is found",
          tai_our_path_p(&TAI_KPLUGIN, hand, strlen(hand), path, sizeof(path)) &&
          !strcmp(path, "ux0:plugins/Return-To-Launcher-Hide-LiveArea.skprx"));
    check("kernel: a commented line is not ours",
          tai_remove_p(&TAI_KPLUGIN, "*KERNEL\n#ur0:tai/return-to-launcher-hide-livearea.skprx\n", 55, kb, sizeof(kb),
                       &kbn) == TAI_NOT_PRESENT);
  }
  check("NoLockScreen found", tai_has_nolockscreen("*main\nur0:tai/nolockscreen.suprx\n", 33) == 1);
  check("NoLockScreen commented out -> not found", tai_has_nolockscreen("*main\n#ur0:tai/nolockscreen.suprx\n", 34) == 0);
  check("NoLockScreen: other name ending -> not found", tai_has_nolockscreen("*main\nur0:tai/xnolockscreen.suprx\n", 34) == 0);
  check("NoLockScreen: no config lines -> not found", tai_has_nolockscreen("*main\n", 6) == 0);
  check("other autoboot: AutoBoot found", tai_other_autoboot("*main\nur0:tai/AutoBoot.suprx\n", 28) != NULL);
  check("other autoboot: commented out -> none", tai_other_autoboot("*main\n# ur0:tai/autoboot.suprx\n", 30) == NULL);
  check("other autoboot: vita-auto-launcher's file name",
        tai_other_autoboot("*main\nur0:tai/VitaAutoLauncher.suprx\n", 37) != NULL);
  check("other autoboot: ours is not one", tai_other_autoboot("*main\nur0:tai/return-to-launcher.suprx\n", 39) == NULL);

  char path[64];
  check("our path: the app's line", tai_our_path("*main\nur0:tai/return-to-launcher.suprx\n", 39, path, sizeof(path)) &&
                                         strcmp(path, "ur0:tai/return-to-launcher.suprx") == 0);
  const char *hand = "*KERNEL\nux0:tai/return-to-launcher.suprx\n*main\n#ur0:tai/return-to-launcher.suprx\n"
                     "  ux0:tai/Return-To-Launcher.suprx  \r\n";
  check("our path: added by hand on ux0, trimmed, case kept",
        tai_our_path(hand, strlen(hand), path, sizeof(path)) && strcmp(path, "ux0:tai/Return-To-Launcher.suprx") == 0);
  check("our path: only outside *main -> none", !tai_our_path("*ALL\nur0:tai/return-to-launcher.suprx\n", 38, path, sizeof(path)));
  check("our path: too long for the buffer -> none",
        !tai_our_path("*main\nur0:tai/return-to-launcher.suprx\n", 39, path, 10));

  /* a sample laid out like a real Vita's config (comments and commented-out
   * plugins inside *main, notes about the next section before it) */
  FILE *f = fopen("sample_tai_config.txt", "rb");
  if (f) {
    static char real[TAI_MAX_SIZE];
    size_t n = fread(real, 1, sizeof(real), f);
    fclose(f);
    check("sample config: already installed", tai_install(real, n, out, sizeof(out), &outn) == TAI_ALREADY);
    check("sample config: remove ok", tai_remove(real, n, out, sizeof(out), &outn) == TAI_OK);
    static char back[TAI_MAX_SIZE + 64];
    size_t bn;
    check("sample config: install after remove ok", tai_install(out, outn, back, sizeof(back), &bn) == TAI_OK);
    check("sample config: only our line differs (remove)", tai_same_except_ours(real, n, out, outn));
    check("sample config: only our line differs (reinstall)", tai_same_except_ours(real, n, back, bn));
    {
      static char kk[70000];
      size_t kn2;
      check("sample config: kernel plugin installs", tai_install_p(&TAI_KPLUGIN, back, bn, kk, sizeof(kk), &kn2) == TAI_OK);
      check("sample config: only our lines differ (both)", tai_same_except_ours(real, n, kk, kn2));
    }
    int c1, c2;
    tai_count(back, bn, &c1, &c2);
    check("sample config: reinstalled under *main once", c1 == 1 && c2 == 1);
    const char *after = strstr(back, "ur0:tai/shellbat.suprx\nur0:tai/return-to-launcher.suprx\n");
    check("sample config: reinstalled right after shellbat.suprx, the last plugin line of *main", after != NULL);
  } else {
    check("sample config present (sample_tai_config.txt, run from companion/test)", 0);
  }
}

static void version_tests(void) {
  check("version: same", ver_cmp("1.0.0", "1.0.0") == 0);
  check("version: patch newer", ver_cmp("1.0.1", "1.0.0") > 0);
  check("version: minor beats patch", ver_cmp("1.1.0", "1.0.9") > 0);
  check("version: numbers, not text (1.10.0 > 1.9.0)", ver_cmp("1.10.0", "1.9.0") > 0);
  check("version: major", ver_cmp("2.0.0", "1.9.9") > 0 && ver_cmp("1.9.9", "2.0.0") < 0);
  check("version: missing parts are 0", ver_cmp("1.0", "1.0.0") == 0);
  check("version: pre-release 1.3.3 counts as newer than 1.0.0", ver_cmp("1.3.3", "1.0.0") > 0);
}

static char wbuf[8192];

static void settings_tests(void) {
  Settings s;
  settings_parse(NULL, 0, &s);
  check("defaults: enabled, no launchers, no autoboot, UP, cancels, 1000",
        s.enabled == 1 && s.nlaunchers == 0 && !s.autoboot[0] && s.skip == 0 && s.input_cancels == 1 &&
            s.return_delay_ms == 1000);

  settings_parse(DEFAULT_CONFIG, strlen(DEFAULT_CONFIG), &s);
  check("default config parses to the defaults", s.enabled == 1 && s.nlaunchers == 0 && s.return_delay_ms == 1000);
  size_t n = settings_write(DEFAULT_CONFIG, strlen(DEFAULT_CONFIG), &s, wbuf, sizeof(wbuf));
  check("default config: hide_livearea on", s.hide_livearea == 1);
  {
    Settings h;
    settings_parse("hide_livearea=0\n", 16, &h);
    check("parse: hide_livearea=0 -> off", h.hide_livearea == 0);
    settings_parse("enabled=1\n", 10, &h);
    check("parse: no hide_livearea line (1.0 config) -> on", h.hide_livearea == 1);
    char hb[512];
    size_t hn = settings_write("hide_livearea=1\n", 16, &h, hb, sizeof(hb) - 1);
    hb[hn] = 0;
    h.hide_livearea = 0;
    hn = settings_write("x=1\nhide_livearea=1\n", 20, &h, hb, sizeof(hb) - 1);
    hb[hn] = 0;
    check("write: hide_livearea=0 replaces its own line", strstr(hb, "x=1\nhide_livearea=0\n") == hb);
  }
  {
    Settings h;
    settings_parse(DEFAULT_CONFIG, strlen(DEFAULT_CONFIG), &h);
    check("default config: lockscreen system", h.lockscreen == 0);
    settings_parse("lockscreen=boot\n", 16, &h);
    check("parse: lockscreen=boot", h.lockscreen == 1);
    settings_parse("lockscreen=Never\n", 17, &h);
    check("parse: lockscreen=Never (any case)", h.lockscreen == 2);
    settings_parse("lockscreen=off\n", 15, &h);
    check("parse: lockscreen=off (unknown) -> system", h.lockscreen == 0);
    settings_parse("enabled=1\n", 10, &h);
    check("parse: no lockscreen line (1.1 config) -> system", h.lockscreen == 0);
    char hb[512];
    h.lockscreen = 2;
    size_t hn = settings_write("x=1\n", 4, &h, hb, sizeof(hb) - 1);
    hb[hn] = 0;
    check("write: lockscreen added to a 1.1 config", strstr(hb, "\nlockscreen=never\n") != NULL);
    h.lockscreen = 1;
    hn = settings_write("lockscreen=never\ny=2\n", 22, &h, hb, sizeof(hb) - 1);
    hb[hn] = 0;
    check("write: lockscreen replaces its own line", strstr(hb, "lockscreen=boot\ny=2\n") == hb);
  }
  check("writing unchanged defaults gives the same text", n == strlen(DEFAULT_CONFIG) && memcmp(wbuf, DEFAULT_CONFIG, n) == 0);

  const char *user =
      "# my notes\nenabled=1\nlaunchers=RFCLAUDE1,RETROFLOW # mine\nlaunchers = HXLC00001\nautoboot=RETROFLOW\n"
      "skip_button=select\nskip_lookback_ms=4000\nreturn_delay_ms=700\nunknown=5\n";
  settings_parse(user, strlen(user), &s);
  check("parse: repeated launchers lines add up (3)", s.nlaunchers == 3 && settings_has_launcher(&s, "HXLC00001"));
  check("parse: autoboot, select, 700", !strcmp(s.autoboot, "RETROFLOW") && !strcmp(skip_names[s.skip], "SELECT") &&
                                            s.return_delay_ms == 700);
  settings_toggle_launcher(&s, "RETROFLOW");
  settings_toggle_launcher(&s, "VITASHELL");
  s.input_cancels = 0;
  n = settings_write(user, strlen(user), &s, wbuf, sizeof(wbuf));
  wbuf[n] = 0;
  const char *want =
      "# my notes\nenabled=1\nlaunchers=RFCLAUDE1,HXLC00001,VITASHELL\nautoboot=RETROFLOW\n"
      "skip_button=SELECT\nskip_lookback_ms=4000\nreturn_delay_ms=700\nunknown=5\ninput_cancels=0\nhide_livearea=1\nlockscreen=system\nps_menu=1\nps_menu_theme=\nlauncher_themes=1\n";
  check("write: own lines changed, others kept, second launchers line merged, missing key added",
        strcmp(wbuf, want) == 0);
  if (strcmp(wbuf, want))
    printf("%s---\n", wbuf);
  Settings back;
  settings_parse(wbuf, n, &back);
  check("write then parse gives the same settings", memcmp(&back, &s, sizeof(s)) == 0);

  const char *bad = "launchers=retroflow,TOOLONG123,ABC,RFCLAUDE1\nautoboot=bad\nreturn_delay_ms=99999\n";
  settings_parse(bad, strlen(bad), &s);
  check("parse: invalid IDs dropped, delay capped at 30000",
        s.nlaunchers == 1 && !s.autoboot[0] && s.return_delay_ms == 30000);
  settings_parse(NULL, 0, &s);
  check("ps_menu: on by default", s.ps_menu == 1);
  settings_parse("ps_menu=0\n", 10, &s);
  check("ps_menu=0 parsed", s.ps_menu == 0);
  settings_parse("ps_menu=2\n", 10, &s);
  check("ps_menu=2 (minimal, 1.2.0) parsed", s.ps_menu == 2);
  {
    char ob[256];
    size_t on = settings_write("ps_menu=1\n", 10, &s, ob, sizeof(ob));
    Settings s2;
    settings_parse(ob, on, &s2);
    check("ps_menu=2 written back as 2", s2.ps_menu == 2 && strstr(ob, "ps_menu=2") != NULL);
  }
  settings_parse("ps_menu=7\n", 10, &s);
  check("ps_menu=7 (unknown) -> on, as the plugin", s.ps_menu == 1);
  /* 1.3.0: themes */
  {
    const char *c = "ps_menu_theme = My theme_2.0 # mine\n";
    settings_parse(c, strlen(c), &s);
    check("ps_menu_theme parsed", !strcmp(s.ps_menu_theme, "My theme_2.0"));
    char ob[4096];
    size_t on = settings_write(c, strlen(c), &s, ob, sizeof(ob) - 1);
    ob[on] = 0;
    check("ps_menu_theme written back", strstr(ob, "ps_menu_theme=My theme_2.0\n") == ob);
    settings_parse("ps_menu_theme=../../app\n", 24, &s);
    check("ps_menu_theme with a path -> none, as the plugin", !s.ps_menu_theme[0]);
    settings_parse("ps_menu_theme=0123456789012345678901234567890123\n", 49, &s);
    check("ps_menu_theme too long -> none, as the plugin", !s.ps_menu_theme[0]);

    static const char names[3][32] = {"Blue", "RETROFLOW", "Tiles"};
    int bad = 0, m;
    char th[32];
    for (int i = 0; i < PM_THEMES + 3; i++) { /* every choice, saved and read again, is the same choice */
      pm_set(i, names, &m, th);
      bad += pm_choice(m, th, names, 3) != i;
    }
    check("PS menu choices: each reads back as itself", bad == 0);
    pm_set(PM_FULL, names, &m, th);
    check("  Full: ps_menu=1, no theme", m == 1 && !th[0]);
    pm_set(PM_THEMES + 2, names, &m, th);
    check("  a theme: ps_menu=1 and its folder", m == 1 && !strcmp(th, "Tiles"));
    check("  Full by name, as the plugin", pm_choice(2, "full", names, 3) == PM_FULL);
    check("  a theme that isn't there", pm_choice(1, "Gone", names, 3) == -1);
    check("  a theme in other capitals", pm_choice(1, "bLUE", names, 3) == PM_THEMES);

    settings_parse(NULL, 0, &s);
    check("launcher_themes: on by default", s.launcher_themes == 1);
    settings_parse("launcher_themes=0\n", 18, &s);
    on = settings_write("a=1\n", 4, &s, ob, sizeof(ob) - 1);
    ob[on] = 0;
    check("launcher_themes=0 parsed and written", s.launcher_themes == 0 && strstr(ob, "launcher_themes=0\n"));

    char nm[48];
    int v;
    const char *ini = "format=1\nversion=12\nname=Ünser Thema\n";
    theme_info(ini, strlen(ini), nm, sizeof(nm), &v);
    check("theme.ini: name and version", !strcmp(nm, "Ünser Thema") && v == 12);
    theme_info("", 0, nm, sizeof(nm), &v);
    check("theme.ini without them: no name, version 0", !nm[0] && v == 0);

    check("eight example themes", theme_bundled_count() == 8);
    for (int i = 0; i < theme_bundled_count(); i++) { /* make_shipped.py was run */
      unsigned crc = 0;
      v = -1;
      for (int k = 0; k < THEME_FILES; k++) {
        static char fb[THEME_FILE_MAX];
        char p[200];
        snprintf(p, sizeof(p), "../../themes/%s/%s", theme_bundled(i), theme_files[k]);
        FILE *f = fopen(p, "rb");
        if (!f)
          continue;
        size_t fn = fread(fb, 1, sizeof(fb), f);
        fclose(f);
        crc = theme_crc(crc, fb, fn);
        if (!k)
          theme_info(fb, fn, nm, sizeof(nm), &v);
      }
      check(theme_bundled(i), theme_is_newest(theme_bundled(i), v, crc) && !theme_outdated(theme_bundled(i), crc) &&
                                  theme_is_bundled(theme_bundled(i)) && !strcmp(nm, theme_bundled(i)));
    }
    static const ThemeShipped old[] = {{"Aa", 1, 10}, {"Aa", 2, 11}, {"Aa", 3, 12}, {"Bb", 1, 20}};
    check("an example theme in an older version is updated",
          theme_outdated_in(old, 4, "aa", 10) && theme_outdated_in(old, 4, "Aa", 11));
    check("  the newest, an edited one or another's is not",
          !theme_outdated_in(old, 4, "Aa", 12) && !theme_outdated_in(old, 4, "Bb", 20) &&
              !theme_outdated_in(old, 4, "Aa", 99) && !theme_outdated_in(old, 4, "Bb", 10));
  }
  settings_parse("skip_button=BANANA\n", 19, &s);
  check("parse: unknown skip button -> UP (as the plugin)", s.skip == 0);

  memset(&s, 0, sizeof(s));
  s.enabled = 1;
  s.input_cancels = 1;
  s.return_delay_ms = 1000;
  for (int i = 0; i < MAX_LAUNCHERS + 3; i++) {
    char t[10];
    snprintf(t, sizeof(t), "TEST%05d", i);
    settings_toggle_launcher(&s, t);
  }
  check("toggle: at most 32 launchers", s.nlaunchers == MAX_LAUNCHERS);
  n = settings_write(NULL, 0, &s, wbuf, sizeof(wbuf));
  Settings b2;
  settings_parse(wbuf, n, &b2);
  check("32 launchers: written on one line and read back", b2.nlaunchers == 32);

  const char *crlf = "enabled=1\r\nreturn_delay_ms=1000\r\n";
  settings_parse(crlf, strlen(crlf), &s);
  s.return_delay_ms = 500;
  n = settings_write(crlf, strlen(crlf), &s, wbuf, sizeof(wbuf));
  wbuf[n] = 0;
  check("write: CRLF kept", strstr(wbuf, "return_delay_ms=500\r\n") && strstr(wbuf, "launchers=\r\n"));
  const char *nonl = "enabled=0";
  settings_parse(nonl, strlen(nonl), &s);
  n = settings_write(nonl, strlen(nonl), &s, wbuf, sizeof(wbuf));
  wbuf[n] = 0;
  check("write: no newline at the end -> new keys on their own lines", !strncmp(wbuf, "enabled=0\nlaunchers=\n", 21));
  check("write: too small a buffer -> 0", settings_write(DEFAULT_CONFIG, strlen(DEFAULT_CONFIG), &s, wbuf, 50) == 0);
}

/* builds a param.sfo with the given STITLE and TITLE (NULL = absent) */
static size_t make_sfo(unsigned char *b, const char *stitle, const char *title) {
  const char *keys[2];
  const char *vals[2];
  int c = 0;
  if (stitle) { keys[c] = "STITLE"; vals[c++] = stitle; }
  if (title) { keys[c] = "TITLE"; vals[c++] = title; }
  memset(b, 0, 1024);
  memcpy(b, "\0PSF\1\1\0\0", 8);
  unsigned kt = 20 + c * 16, ko = 0, dl = 0;
  char kbuf[64] = {0};
  for (int i = 0; i < c; i++) { strcpy(kbuf + ko, keys[i]); ko += strlen(keys[i]) + 1; }
  unsigned dt = kt + ((ko + 3) & ~3u);
  memcpy(b + kt, kbuf, ko);
  ko = 0;
  for (int i = 0; i < c; i++) {
    unsigned char *e = b + 20 + i * 16;
    unsigned len = strlen(vals[i]) + 1;
    e[0] = ko & 0xFF; e[1] = ko >> 8; e[2] = 4; e[3] = 2;
    e[4] = len; e[8] = 128; e[12] = dl & 0xFF; e[13] = dl >> 8;
    memcpy(b + dt + dl, vals[i], len);
    ko += strlen(keys[i]) + 1;
    dl += 128;
  }
  b[8] = kt; b[12] = dt & 0xFF; b[13] = dt >> 8; b[16] = c;
  return dt + dl;
}

static void app_tests(void) {
  check("offered: RETROFLOW", app_offered("RETROFLOW", 0));
  check("offered: VITASHELL", app_offered("VITASHELL", 0));
  check("offered: PCSI00001 (PCSI is not a game)", app_offered("PCSI00001", 0));
  check("offered: PSPEMUCFW (Adrenaline itself, has menucolor.bin)", app_offered("PSPEMUCFW", 1));
  check("not offered: Vita game PCSE00053", !app_offered("PCSE00053", 0));
  check("not offered: Vita game PCSB00001", !app_offered("PCSB00001", 0));
  check("not offered: PSP bubble PSPEMU001", !app_offered("PSPEMU001", 0));
  check("not offered: Adrenaline bubble (menucolor.bin)", !app_offered("ULUS10041", 1));
  check("not offered: RETROLNCR, ADRLANCHR, this app",
        !app_offered("RETROLNCR", 0) && !app_offered("ADRLANCHR", 0) && !app_offered(APP_TITLE_ID, 0));
  check("not offered: 8 or 10 characters", !app_offered("ABCDEFGH", 0) && !app_offered("ABCDEFGHIJ", 0));
  check("not offered: lowercase or symbols", !app_offered("retroflow", 0) && !app_offered("RETRO_FLW", 0));

  unsigned char sfo[1024];
  char name[128];
  size_t n = make_sfo(sfo, "Short", "Long Title");
  check("sfo: STITLE first (as RetroFlow)", sfo_name(sfo, n, name, sizeof(name)) && !strcmp(name, "Short"));
  n = make_sfo(sfo, NULL, "Angry Birds\xE2\x84\xA2 Star Wars");
  check("sfo: TITLE when no STITLE; ™ removed", sfo_name(sfo, n, name, sizeof(name)) && !strcmp(name, "Angry Birds Star Wars"));
  n = make_sfo(sfo, "Assassin's Creed\xC2\xAE III\nLiberation", NULL);
  check("sfo: ® and line break cleaned", sfo_name(sfo, n, name, sizeof(name)) && !strcmp(name, "Assassin's Creed III Liberation"));
  n = make_sfo(sfo, "   ", "Fallback");
  check("sfo: blank STITLE -> TITLE", sfo_name(sfo, n, name, sizeof(name)) && !strcmp(name, "Fallback"));
  n = make_sfo(sfo, "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88", NULL);
  check("sfo: Japanese kept whole", sfo_name(sfo, n, name, sizeof(name)) && !strcmp(name, "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88"));
  check("sfo: cut at cap never splits a character",
        sfo_name(sfo, n, name, 6) && !strcmp(name, "\xE3\x83\x86"));
  check("sfo: not a param.sfo -> 0", !sfo_name((const unsigned char *)"hello world, not an sfo", 23, name, sizeof(name)));
  n = make_sfo(sfo, "X", NULL);
  sfo[16] = 0xFF;
  check("sfo: broken entry count -> 0, no crash", !sfo_name(sfo, n, name, sizeof(name)));

  App apps[4] = {{"VITASHELL", "VitaShell", 1}, {"RETROFLOW", "RetroFlow", 1}, {"AAAAA0001", "retroArch", 1},
                 {"HXLC00001", "RetroFlow", 1}};
  qsort(apps, 4, sizeof(App), app_compare);
  check("sort: by name ignoring case, then title ID",
        !strcmp(apps[0].tid, "AAAAA0001") && !strcmp(apps[1].tid, "HXLC00001") && !strcmp(apps[2].tid, "RETROFLOW") &&
            !strcmp(apps[3].tid, "VITASHELL"));
}

static void sort_tests(void) {
  App apps[6] = {{"RPKG10031", "\xE2\x98\x85RealPackage Installer", 1}, {"TENS01080", "1080 Snowboarding", 1},
                 {"VITASHELL", "VitaShell", 1}, {"RETROFLOW", "RetroFlow", 1}, {"AAAAA0002", "[Beta] Alpha", 1},
                 {"JPN000001", "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88", 1}};
  qsort(apps, 6, sizeof(App), app_compare);
  check("sort: digits first, leading [ and \xE2\x98\x85 skipped, Japanese last",
        !strcmp(apps[0].tid, "TENS01080") && !strcmp(apps[1].tid, "AAAAA0002") && !strcmp(apps[2].tid, "RPKG10031") &&
            !strcmp(apps[3].tid, "RETROFLOW") && !strcmp(apps[4].tid, "VITASHELL") && !strcmp(apps[5].tid, "JPN000001"));
  for (int i = 0; i < 6; i++)
    printf("      %s  %s\n", apps[i].tid, apps[i].name);
}

/* the printf conversions in s, in order ("ssd"); 0 if one is not %s/%d/%u */
static int conversions(const char *s, char *out, size_t n) {
  size_t k = 0;
  for (; *s; s++) {
    if (*s != '%')
      continue;
    s++;
    if (*s == '%')
      continue;
    while (*s && strchr("-+ #0123456789.", *s))
      s++;
    if (*s != 's' && *s != 'd' && *s != 'u')
      return 0;
    if (k + 1 < n)
      out[k++] = *s;
  }
  out[k] = 0;
  return 1;
}

/* well-formed UTF-8, no control characters but \n */
static int good_utf8(const char *s) {
  const unsigned char *p = (const unsigned char *)s;
  while (*p) {
    int n = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
    if (n < 0 || (*p < 0x20 && *p != '\n'))
      return 0;
    p++;
    for (int i = 0; i < n; i++, p++)
      if ((*p & 0xC0) != 0x80)
        return 0;
  }
  return 1;
}

static void lang_tests(void) {
  static const char *const names[LANG_COUNT] = {"ja", "en-US", "fr", "es", "de", "it", "nl", "pt", "ru", "ko",
                                                "zh-Hant", "zh-Hans", "fi", "sv", "da", "no", "pl", "pt-BR",
                                                "en-GB", "tr"};
  for (int id = 0; id < S_COUNT; id++) {
    char c[16];
    const char *en = lang_text(1, id);
    if (!en || !conversions(en, c, sizeof(c)) || !good_utf8(en)) {
      char m[64];
      snprintf(m, sizeof(m), "lang: English text %d is set and well-formed", id);
      check(m, 0);
    }
  }
  for (int l = 0; l < LANG_COUNT; l++) {
    int missing = 0, bad = 0, first = -1;
    for (int id = 0; id < S_COUNT; id++) {
      const char *t = lang_text(l, id), *en = lang_text(1, id);
      char a[16], b[16];
      if (!t) {
        missing++;
        first = first < 0 ? id : first;
        continue;
      }
      if (!en || !conversions(en, a, sizeof(a)) || !conversions(t, b, sizeof(b)) || strcmp(a, b) || !good_utf8(t)) {
        bad++;
        first = first < 0 ? id : first;
      }
    }
    char m[160];
    snprintf(m, sizeof(m), "lang %s: all %d texts, same %%s/%%d/%%u order as English (missing %d, bad %d, first %d)",
             names[l], S_COUNT, missing, bad, first);
    check(m, !missing && !bad);
  }
  /* tr() falls back, and a bad language number means English */
  lang_set(99);
  check("lang: an unknown language number gives English", lang_get() == 1 && !strcmp(tr(S_YES), "Yes"));
  lang_set(4);
  check("lang: German is used when set", !strcmp(tr(S_YES), "Ja"));
  check("lang: an unknown text id gives an empty text", !strcmp(tr(S_COUNT), "") && !strcmp(tr(-1), ""));
  lang_set(1);
  /* the app's tai errors say the same as taicfg.c's English */
  static const int codes[] = {TAI_ALREADY, TAI_NOT_PRESENT, TAI_NO_MAIN, TAI_TWO_MAIN, TAI_ELSEWHERE, TAI_NOT_TEXT,
                              TAI_TOO_BIG, TAI_NO_ROOM, TAI_NO_KERNEL, TAI_TWO_KERNEL};
  int same = 1;
  for (int i = 0; i < (int)(sizeof(codes) / sizeof(codes[0])); i++)
    same = same && !strcmp(tai_error_text(codes[i]), tr(S_TAI_ALREADY + i));
  check("lang: the English tai errors match taicfg.c", same);
}

int main(void) {
  lang_tests();
  sort_tests();
  tai_tests();
  settings_tests();
  app_tests();
  version_tests();
  printf("%s: %d of %d failed\n", fails ? "FAILED" : "ALL PASSED", fails, total);
  return fails != 0;
}
