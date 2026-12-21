/* 1.3.0: the PS menu's themes. A theme is a folder in
 * ux0:data/ReturnToLauncher/themes with a theme.ini (and icons): this reads
 * the theme.ini into a Theme. Plain C with no Vita or C library calls: the
 * plugin uses it, and so do the Mac preview and test (test/).
 *
 * Everything starts from the usual menu (th_defaults), so a theme.ini only
 * says what it changes. Unknown sections and keys are left out, numbers are
 * kept within limits: no theme.ini is an error. What can't be drawn (items
 * on top of each other, off the screen) is for md_layout (menu_draw.c). */
#ifndef THEME_C
#define THEME_C
#include <stddef.h>
#include <stdint.h>

#define TH_FORMAT 1
#define TH_ITEMS 3
#define TH_LINES 4
#define TH_TEXT 96
#define TH_NONE 0x01000000u /* a colour not given */
#define TH_FILE_MAX 8192    /* a theme.ini longer than this is cut */

enum { TH_BG_GAME, TH_BG_COLOR };
enum { TH_LEFT, TH_CENTER, TH_RIGHT, TH_ABOVE };
enum { TH_HEAD_NONE, TH_HEAD_GAME, TH_HEAD_PAUSED, TH_HEAD_OWN };
enum { TH_FIXED, TH_EQUAL, TH_FIT };
enum { TH_ALWAYS, TH_ACTIVE, TH_NEVER };
enum { TH_INSIDE, TH_BELOW };

/* sizes with one decimal are in tenths (text, borders); opacity and fade in % */
typedef struct {
  int fill, fill2, opacity; /* fill2: at the bottom, TH_NONE: one colour */
  int text, text_opacity;
  int icon; /* TH_NONE: the text's colour */
  int border, border_color, border_opacity;
  /* gradients: up to four colours, from the first by _a and _b (between, or
   * TH_NONE) to the last (fill2, border2), at an angle: 0 to the right, 90
   * down */
  int fill_a, fill_b, fill_angle, border2, border_a, border_b, border_angle;
} ThState;

typedef struct {
  int x, y, w, h, color, opacity, fade, reach;
} ThLine;

typedef struct {
  int format, version; /* version: the theme's own, for whoever updates it */
  int lang;            /* the system language text_xx is read for, -1: none */
  int own[1 + TH_ITEMS]; /* the heading's and the buttons' text: how well text_xx matched */
  char name[48], author[48];
  struct { int source, color, color2, blur, overlay, overlay_opacity; } bg;
  struct { int show, around, x, y, w, h, pad, pad_top, pad_bottom, radius, fill, fill2, opacity, border, border_color, border_opacity, border2, border_a, border_b, border_angle; } panel;
  struct { int mode, x, y, w, align, size, bold, color, opacity; char text[TH_TEXT]; } head;
  struct { int show, x, y, size, radius; } icon;
  struct {
    int horizontal, anchor, x, y, w, h, gap, width_mode, pad, radius, align, size, bold;
    int label, label_below, label_gap, text_x, text_y;
  } btn;
  ThState st[2]; /* normal, active */
  struct { int show, position, size, gap, x, y, tint; } icons; /* position: TH_LEFT, TH_RIGHT, TH_ABOVE */
  ThLine line[TH_LINES];
  struct { int show, x, y, align, size, bold, color, opacity; } hints;
  struct { int x, y, w, h; char text[TH_TEXT]; } item[TH_ITEMS]; /* numbers: -1 not given */
} Theme;

enum { TK_INT, TK_DEC, TK_BOOL, TK_COLOR, TK_STR, TK_ENUM };
typedef struct {
  const char *sec, *key;
  unsigned char type;
  unsigned short at;
  short lo, hi;      /* TK_STR: hi the room; TK_COLOR: hi 1, may be none */
  const char *names; /* TK_ENUM: "a|b|c" for 0, 1, 2 */
} ThKey;

#define TH_AT(f) ((unsigned short)offsetof(Theme, f))
#define TH_STATE(s, k)                                                \
  {s, "color", TK_COLOR, TH_AT(st[k].fill), 0, 0, 0},                 \
  {s, "color_2", TK_COLOR, TH_AT(st[k].fill_a), 0, 1, 0},             \
  {s, "color_3", TK_COLOR, TH_AT(st[k].fill_b), 0, 1, 0},             \
  {s, "color_bottom", TK_COLOR, TH_AT(st[k].fill2), 0, 1, 0},         \
  {s, "color_angle", TK_INT, TH_AT(st[k].fill_angle), 0, 359, 0},     \
  {s, "opacity", TK_INT, TH_AT(st[k].opacity), 0, 100, 0},            \
  {s, "text", TK_COLOR, TH_AT(st[k].text), 0, 0, 0},                  \
  {s, "icon", TK_COLOR, TH_AT(st[k].icon), 0, 1, 0},                  \
  {s, "text_opacity", TK_INT, TH_AT(st[k].text_opacity), 0, 100, 0},  \
  {s, "border", TK_DEC, TH_AT(st[k].border), 0, 200, 0},              \
  {s, "border_color", TK_COLOR, TH_AT(st[k].border_color), 0, 0, 0},  \
  {s, "border_color_2", TK_COLOR, TH_AT(st[k].border_a), 0, 1, 0},    \
  {s, "border_color_3", TK_COLOR, TH_AT(st[k].border_b), 0, 1, 0},    \
  {s, "border_color_bottom", TK_COLOR, TH_AT(st[k].border2), 0, 1, 0},\
  {s, "border_angle", TK_INT, TH_AT(st[k].border_angle), 0, 359, 0},  \
  {s, "border_opacity", TK_INT, TH_AT(st[k].border_opacity), 0, 100, 0}
#define TH_LINE(s, k)                                           \
  {s, "x", TK_INT, TH_AT(line[k].x), 0, 960, 0},                \
  {s, "y", TK_INT, TH_AT(line[k].y), 0, 544, 0},                \
  {s, "width", TK_INT, TH_AT(line[k].w), 0, 960, 0},            \
  {s, "height", TK_INT, TH_AT(line[k].h), 0, 544, 0},           \
  {s, "color", TK_COLOR, TH_AT(line[k].color), 0, 0, 0},        \
  {s, "opacity", TK_INT, TH_AT(line[k].opacity), 0, 100, 0},    \
  {s, "fade", TK_INT, TH_AT(line[k].fade), 0, 50, 0},           \
  {s, "reach", TK_INT, TH_AT(line[k].reach), -1, 400, 0}
#define TH_ITEM(s, k)                                           \
  {s, "x", TK_INT, TH_AT(item[k].x), 0, 959, 0},                \
  {s, "y", TK_INT, TH_AT(item[k].y), 0, 543, 0},                \
  {s, "width", TK_INT, TH_AT(item[k].w), 16, 960, 0},           \
  {s, "height", TK_INT, TH_AT(item[k].h), 16, 544, 0}
static const ThKey th_keys[] = {
    {"", "format", TK_INT, TH_AT(format), 0, 999, 0},
    {"", "version", TK_INT, TH_AT(version), 0, 30000, 0},
    {"", "name", TK_STR, TH_AT(name), 0, 48, 0},
    {"", "author", TK_STR, TH_AT(author), 0, 48, 0},
    {"background", "source", TK_ENUM, TH_AT(bg.source), 0, 0, "game|color"},
    {"background", "color", TK_COLOR, TH_AT(bg.color), 0, 0, 0},
    {"background", "color_bottom", TK_COLOR, TH_AT(bg.color2), 0, 1, 0},
    {"background", "blur", TK_INT, TH_AT(bg.blur), 0, 4, 0},
    {"background", "overlay", TK_COLOR, TH_AT(bg.overlay), 0, 0, 0},
    {"background", "overlay_opacity", TK_INT, TH_AT(bg.overlay_opacity), 0, 100, 0},
    {"panel", "show", TK_BOOL, TH_AT(panel.show), 0, 0, 0},
    {"panel", "around", TK_ENUM, TH_AT(panel.around), 0, 0, "none|buttons"},
    {"panel", "x", TK_INT, TH_AT(panel.x), 0, 960, 0},
    {"panel", "y", TK_INT, TH_AT(panel.y), 0, 544, 0},
    {"panel", "width", TK_INT, TH_AT(panel.w), 0, 960, 0},
    {"panel", "height", TK_INT, TH_AT(panel.h), 0, 544, 0},
    {"panel", "padding", TK_INT, TH_AT(panel.pad), 0, 400, 0},
    {"panel", "padding_top", TK_INT, TH_AT(panel.pad_top), 0, 400, 0},
    {"panel", "padding_bottom", TK_INT, TH_AT(panel.pad_bottom), 0, 400, 0},
    {"panel", "radius", TK_INT, TH_AT(panel.radius), 0, 272, 0},
    {"panel", "color", TK_COLOR, TH_AT(panel.fill), 0, 0, 0},
    {"panel", "color_bottom", TK_COLOR, TH_AT(panel.fill2), 0, 1, 0},
    {"panel", "opacity", TK_INT, TH_AT(panel.opacity), 0, 100, 0},
    {"panel", "border", TK_DEC, TH_AT(panel.border), 0, 200, 0},
    {"panel", "border_color", TK_COLOR, TH_AT(panel.border_color), 0, 0, 0},
    {"panel", "border_color_2", TK_COLOR, TH_AT(panel.border_a), 0, 1, 0},
    {"panel", "border_color_3", TK_COLOR, TH_AT(panel.border_b), 0, 1, 0},
    {"panel", "border_color_bottom", TK_COLOR, TH_AT(panel.border2), 0, 1, 0},
    {"panel", "border_angle", TK_INT, TH_AT(panel.border_angle), 0, 359, 0},
    {"panel", "border_opacity", TK_INT, TH_AT(panel.border_opacity), 0, 100, 0},
    {"heading", "x", TK_INT, TH_AT(head.x), 0, 960, 0},
    {"heading", "y", TK_INT, TH_AT(head.y), 0, 544, 0},
    {"heading", "width", TK_INT, TH_AT(head.w), 40, 940, 0},
    {"heading", "align", TK_ENUM, TH_AT(head.align), 0, 0, "left|center|right"},
    {"heading", "size", TK_DEC, TH_AT(head.size), 100, 280, 0},
    {"heading", "bold", TK_BOOL, TH_AT(head.bold), 0, 0, 0},
    {"heading", "color", TK_COLOR, TH_AT(head.color), 0, 0, 0},
    {"heading", "opacity", TK_INT, TH_AT(head.opacity), 0, 100, 0},
    {"game_icon", "show", TK_BOOL, TH_AT(icon.show), 0, 0, 0},
    {"game_icon", "x", TK_INT, TH_AT(icon.x), 0, 944, 0},
    {"game_icon", "y", TK_INT, TH_AT(icon.y), 0, 528, 0},
    {"game_icon", "size", TK_INT, TH_AT(icon.size), 16, 128, 0},
    {"game_icon", "radius", TK_INT, TH_AT(icon.radius), 0, 64, 0},
    {"buttons", "direction", TK_ENUM, TH_AT(btn.horizontal), 0, 0, "vertical|horizontal"},
    {"buttons", "anchor", TK_ENUM, TH_AT(btn.anchor), 0, 0, "left|center|right"},
    {"buttons", "x", TK_INT, TH_AT(btn.x), 0, 960, 0},
    {"buttons", "y", TK_INT, TH_AT(btn.y), 0, 543, 0},
    {"buttons", "width", TK_INT, TH_AT(btn.w), 0, 940, 0},
    {"buttons", "height", TK_INT, TH_AT(btn.h), 16, 400, 0},
    {"buttons", "gap", TK_INT, TH_AT(btn.gap), 0, 400, 0},
    {"buttons", "width_mode", TK_ENUM, TH_AT(btn.width_mode), 0, 0, "fixed|equal|fit"},
    {"buttons", "padding", TK_INT, TH_AT(btn.pad), 0, 400, 0},
    {"buttons", "radius", TK_INT, TH_AT(btn.radius), 0, 200, 0},
    {"buttons", "align", TK_ENUM, TH_AT(btn.align), 0, 0, "left|center|right"},
    {"buttons", "text_size", TK_DEC, TH_AT(btn.size), 100, 280, 0},
    {"buttons", "bold", TK_BOOL, TH_AT(btn.bold), 0, 0, 0},
    {"buttons", "label", TK_ENUM, TH_AT(btn.label), 0, 0, "always|active|none"},
    {"buttons", "label_position", TK_ENUM, TH_AT(btn.label_below), 0, 0, "inside|below"},
    {"buttons", "label_gap", TK_INT, TH_AT(btn.label_gap), 0, 100, 0},
    {"buttons", "text_offset_x", TK_INT, TH_AT(btn.text_x), -200, 200, 0},
    {"buttons", "text_offset_y", TK_INT, TH_AT(btn.text_y), -200, 200, 0},
    TH_STATE("button", 0),
    TH_STATE("button:active", 1),
    {"icons", "show", TK_BOOL, TH_AT(icons.show), 0, 0, 0},
    {"icons", "position", TK_ENUM, TH_AT(icons.position), 0, 0, "left||right|above"},
    {"icons", "size", TK_INT, TH_AT(icons.size), 8, 64, 0},
    {"icons", "gap", TK_INT, TH_AT(icons.gap), 0, 200, 0},
    {"icons", "offset_x", TK_INT, TH_AT(icons.x), -200, 200, 0},
    {"icons", "offset_y", TK_INT, TH_AT(icons.y), -200, 200, 0},
    {"icons", "tint", TK_ENUM, TH_AT(icons.tint), 0, 0, "none|color"},
    TH_LINE("line.1", 0),
    TH_LINE("line.2", 1),
    TH_LINE("line.3", 2),
    TH_LINE("line.4", 3),
    {"hints", "show", TK_BOOL, TH_AT(hints.show), 0, 0, 0},
    {"hints", "x", TK_INT, TH_AT(hints.x), 0, 960, 0},
    {"hints", "y", TK_INT, TH_AT(hints.y), 0, 544, 0},
    {"hints", "align", TK_ENUM, TH_AT(hints.align), 0, 0, "left|center|right"},
    {"hints", "size", TK_DEC, TH_AT(hints.size), 100, 220, 0},
    {"hints", "bold", TK_BOOL, TH_AT(hints.bold), 0, 0, 0},
    {"hints", "color", TK_COLOR, TH_AT(hints.color), 0, 0, 0},
    {"hints", "opacity", TK_INT, TH_AT(hints.opacity), 0, 100, 0},
    TH_ITEM("button.resume", 0),
    TH_ITEM("button.quit", 1),
    TH_ITEM("button.livearea", 2),
};
#define TH_NKEYS ((int)(sizeof(th_keys) / sizeof(th_keys[0])))

/* The built-in themes, as theme.ini text: Full, the usual menu, is every
 * default; Minimal is ps_menu=2. */
static const char th_full_ini[] =
    "format=1\nname=Full\n"
    "[background]\nsource=game\ncolor=#000000\nblur=2\noverlay=#000000\noverlay_opacity=69\n"
    "[panel]\nshow=0\naround=none\nwidth=960\nheight=544\npadding=20\npadding_top=20\npadding_bottom=20\n"
    "color=#000000\nopacity=80\nborder=0\nborder_color=#FFFFFF\nborder_opacity=100\n"
    "[heading]\ntext=game\nx=480\ny=217\nwidth=880\nalign=center\nsize=22\nbold=1\ncolor=#F0F0F0\nopacity=100\n"
    "[game_icon]\nshow=1\nx=416\ny=50\nsize=128\nradius=64\n"
    "[buttons]\ndirection=vertical\nanchor=center\nx=480\ny=248\nwidth=440\nheight=68\ngap=16\nwidth_mode=equal\n"
    "padding=70\nradius=34\nalign=center\ntext_size=21\nbold=1\nlabel=always\nlabel_position=inside\nlabel_gap=8\n"
    "[button]\ncolor=#000000\nopacity=80\ntext=#FFFFFF\ntext_opacity=100\nborder=1.5\nborder_color=#FFFFFF\n"
    "border_opacity=100\n"
    "[button:active]\ncolor=#FFFFFF\nopacity=100\ntext=#000000\ntext_opacity=100\nborder=0\nborder_color=#FFFFFF\n"
    "border_opacity=100\n"
    "[icons]\nshow=0\nposition=left\nsize=32\ngap=12\ntint=color\n"
    "[hints]\nshow=0\nx=480\ny=505\nalign=center\nsize=17.5\nbold=1\ncolor=#FFFFFF\nopacity=100\n";

static const char th_minimal_ini[] =
    "format=1\nname=Minimal\n"
    "[heading]\ntext=paused\ny=248\nsize=25\ncolor=#FFFFFF\n"
    "[game_icon]\nshow=0\n"
    "[buttons]\ndirection=horizontal\ny=280\nwidth=0\nheight=44\ngap=28\nwidth_mode=fit\npadding=14\nradius=3\n"
    "text_offset_y=-1\n"
    "[button]\nopacity=0\ntext_opacity=85\nborder=0\n"
    "[button:active]\nopacity=92\n"
    "[line.1]\nx=120\ny=196\nwidth=720\nheight=2\ncolor=#FFFFFF\nopacity=82\nfade=18\nreach=60\n"
    "[line.2]\nx=120\ny=348\nwidth=720\nheight=2\ncolor=#FFFFFF\nopacity=82\nfade=18\nreach=60\n"
    "[hints]\nshow=1\n";

static int th_low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int th_same(const char *s, int n, const char *lit) { /* s, n long, is lit (any case) */
  int i = 0;
  for (; i < n && lit[i]; i++)
    if (th_low((unsigned char)s[i]) != th_low((unsigned char)lit[i]))
      return 0;
  return i == n && !lit[i];
}
static int th_space(int c) { return c == ' ' || c == '\t' || c == '\r'; }

static int th_number(const char *v, int n, int dec, int *out) {
  int i = 0, neg = 0, r = 0, digits = 0;
  if (i < n && (v[i] == '-' || v[i] == '+'))
    neg = v[i++] == '-';
  for (; i < n && v[i] >= '0' && v[i] <= '9'; i++, digits++)
    if (r < 100000)
      r = r * 10 + (v[i] - '0');
  if (!digits)
    return 0;
  if (dec) {
    r *= 10;
    if (i + 1 < n && v[i] == '.' && v[i + 1] >= '0' && v[i + 1] <= '9')
      r += v[i + 1] - '0';
  }
  *out = neg ? -r : r;
  return 1;
}

static int th_color(const char *v, int n, int *out) { /* #RRGGBB or #RGB */
  unsigned c = 0;
  if (n != 7 && n != 4)
    return 0;
  if (v[0] != '#')
    return 0;
  for (int i = 1; i < n; i++) {
    int d = th_low((unsigned char)v[i]);
    d = d >= '0' && d <= '9' ? d - '0' : d >= 'a' && d <= 'f' ? d - 'a' + 10 : -1;
    if (d < 0)
      return 0;
    c = n == 4 ? c << 8 | (unsigned)(d * 17) : c << 4 | (unsigned)d;
  }
  *out = (int)c;
  return 1;
}

static void th_str(char *o, int room, const char *v, int n) {
  int i = 0;
  for (; i < n && i < room - 1; i++)
    o[i] = v[i];
  if (i < n) /* cut: not inside a UTF-8 character */
    while (i > 0 && ((unsigned char)v[i] & 0xC0) == 0x80)
      i--;
  o[i] = 0;
}

/* text_xx, a text for one language: xx by system language number. */
static const char *const th_langs[20] = {"ja", "en", "fr", "es", "de", "it",    "nl",    "pt",    "ru",    "ko",
                                         "zh_tw", "zh_cn", "fi", "sv", "da", "no", "pl", "pt_br", "en_gb", "tr"};

/* How well the code c suits language lang: 2 its own, 1 the language it is
 * a variety of (en for en_gb, pt for pt_br), 0 another one, -1 no code. */
static int th_lang_fits(const char *c, int n, int lang) {
  for (int l = 0; l < 20; l++)
    if (th_same(c, n, th_langs[l]))
      return l == lang ? 2 : (l == 1 && lang == 18) || (l == 7 && lang == 17);
  return -1;
}

/* The texts of the heading (which 0) and the buttons (1-3). A text_xx that
 * suits the Vita's language comes before text, wherever they are in the
 * file; with neither, the built-in text (in the Vita's language) stays. */
static int th_text(Theme *t, int which, const char *k, int kl, const char *v, int vl) {
  int fits = 0;
  if (kl > 5 && th_same(k, 5, "text_")) {
    fits = th_lang_fits(k + 5, kl - 5, t->lang);
    if (fits < 0)
      return 0;
    if (!fits || !vl)
      return 1;
  } else if (!th_same(k, kl, "text"))
    return 0;
  if (fits < t->own[which])
    return 1;
  t->own[which] = fits;
  if (which) {
    th_str(t->item[which - 1].text, TH_TEXT, v, vl);
    return 1;
  }
  t->head.mode = fits                                        ? TH_HEAD_OWN
                 : !vl || th_same(v, vl, "none")             ? TH_HEAD_NONE
                 : th_same(v, vl, "game")                    ? TH_HEAD_GAME
                 : th_same(v, vl, "paused")                  ? TH_HEAD_PAUSED
                                                             : TH_HEAD_OWN;
  if (t->head.mode == TH_HEAD_OWN)
    th_str(t->head.text, TH_TEXT, v, vl);
  return 1;
}

static int th_set(Theme *t, const char *sec, int sl, const char *k, int kl, const char *v, int vl) {
  static const char *const texts[1 + TH_ITEMS] = {"heading", "button.resume", "button.quit", "button.livearea"};
  for (int i = 0; i <= TH_ITEMS; i++)
    if (th_same(sec, sl, texts[i]) && th_text(t, i, k, kl, v, vl))
      return 1;
  for (int i = 0; i < TH_NKEYS; i++) {
    const ThKey *d = &th_keys[i];
    if (!th_same(k, kl, d->key) || !th_same(sec, sl, d->sec))
      continue;
    int *at = (int *)((char *)t + d->at), n;
    switch (d->type) {
    case TK_INT:
    case TK_DEC:
      if (!th_number(v, vl, d->type == TK_DEC, &n))
        return 0;
      *at = n < d->lo ? d->lo : n > d->hi ? d->hi : n;
      return 1;
    case TK_BOOL:
      if (th_same(v, vl, "1") || th_same(v, vl, "yes") || th_same(v, vl, "on") || th_same(v, vl, "true"))
        *at = 1;
      else if (th_same(v, vl, "0") || th_same(v, vl, "no") || th_same(v, vl, "off") || th_same(v, vl, "false"))
        *at = 0;
      else
        return 0;
      return 1;
    case TK_COLOR:
      if (th_same(v, vl, "none")) {
        if (!d->hi)
          return 0;
        *at = (int)TH_NONE;
        return 1;
      }
      return th_color(v, vl, at);
    case TK_STR:
      th_str((char *)at, d->hi, v, vl);
      return 1;
    default: { /* TK_ENUM */
      const char *p = d->names;
      for (n = 0;; n++) {
        int l = 0;
        while (p[l] && p[l] != '|')
          l++;
        if (l && l == vl) {
          int j = 0;
          while (j < l && th_low((unsigned char)v[j]) == p[j])
            j++;
          if (j == l) {
            *at = n;
            return 1;
          }
        }
        if (!p[l])
          return 0;
        p += l + 1;
      }
    }
    }
  }
  return 0;
}

/* Reads theme.ini text over t. Returns how many settings were not
 * understood; *bad_line (may be NULL) is the first one's line, or 0. A line
 * starting with # or ; is a comment, and so is the rest after " ;". */
static int th_read(Theme *t, const char *s, int n, int *bad_line) {
  const char *sec = "";
  int sl = 0, i = 0, line = 0, bad = 0;
  if (bad_line)
    *bad_line = 0;
  if (n >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
    i = 3; /* Windows Notepad's mark */
  while (i < n) {
    int a = i, e;
    while (i < n && s[i] != '\n')
      i++;
    e = i++;
    line++;
    while (a < e && th_space((unsigned char)s[a]))
      a++;
    if (a == e || s[a] == '#' || s[a] == ';')
      continue;
    for (int j = a + 1; j < e; j++)
      if (s[j] == ';' && th_space((unsigned char)s[j - 1])) {
        e = j;
        break;
      }
    while (e > a && th_space((unsigned char)s[e - 1]))
      e--;
    int ok = 0;
    if (s[a] == '[') {
      if (s[e - 1] == ']') {
        sec = s + a + 1;
        sl = e - a - 2;
        for (int k = 0; k < TH_NKEYS && !ok; k++)
          ok = th_same(sec, sl, th_keys[k].sec);
      }
    } else {
      int q = a;
      while (q < e && s[q] != '=')
        q++;
      if (q < e) {
        int ke = q, v = q + 1;
        while (ke > a && th_space((unsigned char)s[ke - 1]))
          ke--;
        while (v < e && th_space((unsigned char)s[v]))
          v++;
        ok = th_set(t, sec, sl, s + a, ke - a, s + v, e - v);
      }
    }
    if (!ok && !bad++ && bad_line)
      *bad_line = line;
  }
  return bad;
}

static void th_defaults(Theme *t) {
  for (unsigned i = 0; i < sizeof(*t); i++)
    ((volatile char *)t)[i] = 0;
  t->lang = -1;
  t->bg.color2 = t->panel.fill2 = t->st[0].fill2 = t->st[1].fill2 = (int)TH_NONE;
  t->st[0].icon = t->st[1].icon = (int)TH_NONE;
  for (int k = 0; k < 2; k++) {
    ThState *s = &t->st[k];
    s->fill_a = s->fill_b = s->border2 = s->border_a = s->border_b = (int)TH_NONE;
    s->fill_angle = s->border_angle = 90;
  }
  t->panel.border2 = t->panel.border_a = t->panel.border_b = (int)TH_NONE;
  t->panel.border_angle = 90;
  for (int k = 0; k < TH_ITEMS; k++)
    t->item[k].x = t->item[k].y = t->item[k].w = t->item[k].h = -1;
  for (int k = 0; k < TH_LINES; k++) {
    t->line[k].color = 0xFFFFFF;
    t->line[k].opacity = 100;
    t->line[k].reach = -1;
  }
  th_read(t, th_full_ini, (int)sizeof(th_full_ini) - 1, 0);
}

static void th_minimal(Theme *t) {
  th_defaults(t);
  th_read(t, th_minimal_ini, (int)sizeof(th_minimal_ini) - 1, 0);
}

/* A theme's folder name: letters, digits, space, - _ . (not first), at most
 * 31: never a way out of the themes folder. */
static int th_name_ok(const char *s, int n) {
  if (n <= 0 || n > 31 || s[0] == '.')
    return 0;
  for (int i = 0; i < n; i++) {
    int c = th_low((unsigned char)s[i]);
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_' || c == '.'))
      return 0;
  }
  return 1;
}
#endif
