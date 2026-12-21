/* 1.7: the PS menu's picture, built from layers. Plain C with no Vita
 * calls: the kernel plugin uses it, and so does the Mac preview
 * (../plugin/test/theme_lib.c), so what is previewed is what is drawn.
 *
 *   background  the game's last frame, shrunk to a 120 x 68 grid by
 *               averaging, blurred, darkened (ml_grid_*), stretched back
 *               with bilinear filtering; black if it could not be read
 *               (1.3.0: how much blur and which overlay: MlScene)
 *   L           everything, no item highlighted
 *   F           the items highlighted: taken instead of L inside the
 *               highlighted item's box, so it also holds whatever is under
 *               the item there (a panel, lines)
 *   icon        the game's icon, on top
 * 1.3.0 (themes): L and F cover the whole screen, in colour: premultiplied
 * A8B8G8R8 a pixel. Which boxes, which background and where the icon goes
 * come from the plugin (MlScene): the layout is the theme's
 * (../plugin/theme.c, ../plugin/menu_draw.c). */
#ifndef MENU_LAYERS_H
#define MENU_LAYERS_H
#include <stdint.h>

/* Row y of layer k (0 L, 1 F), unpacked: ML_W pixels. The kernel plugin
 * defines this before including this file, to unpack one row at a time
 * from the compressed art (1.11: unpacked whole, L and F needed 1.2 MB at
 * a PS press, more than FAKE-08 leaves free). */
#ifndef ML_ROW
#define ML_ROW(layer, k, y) ((layer) + (y) * ML_W)
#endif
/* Where ml_compose writes row y (the kernel plugin's half-size screen:
 * two rows at a time into a strip, then shrunk). */
#ifndef ML_DST_ROW
#define ML_DST_ROW(fb, y) ((fb) + (y) * ML_W)
#endif

/* 1.3.0, blur 0 (ml_sharp): the game's own picture instead of the grid.
 * Puts its pixels xa .. xb - 1 of screen row y in o[xa ..]; 0: not to be
 * had, the grid then. Defined before including this file, or never sharp. */
#ifndef ML_SHARP_ROW
#define ML_SHARP_ROW(y, xa, xb, o) 0
#endif

#define ML_W 960
#define ML_H 544
#define ML_ROWS 3 /* Resume, Quit, LiveArea: in this order for moves */
#define ML_ICON_S 128 /* the game icon at most */
#define ML_ICON_BYTES (ML_ICON_S * ML_ICON_S * 4)
/* background */
#define ML_GW 120
#define ML_GH 68
#define ML_CELL 8
#define ML_BLUR_MAX 4
#define ML_BLUR_USUAL 2 /* the grid's, where a sharp background can't be had */

/* 1.3.0: the scene, from the theme (rtlMenuLayer RTL_MENU_LAYER_SCENE).
 * Only ints: copied whole from the plugin, checked by ml_scene_ok. */
typedef struct {
  int box[ML_ROWS][4]; /* x0, y0, x1, y1: what a highlight changes */
  int hit[ML_ROWS][4]; /* where a touch counts */
  int icon[3];         /* the game icon: x, y, size; size 0: none */
  int blur;            /* background: passes, 1 .. ML_BLUR_MAX; 0: sharp */
  int keep;            /* how much of the game's picture stays, 0 .. 256 */
  int over[3];         /* the overlay's r, g, b, over the rest of it */
} MlScene;

static inline int ml_rect_ok(const int *r) {
  return r[0] >= 0 && r[1] >= 0 && r[2] <= ML_W && r[3] <= ML_H && r[0] < r[2] && r[1] < r[3];
}
static inline int ml_sharp(const MlScene *s) { return s->blur == 0; }
/* 1: safe to draw and to use (inside the screen, boxes apart) */
static inline int ml_scene_ok(const MlScene *s) {
  for (int i = 0; i < ML_ROWS; i++) {
    if (!ml_rect_ok(s->box[i]) || !ml_rect_ok(s->hit[i]))
      return 0;
    for (int j = 0; j < i; j++)
      if (s->box[i][0] < s->box[j][2] && s->box[j][0] < s->box[i][2] && s->box[i][1] < s->box[j][3] &&
          s->box[j][1] < s->box[i][3])
        return 0;
  }
  if (s->icon[2] && (s->icon[2] < 0 || s->icon[2] > ML_ICON_S || s->icon[0] < 0 || s->icon[1] < 0 ||
                     s->icon[0] > ML_W - s->icon[2] || s->icon[1] > ML_H - s->icon[2]))
    return 0;
  if (s->blur < 0 || s->blur > ML_BLUR_MAX || s->keep < 0 || s->keep > 256)
    return 0;
  for (int c = 0; c < 3; c++)
    if (s->over[c] < 0 || s->over[c] > 255)
      return 0;
  return 1;
}

/* ---- a row of L or F compressed on its own (1.3.0). Tokens, t first:
 *   t < 0x80   t + 1 pixels of a, g (black, white, grey, premultiplied)
 *   t < 0xC0   (t & 0x3F) + 1 pixels of r, g, b, a (premultiplied)
 *   else       ((t & 0x3F) << 8 | next) + 1 clear pixels
 * A row the same as the one above is kept once (its offset is). */
#define ML_ROW_PACK_MAX (ML_W * 5)

/* Packs px (ML_W pixels) into o: its bytes, or -1 if over cap. */
static inline int ml_pack_row(const uint32_t *px, uint8_t *o, int cap) {
  int n = 0, x = 0;
  while (x < ML_W) {
    uint32_t c = px[x];
    unsigned a = c >> 24, r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
    int grey = r == g && g == b, max = !a ? ML_W : grey ? 128 : 64, run = 1;
    if (!a) { /* clear, whatever its colour */
      while (x + run < ML_W && !(px[x + run] >> 24))
        run++;
    } else {
      while (x + run < ML_W && run < max && px[x + run] == c)
        run++;
    }
    int len = !a ? 2 : grey ? 3 : 5;
    if (n + len > cap)
      return -1;
    if (!a) {
      o[n] = (uint8_t)(0xC0 | (run - 1) >> 8);
      o[n + 1] = (uint8_t)(run - 1);
    } else if (grey) {
      o[n] = (uint8_t)(run - 1);
      o[n + 1] = (uint8_t)a;
      o[n + 2] = (uint8_t)r;
    } else {
      o[n] = (uint8_t)(0x80 | (run - 1));
      o[n + 1] = (uint8_t)r;
      o[n + 2] = (uint8_t)g;
      o[n + 3] = (uint8_t)b;
      o[n + 4] = (uint8_t)a;
    }
    n += len;
    x += run;
  }
  return n;
}

/* Where the packed rows are kept: L's then F's in one piece of memory,
 * off[k * ML_H + y] each row's start. The same code on the Vita and in the
 * Mac test. */
typedef struct {
  uint8_t *data;
  uint32_t *off;
  unsigned len, cap, last; /* last: the start of the last row kept */
} MlStore;

/* Adds row i (of 2 * ML_H, in order): 0, or -1 no room. */
static inline int ml_store_row(MlStore *s, int i, const uint32_t *px) {
  int n = ml_pack_row(px, s->data + s->len, (int)(s->cap - s->len));
  if (n < 0)
    return -1;
  if (i && (int)(s->len - s->last) == n) { /* the same as the row before? */
    int k = 0;
    while (k < n && s->data[s->last + k] == s->data[s->len + k])
      k++;
    if (k == n) {
      s->off[i] = s->last;
      return 0;
    }
  }
  s->off[i] = s->last = s->len;
  s->len += (unsigned)n;
  return 0;
}

/* Unpacks the row at s (at most n bytes) into out; short: clear. */
static inline void ml_unpack_row(const uint8_t *s, unsigned n, uint32_t *out) {
  unsigned i = 0;
  int x = 0;
  while (x < ML_W && i < n) {
    unsigned t = s[i], run, len = t < 0x80 ? 3 : t < 0xC0 ? 5 : 2;
    uint32_t c = 0;
    if (i + len > n)
      break;
    if (t < 0x80) {
      run = t + 1;
      c = (uint32_t)s[i + 1] << 24 | s[i + 2] * 0x010101u;
    } else if (t < 0xC0) {
      run = (t & 0x3F) + 1;
      c = (uint32_t)s[i + 4] << 24 | (uint32_t)s[i + 3] << 16 | (uint32_t)s[i + 2] << 8 | s[i + 1];
    } else {
      run = ((t & 0x3F) << 8 | s[i + 1]) + 1;
    }
    i += len;
    while (run-- && x < ML_W)
      out[x++] = c;
  }
  while (x < ML_W)
    out[x++] = 0;
}

/* ---- background grid: sums of 8 samples a cell, from up to two source
 * rows a grid row; sums is ML_GW * ML_GH * 3 uint16. */
static inline uint32_t ml_rgb(uint32_t v, int fmt10) {
  if (fmt10) /* A2B10G10R10: R in bits 0-9, G 10-19, B 20-29 */
    return ((v >> 2) & 0xFF) | (((v >> 12) & 0xFF) << 8) | (((v >> 22) & 0xFF) << 16);
  return v & 0xFFFFFF; /* A8B8G8R8: R in the low byte */
}

/* The two source rows sampled for grid row gy of a frame h high. */
static inline int ml_src_row(int gy, int k, int h) {
  return ((gy * ML_CELL + 2 + 4 * k) * h) / ML_H;
}

/* Adds 4 samples a cell of one source row (w wide) into grid row gy. */
static inline void ml_grid_add(uint16_t *sums, int gy, const uint32_t *row, int w, int fmt10) {
  uint16_t *g = sums + gy * ML_GW * 3;
  for (int gx = 0; gx < ML_GW; gx++)
    for (int k = 0; k < 4; k++) {
      uint32_t c = ml_rgb(row[((gx * ML_CELL + 1 + 2 * k) * w) / ML_W], fmt10);
      g[gx * 3] += c & 0xFF;
      g[gx * 3 + 1] += (c >> 8) & 0xFF;
      g[gx * 3 + 2] += (c >> 16) & 0xFF;
    }
}

/* Averages (8 samples a cell), blurs `blur` times with a 3 x 3 box, then
 * the overlay (keep of 256 of the picture stays): out is ML_GW * ML_GH * 3
 * bytes; tmp the same size. */
static inline void ml_grid_finish(const uint16_t *sums, uint8_t *out, uint8_t *tmp, const MlScene *sc) {
  for (int i = 0; i < ML_GW * ML_GH * 3; i++)
    out[i] = (uint8_t)((sums[i] + 4) >> 3);
  for (int pass = 0; pass < (sc->blur ? sc->blur : ML_BLUR_USUAL); pass++) {
    for (int y = 0; y < ML_GH; y++)
      for (int x = 0; x < ML_GW; x++)
        for (int c = 0; c < 3; c++) {
          int s = 0, n = 0;
          for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
              int yy = y + dy, xx = x + dx;
              if (yy < 0 || yy >= ML_GH || xx < 0 || xx >= ML_GW)
                continue;
              s += out[(yy * ML_GW + xx) * 3 + c];
              n++;
            }
          tmp[(y * ML_GW + x) * 3 + c] = (uint8_t)((s + n / 2) / n);
        }
    for (int i = 0; i < ML_GW * ML_GH * 3; i++)
      out[i] = tmp[i];
  }
  for (int i = 0; i < ML_GW * ML_GH * 3; i++)
    out[i] = (uint8_t)((out[i] * sc->keep + sc->over[i % 3] * (256 - sc->keep)) >> 8);
}

/* ---- compose screen rows [y0, y1) into fb, and into fb2 too unless NULL
 * (A8B8G8R8, ML_W pitch). grid NULL: black. focus: the highlighted row
 * (from F inside its box), -1 none. L NULL: the background alone. Each row
 * is built in `row` (ML_W pixels of ordinary memory) and then copied out
 * whole: the screens are in video memory, which is slow to read back
 * (1.7-dev1/1.8-dev1 built them in place: 356 ms for the screen on the
 * Vita). The background is stretched in two steps: between two grid rows
 * once a screen row, then along it from a table. */
static inline unsigned ml_div255(unsigned v) { return (v + 128 + ((v + 128) >> 8)) >> 8; }

static inline uint32_t ml_over_argb(uint32_t px, uint32_t s) {
  unsigned a = s >> 24;
  if (!a)
    return px;
  if (a == 255)
    return s;
  unsigned ia = 255 - a, out = 0xFF000000u;
  for (int sh = 0; sh < 24; sh += 8) {
    unsigned c = ml_div255(((px >> sh) & 0xFF) * ia) + ((s >> sh) & 0xFF);
    out |= (c > 255 ? 255 : c) << sh;
  }
  return out;
}

/* the background row cache (below): cleared for each new picture */
static int ml_bg_y = -1;
static void *ml_xinit; /* the scratch ml_compose's tables were made in */
/* Before drawing from a new frame, or in new working memory: 1.11-dev15
 * to dev21 got working memory at each press, often at the same address,
 * so the tables were thought made and read from fresh memory (the
 * background smeared into horizontal streaks). */
static inline void ml_bg_reset(void) {
  ml_bg_y = -1;
  ml_xinit = 0;
}

/* ml_compose's working memory, given by the caller (the kernel plugin keeps
 * its fixed memory small: 1.8-dev2 had these as 7.4 KB of statics). */
#define ML_SCRATCH_BYTES (ML_W * 4 * 2 + ML_W * 2 + ML_GW * 3 * 2 + ML_W)

/* Columns xa .. xb - 1 only (a highlight move: the rows' width). */
static inline void ml_compose(uint32_t *fb, uint32_t *fb2, int y0, int y1, int xa, int xb, const uint8_t *grid,
                              const uint32_t *L, const uint32_t *F, const uint32_t *icon, int focus,
                              const MlScene *sc, void *scratch) {
  if (xa < 0)
    xa = 0;
  if (xb > ML_W)
    xb = ML_W;
  uint32_t *row = (uint32_t *)scratch, *bg = row + ML_W;
  uint16_t *xf = (uint16_t *)(bg + ML_W), *vr = xf + ML_W;
  uint8_t *xg = (uint8_t *)(vr + ML_GW * 3);
  if (ml_xinit != scratch) {
    for (int x = 0; x < ML_W; x++) {
      int u = (x * 2 + 1) * 16 - 128; /* in 1/256 of a cell, from cell centres */
      int gx = u >> 8, fx = u & 255;
      if (u < 0) { gx = 0; fx = 0; }
      if (gx >= ML_GW - 1) { gx = ML_GW - 2; fx = 256; }
      xg[x] = (uint8_t)gx;
      xf[x] = (uint16_t)fx;
    }
    ml_xinit = scratch;
  }
  for (int y = y0; y < y1; y++) {
    if (grid && ml_sharp(sc) && ML_SHARP_ROW(y, xa, xb, row)) {
      /* the overlay over it, red and blue at once */
      unsigned k = (unsigned)sc->keep, n = 256 - k;
      uint32_t orb = ((uint32_t)sc->over[2] << 16 | (uint32_t)sc->over[0]) * n, og = ((uint32_t)sc->over[1] << 8) * n;
      for (int x = xa; x < xb; x++) {
        uint32_t c = row[x];
        row[x] = 0xFF000000u | (((c & 0xFF00FF) * k + orb) >> 8 & 0xFF00FF) | (((c & 0xFF00) * k + og) >> 8 & 0xFF00);
      }
    } else if (grid) {
      /* the background, once per 2 x 2 pixels (it is a blur: no visible
       * difference), kept for the next row */
      static const uint8_t *bg_grid;
      int ye = y & ~1;
      if (ye != ml_bg_y || grid != bg_grid) {
        int v = (ye * 2 + 2) * 16 - 128; /* the 2-row block's centre */
        int gy = v >> 8, fy = v & 255;
        if (v < 0) { gy = 0; fy = 0; }
        if (gy >= ML_GH - 1) { gy = ML_GH - 2; fy = 256; }
        const uint8_t *g0 = grid + gy * ML_GW * 3, *g1 = g0 + ML_GW * 3;
        /* vr: between the two grid rows, x 256 */
        for (int i = 0; i < ML_GW * 3; i++)
          vr[i] = (uint16_t)(g0[i] * (256 - fy) + g1[i] * fy);
        for (int x = 0; x < ML_W; x += 2) {
          const uint16_t *p = vr + xg[x + 1] * 3;
          unsigned f = xf[x + 1], nf = 256 - f;
          unsigned r = (p[0] * nf + p[3] * f) >> 16, g = (p[1] * nf + p[4] * f) >> 16,
                   b = (p[2] * nf + p[5] * f) >> 16;
          bg[x] = bg[x + 1] = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
        ml_bg_y = ye;
        bg_grid = grid;
      }
      for (int x = xa; x < xb; x++)
        row[x] = bg[x];
    } else {
      /* no picture: the overlay over black */
      unsigned k = 256 - (unsigned)sc->keep;
      uint32_t c = 0xFF000000u | ((unsigned)sc->over[2] * k >> 8) << 16 | ((unsigned)sc->over[1] * k >> 8) << 8 |
                   ((unsigned)sc->over[0] * k >> 8);
      for (int x = xa; x < xb; x++)
        row[x] = c;
    }
    if (L) {
      const uint32_t *p = ML_ROW(L, 0, y);
      int fa = xb, fe = xb; /* F's columns in this row */
      if (focus >= 0 && y >= sc->box[focus][1] && y < sc->box[focus][3]) {
        fa = sc->box[focus][0] < xa ? xa : sc->box[focus][0] > xb ? xb : sc->box[focus][0];
        fe = sc->box[focus][2] < fa ? fa : sc->box[focus][2] > xb ? xb : sc->box[focus][2];
      }
      for (int x = xa; x < fa; x++)
        row[x] = ml_over_argb(row[x], p[x]);
      for (int x = fe; x < xb; x++)
        row[x] = ml_over_argb(row[x], p[x]);
      if (fa < fe) {
        p = ML_ROW(F, 1, y);
        for (int x = fa; x < fe; x++)
          row[x] = ml_over_argb(row[x], p[x]);
      }
    }
    if (icon && y >= sc->icon[1] && y < sc->icon[1] + sc->icon[2]) {
      const uint32_t *s = icon + (y - sc->icon[1]) * sc->icon[2];
      for (int x = 0; x < sc->icon[2]; x++)
        if (sc->icon[0] + x >= xa && sc->icon[0] + x < xb)
          row[sc->icon[0] + x] = ml_over_argb(row[sc->icon[0] + x], s[x]);
    }
    uint32_t *d = ML_DST_ROW(fb, y), *d2 = fb2 ? ML_DST_ROW(fb2, y) : 0;
    for (int x = xa; x < xb; x++)
      d[x] = row[x];
    if (d2)
      for (int x = xa; x < xb; x++)
        d2[x] = row[x];
  }
}

/* The item at screen (x, y), or -1. */
static inline int ml_hit(const MlScene *sc, int x, int y) {
  for (int r = 0; r < ML_ROWS; r++)
    if (x >= sc->hit[r][0] && x < sc->hit[r][2] && y >= sc->hit[r][1] && y < sc->hit[r][3])
      return r;
  return -1;
}
#endif
