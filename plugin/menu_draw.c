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

typedef struct {
  int x0, x1;                          /* the rows' span */
  const unsigned char *name;           /* ML_W x ML_NAME_H alpha, or NULL */
  const unsigned char *label[ML_ROWS]; /* MD_LABEL_W x MD_LABEL_H alpha, or NULL */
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
