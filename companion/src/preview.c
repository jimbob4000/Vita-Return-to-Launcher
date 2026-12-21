/* See preview.h. The plugin's menu_art.c reads and draws the theme as it does
 * for a game; what it hands to the kernel plugin there (rtlMenuLayer) is kept
 * here the same way, and menu_layers.h puts the screen together as the kernel
 * plugin does. Only the paused game's picture is made up. */
#include "preview.h"
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <malloc.h>
#include <png.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../hide-livearea/hide_livearea.h"

static const uint32_t *pv_row(int k, int y);
#define ML_ROW(layer, k, y) ((void)(layer), pv_row((k), (y)))
static int pv_sharp_row(int y, int xa, int xb, uint32_t *o);
#define ML_SHARP_ROW(y, xa, xb, o) pv_sharp_row((y), (xa), (xb), (o))

/* ---- what menu_art.c has in the plugin */
#define ART_IN_APP
static char pv_root[64];
#define THEMES pv_root
static char pv_why[160];
static int pv_circle;

static void log_line(const char *fmt, ...) { /* the last line said is why a theme failed */
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(pv_why, sizeof(pv_why), fmt, ap);
  va_end(ap);
}
static SceUInt64 now_ms(void) { return sceKernelGetProcessTimeWide() / 1000; }

static int read_text(const char *path, char *buf, int cap) {
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return -1;
  int n = sceIoRead(fd, buf, (SceSize)(cap - 1));
  sceIoClose(fd);
  if (n < 0)
    return -1;
  buf[n] = 0;
  return n;
}

static int pv_reg(const char *key, int *v) { /* only button_assign is asked for */
  (void)key;
  *v = !pv_circle;
  return 0;
}
#define sceRegMgrGetKeyInt(dir, key, v) pv_reg(key, v)
static int art_pvf_lookup(void);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../plugin/menu_art.c"
#pragma GCC diagnostic pop

static int art_pvf_lookup(void) {
  apvf.newlib = scePvfNewLib;
  apvf.donelib = scePvfDoneLib;
  apvf.setem = scePvfSetEM;
  apvf.setres = scePvfSetResolution;
  apvf.open_latin = scePvfOpenDefaultLatinFontOnSharedMemory;
  apvf.open_jpn = scePvfOpenDefaultJapaneseFontOnSharedMemory;
  apvf.open = scePvfOpen;
  apvf.close = scePvfClose;
  apvf.charsize = scePvfSetCharSize;
  apvf.embolden = scePvfSetEmboldenRate;
  apvf.iselem = scePvfIsElement;
  apvf.charinfo = scePvfGetCharInfo;
  apvf.glyph = scePvfGetCharGlyphImage;
  apvf.found = 13;
  return 1;
}

/* ---- what the kernel plugin keeps */
#define PV_ROWS_MAX 106496 /* as much as it has room for (menu.c ART_ROWS_MAX) */
typedef struct {
  _Alignas(16) unsigned char art[ART_MEM];
  uint32_t screen[ML_W * ML_H];
  uint32_t out[PREVIEW_W * PREVIEW_H];
  uint32_t game[PREVIEW_W * PREVIEW_H]; /* the made-up game */
  uint8_t rows[PV_ROWS_MAX];
  uint32_t off[2 * ML_H];
  uint32_t unpacked[2][ML_W];
  uint32_t icon[ML_ICON_S * ML_ICON_S];
  uint16_t sums[ML_GW * ML_GH * 3];
  uint8_t grid[ML_GW * ML_GH * 3], tmp[ML_GW * ML_GH * 3];
  uint32_t scratch[ML_SCRATCH_BYTES / 4 + 1];
  uint32_t line[ML_W];
} PvMem;
static PvMem *pv;
static MlStore pv_store;
static MlScene pv_scene;
static int pv_icon;

static const uint32_t *pv_row(int k, int y) {
  unsigned o = pv->off[k * ML_H + y];
  ml_unpack_row(pv->rows + o, pv_store.len - o, pv->unpacked[k]);
  return pv->unpacked[k];
}

int rtlMenuInfo(int k) {
  (void)k;
  return (int)pv_store.len;
}

int rtlMenuLayer(int which, int y, int rows, const void *px) {
  switch (which) {
  case RTL_MENU_LAYER_BUILTIN:
    pv_store = (MlStore){pv->rows, pv->off, 0, PV_ROWS_MAX, 0};
    pv_icon = 0;
    return 0;
  case RTL_MENU_LAYER_ICON:
    memcpy(pv->icon, px, (size_t)(y * y * 4));
    pv_icon = 1;
    return 0;
  case RTL_MENU_LAYER_L2:
  case RTL_MENU_LAYER_F2:
    for (int i = 0; i < rows; i++)
      if (ml_store_row(&pv_store, (which == RTL_MENU_LAYER_F2) * ML_H + y + i, (const uint32_t *)px + i * ML_W) < 0)
        return -6;
    return 0;
  case RTL_MENU_LAYER_SCENE:
    memcpy(&pv_scene, px, sizeof(pv_scene));
    return ml_scene_ok(&pv_scene) ? 0 : -1;
  }
  return -1;
}

/* The game's picture: the designer's evening one (docs/designer/designer.js,
 * pass() with EVENING) at half size, each pixel twice. */
static int pv_sharp_row(int y, int xa, int xb, uint32_t *o) {
  for (int x = xa; x < xb; x++)
    o[x] = pv->game[(y >> 1) * PREVIEW_W + (x >> 1)];
  return 1;
}
static void pv_game(void) { /* black if it can't be read */
  SceUID fd = sceIoOpen("app0:preview_game.png", SCE_O_RDONLY, 0);
  int n = fd < 0 ? 0 : sceIoRead(fd, pv->screen, sizeof(pv->screen)); /* not in use yet */
  if (fd >= 0)
    sceIoClose(fd);
  png_image im;
  memset(&im, 0, sizeof(im));
  im.version = PNG_IMAGE_VERSION;
  int ok = n > 0 && png_image_begin_read_from_memory(&im, pv->screen, (size_t)n);
  im.format = PNG_FORMAT_RGBA;
  if (!ok || im.width != PREVIEW_W || im.height != PREVIEW_H || !png_image_finish_read(&im, NULL, pv->game, 0, NULL))
    memset(pv->game, 0, sizeof(pv->game));
  png_image_free(&im);
}

/* Draws the theme into pv->out: 1, or 0 and pv_why. */
static int pv_draw(const char *name, int lang) {
  ArtRest *rest = (ArtRest *)(pv->art + ART_HEAP + ART_FILE + ART_WORK + ART_ICON);
  int r;
  pv_why[0] = 0;
  if (pv_root[0]) {
    r = art_folder("RTLCONFIG", name, 1, pv->art, rest, lang);
  } else {
    strcmp(name, "Minimal") ? th_defaults(&rest->theme) : th_minimal(&rest->theme);
    r = art_theme("RTLCONFIG", name, NULL, pv->art, rest, lang);
  }
  if (r < 0)
    return 0;
  memset(pv->sums, 0, sizeof(pv->sums));
  for (int gy = 0; gy < ML_GH; gy++)
    for (int k = 0; k < 2; k++) {
      pv_sharp_row(ml_src_row(gy, k, ML_H), 0, ML_W, pv->line);
      ml_grid_add(pv->sums, gy, pv->line, ML_W, 0);
    }
  ml_grid_finish(pv->sums, pv->grid, pv->tmp, &pv_scene);
  ml_bg_reset();
  const uint32_t *some = pv->scratch; /* L and F: through ML_ROW */
  ml_compose(pv->screen, NULL, 0, ML_H, 0, ML_W, pv->grid, some, some, pv_icon && pv_scene.icon[2] ? pv->icon : NULL, 0,
             &pv_scene, pv->scratch);
  for (int y = 0; y < PREVIEW_H; y++)
    for (int x = 0; x < PREVIEW_W; x++) { /* half the size: 2 x 2 pixels averaged */
      const uint32_t *p = pv->screen + y * 2 * ML_W + x * 2;
      uint32_t rb = (p[0] & 0xFF00FF) + (p[1] & 0xFF00FF) + (p[ML_W] & 0xFF00FF) + (p[ML_W + 1] & 0xFF00FF);
      uint32_t g = (p[0] & 0xFF00) + (p[1] & 0xFF00) + (p[ML_W] & 0xFF00) + (p[ML_W + 1] & 0xFF00);
      pv->out[y * PREVIEW_W + x] = 0xFF000000u | ((rb + 0x20002) >> 2 & 0xFF00FF) | ((g + 0x200) >> 2 & 0xFF00);
    }
  return 1;
}

/* ---- the thread. The caller writes `asked` (under the mutex) and raises
 * ask_no; the thread answers with done_no and the result. */
static SceUID pv_thread = -1, pv_sema = -1, pv_mutex = -1;
static struct {
  char root[64], name[32];
} asked;
static volatile int ask_no, done_no, done_ok, pv_quit;
static int pv_lang;

static int pv_main(SceSize n, void *a) {
  (void)n;
  (void)a;
  for (;;) {
    sceKernelWaitSema(pv_sema, 1, NULL);
    if (pv_quit)
      return 0;
    char name[32];
    sceKernelLockMutex(pv_mutex, 1, NULL);
    int no = ask_no;
    memcpy(pv_root, asked.root, sizeof(pv_root));
    memcpy(name, asked.name, sizeof(name));
    sceKernelUnlockMutex(pv_mutex, 1);
    if (no == done_no) /* asked several times, answered with the last */
      continue;
    done_ok = pv_draw(name, pv_lang);
    __sync_synchronize();
    done_no = no;
  }
}

int preview_start(int lang, int circle) {
  pv_lang = lang;
  pv_circle = circle;
  pv_quit = 0;
  ask_no = done_no = 0;
  pv = memalign(16, sizeof(PvMem));
  if (!pv)
    return 0;
  pv_game();
  pv_sema = sceKernelCreateSema("rtl_preview", 0, 0, 1000, NULL);
  pv_mutex = sceKernelCreateMutex("rtl_preview", 0, 0, NULL);
  /* below the app's own thread: the list keeps moving while it draws */
  pv_thread = sceKernelCreateThread("rtl_preview", pv_main, 0x10000100 + 20, 0x10000, 0, 0, NULL);
  if (pv_sema < 0 || pv_mutex < 0 || pv_thread < 0 || sceKernelStartThread(pv_thread, 0, NULL) < 0) {
    if (pv_thread >= 0)
      sceKernelDeleteThread(pv_thread);
    pv_thread = -1;
    preview_stop();
    return 0;
  }
  return 1;
}

void preview_stop(void) {
  if (pv_thread >= 0) {
    pv_quit = 1;
    sceKernelSignalSema(pv_sema, 1);
    sceKernelWaitThreadEnd(pv_thread, NULL, NULL);
    sceKernelDeleteThread(pv_thread);
  }
  if (pv_sema >= 0)
    sceKernelDeleteSema(pv_sema);
  if (pv_mutex >= 0)
    sceKernelDeleteMutex(pv_mutex);
  pv_thread = pv_sema = pv_mutex = -1;
  free(pv);
  pv = NULL;
}

void preview_ask(const char *root, const char *name) {
  if (pv_thread < 0)
    return;
  sceKernelLockMutex(pv_mutex, 1, NULL);
  snprintf(asked.root, sizeof(asked.root), "%s", root ? root : "");
  snprintf(asked.name, sizeof(asked.name), "%s", name);
  ask_no++;
  sceKernelUnlockMutex(pv_mutex, 1);
  sceKernelSignalSema(pv_sema, 1);
}

int preview_state(void) {
  if (pv_thread < 0 || done_no != ask_no || !ask_no)
    return PREVIEW_BUSY;
  __sync_synchronize();
  return done_ok ? PREVIEW_READY : PREVIEW_FAILED;
}
const uint32_t *preview_pixels(void) { return pv->out; }
const char *preview_why(void) { /* without the log's own start of the line */
  static const char start[] = "PS menu: ";
  return strncmp(pv_why, start, sizeof(start) - 1) ? pv_why : pv_why + sizeof(start) - 1;
}
