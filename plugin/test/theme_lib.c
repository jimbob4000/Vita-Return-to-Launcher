/* Host library for theme_test.py, theme_preview.py and make_menu.py
 * (ctypes): a theme.ini through the Vita's own code to finished screens.
 * theme.c reads it, menu_draw.c lays it out and draws L and F in bands,
 * menu_layers.h packs the rows as the kernel plugin keeps them, unpacks
 * them and composes the screen over the game's picture. Text comes from a
 * Python function (a Mac font here, the Vita's own there). */
#include <stdlib.h>
#include <string.h>
static const uint32_t *lib_row(int k, int y);
#define ML_ROW(layer, k, y) ((void)(layer), lib_row((k), (y)))
#include <stdint.h>
static int lib_sharp_row(int y, int xa, int xb, uint32_t *o);
#define ML_SHARP_ROW(y, xa, xb, o) lib_sharp_row((y), (xa), (xb), (o))
#include "../menu_draw.c"

#define CAP (1 << 22)
static uint8_t data[CAP];
static uint32_t off[2 * ML_H];
static MlStore store = {data, off, 0, CAP, 0};
static unsigned l_len;
static Theme theme;
static MdArt art;
static uint8_t work[MD_WORK_BYTES];

static const uint32_t *lib_row(int k, int y) {
  static uint32_t rows[2][ML_W];
  ml_unpack_row(data + off[k * ML_H + y], store.len - off[k * ML_H + y], rows[k]);
  return rows[k];
}

static const uint32_t *game; /* the game's frame, for a sharp background */
static int lib_sharp_row(int y, int xa, int xb, uint32_t *o) {
  memcpy(o + xa, game + y * ML_W + xa, (size_t)(xb - xa) * 4);
  return 1;
}

/* built_in: 0 Full, 1 Minimal; then ini over it. The settings not understood. */
int lib_theme(int built_in, const char *ini, int n, int *bad_line, int lang) {
  built_in ? th_minimal(&theme) : th_defaults(&theme);
  theme.lang = lang;
  return ini ? th_read(&theme, ini, n, bad_line) : 0;
}
const Theme *lib_get(void) { return &theme; }
int lib_version(void) { return theme.version; }
int lib_heading(const char **s) { *s = theme.head.text; return theme.head.mode; }
const char *lib_item_text(int k) { return theme.item[k].text; }
const char *lib_builtin_ini(int k) { return k ? th_minimal_ini : th_full_ini; }
int lib_icons(int *size) { *size = theme.icons.size; return theme.icons.show; }
int lib_game_icon(int *size, int *radius) { *size = theme.icon.size; *radius = theme.icon.radius; return theme.icon.show; }

/* Lays out and draws. < 0: not usable (lib_why). Else 0; sizes: L's and
 * F's packed bytes. */
int lib_draw(const char *title, const char *const *texts, int circle, const uint32_t *const *icons, MdTextFn fn,
             int *sizes) {
  int r = md_layout(&art, &theme, title, texts, circle, icons, fn, NULL, work);
  if (r < 0)
    return r;
  static uint32_t band[24 * ML_W];
  static float acc[ML_W * 4];
  store.len = store.last = 0;
  for (int k = 0; k < 2; k++) {
    for (int y = 0; y < ML_H; y += 24) {
      int n = ML_H - y < 24 ? ML_H - y : 24;
      md_band(band, y, n, k, &art, acc);
      for (int j = 0; j < n; j++) {
        if (ml_store_row(&store, k * ML_H + y + j, band + j * ML_W) < 0)
          return -100;
        if (memcmp(lib_row(k, y + j), band + j * ML_W, ML_W * 4)) { /* packed and unpacked the same? */
          const uint32_t *u = lib_row(k, y + j);
          for (int x = 0; x < ML_W; x++)
            if (u[x] != band[j * ML_W + x] && (u[x] >> 24 || band[j * ML_W + x] >> 24))
              return -101;
        }
      }
    }
    if (!k)
      l_len = store.len;
  }
  if (sizes) {
    sizes[0] = (int)l_len;
    sizes[1] = (int)(store.len - l_len);
  }
  return 0;
}
const char *lib_why(void) { return art.why; }
const MlScene *lib_scene(void) { return &art.sc; }
int lib_label_size(void) { return art.label_size; }
int lib_packed(const uint8_t **d, const uint32_t **o) { *d = data; *o = off; return (int)store.len; }

/* The screen with item `focus` highlighted into fb (960 x 544). bg: the
 * game's frame or NULL; icon: the game's, size square, premultiplied. from
 * >= 0: drawn with that item highlighted, then only the two boxes again, as
 * the kernel plugin does for a move. */
void lib_screen(uint32_t *fb, const uint32_t *bg, const uint32_t *icon, int focus, int from) {
  static uint16_t sums[ML_GW * ML_GH * 3];
  static uint8_t grid[ML_GW * ML_GH * 3], tmp[ML_GW * ML_GH * 3];
  static uint32_t scratch[ML_SCRATCH_BYTES / 4 + 1];
  const MlScene *sc = &art.sc;
  game = bg;
  if (bg) {
    memset(sums, 0, sizeof(sums));
    for (int gy = 0; gy < ML_GH; gy++)
      for (int k = 0; k < 2; k++)
        ml_grid_add(sums, gy, bg + ml_src_row(gy, k, ML_H) * ML_W, ML_W, 0);
    ml_grid_finish(sums, grid, tmp, sc);
  }
  ml_bg_reset();
  const uint8_t *g = bg ? grid : NULL;
  const uint32_t *some = scratch; /* L and F: through ML_ROW */
  ml_compose(fb, NULL, 0, ML_H, 0, ML_W, g, some, some, sc->icon[2] ? icon : NULL, from >= 0 ? from : focus, sc, scratch);
  if (from >= 0)
    for (int k = 0; k < 2; k++) {
      const int *b = sc->box[k ? focus : from];
      ml_compose(fb, NULL, b[1], b[3], b[0], b[2], g, some, some, sc->icon[2] ? icon : NULL, focus, sc, scratch);
    }
}
/* layer k (0 L, 1 F) whole, unpacked */
void lib_layer(uint32_t *out, int k) {
  for (int y = 0; y < ML_H; y++)
    memcpy(out + y * ML_W, lib_row(k, y), ML_W * 4);
}
