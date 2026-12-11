/* Probe build only (make FONT_PROBE=1), included by main.c: can this plugin
 * draw with the Vita's own fonts from inside SceShell? Runs once, about 40 s
 * after start, from the worker thread. Read-only for the system: it only
 * writes its findings to ux0:data/ReturnToLauncher/ (fontprobe.txt and
 * fontprobe.pgm, a greyscale picture of what it drew).
 *
 * Every font function is looked up by taiGetModuleExportFunc and called
 * only if found (a never-linked import, called, crashes the Vita). */
#include <psp2/kernel/sysmem.h>
#include <psp2/pvf.h>

#define FP_TXT "ux0:data/ReturnToLauncher/fontprobe.txt"
#define FP_PGM "ux0:data/ReturnToLauncher/fontprobe.pgm"
#define FP_W 1024
#define FP_H 448
#define FP_HEAP (512 * 1024)
#define PVF_LIB 0x68D59260

static char fp_log[8192];
static int fp_len;
static void fp_line(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  if (fp_len < (int)sizeof(fp_log) - 200) {
    fp_len += sceClibVsnprintf(fp_log + fp_len, sizeof(fp_log) - fp_len, fmt, ap);
    fp_log[fp_len++] = '\n';
  }
  va_end(ap);
}

static char *fp_heap;
static unsigned fp_used;
static ScePvfPointer fp_alloc(ScePvfPointer u, ScePvfU32 n) {
  (void)u;
  n = (n + 15) & ~15u;
  if (fp_used + n > FP_HEAP)
    return NULL;
  void *p = fp_heap + fp_used;
  fp_used += n;
  return p;
}
static ScePvfPointer fp_realloc(ScePvfPointer u, ScePvfPointer old, ScePvfU32 n) {
  void *p = fp_alloc(u, n);
  if (p && old) { /* bump heap: the old size is unknown; copy what can exist */
    unsigned room = (unsigned)((char *)p - (char *)old);
    sceClibMemcpy(p, old, n < room ? n : room);
  }
  return p;
}
static void fp_free(ScePvfPointer u, ScePvfPointer p) {
  (void)u;
  (void)p;
}

typedef ScePvfLibId (*NewLib_t)(ScePvfInitRec *, ScePvfError *);
typedef ScePvfError (*DoneLib_t)(ScePvfLibId);
typedef ScePvfError (*SetF2_t)(ScePvfLibId, ScePvfFloat32, ScePvfFloat32);
typedef ScePvfError (*SetEM_t)(ScePvfLibId, ScePvfFloat32);
typedef ScePvfInt (*NumFonts_t)(ScePvfLibId, ScePvfError *);
typedef ScePvfError (*FontList_t)(ScePvfLibId, ScePvfFontStyleInfo *, ScePvfInt);
typedef ScePvfFontId (*OpenDef_t)(ScePvfLibId, ScePvfError *);
typedef ScePvfFontId (*Open_t)(ScePvfLibId, ScePvfFontIndex, ScePvfU32, ScePvfError *);
typedef ScePvfError (*Close_t)(ScePvfFontId);
typedef ScePvfError (*CharSize_t)(ScePvfFontId, ScePvfFloat32, ScePvfFloat32);
typedef ScePvfBool (*IsElem_t)(ScePvfFontId, ScePvfCharCode);
typedef ScePvfError (*CharInfo_t)(ScePvfFontId, ScePvfCharCode, ScePvfCharInfo *);
typedef ScePvfError (*Glyph_t)(ScePvfFontId, ScePvfCharCode, ScePvfUserImageBufferRec *);
typedef int (*SysmodInt_t)(int);

static struct {
  NewLib_t newlib;
  DoneLib_t donelib;
  SetEM_t setem;
  SetF2_t setres;
  NumFonts_t numfonts;
  FontList_t fontlist;
  OpenDef_t open_latin, open_jpn;
  Open_t open;
  Close_t close;
  CharSize_t charsize;
  IsElem_t iselem;
  CharInfo_t charinfo;
  Glyph_t glyph;
} pvf;

static int fp_find(uint32_t nid, void *out) {
  uintptr_t a = 0;
  int r = taiGetModuleExportFunc("SceLibPvf", PVF_LIB, nid, &a);
  if (r < 0 || !a)
    return 0;
  *(uintptr_t *)out = a;
  return 1;
}

static int fp_lookup(void) {
  int n = 0;
  n += fp_find(0x72E58672, &pvf.newlib);
  n += fp_find(0xE17717EC, &pvf.donelib);
  n += fp_find(0xDFB677C5, &pvf.setem);
  n += fp_find(0xC4444FB3, &pvf.setres);
  n += fp_find(0xF6C4A855, &pvf.numfonts);
  n += fp_find(0x66F2D767, &pvf.fontlist);
  n += fp_find(0x9CBC1A46, &pvf.open_latin);
  n += fp_find(0xFEEE373A, &pvf.open_jpn);
  n += fp_find(0xE35434BB, &pvf.open);
  n += fp_find(0xD282C23C, &pvf.close);
  n += fp_find(0xF17ADE4D, &pvf.charsize);
  n += fp_find(0x9F018F25, &pvf.iselem);
  n += fp_find(0xA88EEDB0, &pvf.charinfo);
  n += fp_find(0x37DA496A, &pvf.glyph);
  return n;
}

static unsigned char *fp_img;

/* Draws one character with its pen at (x, baseline y); returns the advance. */
static int fp_char(ScePvfFontId f, unsigned cp, int x, int y) {
  ScePvfCharInfo ci;
  sceClibMemset(&ci, 0, sizeof(ci));
  if (pvf.charinfo(f, (ScePvfCharCode)cp, &ci) < 0)
    return 0;
  ScePvfUserImageBufferRec b;
  sceClibMemset(&b, 0, sizeof(b));
  b.pixelFormat = SCE_PVF_USERIMAGE_DIRECT8;
  b.xPos64 = x << 6;
  b.yPos64 = y << 6;
  b.rect.width = FP_W;
  b.rect.height = FP_H;
  b.bytesPerLine = FP_W;
  b.buffer = fp_img;
  pvf.glyph(f, (ScePvfCharCode)cp, &b);
  return (int)(ci.glyphMetrics.horizontalAdvance64 >> 6);
}

/* UTF-8, BMP only */
static int fp_text(ScePvfFontId f, const char *s, int x, int y) {
  const unsigned char *p = (const unsigned char *)s;
  int missing = 0;
  while (*p) {
    unsigned cp = *p++;
    if (cp >= 0xE0 && p[0] && p[1]) {
      cp = ((cp & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F);
      p += 2;
    } else if (cp >= 0xC0 && p[0]) {
      cp = ((cp & 0x1F) << 6) | (p[0] & 0x3F);
      p += 1;
    }
    if (!pvf.iselem(f, (ScePvfCharCode)cp))
      missing++;
    x += fp_char(f, cp, x, y);
  }
  return missing;
}

/* Scan the private-use area and a few symbol blocks; draw what exists in
 * 32 px cells from (0, y0), 32 a row. Returns the rows used. */
static int fp_scan(ScePvfFontId f, const char *name, int y0) {
  static const unsigned ranges[][2] = {{0xE000, 0xF8FF}, {0x2190, 0x21FF}, {0x25A0, 0x25FF}, {0x2460, 0x24FF}};
  int cells = 0;
  char list[600];
  int ll = 0;
  list[0] = 0;
  for (unsigned r = 0; r < sizeof(ranges) / sizeof(ranges[0]); r++) {
    unsigned run0 = 0, last = 0;
    for (unsigned cp = ranges[r][0]; cp <= ranges[r][1]; cp++) {
      if (!pvf.iselem(f, (ScePvfCharCode)cp))
        continue;
      if (cells < 32 * 8 && y0 + (cells / 32 + 1) * 32 <= FP_H)
        fp_char(f, cp, (cells % 32) * 32 + 4, y0 + (cells / 32) * 32 + 24);
      cells++;
      if (run0 && cp == last + 1) {
        last = cp;
        continue;
      }
      if (run0 && ll < (int)sizeof(list) - 24)
        ll += sceClibSnprintf(list + ll, sizeof(list) - ll, " %04X-%04X", run0, last);
      run0 = last = cp;
    }
    if (run0 && ll < (int)sizeof(list) - 24)
      ll += sceClibSnprintf(list + ll, sizeof(list) - ll, " %04X-%04X", run0, last);
  }
  fp_line("%s: %d symbols (private use, arrows, shapes, enclosed):%s", name, cells, list);
  int rows = (cells < 256 ? cells : 256) / 32 + 1;
  return rows;
}

static void font_probe(void) {
  fp_len = 0;
  int n = fp_lookup();
  fp_line("font probe: %d of 14 ScePvf functions found already", n);
  if (n < 14) {
    uintptr_t isl = 0, ld = 0;
    taiGetModuleExportFunc("SceSysmodule", 0x03FCF19D, 0x53099B7A, &isl);
    taiGetModuleExportFunc("SceSysmodule", 0x03FCF19D, 0x79A0160A, &ld);
    fp_line("sysmodule: IsLoaded %s, LoadModule %s", isl ? "found" : "missing", ld ? "found" : "missing");
    if (isl)
      fp_line("sceSysmoduleIsLoaded(PGF 0x0E) = 0x%08X", (unsigned)((SysmodInt_t)isl)(0x0E));
    if (ld)
      fp_line("sceSysmoduleLoadModule(PGF 0x0E) = 0x%08X", (unsigned)((SysmodInt_t)ld)(0x0E));
    n = fp_lookup();
    fp_line("after loading: %d of 14 found", n);
  }
  SceUID heap_id = -1;
  ScePvfLibId lib = NULL;
  if (n < 14)
    goto out;
  /* SceShell's memory is tight (2.7 MB was refused): try smaller blocks and
   * other kinds, and note which work, for the real menu */
  {
    static const struct { unsigned type, size; const char *name; } tries[] = {
        {SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 0x100000, "USER_RW 1 MB"},
        {SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 0x80000, "USER_RW 512 KB"},
        {SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 0x40000, "USER_RW 256 KB"},
        {SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0x100000, "USER_CDRAM_RW 1 MB"},
        {SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, 0x100000, "USER_MAIN_PHYCONT_NC_RW 1 MB"},
    };
    for (unsigned i = 0; i < sizeof(tries) / sizeof(tries[0]); i++) {
      SceUID id = sceKernelAllocMemBlock("rtl_font_probe", tries[i].type, tries[i].size, NULL);
      fp_line("alloc %s -> 0x%08X", tries[i].name, (unsigned)id);
      if (id >= 0)
        sceKernelFreeMemBlock(id);
    }
  }
  heap_id = sceKernelAllocMemBlock("rtl_font_probe", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, FP_HEAP + FP_W * FP_H, NULL);
  if (heap_id < 0)
    heap_id = sceKernelAllocMemBlock("rtl_font_probe", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0x100000, NULL);
  if (heap_id < 0) {
    fp_line("no memory 0x%08X", (unsigned)heap_id);
    goto out;
  }
  void *base = NULL;
  sceKernelGetMemBlockBase(heap_id, &base);
  fp_img = base;
  fp_heap = (char *)base + FP_W * FP_H;
  fp_used = 0;
  sceClibMemset(fp_img, 0, FP_W * FP_H);

  ScePvfInitRec init;
  sceClibMemset(&init, 0, sizeof(init));
  init.maxNumFonts = 4;
  init.allocFunc = fp_alloc;
  init.reallocFunc = fp_realloc;
  init.freeFunc = fp_free;
  ScePvfError err = 0;
  lib = pvf.newlib(&init, &err);
  fp_line("scePvfNewLib -> %p err 0x%08X", lib, (unsigned)err);
  if (!lib)
    goto out;
  pvf.setem(lib, 72.0f / (10.0f * 25.4f));
  pvf.setres(lib, 72.0f, 72.0f);

  int nf = pvf.numfonts(lib, &err);
  fp_line("system fonts: %d (err 0x%08X)", nf, (unsigned)err);
  if (nf > 0) {
    static ScePvfFontStyleInfo info[24];
    if (nf > 24)
      nf = 24;
    if (pvf.fontlist(lib, info, nf) >= 0)
      for (int i = 0; i < nf; i++)
        fp_line("  %d: %s / %s, file %s, family %d style %d lang %d", i, info[i].fontName, info[i].styleName,
                info[i].fileName, info[i].familyCode, info[i].style, info[i].languageCode);
  }

  ScePvfFontId lat = pvf.open_latin(lib, &err);
  fp_line("default Latin (shared) -> %p err 0x%08X", lat, (unsigned)err);
  ScePvfFontId jpn = pvf.open_jpn(lib, &err);
  fp_line("default Japanese (shared) -> %p err 0x%08X", jpn, (unsigned)err);
  if (!lat && nf > 0) {
    lat = pvf.open(lib, 0, 0, &err);
    fp_line("font 0 by index -> %p err 0x%08X", lat, (unsigned)err);
  }

  int y = 0;
  if (lat) {
    pvf.charsize(lat, 14.0f, 14.0f);
    y += fp_scan(lat, "Latin", y) * 32;
    int m = fp_text(lat, "Assassin's Creed\xC2\xAE III Liberation  Need For Speed\xE2\x84\xA2  \xC3\x89t\xC3\xA9", 8, y + 34);
    fp_line("Latin test line: %d characters missing", m);
    y += 48;
  }
  if (jpn) {
    pvf.charsize(jpn, 14.0f, 14.0f);
    y += fp_scan(jpn, "Japanese", y) * 32;
    int m = fp_text(jpn, "\xE3\x83\x9E\xE3\x82\xAF\xE3\x83\xAD\xE3\x82\xB9\xCE\x94\xE3\x82\xB9\xE3\x82\xAF\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\x96\xE3\x83\xAB", 8, y + 34);
    fp_line("Japanese test line: %d characters missing", m);
    y += 48;
  }
  if (lat)
    pvf.close(lat);
  if (jpn)
    pvf.close(jpn);
  pvf.donelib(lib);
  fp_line("heap used %u bytes", fp_used);

  SceUID fd = sceIoOpen(FP_PGM, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd >= 0) {
    char hdr[32];
    int hl = sceClibSnprintf(hdr, sizeof(hdr), "P5\n%d %d\n255\n", FP_W, FP_H);
    sceIoWrite(fd, hdr, hl);
    sceIoWrite(fd, fp_img, FP_W * FP_H);
    sceIoClose(fd);
  }
out:
  if (heap_id >= 0)
    sceKernelFreeMemBlock(heap_id);
  SceUID tf = sceIoOpen(FP_TXT, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (tf >= 0) {
    sceIoWrite(tf, fp_log, fp_len);
    sceIoClose(tf);
  }
  log_line("font probe done (see fontprobe.txt)");
}
