/* 1.7: draws the PS menu's L and F layers (see ../hide-livearea/menu_layers.h)
 * a band of screen rows at a time. Plain C: the plugin uses it, and so does
 * the Mac preview (test/menu_preview.c).
 *
 * The design (Adobe XD): rows are pills 68 high with full round ends,
 *   not highlighted: black at 80 % (the blurred game shows through a
 *     little), a white border 1.5 px, white label;
 *   highlighted: white, black label (1.2.0-dev10 also had a ✕ key at
 *     the left: removed, the highlight says enough and ✕ is ○ in Japan).
 * Labels are never cut: rows widen to fit the longest (md_row_span). */
#include "../hide-livearea/menu_layers.h"

#define MD_LABEL_W 940 /* label alpha strips: 940 x 40, screen x = strip x + 10 */
#define MD_LABEL_H 40
#define MD_LABEL_X 10
#define MD_ROW_MIN_W 440
#define MD_ROW_PAD 70 /* each side of the longest label */
#define MD_FILL_ALPHA 0.80f

/* 1.2.0, the minimal style (ml_style 1): one row, PSP-like */
#define MD_MIN_PAD 14     /* the highlight box: each side of its label */
#define MD_MIN_GAP 56     /* between labels */
#define MD_MIN_GAP_MIN 24 /* squeezed for long labels */
#define MD_MIN_LINE_X0 120 /* the lines span at least this, fading at the ends */
#define MD_MIN_LINE_X1 840
#define MD_HINT_W 400 /* hint word strips: 400 x ML_MIN_HINT_H, text centred */
#define MD_HINT_GLYPH 16
#define MD_HINT_SPACE 8  /* glyph to word */
#define MD_HINT_GAP 44   /* between the two hints */

typedef struct {
  int x0, x1;                          /* the rows' span (style 1: the lines') */
  const unsigned char *name;           /* ML_W x ML_NAME_H alpha, or NULL (style 1: the title) */
  const unsigned char *label[ML_ROWS]; /* MD_LABEL_W x MD_LABEL_H alpha, or NULL */
  /* style 1 */
  int style;
  int lw[ML_ROWS];                     /* the labels' widths */
  int ix[ML_ROWS][2];                  /* the boxes (md_min_layout) */
  const unsigned char *hint[2];        /* confirm, back: MD_HINT_W x ML_MIN_HINT_H alpha, or NULL */
  int hw[2];                           /* their widths */
  int confirm_circle;                  /* 1: confirm is circle (Japanese Vitas) */
  int hx[2];                           /* each hint's glyph left */
} MdArt;

/* The rows' span for the widest label (its width in pixels). */
static void md_row_span(int widest, int *x0, int *x1) {
  int w = widest + 2 * MD_ROW_PAD;
  if (w < MD_ROW_MIN_W)
    w = MD_ROW_MIN_W;
  if (w > ML_W - 20)
    w = ML_W - 20;
  w &= ~1;
  *x0 = (ML_W - w) / 2;
  *x1 = *x0 + w;
}

static float md_clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* Style 1: the boxes side by side, centred; the lines; the hints. 0, or -1
 * if the labels don't fit on one row (the caller draws style 0). */
static int md_min_layout(MdArt *a) {
  int sum = 0;
  for (int r = 0; r < ML_ROWS; r++)
    sum += a->lw[r];
  int gap = MD_MIN_GAP;
  while (gap > MD_MIN_GAP_MIN && sum + 2 * gap > ML_W - 2 * MD_MIN_PAD - 40)
    gap -= 4;
  int total = sum + 2 * gap;
  if (total > ML_W - 2 * MD_MIN_PAD - 40)
    return -1;
  int x = (ML_W - total) / 2;
  for (int r = 0; r < ML_ROWS; r++) {
    a->ix[r][0] = x - MD_MIN_PAD;
    a->ix[r][1] = x + a->lw[r] + MD_MIN_PAD;
    x += a->lw[r] + gap;
  }
  a->x0 = a->ix[0][0] - 60 < MD_MIN_LINE_X0 ? a->ix[0][0] - 60 : MD_MIN_LINE_X0;
  a->x1 = a->ix[2][1] + 60 > MD_MIN_LINE_X1 ? a->ix[2][1] + 60 : MD_MIN_LINE_X1;
  if (a->x0 < 10)
    a->x0 = 10;
  if (a->x1 > ML_W - 10)
    a->x1 = ML_W - 10;
  int hw = 0;
  for (int k = 0; k < 2; k++)
    hw += MD_HINT_GLYPH + (a->hint[k] ? MD_HINT_SPACE + a->hw[k] : 0);
  hw += MD_HINT_GAP;
  a->hx[0] = (ML_W - hw) / 2;
  a->hx[1] = a->hx[0] + MD_HINT_GLYPH + (a->hint[0] ? MD_HINT_SPACE + a->hw[0] : 0) + MD_HINT_GAP;
  return 0;
}

/* coverage of a pixel by a line of half width hw from (ax, ay) to (bx, by) */
static float md_seg(float px, float py, float ax, float ay, float bx, float by, float hw) {
  float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
  float t = (wx * vx + wy * vy) / (vx * vx + vy * vy);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  float dx = wx - t * vx, dy = wy - t * vy, d2 = dx * dx + dy * dy;
  if (d2 > (hw + 1) * (hw + 1))
    return 0;
  float d = hw;
  for (int i = 0; i < 3; i++)
    d = 0.5f * (d + d2 / (d > 0.01f ? d : 0.01f));
  return md_clamp01(hw - d + 0.5f);
}

/* coverage by a ring of radius r, half width hw, centred at (cx, cy) */
static float md_ring(float px, float py, float cx, float cy, float r, float hw) {
  float dx = px - cx, dy = py - cy, d2 = dx * dx + dy * dy;
  if (d2 > (r + hw + 1) * (r + hw + 1) || (r > hw + 1 && d2 < (r - hw - 1) * (r - hw - 1)))
    return 0;
  float d = r;
  for (int i = 0; i < 3; i++)
    d = 0.5f * (d + d2 / (d > 0.01f ? d : 0.01f));
  float e = d - r;
  return md_clamp01(hw - (e < 0 ? -e : e) + 0.5f);
}

/* coverage by a rectangle x0..x1, y0..y1 with corners of radius rr */
static float md_rrect(float px, float py, float x0, float y0, float x1, float y1, float rr) {
  float cx = px < x0 + rr ? x0 + rr : px > x1 - rr ? x1 - rr : px;
  float cy = py < y0 + rr ? y0 + rr : py > y1 - rr ? y1 - rr : py;
  float dx = px - cx, dy = py - cy, d2 = dx * dx + dy * dy;
  if (d2 > (rr + 1) * (rr + 1))
    return 0;
  if (d2 < (rr - 1) * (rr - 1))
    return 1;
  float d = rr;
  for (int i = 0; i < 3; i++)
    d = 0.5f * (d + d2 / d);
  return md_clamp01(rr - d + 0.5f);
}

/* coverage of a pixel by a capsule (segment ax..bx at cy, radius r) */
static float md_capsule(float px, float py, float ax, float bx, float cy, float r) {
  float dx = px < ax ? ax - px : px > bx ? px - bx : 0, dy = py - cy;
  float d2 = dx * dx + dy * dy;
  if (d2 > (r + 1) * (r + 1))
    return 0;
  if (d2 < (r - 1) * (r - 1))
    return 1;
  /* square root by two Newton steps from a close start */
  float d = r;
  for (int i = 0; i < 3; i++)
    d = 0.5f * (d + d2 / d);
  return md_clamp01(r - d + 0.5f);
}

/* premultiplied "over" of grey g (0..255) at coverage c */
static inline void md_over(float *a, float *pg, float g, float c) {
  *pg = g * c + *pg * (1 - c);
  *a = 255 * c + *a * (1 - c);
}

/* Draws screen rows [y0, y0 + n) of layer L (highlight 0) or F (1) into
 * out: n x ML_W pixels, 2 bytes each (alpha, premultiplied grey). */
static void md_band(unsigned char *out, int y0, int n, int highlight, const MdArt *art) {
  const float R = ML_ROW_H / 2.0f, B = 1.5f; /* border 1.5 px (1 px looked too thin on the Vita) */
  for (int j = 0; j < n; j++) {
    int y = y0 + j;
    unsigned char *o = out + j * ML_W * 2;
    int r = -1;
    for (int k = 0; k < ML_ROWS; k++)
      if (y >= ml_row_top(k) - 1 && y < ml_row_top(k) + ML_ROW_H + 1)
        r = k;
    int ny = y - ML_NAME_Y, has_name = !highlight && art->name && ny >= 0 && ny < ML_NAME_H;
    for (int x = 0; x < ML_W; x++) {
      float a = 0, pg = 0, px = x + 0.5f, py = y + 0.5f;
      if (has_name) {
        unsigned char t = art->name[ny * ML_W + x];
        if (t)
          md_over(&a, &pg, 240, t / 255.0f);
      }
      if (r >= 0 && x >= art->x0 - 1 && x < art->x1 + 1) {
        float top = (float)ml_row_top(r), cy = top + R;
        float ax = art->x0 + R, bx = art->x1 - R;
        float outer = md_capsule(px, py, ax, bx, cy, R);
        int ly = y - (ml_row_top(r) + ML_LABEL_DY), lx = x - MD_LABEL_X;
        unsigned char t = art->label[r] && ly >= 0 && ly < MD_LABEL_H && lx >= 0 && lx < MD_LABEL_W
                              ? art->label[r][ly * MD_LABEL_W + lx]
                              : 0;
        if (!highlight) {
          float inner = md_capsule(px, py, ax, bx, cy, R - B);
          md_over(&a, &pg, 0, MD_FILL_ALPHA * inner);
          md_over(&a, &pg, 255, md_clamp01(outer - inner));
          if (t)
            md_over(&a, &pg, 255, t / 255.0f);
        } else if (outer > 0) {
          md_over(&a, &pg, 255, outer);
          if (t)
            md_over(&a, &pg, 0, t / 255.0f);
        }
      }
      int ia = (int)(a + 0.5f), ig = (int)(pg + 0.5f);
      o[x * 2] = (unsigned char)(ia > 255 ? 255 : ia);
      o[x * 2 + 1] = (unsigned char)(ig > ia ? ia : ig);
    }
  }
}

/* Style 1 (minimal): rows [y0, y0 + n) of L (highlight 0: lines, labels,
 * hints) or F (1: every item's box with its label in black; the kernel
 * takes F only in the focused box's columns). */
static void md_band_min(unsigned char *out, int y0, int n, int highlight, const MdArt *art) {
  const float LINE_A = 0.82f, BOX_A = 0.92f, LABEL_A = 0.85f; /* labels not highlighted: a little dimmer */
  for (int j = 0; j < n; j++) {
    int y = y0 + j;
    unsigned char *o = out + j * ML_W * 2;
    int ly = y - (ML_MIN_BOX_Y + ML_MIN_LABEL_DY), in_lab = ly >= 0 && ly < MD_LABEL_H;
    int on_line = !highlight && (y == ML_MIN_LINE_Y0 || y == ML_MIN_LINE_Y0 + 1 || y == ML_MIN_LINE_Y1 ||
                                 y == ML_MIN_LINE_Y1 + 1);
    int hy = y - ML_MIN_HINT_Y, in_hint = !highlight && hy >= 0 && hy < ML_MIN_HINT_H;
    int in_box = highlight && y >= ML_MIN_BOX_Y - 1 && y < ML_MIN_BOX_Y + ML_MIN_BOX_H + 1;
    int ty = y - ML_MIN_TITLE_Y, in_title = !highlight && art->name && ty >= 0 && ty < ML_NAME_H;
    float fade = (art->x1 - art->x0) * 0.18f;
    for (int x = 0; x < ML_W; x++) {
      float a = 0, pg = 0, px = x + 0.5f, py = y + 0.5f;
      if (in_title) { /* "Game paused", centred like the name */
        unsigned char t = art->name[ty * ML_W + x];
        if (t)
          md_over(&a, &pg, 255, t / 255.0f);
      }
      if (on_line && x >= art->x0 && x < art->x1) {
        float k = md_clamp01((px - art->x0) / fade);
        float k2 = md_clamp01((art->x1 - px) / fade);
        md_over(&a, &pg, 255, LINE_A * (k < k2 ? k : k2));
      }
      for (int r = 0; r < ML_ROWS; r++) {
        int bx0 = art->ix[r][0], bx1 = art->ix[r][1];
        if (x < bx0 - 1 || x >= bx1 + 1)
          continue;
        if (in_box)
          md_over(&a, &pg, 255, BOX_A * md_rrect(px, py, bx0, ML_MIN_BOX_Y, bx1, ML_MIN_BOX_Y + ML_MIN_BOX_H, 3));
        if (in_lab && art->label[r]) {
          /* the label is centred in its strip: strip centre at the box's centre */
          int lx = x - (bx0 + bx1) / 2 + MD_LABEL_W / 2;
          unsigned char t = lx >= 0 && lx < MD_LABEL_W ? art->label[r][ly * MD_LABEL_W + lx] : 0;
          if (t)
            md_over(&a, &pg, highlight ? 0 : 255, (highlight ? 1.0f : LABEL_A) * t / 255.0f);
        }
      }
      if (in_hint) {
        for (int k = 0; k < 2; k++) {
          float gx = art->hx[k] + MD_HINT_GLYPH / 2.0f, gy = ML_MIN_HINT_Y + 24 - 7.0f;
          if (px > gx - 12 && px < gx + 12) {
            int circle = k == 0 ? art->confirm_circle : !art->confirm_circle;
            float c = circle ? md_ring(px, py, gx, gy, 6.6f, 1.3f)
                             : (md_seg(px, py, gx - 6, gy - 6, gx + 6, gy + 6, 1.4f) +
                                md_seg(px, py, gx + 6, gy - 6, gx - 6, gy + 6, 1.4f));
            if (c > 0)
              md_over(&a, &pg, 255, md_clamp01(c));
          }
          if (art->hint[k]) {
            int left = art->hx[k] + MD_HINT_GLYPH + MD_HINT_SPACE;
            int sx = x - left + (MD_HINT_W - art->hw[k]) / 2;
            if (x >= left && sx >= 0 && sx < MD_HINT_W) {
              unsigned char t = art->hint[k][hy * MD_HINT_W + sx];
              if (t)
                md_over(&a, &pg, 255, t / 255.0f);
            }
          }
        }
      }
      int ia = (int)(a + 0.5f), ig = (int)(pg + 0.5f);
      o[x * 2] = (unsigned char)(ia > 255 ? 255 : ia);
      o[x * 2 + 1] = (unsigned char)(ig > ia ? ia : ig);
    }
  }
}
