/* The theme designer's engine: the plugin's own theme reader and drawing
 * (theme.c, menu_draw.c) and the kernel plugin's storing and painting
 * (menu_layers.h), as WebAssembly. The page (docs/designer) only supplies
 * text, with a browser font. Built by build.sh. */
#include <stddef.h>
#include <stdint.h>
#define EXPORT(name) __attribute__((export_name(#name))) name

/* clang turns loops into these; there is no C library here */
void *memcpy(void *d, const void *s, size_t n) {
  for (size_t i = 0; i < n; i++)
    ((volatile uint8_t *)d)[i] = ((const uint8_t *)s)[i];
  return d;
}
void *memset(void *d, int c, size_t n) {
  for (size_t i = 0; i < n; i++)
    ((volatile uint8_t *)d)[i] = (uint8_t)c;
  return d;
}

static const uint32_t *kept_row(int k, int y);
#define ML_ROW(layer, k, y) ((void)(layer), kept_row((k), (y)))
static int game_row(int y, int xa, int xb, uint32_t *o);
#define ML_SHARP_ROW(y, xa, xb, o) game_row((y), (xa), (xb), (o))
#include "../plugin/menu_draw.c"

#define BAND 24
#define ROWS_MAX 106496 /* the kernel plugin's room (menu.c ART_ROWS_MAX) */
static char ini[65536];
static char strings[7][256]; /* the game's name, then md_layout's six texts */
static uint8_t image[128 * 128 * 4];
static uint32_t game[ML_W * ML_H], fb[ML_W * ML_H];
static uint32_t icon[ML_ICON_S * ML_ICON_S], buttons[ML_ROWS][64 * 64];
static int has_icon, has_button[ML_ROWS];
static Theme theme;
static MdArt art;
static uint8_t work[MD_WORK_BYTES], rows[ROWS_MAX];
static uint32_t off[2 * ML_H], band[BAND * ML_W];
static float acc[ML_W * 4];
static MlStore store;
static int bad_line;

static const uint32_t *kept_row(int k, int y) {
  static uint32_t r[2][ML_W];
  unsigned o = off[k * ML_H + y];
  ml_unpack_row(rows + o, store.len - o, r[k]);
  return r[k];
}

static int game_row(int y, int xa, int xb, uint32_t *o) { /* a sharp background */
  for (int x = xa; x < xb; x++)
    o[x] = game[y * ML_W + x];
  return 1;
}

__attribute__((import_module("page"), import_name("text"))) int page_text(const char *s, int size, int bold, uint8_t *a,
                                                                          int aw, int ah, int base, int maxw);
static int text(void *ctx, const char *s, int size, int bold, unsigned char *a, int aw, int ah, int base, int maxw) {
  (void)ctx;
  return page_text(s, size, bold, a, aw, ah, base, maxw);
}

/* where the page puts things */
char *EXPORT(e_ini)(void) { return ini; }
int EXPORT(e_ini_max)(void) { return TH_FILE_MAX; }
char *EXPORT(e_string)(int k) { return strings[k]; }
uint8_t *EXPORT(e_image)(void) { return image; }
uint32_t *EXPORT(e_game)(void) { return game; }
uint32_t *EXPORT(e_screen)(void) { return fb; }

/* the settings, from theme.c's own table */
int EXPORT(e_keys)(void) { return TH_NKEYS; }
const char *EXPORT(e_key_section)(int i) { return th_keys[i].sec; }
const char *EXPORT(e_key_name)(int i) { return th_keys[i].key; }
const char *EXPORT(e_key_names)(int i) { return th_keys[i].names; }
int EXPORT(e_key_type)(int i) { return th_keys[i].type; }
int EXPORT(e_key_lo)(int i) { return th_keys[i].lo; }
int EXPORT(e_key_hi)(int i) { return th_keys[i].hi; }
/* a setting's value now: a number, or where its text is */
int EXPORT(e_value)(int i) {
  const char *at = (const char *)&theme + th_keys[i].at;
  return th_keys[i].type == TK_STR ? (int)(intptr_t)at : *(const int *)at;
}

/* Reads n bytes of e_ini over the usual menu (built_in 1: over nothing but
 * Minimal) for system language lang: the settings not understood. */
int EXPORT(e_read)(int n, int lang, int built_in) {
  built_in ? th_minimal(&theme) : th_defaults(&theme);
  theme.lang = lang;
  bad_line = 0;
  return th_read(&theme, ini, n > TH_FILE_MAX ? TH_FILE_MAX : n, &bad_line);
}
int EXPORT(e_bad_line)(void) { return bad_line; }
const char *EXPORT(e_builtin_ini)(int k) { return k ? th_minimal_ini : th_full_ini; }

/* e_image, w x h RGBA, is the game's icon (k -1) or button k's; w 0: none */
void EXPORT(e_icon)(int k, int w, int h) {
  if (k < 0) {
    has_icon = w > 0;
    if (w)
      md_round_icon(image, w, h, icon, theme.icon.size, theme.icon.radius);
  } else {
    has_button[k] = w > 0;
    if (w)
      md_button_icon(image, w, h, buttons[k], theme.icons.size);
  }
}

/* Places and draws everything: 0, or < 0 and e_why. */
int EXPORT(e_draw)(int circle) {
  const uint32_t *icons[ML_ROWS];
  const char *texts[6];
  for (int k = 0; k < ML_ROWS; k++)
    icons[k] = theme.icons.show && has_button[k] ? buttons[k] : NULL;
  for (int k = 0; k < 6; k++)
    texts[k] = strings[k + 1];
  int r = md_layout(&art, &theme, strings[0], texts, circle, icons, text, NULL, work);
  if (r < 0)
    return r;
  store = (MlStore){rows, off, 0, ROWS_MAX, 0};
  for (int k = 0; k < 2; k++)
    for (int y = 0; y < ML_H; y += BAND) {
      int n = ML_H - y < BAND ? ML_H - y : BAND;
      md_band(band, y, n, k, &art, acc);
      for (int j = 0; j < n; j++)
        if (ml_store_row(&store, k * ML_H + y + j, band + j * ML_W) < 0) {
          art.why = "too much detail for the Vita's memory: use smaller icons, tint them, or use fewer or smaller gradients";
          return -6;
        }
    }
  return 0;
}
const char *EXPORT(e_why)(void) { return art.why; }
int EXPORT(e_label_size)(void) { return art.label_size; }
int EXPORT(e_used)(void) { return (int)(store.len * 100 / ROWS_MAX); }

/* The screen with button `focus` highlighted, into e_screen. */
void EXPORT(e_compose)(int focus) {
  static uint16_t sums[ML_GW * ML_GH * 3];
  static uint8_t grid[ML_GW * ML_GH * 3], tmp[ML_GW * ML_GH * 3];
  static uint32_t scratch[ML_SCRATCH_BYTES / 4 + 1];
  for (int i = 0; i < ML_GW * ML_GH * 3; i++)
    sums[i] = 0;
  for (int gy = 0; gy < ML_GH; gy++)
    for (int k = 0; k < 2; k++)
      ml_grid_add(sums, gy, game + ml_src_row(gy, k, ML_H) * ML_W, ML_W, 0);
  ml_grid_finish(sums, grid, tmp, &art.sc);
  ml_bg_reset();
  ml_compose(fb, NULL, 0, ML_H, 0, ML_W, grid, scratch, scratch, has_icon && art.sc.icon[2] ? icon : NULL, focus,
             &art.sc, scratch);
  for (int i = 0; i < ML_W * ML_H; i++)
    fb[i] |= 0xFF000000u;
}

/* Where part k is (x0, y0, x1, y1; x0 == x1: not there), for clicks:
 * 0-2 the buttons, 3 heading, 4 game icon, 5 hints, 6 panel, 7-10 lines. */
const int *EXPORT(e_rect)(int k) {
  static int r[4];
  const int *from = NULL;
  r[0] = r[1] = r[2] = r[3] = 0;
  if (k < 3)
    from = art.sc.hit[k];
  else if (k == 3 && art.head.px && art.head.w) { /* the room it has, not only its text */
    int w = theme.head.w, x = theme.head.x;
    r[0] = theme.head.align == TH_LEFT ? x : theme.head.align == TH_CENTER ? x - w / 2 : x - w;
    r[1] = art.head.y;
    r[2] = r[0] + w;
    r[3] = art.head.y + art.head.sh;
  } else if (k == 4 && art.sc.icon[2]) {
    r[0] = art.sc.icon[0];
    r[1] = art.sc.icon[1];
    r[2] = r[0] + art.sc.icon[2];
    r[3] = r[1] + art.sc.icon[2];
  } else if (k == 5 && art.hint[0].px) {
    r[0] = art.hx[0] - 16;
    r[1] = art.hint[0].y;
    r[2] = art.hint[1].x1;
    r[3] = art.hint[0].y + art.hint[0].sh;
  } else if (k == 6)
    from = art.panel;
  else if (k >= 7 && k < 7 + TH_LINES)
    from = art.line[k - 7];
  for (int i = 0; from && i < 4; i++)
    r[i] = from[i];
  return r;
}
