#ifndef RTL_LANG_H
#define RTL_LANG_H

/* The app's texts, in the Vita's language (the system setting, the same 20
 * as the PS menu). A text a language lacks is shown in English. A
 * translation keeps the English text's %s / %d / %u in the same order
 * (checked by the host tests). */
enum {
  S_YES, S_NO, S_OK, S_SELECT, S_RESET, S_SAVE_CLOSE, S_CHANGE, S_BACK, S_EXIT,
  S_ON, S_OFF, S_NONE,
  S_READING_APPS, S_SAVE_FAILED, S_SAVED_AUTOBOOT, S_SAVED,
  /* the app pickers */
  S_PICK_AUTOBOOT, S_PICK_LAUNCHERS_N, S_PICK_LAUNCHERS, S_NOT_LISTED_NOTE, S_NOT_INSTALLED_TAG, S_NO_APPS,
  S_N_OF_N, S_MAX_LAUNCHERS, S_CLEAR_ALL, S_CLEAR_ONE, S_AUTOBOOT_BLOCKED,
  /* settings */
  S_SETTINGS, S_SET_PLUGIN, S_SET_SKIP, S_SET_INPUT, S_SET_WAIT, S_SET_HIDE, S_SET_PSMENU, S_SET_LOCK,
  S_LOCK_SHOW, S_LOCK_SKIP_START, S_LOCK_NEVER,
  S_HELP_PLUGIN, S_HELP_SKIP, S_HELP_INPUT, S_HELP_WAIT, S_HELP_HIDE, S_HELP_PSMENU, S_HELP_LOCK,
  S_SAVED_NOLOCK, S_SAVED_LOCK, S_IDLE_OFF, S_IDLE_NO_LAUNCHERS, S_IDLE_NO_APPS,
  /* the log */
  S_LOG_TITLE, S_NO_LOG, S_SCROLL,
  /* install, update, remove */
  S_TAI_READ_FAIL, S_NOTHING_CHANGED, S_BACKUP_FAIL, S_CHECK_FAIL, S_PUT_BACK, S_RESTORE_FROM, S_DONE_ADDED,
  S_REMOVED_FROM, S_INSTALL_Q_K, S_INSTALL_Q, S_INSTALLING, S_UPDATING, S_REMOVING, S_COPY_FAIL,
  S_RESTART_TO_START, S_RESTART_THEN_CHOOSE, S_OLDER_VERSION, S_UPD_MISSING, S_UPD_REPLACE_NEWER, S_UPD_ADD_K,
  S_UPD_K, S_UPD_NEWER_AT_START, S_UPD_PLUGIN, S_UPD_ALSO_K, S_UPD_TAI_SAME, S_UPD_DONE, S_WRITE_FAIL,
  S_REMOVE_Q, S_RESTART_UNLOAD,
  /* the main screen */
  S_LAUNCHERS, S_N_SELECTED, S_OPEN_AT_STARTUP, S_NOT_INSTALLED_PAREN, S_SUM_ON, S_SUM_BLACK, S_SUM_PSMENU,
  S_SUM_LOCK_WAKE, S_SUM_NO_LOCK, S_INSTALL, S_COPY_FILE, S_REPLACE, S_UPDATE_K, S_ADD_K, S_UPDATE, S_REMOVE,
  S_VIEW_LOG, S_RESTART_NOW,
  S_ST_TAI_FAIL, S_ST_MISSING, S_ST_RESTART, S_ST_NEWER, S_ST_K_UPDATE, S_ST_K_MISSING, S_ST_UPDATE, S_ST_OLDER,
  S_ST_RUNNING, S_ST_INSTALLED_RESTART, S_ST_NOT_INSTALLED,
  S_W_K_ELSEWHERE, S_W_ELSEWHERE, S_W_ALSO_REOPENS, S_W_AUTOBOOT_OFF, S_W_RESTART_APPLY, S_RESTART_Q,
  /* the tai config's errors (taicfg.c keeps its own English for the tests) */
  S_TAI_ALREADY, S_TAI_NOT_PRESENT, S_TAI_NO_MAIN, S_TAI_TWO_MAIN, S_TAI_ELSEWHERE, S_TAI_NOT_TEXT,
  S_TAI_TOO_BIG, S_TAI_NO_ROOM, S_TAI_NO_KERNEL, S_TAI_TWO_KERNEL, S_TAI_UNKNOWN,
  S_COUNT
};

#define LANG_COUNT 20 /* the system's language numbers, 0-19 */

/* the language used: lang (0-19, else English) */
void lang_set(int lang);
int lang_get(void);
/* the text for id in the language set */
const char *tr(int id);
/* for the tests: language lang's own text, or NULL */
const char *lang_text(int lang, int id);

#endif
