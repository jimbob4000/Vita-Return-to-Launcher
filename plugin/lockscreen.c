/* 1.2: lockscreen=system|boot|never (config.txt). Included by main.c.
 *
 * SceShell asks one function whether to show the lock screen at boot, and
 * another when the Vita wakes from sleep; each call is followed by
 * `cmp r0, #1`. Replacing a call with `movs r0, #1; nop` makes SceShell go
 * straight on. The places per SceShell build are from TheFloW's
 * NoLockScreen (VitaTweaks, GPL-3; credited in THIRD_PARTY_NOTICES.md, no
 * code copied): its first patch (v1) is the wake one, the one it added in
 * v2 ("also disable lockscreen at boot") is the boot one.
 *
 * Safety: nothing is written unless SceShell is a build listed here and
 * the bytes at the place are a call (BL/BLX) followed by `cmp r0, #1`
 * (checked on 3.65: 26 f2 c4 ea 01 28 at boot, 25 f2 44 ec 01 28 on
 * wake). Anything else leaves the lock screen as it is. Applied in
 * module_start, before SceShell shows the boot lock screen; a change of
 * the setting needs a restart. Skipping the lock screen also skips the
 * passcode, as with NoLockScreen. */

enum { LS_SYSTEM, LS_BOOT, LS_NEVER };

/* `movs r0, #1` then `nop` (Thumb), as stored */
static const unsigned char ls_patch[4] = {0x01, 0x20, 0x00, 0xBF};

typedef struct {
  unsigned nid;  /* SceShell's module NID */
  unsigned boot; /* offsets in its first segment, 0 = none */
  unsigned wake;
  const char *name;
} LsBuild;

static const LsBuild ls_builds[] = {
    {0x0552F692, 0x2354D2, 0x2361D2, "3.60"},
    {0x6CB01295, 0, 0x229BF0, "3.60 PDEL"},
    {0xEAB89D5C, 0x22D906, 0x22E606, "3.60 PTEL"},
    {0x5549BF1F, 0x23556E, 0x23626E, "3.65"},
    {0x34B4D82E, 0x23556E, 0x23626E, "3.67"},
    {0x12DAC0F3, 0x23556E, 0x23626E, "3.68"},
    {0x0703C828, 0x23556E, 0x23626E, "3.69"},
    {0x2053B5A5, 0x23556E, 0x23626E, "3.70"},
    {0xF476E785, 0x23556E, 0x23626E, "3.71"},
    {0x939FFBE9, 0x23556E, 0x23626E, "3.72"},
    {0x734D476A, 0x23556E, 0x23626E, "3.73"},
    {0xE6A02F2B, 0, 0x229C8C, "3.65 PDEL"},
    {0x587F9CED, 0x22D9A2, 0x22E6A2, "3.65 PTEL"},
};

/* A Thumb BL or BLX, then `cmp r0, #1`. */
static int ls_looks_right(const unsigned char *p) {
  unsigned h1 = p[0] | p[1] << 8, h2 = p[2] | p[3] << 8, h3 = p[4] | p[5] << 8;
  return (h1 & 0xF800) == 0xF000 && (h2 & 0xC000) == 0xC000 && h3 == 0x2801;
}

static const LsBuild *ls_find(unsigned nid) {
  for (unsigned i = 0; i < sizeof(ls_builds) / sizeof(ls_builds[0]); i++)
    if (ls_builds[i].nid == nid)
      return &ls_builds[i];
  return NULL;
}

/* parse lockscreen=: system (or anything unknown), boot, never */
static int ls_parse(const char *v, int vl) {
  if (vl == 4 && sceClibStrncasecmp(v, "boot", 4) == 0)
    return LS_BOOT;
  if (vl == 5 && sceClibStrncasecmp(v, "never", 5) == 0)
    return LS_NEVER;
  return LS_SYSTEM;
}

#ifndef RTL_HOST_TEST
static SceUID ls_inject[2] = {-1, -1};
static char ls_report[96]; /* logged once the log is ready */

static int ls_one(SceUID modid, const unsigned char *text, unsigned size, unsigned off, int k) {
  if (!off)
    return 1; /* this build has none (PDEL at boot): nothing to skip */
  if (off + 6 > size || !ls_looks_right(text + off))
    return 0;
  ls_inject[k] = taiInjectData(modid, 0, off, ls_patch, sizeof(ls_patch));
  return ls_inject[k] >= 0 ? 1 : -1;
}

static void ls_apply(int mode) {
  if (mode == LS_SYSTEM)
    return;
  const char *what = mode == LS_BOOT ? "skipped at boot" : "skipped at boot and on wake";
  tai_module_info_t info;
  sceClibMemset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (taiGetModuleInfo("SceShell", &info) < 0) {
    sceClibSnprintf(ls_report, sizeof(ls_report), "lock screen: SceShell not found, left as is");
    return;
  }
  const LsBuild *b = ls_find(info.module_nid);
  if (!b) {
    sceClibSnprintf(ls_report, sizeof(ls_report), "lock screen: SceShell 0x%08X not known, left as is",
                    info.module_nid);
    return;
  }
  SceKernelModuleInfo mi;
  sceClibMemset(&mi, 0, sizeof(mi));
  mi.size = sizeof(mi);
  if (sceKernelGetModuleInfo(info.modid, &mi) < 0 || !mi.segments[0].vaddr) {
    sceClibSnprintf(ls_report, sizeof(ls_report), "lock screen: SceShell %s unreadable, left as is", b->name);
    return;
  }
  const unsigned char *text = (const unsigned char *)mi.segments[0].vaddr;
  unsigned size = mi.segments[0].memsz;
  int boot = ls_one(info.modid, text, size, b->boot, 0);
  int wake = mode == LS_NEVER ? ls_one(info.modid, text, size, b->wake, 1) : 1;
  if (boot == 1 && wake == 1)
    sceClibSnprintf(ls_report, sizeof(ls_report), "lock screen: %s (SceShell %s)", what, b->name);
  else
    sceClibSnprintf(ls_report, sizeof(ls_report), "lock screen: boot %s, wake %s (SceShell %s)",
                    boot == 1 ? "ok" : boot ? "patch refused" : "code not as expected",
                    mode != LS_NEVER ? "left as is" : wake == 1 ? "ok" : wake ? "patch refused" : "code not as expected",
                    b->name);
}

static void ls_release(void) {
  for (int k = 1; k >= 0; k--)
    if (ls_inject[k] >= 0) {
      taiInjectRelease(ls_inject[k]);
      ls_inject[k] = -1;
    }
}
#endif
