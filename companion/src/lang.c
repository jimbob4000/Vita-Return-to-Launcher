#include "lang.h"

#include <stddef.h>

/* English, the fallback for every other language */
static const char *const lang_en[S_COUNT] = {
    [S_YES] = "Yes",
    [S_NO] = "No",
    [S_OK] = "OK",
    [S_SELECT] = "Select",
    [S_RESET] = "Reset",
    [S_SAVE_CLOSE] = "Save and close",
    [S_CHANGE] = "Change",
    [S_BACK] = "Back",
    [S_EXIT] = "Exit",
    [S_ON] = "On",
    [S_OFF] = "Off",
    [S_NONE] = "None",
    [S_READING_APPS] = "Reading installed apps...",
    [S_SAVE_FAILED] = "Could not save %s.",
    [S_SAVED_AUTOBOOT] = "Saved.\nAutoboot applies the next time the Vita starts.",
    [S_SAVED] = "Saved.\nThe plugin uses the new settings within 30 seconds.",
    [S_PICK_AUTOBOOT] = "Choose the app to open at startup",
    [S_PICK_LAUNCHERS_N] = "Choose launchers (%d selected)",
    [S_PICK_LAUNCHERS] = "Choose launchers",
    [S_NOT_LISTED_NOTE] = "Vita games and PSP bubbles are not listed",
    [S_NOT_INSTALLED_TAG] = "not installed",
    [S_NO_APPS] = "No apps found in ux0:app.",
    [S_N_OF_N] = "%d of %d",
    [S_MAX_LAUNCHERS] = "Up to 32 launchers can be selected.",
    [S_CLEAR_ALL] = "Clear all %d launchers?",
    [S_CLEAR_ONE] = "Clear the selected launcher?",
    [S_AUTOBOOT_BLOCKED] = "Open at startup won't work while %s is installed.\n\n"
                           "To use it, remove %s's line from %s and restart the Vita.\n"
                           "Or keep %s and set this to None.",
    [S_SETTINGS] = "Settings",
    [S_SET_PLUGIN] = "Plugin",
    [S_SET_SKIP] = "Skip button (hold while closing a game)",
    [S_SET_INPUT] = "Touch or press on LiveArea cancels",
    [S_SET_WAIT] = "Wait before the launcher opens",
    [S_SET_HIDE] = "Hide LiveArea (black screen)",
    [S_SET_PSMENU] = "PS menu in games",
    [S_SET_LOCK] = "Lock screen",
    [S_LOCK_SHOW] = "Show",
    [S_LOCK_SKIP_START] = "Skip at start",
    [S_LOCK_NEVER] = "Never show",
    [S_PSMENU_FULL] = "Full",
    [S_PSMENU_MIN] = "Minimal",
    [S_SET_LTHEMES] = "Use launcher themes",
    [S_HELP_LTHEMES] = "A launcher's own theme is used for its games. Others use your choice above.",
    [S_IDLE_NO_PSMENU] = "The PS menu is off.",
    [S_IDLE_NO_LTHEMES] = "None of your launchers has its own theme.",
    [S_HELP_PLUGIN] = "Off: the plugin does nothing (no returns, no autoboot).",
    [S_HELP_SKIP] = "Hold it while closing a game to stay on LiveArea.",
    [S_HELP_INPUT] = "A touch or button press on LiveArea also keeps you there.",
    [S_HELP_WAIT] = "After you close a game. L / R: 1000 ms steps.",
    [S_HELP_HIDE] = "Black instead of LiveArea while a game starts or closes. PS shows it.",
    [S_HELP_PSMENU] = "PS in a game your launcher started: Resume, Quit or Go to LiveArea.",
    [S_HELP_LOCK] = "Skipping it skips the passcode too. Applies after a restart.",
    [S_SAVED_NOLOCK] = "Saved.\n\nNoLockScreen is installed and skips the lock screen itself.\n"
                       "For this setting to work, remove nolockscreen.suprx's line from the\n"
                       "tai config and restart the Vita.",
    [S_SAVED_LOCK] = "Saved.\nThe lock screen setting applies the next time the Vita starts.",
    [S_IDLE_OFF] = "Does nothing while the plugin is off.",
    [S_IDLE_NO_LAUNCHERS] = "Does nothing until you choose launchers.",
    [S_IDLE_NO_APPS] = "Does nothing until you choose launchers or an app to open at startup.",
    [S_LOG_TITLE] = "Plugin log",
    [S_NO_LOG] = "No log yet: the plugin writes it about 20 s after the Vita starts.",
    [S_SCROLL] = "Up / Down: scroll",
    [S_TAI_READ_FAIL] = "Could not read %s.",
    [S_NOTHING_CHANGED] = "Nothing was changed.",
    [S_BACKUP_FAIL] = "Could not write the backup %s.\nNothing was changed.",
    [S_CHECK_FAIL] = "Writing %s failed its check.",
    [S_PUT_BACK] = "The original file was put back.",
    [S_RESTORE_FROM] = "Restore it from the backup:",
    [S_DONE_ADDED] = "Done: added to %s\nBackup: %s",
    [S_REMOVED_FROM] = "Removed from %s\nBackup: %s",
    [S_INSTALL_Q_K] = "Install the plugin (%s)?\n\n"
                      "Copies return-to-launcher.suprx and its kernel plugin\n"
                      "(black screen, PS menu), return-to-launcher-hide-livearea.skprx,\n"
                      "to ur0:tai, and adds one line for each (under *main and\n"
                      "*KERNEL) in %s. A backup is saved first.\n\n"
                      "Then restart the Vita. If it won't start, hold L while turning it on.",
    [S_INSTALL_Q] = "Install the plugin (%s)?\n\n"
                    "Copies it to %s and adds one line under *main\n"
                    "in %s (a backup is saved first).\n\n"
                    "Then restart the Vita. If it won't start, hold L while turning it on.",
    [S_INSTALLING] = "Installing...",
    [S_UPDATING] = "Updating...",
    [S_REMOVING] = "Removing...",
    [S_COPY_FAIL] = "Could not copy the plugin files.\nThe tai config was not changed.",
    [S_RESTART_TO_START] = "Restart the Vita to start it.",
    [S_RESTART_THEN_CHOOSE] = "Restart the Vita, then choose your launchers.",
    [S_OLDER_VERSION] = "an older version",
    [S_UPD_MISSING] = "The plugin file is missing.\nCopy this app's plugin (%s) to\n%s?",
    [S_UPD_REPLACE_NEWER] = "Replace the installed plugin (%s) with\nthis app's older %s?\n%s",
    [S_UPD_ADD_K] = "Add the kernel plugin (black screen, PS menu)?\n\n"
                    "Copies it to %s\nand adds its line under *KERNEL in %s\n(a backup is saved first).",
    [S_UPD_K] = "Update the kernel plugin (black screen, PS menu)?\n%s",
    [S_UPD_NEWER_AT_START] = "This app has a newer plugin.",
    [S_UPD_PLUGIN] = "Update the plugin from %s to %s?\n%s",
    [S_UPD_ALSO_K] = "Also adds the kernel plugin for the black screen\nand the PS menu (%s)\n"
                     "and its line under *KERNEL in the tai config\n(a backup is saved first).",
    [S_UPD_TAI_SAME] = "The tai config is not changed.",
    [S_UPD_DONE] = "Done. Restart the Vita to use %s.",
    [S_WRITE_FAIL] = "Could not write the plugin files:\n%s",
    [S_REMOVE_Q] = "Remove the plugin?\n\nRemoves its lines from %s\n(a backup is saved first). The plugin files and\n"
                   "your settings stay, so Install puts it back.",
    [S_RESTART_UNLOAD] = "Restart the Vita to unload it.",
    [S_LAUNCHERS] = "Launchers",
    [S_N_SELECTED] = "%d selected",
    [S_OPEN_AT_STARTUP] = "Open at startup",
    [S_NOT_INSTALLED_PAREN] = "%s (not installed)",
    [S_SUM_ON] = "On, wait %u ms",
    [S_SUM_BLACK] = ", black screen",
    [S_SUM_PSMENU] = ", PS menu",
    [S_SUM_LOCK_WAKE] = ", lock screen on wake only",
    [S_SUM_NO_LOCK] = ", no lock screen",
    [S_INSTALL] = "Install plugin",
    [S_COPY_FILE] = "Copy plugin file",
    [S_REPLACE] = "Replace plugin",
    [S_UPDATE_K] = "Update kernel plugin",
    [S_ADD_K] = "Add kernel plugin",
    [S_UPDATE] = "Update plugin",
    [S_REMOVE] = "Remove plugin",
    [S_VIEW_LOG] = "View plugin log",
    [S_RESTART_NOW] = "Restart the Vita now",
    [S_ST_TAI_FAIL] = "Could not read the tai config",
    [S_ST_MISSING] = "The plugin file is missing",
    [S_ST_RESTART] = "Restart the Vita to use %s",
    [S_ST_NEWER] = "Installed and running (%s, newer than this app's)",
    [S_ST_K_UPDATE] = "The kernel plugin needs updating",
    [S_ST_K_MISSING] = "The kernel plugin (black screen, PS menu) is not installed",
    [S_ST_UPDATE] = "Update available: %s  >  %s",
    [S_ST_OLDER] = "older",
    [S_ST_RUNNING] = "Installed and running (%s)",
    [S_ST_INSTALLED_RESTART] = "Installed: restart the Vita to use %s",
    [S_ST_NOT_INSTALLED] = "Not installed",
    [S_W_K_ELSEWHERE] = "The kernel plugin is listed outside *KERNEL in the tai config.",
    [S_W_ELSEWHERE] = "The plugin is also listed outside *main in the tai config.",
    [S_W_ALSO_REOPENS] = "%s also reopens launchers: remove its line from the tai config.",
    [S_W_AUTOBOOT_OFF] = "Open at startup is off while %s is installed.",
    [S_W_RESTART_APPLY] = "Restart the Vita to apply the plugin change.",
    [S_RESTART_Q] = "Restart the Vita now?",
    [S_TAI_ALREADY] = "The plugin is already in the tai config.",
    [S_TAI_NOT_PRESENT] = "The plugin is not in the tai config.",
    [S_TAI_NO_MAIN] = "The tai config has no *main section.",
    [S_TAI_TWO_MAIN] = "The tai config has more than one *main section.",
    [S_TAI_ELSEWHERE] = "A plugin of ours is listed in the wrong section of the tai config.",
    [S_TAI_NOT_TEXT] = "The tai config is not a plain text file.",
    [S_TAI_TOO_BIG] = "The tai config is too big (over 64 KB).",
    [S_TAI_NO_ROOM] = "Out of memory.",
    [S_TAI_NO_KERNEL] = "The tai config has no *KERNEL section.",
    [S_TAI_TWO_KERNEL] = "The tai config has more than one *KERNEL section.",
    [S_TAI_UNKNOWN] = "Unknown error.",
};

#include "lang/ja.h"
#include "lang/fr.h"
#include "lang/es.h"
#include "lang/de.h"
#include "lang/it.h"
#include "lang/nl.h"
#include "lang/pt.h"
#include "lang/ru.h"
#include "lang/ko.h"
#include "lang/zh_tw.h"
#include "lang/zh_cn.h"
#include "lang/fi.h"
#include "lang/sv.h"
#include "lang/da.h"
#include "lang/no.h"
#include "lang/pl.h"
#include "lang/pt_br.h"
#include "lang/tr.h"

/* by the system's language number (/CONFIG/SYSTEM/language) */
static const char *const *const tables[LANG_COUNT] = {
    lang_ja,    /* 0 Japanese */
    lang_en,    /* 1 English (US) */
    lang_fr,    /* 2 French */
    lang_es,    /* 3 Spanish */
    lang_de,    /* 4 German */
    lang_it,    /* 5 Italian */
    lang_nl,    /* 6 Dutch */
    lang_pt,    /* 7 Portuguese */
    lang_ru,    /* 8 Russian */
    lang_ko,    /* 9 Korean */
    lang_zh_tw, /* 10 Chinese (traditional) */
    lang_zh_cn, /* 11 Chinese (simplified) */
    lang_fi,    /* 12 Finnish */
    lang_sv,    /* 13 Swedish */
    lang_da,    /* 14 Danish */
    lang_no,    /* 15 Norwegian */
    lang_pl,    /* 16 Polish */
    lang_pt_br, /* 17 Portuguese (Brazil) */
    lang_en,    /* 18 English (UK) */
    lang_tr,    /* 19 Turkish */
};

static int cur = 1;

void lang_set(int lang) { cur = lang >= 0 && lang < LANG_COUNT ? lang : 1; }
int lang_get(void) { return cur; }

const char *lang_text(int lang, int id) {
  if (lang < 0 || lang >= LANG_COUNT || id < 0 || id >= S_COUNT)
    return NULL;
  return tables[lang][id];
}

const char *tr(int id) {
  if (id < 0 || id >= S_COUNT)
    return "";
  const char *s = tables[cur][id];
  return s ? s : lang_en[id] ? lang_en[id] : "";
}
