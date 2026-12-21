/* Draws the PS menu's L and F layers (see ../hide-livearea/menu_layers.h)
 * from a theme (theme.c), a band of screen rows at a time. Plain C: the
 * plugin uses it, and so do the Mac preview and test (test/), so what is
 * previewed is what is drawn. Text comes from a function the caller gives:
 * the Vita's fonts there, a Mac font here.
 *
 * md_layout places everything and draws the texts; md_band then draws rows.
 * 1.3.0: one general menu; until 1.2.1 the usual and the minimal menu were
 * two fixed ones. As themes (th_full_ini, th_minimal_ini) they come out the
 * same to the pixel (test/theme_test.py). */
#include "../hide-livearea/menu_layers.h"
#include "theme.c"

#define MD_HEAD_W ML_W /* text strips: 8-bit coverage, the text centred */
#define MD_HEAD_H 40
#define MD_HEAD_BASE 29
#define MD_LABEL_W 940
#define MD_LABEL_H 40
#define MD_LABEL_BASE 28
#define MD_HINT_W 400
#define MD_HINT_H 32
#define MD_HINT_BASE 24
#define MD_WORK_BYTES (MD_HEAD_W * MD_HEAD_H + ML_ROWS * MD_LABEL_W * MD_LABEL_H + 2 * MD_HINT_W * MD_HINT_H)
#define MD_ACC_BYTES (ML_W * 4 * 4) /* md_band's row of floats */
#define MD_HINT_GLYPH 16
#define MD_HINT_SPACE 8 /* glyph to word */
#define MD_HINT_GAP 44  /* between the two hints */
#define MD_MAX_W 940    /* the buttons grow with their text up to this */
#define MD_ROW_MAX_W 920 /* ... side by side */

/* Draws s centred in the aw x ah buffer a (cleared first), on the baseline
 * base; size in tenths; wider than maxw (0: any) it is cut with an
 * ellipsis. Its width, or < 0. */
typedef int (*MdTextFn)(void *ctx, const char *s, int size, int bold, unsigned char *a, int aw, int ah, int base,
                        int maxw);

typedef struct {
  const unsigned char *px; /* sw x sh, or NULL */
  int sw, sh, w;           /* w: the text's width */
  int x, y;                /* the strip's corner on the screen */
  int x0, x1;              /* the columns it may cover */
} MdText;

typedef struct {
  const Theme *t;
  MdText head, label[ML_ROWS], hint[2];
  int hx[2], confirm_circle;       /* the hints' button marks; confirm is circle (Japanese Vitas) */
  const uint32_t *icon[ML_ROWS];   /* icons.size square, premultiplied A8B8G8R8, or NULL */
  int ix[ML_ROWS], iy[ML_ROWS];    /* where they go */
  int bx[ML_ROWS][4];              /* the buttons */
  int panel[4], line[TH_LINES][4]; /* x0 == x1: none */
  int label_size;                  /* as drawn: smaller than the theme's if it didn't fit */
  MlScene sc;                      /* for the kernel plugin */
  const char *why;                 /* md_layout < 0: the reason, for the log */
} MdArt;

/* ---- icons, from RGBA of w x h to what the menu takes: premultiplied */

/* The game's: S x S with round corners. */
static void md_round_icon(const unsigned char *rgba, int w, int h, uint32_t *icon, int S, int radius) {
  if (radius > S / 2)
    radius = S / 2;
  const int R = radius * 8, far = S * 8 - R; /* in eighths of a pixel */
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      unsigned in = 0, sum[4] = {0, 0, 0, 0}; /* 4 x 4 samples inside the corners */
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          int u = (x * 4 + sx) * 2 + 1, v = (y * 4 + sy) * 2 + 1;
          int dx = u < R ? u - R : u > far ? u - far : 0, dy = v < R ? v - R : v > far ? v - far : 0;
          if (dx * dx + dy * dy > R * R)
            continue;
          const unsigned char *p = rgba + ((v * h / (S * 8)) * w + (u * w / (S * 8))) * 4;
          in++;
          for (int c = 0; c < 3; c++)
            sum[c] += p[c] * (unsigned)p[3];
          sum[3] += p[3];
        }
      unsigned a = sum[3] / 16;
      icon[y * S + x] = in ? a << 24 | sum[2] / (16 * 255) << 16 | sum[1] / (16 * 255) << 8 | sum[0] / (16 * 255) : 0;
    }
}

/* A button's: scaled to S x S, its shape kept. */
static void md_button_icon(const unsigned char *rgba, int w, int h, uint32_t *out, int S) {
  int m = w > h ? w : h;
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      unsigned sum[4] = {0, 0, 0, 0};
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          int u = ((x * 4 + sx) * 2 + 1) * m / (S * 8) - (m - w) / 2, v = ((y * 4 + sy) * 2 + 1) * m / (S * 8) - (m - h) / 2;
          if (u < 0 || v < 0 || u >= w || v >= h)
            continue;
          const unsigned char *p = rgba + (v * w + u) * 4;
          for (int c = 0; c < 3; c++)
            sum[c] += p[c] * (unsigned)p[3];
          sum[3] += p[3];
        }
      out[y * S + x] = sum[3] / 16 << 24 | sum[2] / (16 * 255) << 16 | sum[1] / (16 * 255) << 8 | sum[0] / (16 * 255);
    }
}

/* ---- layout */

/* puts a text's strip so that it starts (align 0), is centred (1) or ends (2) at x */
static void md_text_at(MdText *m, const unsigned char *px, int sw, int sh, int w, int x, int align, int y) {
  m->px = px;
  m->sw = sw;
  m->sh = sh;
  m->w = w;
  m->x = align == TH_CENTER ? x - sw / 2 : (align == TH_LEFT ? x : x - w) - (sw - w) / 2;
  m->y = y;
  m->x0 = m->x + (sw - w) / 2 - 8; /* a glyph may reach out of its width a little */
  m->x1 = m->x + (sw - w) / 2 + w + 8;
}

static int md_max(int a, int b) { return a > b ? a : b; }
static int md_min(int a, int b) { return a < b ? a : b; }

/* Places everything. texts: the three labels, then "Game paused", and the
 * two hints (confirm, back). work: MD_WORK_BYTES. 0, or < 0 (why) when the
 * theme can't be used: the caller draws the built-in menu. */
static int md_layout(MdArt *a, const Theme *t, const char *title, const char *const *texts, int confirm_circle,
                     const uint32_t *const *icons, MdTextFn fn, void *ctx, unsigned char *work) {
  unsigned char *head = work, *lab = head + MD_HEAD_W * MD_HEAD_H, *hnt = lab + ML_ROWS * MD_LABEL_W * MD_LABEL_H;
  for (unsigned i = 0; i < sizeof(*a); i++)
    ((volatile char *)a)[i] = 0;
  a->t = t;
  a->why = "";
  a->confirm_circle = confirm_circle;
  if (t->format > TH_FORMAT) {
    a->why = "made for a newer version";
    return -1;
  }

  /* the labels, smaller until every button fits its text */
  int iw[ML_ROWS], lw[ML_ROWS] = {0, 0, 0}, bw[ML_ROWS], gap = t->btn.gap, total = 0;
  int inside = t->btn.label != TH_NEVER && !t->btn.label_below, below = t->btn.label != TH_NEVER && t->btn.label_below;
  int above = t->icons.position == TH_ABOVE;
  for (int r = 0; r < ML_ROWS; r++) {
    a->icon[r] = t->icons.show && icons ? icons[r] : 0;
    iw[r] = a->icon[r] ? t->icons.size : 0;
    if (!iw[r] && t->btn.label != TH_ALWAYS) {
      a->why = "a button has neither text nor icon";
      return -2;
    }
  }
  int pad = t->btn.pad;
  if (t->btn.width_mode == TH_FIXED && t->btn.align == TH_CENTER && pad > 8)
    pad = 8; /* only what keeps the text off the edge */
  int size = t->btn.size, least = md_max(100, t->btn.size * 6 / 10);
  for (int cut = 0;; size -= 10) {
    int fits = 1, room[ML_ROWS];
    if (size < least) {
      size = least;
      cut = 1; /* still too wide: end with an ellipsis */
    }
    for (int r = 0; r < ML_ROWS && t->btn.label != TH_NEVER; r++) {
      const char *s = t->item[r].text[0] ? t->item[r].text : texts[r];
      lw[r] = fn(ctx, s, size, t->btn.bold, lab + r * MD_LABEL_W * MD_LABEL_H, MD_LABEL_W, MD_LABEL_H, MD_LABEL_BASE, 0);
      if (lw[r] < 0) {
        a->why = "the text could not be drawn";
        return -3;
      }
    }
    int widest = t->btn.w, most = 0;
    for (int r = 0; r < ML_ROWS; r++) {
      int in = !inside ? iw[r] : above ? md_max(lw[r], iw[r]) : lw[r] + (iw[r] ? iw[r] + t->icons.gap : 0);
      bw[r] = in + 2 * pad;
      most = md_max(most, bw[r]);
    }
    widest = md_max(widest, most);
    for (int r = 0; r < ML_ROWS; r++) {
      int need = bw[r];
      if (t->btn.width_mode == TH_FIXED)
        bw[r] = md_max(t->btn.w, 16);
      else if (t->btn.width_mode == TH_EQUAL)
        bw[r] = md_min((widest + 1) & ~1, MD_MAX_W); /* even, and not narrower than the widest text */
      else
        bw[r] = md_min(md_max(need, t->btn.w), MD_MAX_W);
      if (t->item[r].w >= 0)
        bw[r] = t->item[r].w;
      room[r] = lw[r] - (need - bw[r]);
      if (inside && need > bw[r])
        fits = 0;
    }
    gap = t->btn.gap;
    total = bw[0] + bw[1] + bw[2] + 2 * gap;
    if (t->btn.horizontal && t->btn.width_mode != TH_FIXED) {
      while (gap >= 4 && total > MD_ROW_MAX_W) {
        gap -= 4;
        total -= 8;
      }
      if (total > MD_ROW_MAX_W) {
        fits = 0;
        for (int r = 0; r < ML_ROWS; r++) { /* only used at the smallest size: a third each */
          int third = (MD_ROW_MAX_W - 2 * gap) / 3;
          if (cut && bw[r] > third) {
            room[r] -= bw[r] - third;
            bw[r] = third;
          }
        }
        total = bw[0] + bw[1] + bw[2] + 2 * gap;
      }
    }
    if (below)
      for (int r = 0; r < ML_ROWS; r++) {
        room[r] = t->btn.horizontal ? bw[r] + gap - 4 : 900; /* not into the next one's */
        if (lw[r] > room[r])
          fits = 0;
      }
    if (fits)
      break;
    if (cut) {
      for (int r = 0; r < ML_ROWS && t->btn.label != TH_NEVER; r++) {
        if (lw[r] <= room[r])
          continue;
        if (room[r] < 12) {
          a->why = "no room for a button's text";
          return -4;
        }
        lw[r] = fn(ctx, t->item[r].text[0] ? t->item[r].text : texts[r], size, t->btn.bold,
                   lab + r * MD_LABEL_W * MD_LABEL_H, MD_LABEL_W, MD_LABEL_H, MD_LABEL_BASE, room[r]);
        if (lw[r] < 0) {
          a->why = "the text could not be drawn";
          return -3;
        }
      }
      break;
    }
  }
  a->label_size = size;

  /* the buttons */
  int x = t->btn.x, y = t->btn.y, bx0 = ML_W, bx1 = 0, by0 = ML_H, by1 = 0;
  if (t->btn.horizontal) {
    x = t->btn.anchor == TH_LEFT ? x : t->btn.anchor == TH_CENTER ? (2 * x - total) / 2 : x - total;
    x = md_max(0, md_min(x, ML_W - total));
  }
  for (int r = 0; r < ML_ROWS; r++) {
    int *b = a->bx[r], h = t->item[r].h >= 0 ? t->item[r].h : t->btn.h;
    if (t->btn.horizontal) {
      b[0] = x;
      x += bw[r] + gap;
    } else {
      b[0] = t->btn.anchor == TH_LEFT ? x : t->btn.anchor == TH_CENTER ? (2 * x - bw[r]) / 2 : x - bw[r];
      b[0] = md_max(0, md_min(b[0], ML_W - bw[r]));
    }
    if (t->item[r].x >= 0)
      b[0] = t->item[r].x;
    b[1] = t->item[r].y >= 0 ? t->item[r].y : y;
    if (!t->btn.horizontal)
      y += h + gap;
    b[2] = b[0] + bw[r];
    b[3] = b[1] + h;
    bx0 = md_min(bx0, b[0]);
    by0 = md_min(by0, b[1]);
    bx1 = md_max(bx1, b[2]);
    by1 = md_max(by1, b[3]);

    /* what is in it: the icon, the label, or both as one */
    int caps = size * 8 / 100; /* about as high as the capitals */
    int down = (size * 36 + 500) / 1000; /* the middle of the capitals to the baseline */
    int cx2 = b[0] + b[2], al = t->btn.align, base = b[1] + h / 2 + down; /* cx2: twice the middle */
    int in = !inside ? iw[r] : above ? md_max(lw[r], iw[r]) : lw[r] + (iw[r] ? iw[r] + t->icons.gap : 0);
    int left = al == TH_LEFT ? b[0] + pad : al == TH_CENTER ? (cx2 - in) / 2 : b[2] - pad - in;
    int ix = left, iy = b[1] + (h - t->icons.size) / 2, tx = left;
    if (inside && iw[r]) {
      if (above) {
        int high = t->icons.size + t->icons.gap + caps;
        iy = b[1] + (h - high) / 2;
        base = iy + high;
        ix = al == TH_LEFT ? left : al == TH_CENTER ? (cx2 - iw[r]) / 2 : b[2] - pad - iw[r];
        tx = al == TH_LEFT ? left : al == TH_CENTER ? (cx2 - lw[r]) / 2 : b[2] - pad - lw[r];
      } else if (t->icons.position == TH_RIGHT) {
        ix = left + lw[r] + t->icons.gap;
      } else {
        tx = left + iw[r] + t->icons.gap;
      }
    }
    a->ix[r] = ix + t->icons.x;
    a->iy[r] = iy + t->icons.y;
    const unsigned char *lp = lab + r * MD_LABEL_W * MD_LABEL_H;
    int *pb = a->sc.box[r];
    for (int k = 0; k < 4; k++)
      pb[k] = b[k];
    if (inside) {
      if (al == TH_CENTER && !iw[r])
        md_text_at(&a->label[r], lp, MD_LABEL_W, MD_LABEL_H, lw[r], cx2 / 2 + t->btn.text_x, TH_CENTER,
                   base + t->btn.text_y - MD_LABEL_BASE);
      else
        md_text_at(&a->label[r], lp, MD_LABEL_W, MD_LABEL_H, lw[r], tx + t->btn.text_x, TH_LEFT,
                   base + t->btn.text_y - MD_LABEL_BASE);
      a->label[r].x0 = md_max(a->label[r].x0, b[0]);
      a->label[r].x1 = md_min(a->label[r].x1, b[2]);
    } else if (below) {
      int lb = b[3] + t->btn.label_gap + caps;
      md_text_at(&a->label[r], lp, MD_LABEL_W, MD_LABEL_H, lw[r], cx2 / 2, TH_CENTER, lb - MD_LABEL_BASE);
      a->label[r].x0 += 7; /* side by side the texts may be 4 px apart */
      a->label[r].x1 -= 7;
      pb[0] = md_min(pb[0], a->label[r].x0);
      pb[2] = md_max(pb[2], a->label[r].x1);
      pb[3] = lb + size * 35 / 1000 + 2;
    }
    for (int k = 0; k < 4; k++)
      a->sc.hit[r][k] = pb[k];
    if (t->btn.horizontal) { /* a finger is bigger than a low row */
      a->sc.hit[r][1] = md_max(0, pb[1] - 20);
      a->sc.hit[r][3] = md_min(ML_H, pb[3] + 20);
    }
  }

  /* the panel and the lines */
  if (t->panel.show) {
    int *p = a->panel;
    if (t->panel.around) {
      p[0] = bx0 - t->panel.pad;
      p[1] = by0 - t->panel.pad_top;
      p[2] = bx1 + t->panel.pad;
      p[3] = by1 + t->panel.pad_bottom;
    } else {
      p[0] = t->panel.x;
      p[1] = t->panel.y;
      p[2] = p[0] + t->panel.w;
      p[3] = p[1] + t->panel.h;
    }
    if (p[0] >= p[2] || p[1] >= p[3])
      p[2] = p[0];
  }
  for (int k = 0; k < TH_LINES; k++) {
    const ThLine *l = &t->line[k];
    int *p = a->line[k];
    if (!l->w || !l->h || !l->opacity)
      continue;
    p[0] = l->x;
    p[1] = l->y;
    p[2] = l->x + l->w;
    p[3] = l->y + l->h;
    if (l->reach >= 0) { /* at least this far past the buttons */
      p[0] = md_max(md_min(p[0], bx0 - l->reach), 10);
      p[2] = md_min(md_max(p[2], bx1 + l->reach), ML_W - 10);
    }
  }

  /* the heading */
  const char *hs = t->head.mode == TH_HEAD_GAME     ? title
                   : t->head.mode == TH_HEAD_PAUSED ? texts[3]
                   : t->head.mode == TH_HEAD_OWN    ? t->head.text
                                                    : 0;
  if (hs && hs[0]) {
    int w = fn(ctx, hs, t->head.size, t->head.bold, head, MD_HEAD_W, MD_HEAD_H, MD_HEAD_BASE, t->head.w);
    if (w >= 0)
      md_text_at(&a->head, head, MD_HEAD_W, MD_HEAD_H, w, t->head.x, t->head.align, t->head.y - MD_HEAD_BASE);
  }

  /* the hints */
  if (t->hints.show) {
    int hw[2], sum = MD_HINT_GAP;
    for (int k = 0; k < 2; k++) {
      hw[k] = fn(ctx, texts[4 + k], t->hints.size, t->hints.bold, hnt + k * MD_HINT_W * MD_HINT_H, MD_HINT_W, MD_HINT_H,
                 MD_HINT_BASE, 0);
      sum += MD_HINT_GLYPH + (hw[k] >= 0 ? MD_HINT_SPACE + hw[k] : 0);
    }
    int hx = t->hints.align == TH_LEFT ? t->hints.x : t->hints.align == TH_CENTER ? (2 * t->hints.x - sum) / 2 : t->hints.x - sum;
    for (int k = 0; k < 2; k++) {
      a->hx[k] = hx;
      hx += MD_HINT_GLYPH;
      if (hw[k] >= 0) {
        hx += MD_HINT_SPACE;
        md_text_at(&a->hint[k], hnt + k * MD_HINT_W * MD_HINT_H, MD_HINT_W, MD_HINT_H, hw[k], hx, TH_LEFT,
                   t->hints.y - MD_HINT_BASE);
        a->hint[k].x0 = hx; /* not into its button mark */
        hx += hw[k];
      }
      hx += MD_HINT_GAP;
    }
  }

  /* the kernel plugin's part */
  if (t->icon.show) {
    a->sc.icon[0] = t->icon.x;
    a->sc.icon[1] = t->icon.y;
    a->sc.icon[2] = t->icon.size;
  }
  a->sc.blur = t->bg.blur || t->bg.source != TH_BG_COLOR ? t->bg.blur : 1; /* 0, sharp: only the game's picture */
  a->sc.keep = 256 - (t->bg.overlay_opacity * 256 + 50) / 100;
  for (int c = 0; c < 3; c++)
    a->sc.over[c] = (t->bg.overlay >> (16 - 8 * c)) & 0xFF;
  if (!ml_scene_ok(&a->sc)) {
    a->why = "buttons overlap, or something is off the screen";
    return -5;
  }
  return 0;
}

/* ---- drawing */

static float md_clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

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
  if (x1 <= x0 || y1 <= y0)
    return 0;
  if (rr < 1.5f) { /* square corners: the pixel's share of it */
    float w = (px + 0.5f < x1 ? px + 0.5f : x1) - (px - 0.5f > x0 ? px - 0.5f : x0);
    float h = (py + 0.5f < y1 ? py + 0.5f : y1) - (py - 0.5f > y0 ? py - 0.5f : y0);
    return md_clamp01(w) * md_clamp01(h);
  }
  float cx = px < x0 + rr ? x0 + rr : px > x1 - rr ? x1 - rr : px;
  float cy = py < y0 + rr ? y0 + rr : py > y1 - rr ? y1 - rr : py;
  float dx = px - cx, dy = py - cy, d2 = dx * dx + dy * dy;
  if (d2 > (rr + 1) * (rr + 1))
    return 0;
  if (d2 < (rr - 1) * (rr - 1))
    return 1;
  /* square root by a few Newton steps from a close start */
  float d = rr;
  for (int i = 0; i < 3; i++)
    d = 0.5f * (d + d2 / d);
  return md_clamp01(rr - d + 0.5f);
}

/* premultiplied "over" of colour (0xRRGGBB) at coverage c; p: r, g, b, a */
typedef struct {
  float v[3];
} MdColor;
static MdColor md_color(int c) {
  MdColor o = {{(float)((c >> 16) & 0xFF), (float)((c >> 8) & 0xFF), (float)(c & 0xFF)}};
  return o;
}
static inline void md_over(float *p, const MdColor *k, float c) {
  for (int i = 0; i < 3; i++)
    p[i] = k->v[i] * c + p[i] * (1 - c);
  p[3] = 255 * c + p[3] * (1 - c);
}

/* the colour at row y of something from y0 to y1 (c2: at the bottom) */
static MdColor md_at(int c, int c2, int y, int y0, int y1) {
  MdColor a = md_color(c);
  if (c2 != (int)TH_NONE) {
    MdColor b = md_color(c2);
    float t = (y + 0.5f - y0) / (y1 - y0);
    for (int i = 0; i < 3; i++)
      a.v[i] += (b.v[i] - a.v[i]) * t;
  }
  return a;
}

/* A colour, or a gradient of up to four at an angle. The rows are kept as
 * runs of one colour, so at an angle it goes in steps (a smooth one across
 * a button took 125 KB), as many as md_grad_steps finds room for; every
 * row's steps are elsewhere, so they don't line up into bands. */
typedef struct {
  MdColor c[4];
  int n, across; /* across: not simply up or down */
  float ux, uy;  /* the direction */
} MdGrad;

/* sine of whole degrees (Bhaskara's formula: within 0.002, exact at 0, 90) */
static float md_sin(int d) {
  d %= 360;
  int neg = d >= 180;
  if (neg)
    d -= 180;
  float v = 4.0f * (d * (180 - d)) / (40500 - d * (180 - d));
  return neg ? -v : v;
}
static MdGrad md_grad(int first, int a, int b, int last, int angle) {
  const int c[4] = {first, a, b, last};
  MdGrad g;
  g.n = 0;
  for (int i = 0; i < 4; i++)
    if (c[i] != (int)TH_NONE)
      g.c[g.n++] = md_color(c[i]);
  g.ux = md_sin(angle + 90);
  g.uy = md_sin(angle);
  g.across = g.n > 1 && angle != 90 && angle != 270;
  return g;
}
/* the colour at t, 0 to 1 */
static MdColor md_grad_color(const MdGrad *g, float t) {
  float u = md_clamp01(t) * (g->n - 1);
  int i = (int)u;
  if (i > g->n - 2)
    i = g->n - 2;
  if (i < 0)
    return g->c[0];
  MdColor o = g->c[i];
  for (int k = 0; k < 3; k++)
    o.v[k] += (g->c[i + 1].v[k] - o.v[k]) * (u - i);
  return o;
}
/* row y of box b: straight up or down, or one colour */
static MdColor md_grad_row(const MdGrad *g, const int *b, int y) {
  float t = (y + 0.5f - b[1]) / (b[3] - b[1]);
  return md_grad_color(g, g->uy < 0 ? 1 - t : t);
}
static float md_abs(float v) { return v < 0 ? -v : v; }
/* at an angle: the step pixel x is in, 0 to steps */
static int md_grad_step(const MdGrad *g, const int *b, int x, int y, int steps) {
  static const float at[4] = {0.125f, 0.625f, 0.375f, 0.875f};
  float w = (float)(b[2] - b[0]), h = (float)(b[3] - b[1]);
  float t = ((x + 0.5f - b[0] - w / 2) * g->ux + (y + 0.5f - b[1] - h / 2) * g->uy) /
                (w * md_abs(g->ux) + h * md_abs(g->uy)) + 0.5f;
  return (int)(md_clamp01(t) * steps + at[y & 3]);
}
/* about how many bytes a box's gradient adds to the rows kept */
static int md_grad_bytes(const MdGrad *g, const int *b, int steps, int rows) {
  float w = (float)(b[2] - b[0]), h = (float)(b[3] - b[1]);
  if (!g->across || w <= 0 || h <= 0)
    return 0;
  float n = steps * w * md_abs(g->ux) / (w * md_abs(g->ux) + h * md_abs(g->uy));
  return (int)((n < w ? n : w) * 5) * rows;
}

typedef struct {
  int radius, opacity, border, border_opacity;
  MdGrad fill, edge;
} MdShape;
static MdShape md_button_shape(const Theme *t, int active) {
  const ThState *s = &t->st[active];
  MdShape o = {t->btn.radius, s->opacity, s->border, s->border_opacity,
               md_grad(s->fill, s->fill_a, s->fill_b, s->fill2, s->fill_angle),
               md_grad(s->border_color, s->border_a, s->border_b, s->border2, s->border_angle)};
  return o;
}
static MdShape md_panel_shape(const Theme *t) {
  MdShape o = {t->panel.radius, t->panel.opacity, t->panel.border, t->panel.border_opacity,
               md_grad(t->panel.fill, (int)TH_NONE, (int)TH_NONE, t->panel.fill2, 90),
               md_grad(t->panel.border_color, t->panel.border_a, t->panel.border_b, t->panel.border2,
                       t->panel.border_angle)};
  return o;
}
static int md_shape_bytes(const MdShape *s, const int *b, int steps) {
  int n = 0, e = (s->border + 9) / 10;
  if (s->opacity)
    n += md_grad_bytes(&s->fill, b, steps, b[3] - b[1]);
  if (s->border && s->border_opacity && s->edge.across && b[2] > b[0])
    n += md_grad_bytes(&s->edge, b, steps, 2 * e) + (b[3] - b[1]) * 30;
  return n;
}
/* The steps of the gradients at an angle: the most that take about 40 KB
 * of the kernel plugin's 104 (the example themes' menus take 21 to 53). */
#define MD_GRAD_BYTES (40 * 1024)
static int md_grad_steps(const MdArt *a) {
  static const unsigned char most[] = {128, 96, 64, 48, 32, 24, 16};
  MdShape p = md_panel_shape(a->t), s[2] = {md_button_shape(a->t, 0), md_button_shape(a->t, 1)};
  for (unsigned i = 0;; i++) {
    int n = md_shape_bytes(&p, a->panel, most[i]);
    for (int r = 0; r < ML_ROWS; r++)
      n += md_shape_bytes(&s[0], a->bx[r], most[i]) + md_shape_bytes(&s[1], a->bx[r], most[i]);
    if (n <= MD_GRAD_BYTES || i + 1 == sizeof(most))
      return most[i];
  }
}

/* row y of a filled, bordered, rounded rectangle, columns xa .. xb - 1 */
static void md_shape(float *acc, int y, int xa, int xb, const int *b, const MdShape *s, int steps) {
  if (y < b[1] || y >= b[3] || b[0] >= b[2] || (!s->opacity && (!s->border || !s->border_opacity)))
    return;
  MdColor fill = md_grad_row(&s->fill, b, y), edge = md_grad_row(&s->edge, b, y);
  int fill_at = -1, edge_at = -1; /* the steps those are of */
  float R = (float)s->radius, B = s->border / 10.0f, op = s->opacity / 100.0f, bop = s->border_opacity / 100.0f;
  float half = md_min(b[2] - b[0], b[3] - b[1]) / 2.0f, py = y + 0.5f;
  if (R > half)
    R = half;
  float Ri = R > B ? R - B : 0;
  /* between the corners every column is the same */
  int side = (int)(R > B ? R : B) + 2, m0 = b[0] + side, m1 = b[2] - side;
  float outer = 0, inner = 0;
  for (int x = md_max(xa, b[0]); x < xb && x < b[2]; x++) {
    if (x <= m0 || x >= m1 || x == xa) {
      float px = x + 0.5f;
      outer = md_rrect(px, py, b[0], b[1], b[2], b[3], R);
      inner = s->border ? md_rrect(px, py, b[0] + B, b[1] + B, b[2] - B, b[3] - B, Ri) : outer;
    }
    if (outer <= 0)
      continue;
    if (op > 0) {
      if (s->fill.across) {
        int k = md_grad_step(&s->fill, b, x, y, steps);
        if (k != fill_at)
          fill = md_grad_color(&s->fill, (float)(fill_at = k) / steps);
      }
      md_over(acc + x * 4, &fill, op * inner);
    }
    if (s->border && outer > inner) {
      if (s->edge.across) {
        int k = md_grad_step(&s->edge, b, x, y, steps);
        if (k != edge_at)
          edge = md_grad_color(&s->edge, (float)(edge_at = k) / steps);
      }
      md_over(acc + x * 4, &edge, bop * md_clamp01(outer - inner));
    }
  }
}

static void md_text(float *acc, int y, int xa, int xb, const MdText *m, int color, int opacity) {
  int ty = y - m->y;
  if (!m->px || ty < 0 || ty >= m->sh)
    return;
  MdColor k = md_color(color);
  float op = opacity / 100.0f;
  const unsigned char *s = m->px + ty * m->sw;
  int x = md_max(md_max(xa, m->x0), m->x), e = md_min(md_min(xb, m->x1), m->x + m->sw);
  for (; x < e; x++)
    if (s[x - m->x])
      md_over(acc + x * 4, &k, op * s[x - m->x] / 255.0f);
}

/* Columns xa .. xb - 1 of screen row y, item `active` highlighted (-1 none). */
static void md_row(uint32_t *out, float *acc, int y, int xa, int xb, int active, const MdArt *a) {
  const Theme *t = a->t;
  for (int i = xa * 4; i < xb * 4; i++)
    acc[i] = 0;
  if (t->bg.source == TH_BG_COLOR) {
    MdColor k = md_at(t->bg.color, t->bg.color2, y, 0, ML_H);
    for (int x = xa; x < xb; x++)
      md_over(acc + x * 4, &k, 1);
  }
  const MdShape ps = md_panel_shape(t), bs[2] = {md_button_shape(t, 0), md_button_shape(t, 1)};
  const int steps = md_grad_steps(a);
  md_shape(acc, y, xa, xb, a->panel, &ps, steps);
  for (int n = 0; n < TH_LINES; n++) {
    const int *l = a->line[n];
    if (y < l[1] || y >= l[3])
      continue;
    MdColor k = md_color(t->line[n].color);
    float op = t->line[n].opacity / 100.0f, f = t->line[n].fade / 100.0f;
    int wide = l[2] - l[0] >= l[3] - l[1]; /* it fades along its length */
    float fade = (wide ? l[2] - l[0] : l[3] - l[1]) * f;
    for (int x = md_max(xa, l[0]); x < xb && x < l[2]; x++) {
      float c = 1;
      if (t->line[n].fade) {
        float p = wide ? x + 0.5f - l[0] : y + 0.5f - l[1], q = wide ? l[2] - (x + 0.5f) : l[3] - (y + 0.5f);
        float k1 = md_clamp01(p / fade), k2 = md_clamp01(q / fade);
        c = k1 < k2 ? k1 : k2;
      }
      md_over(acc + x * 4, &k, op * c);
    }
  }
  md_text(acc, y, xa, xb, &a->head, t->head.color, t->head.opacity);
  for (int r = 0; r < ML_ROWS; r++) {
    if (y < a->sc.box[r][1] || y >= a->sc.box[r][3] || a->sc.box[r][0] >= xb || a->sc.box[r][2] <= xa)
      continue;
    const ThState *s = &t->st[r == active];
    md_shape(acc, y, xa, xb, a->bx[r], &bs[r == active], steps);
    int S = t->icons.size, iy = y - a->iy[r];
    if (a->icon[r] && iy >= 0 && iy < S) {
      const uint32_t *ip = a->icon[r] + iy * S;
      MdColor k = md_color(s->icon != (int)TH_NONE ? s->icon : s->text);
      float op = s->text_opacity / 100.0f;
      int cl = md_max(xa, a->sc.box[r][0]), cr = md_min(xb, a->sc.box[r][2]); /* a highlight only redraws the box */
      for (int x = md_max(cl, a->ix[r]); x < cr && x < a->ix[r] + S; x++) {
        uint32_t p = ip[x - a->ix[r]];
        unsigned pa = p >> 24;
        if (!pa)
          continue;
        if (!t->icons.tint)
          for (int c = 0; c < 3; c++)
            k.v[c] = ((p >> (8 * c)) & 0xFF) * 255.0f / pa;
        md_over(acc + x * 4, &k, op * pa / 255.0f);
      }
    }
    if (t->btn.label == TH_ALWAYS || r == active)
      md_text(acc, y, xa, xb, &a->label[r], s->text, s->text_opacity);
  }
  if (t->hints.show && y >= t->hints.y - 20 && y < t->hints.y + 12) {
    MdColor k = md_color(t->hints.color);
    float op = t->hints.opacity / 100.0f, py = y + 0.5f, gy = t->hints.y - 7.0f;
    for (int h = 0; h < 2; h++) {
      float gx = a->hx[h] + MD_HINT_GLYPH / 2.0f;
      int circle = h == 0 ? a->confirm_circle : !a->confirm_circle;
      for (int x = md_max(xa, a->hx[h] - 4); x < xb && x < a->hx[h] + MD_HINT_GLYPH + 4; x++) {
        float px = x + 0.5f;
        float c = circle ? md_ring(px, py, gx, gy, 6.6f, 1.3f)
                         : (md_seg(px, py, gx - 6, gy - 6, gx + 6, gy + 6, 1.4f) +
                            md_seg(px, py, gx + 6, gy - 6, gx - 6, gy + 6, 1.4f));
        if (c > 0)
          md_over(acc + x * 4, &k, op * md_clamp01(c));
      }
      md_text(acc, y, xa, xb, &a->hint[h], t->hints.color, t->hints.opacity);
    }
  }
  for (int x = xa; x < xb; x++) {
    const float *p = acc + x * 4;
    unsigned v[4];
    for (int c = 3; c >= 0; c--) {
      int i = (int)(p[c] + 0.5f);
      v[c] = (unsigned)(i > 255 ? 255 : i);
      if (c < 3 && v[c] > v[3])
        v[c] = v[3];
    }
    out[x] = v[3] << 24 | v[2] << 16 | v[1] << 8 | v[0];
  }
}

/* Draws screen rows [y0, y0 + n) of layer L (highlight 0) or F (1) into
 * out, n x ML_W pixels. acc: MD_ACC_BYTES. */
static void md_band(uint32_t *out, int y0, int n, int highlight, const MdArt *a, float *acc) {
  for (int y = y0; y < y0 + n; y++, out += ML_W) {
    if (!highlight) {
      md_row(out, acc, y, 0, ML_W, -1, a);
      continue;
    }
    for (int x = 0; x < ML_W; x++)
      out[x] = 0;
    for (int r = 0; r < ML_ROWS; r++) {
      const int *b = a->sc.box[r];
      if (y >= b[1] && y < b[3])
        md_row(out, acc, y, b[0], b[2], r, a);
    }
  }
}
