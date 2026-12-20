/* 1.7+: the PS menu's art for the tracked game, included by main.c.
 *
 * The kernel plugin shows the game's picture (blurred, darkened) under
 * layers (../hide-livearea/menu_layers.h); until the plugin draws its own,
 * built-in English ones. When a game from the launcher is tracked, this
 * draws them (menu_draw.c) and hands them over (rtlMenuLayer): what the
 * theme asks for (1.3.0, theme.c: a theme.ini and its icons, or one of the
 * two built-in themes), in the system language. Text is drawn with the
 * Vita's own fonts (ScePvf, already loaded in SceShell: measured on
 * hardware), so any language works; the game's icon is
 * ur0:appmeta/<id>/icon0.png. A theme that can't be used gives way to the
 * built-in one; whatever else fails leaves the built-in English screen.
 *
 * Every ScePvf function is looked up by taiGetModuleExportFunc and only
 * called if found. Work memory: one 1 MB block for the time it takes
 * (SceShell allowed 1 MB on hardware; 2.7 MB was refused). */
/* The companion app includes this file too (ART_IN_APP, its src/preview.c),
 * to show what a theme looks like: it brings its own font calls, log_line,
 * rtlMenuLayer and so on. */
#include <psp2/kernel/sysmem.h>
#include <psp2/pvf.h>
#ifndef ART_IN_APP
#include <psp2/registrymgr.h>
/* gcc turns some loops and initialisers into memset/memcpy calls; this
 * plugin has no C library, so they go to SceLibKernel's. */
void *memset(void *d, int c, unsigned int n) { return sceClibMemset(d, c, n); }
void *memcpy(void *d, const void *s, unsigned int n) { return sceClibMemcpy(d, s, n); }
#endif

#define PNG_MAX_W 128 /* icons are 128 x 128; the output area holds that */
#define PNG_MAX_H 128
#include "png.c"
#include "menu_draw.c"

#define ART_MEM   0x100000
#define ART_HEAP  0x90000 /* the font library's (two fonts took 472 KB) */
#define ART_FILE  0x18000
#define ART_WORK  0x30000
#define ART_ICON  ML_ICON_BYTES
/* heap + file + work + icon = 928 KB, and the rest (96 KB): */
typedef struct {
  Theme theme;
  MdArt art;
  float acc[ML_W * 4]; /* md_band's */
  uint32_t icons[ML_ROWS][64 * 64];
  char ini[TH_FILE_MAX];
} ArtRest;
/* Once the icons are read, the work area holds the texts (MD_WORK_BYTES)
 * and the file area a band of a layer at a time. */
#define ART_BAND  24
_Static_assert(ART_HEAP + ART_FILE + ART_WORK + ART_ICON + sizeof(ArtRest) <= ART_MEM, "the PS menu's work memory");
_Static_assert(MD_WORK_BYTES <= ART_WORK && ART_BAND * ML_W * 4 <= ART_FILE, "the PS menu's work areas");
#define ART_BOLD 6.0f /* made bold by the library: only where there is no bold face */
#ifndef THEMES
#define THEMES DIR "/themes"
#endif

/* the rows, top to bottom, by system language (registry
 * /CONFIG/SYSTEM/language). "game" though it may be an app: clearer. */
static const char *const art_labels[20][3] = {
    {"ゲームを再開", "ゲームを終了", "LiveAreaに戻る"},              /* 0 Japanese */
    {"Resume game", "Quit game", "Go to LiveArea"},                  /* 1 English (US) */
    {"Reprendre le jeu", "Quitter le jeu", "Aller au LiveArea"},     /* 2 French */
    {"Reanudar juego", "Salir del juego", "Ir a LiveArea"},          /* 3 Spanish */
    {"Spiel fortsetzen", "Spiel beenden", "Zu LiveArea"},            /* 4 German */
    {"Riprendi il gioco", "Esci dal gioco", "Vai a LiveArea"},       /* 5 Italian */
    {"Spel hervatten", "Spel afsluiten", "Naar LiveArea"},           /* 6 Dutch */
    {"Retomar o jogo", "Sair do jogo", "Ir para LiveArea"},          /* 7 Portuguese */
    {"Продолжить игру", "Выйти из игры", "Перейти в LiveArea"},      /* 8 Russian */
    {"게임 계속하기", "게임 종료", "LiveArea로 이동"},                /* 9 Korean */
    {"繼續遊戲", "結束遊戲", "前往LiveArea"},                         /* 10 Chinese (trad.) */
    {"继续游戏", "退出游戏", "前往LiveArea"},                         /* 11 Chinese (simpl.) */
    {"Jatka peliä", "Lopeta peli", "Siirry LiveAreaan"},             /* 12 Finnish */
    {"Fortsätt spelet", "Avsluta spelet", "Gå till LiveArea"},       /* 13 Swedish */
    {"Genoptag spillet", "Afslut spillet", "Gå til LiveArea"},       /* 14 Danish */
    {"Fortsett spillet", "Avslutt spillet", "Gå til LiveArea"},      /* 15 Norwegian */
    {"Wznów grę", "Zakończ grę", "Przejdź do LiveArea"},             /* 16 Polish */
    {"Continuar jogo", "Sair do jogo", "Ir para LiveArea"},          /* 17 Portuguese (BR) */
    {"Resume game", "Quit game", "Go to LiveArea"},                  /* 18 English (UK) */
    {"Oyuna devam et", "Oyundan çık", "LiveArea'ya git"},            /* 19 Turkish */
};

/* 1.2.0: the heading "Game paused", then the button hints (confirm, back:
 * back resumes the game), by system language */
static const char *const art_min_text[20][3] = {
    {"一時停止中", "決定", "再開"},                       /* 0 Japanese */
    {"Game paused", "Choose", "Resume"},                  /* 1 English (US) */
    {"Jeu en pause", "Choisir", "Reprendre"},             /* 2 French */
    {"Juego en pausa", "Elegir", "Reanudar"},             /* 3 Spanish */
    {"Spiel pausiert", "Auswählen", "Fortsetzen"},        /* 4 German */
    {"Gioco in pausa", "Scegli", "Riprendi"},             /* 5 Italian */
    {"Spel gepauzeerd", "Kiezen", "Hervatten"},           /* 6 Dutch */
    {"Jogo em pausa", "Escolher", "Retomar"},             /* 7 Portuguese */
    {"Игра приостановлена", "Выбрать", "Продолжить"},     /* 8 Russian */
    {"게임 일시 정지", "선택", "계속하기"},               /* 9 Korean */
    {"遊戲已暫停", "選擇", "繼續"},                       /* 10 Chinese (traditional) */
    {"游戏已暂停", "选择", "继续"},                       /* 11 Chinese (simplified) */
    {"Peli tauolla", "Valitse", "Jatka"},                 /* 12 Finnish */
    {"Spelet är pausat", "Välj", "Fortsätt"},             /* 13 Swedish */
    {"Spillet er sat på pause", "Vælg", "Genoptag"},      /* 14 Danish */
    {"Spillet er satt på pause", "Velg", "Fortsett"},     /* 15 Norwegian */
    {"Gra wstrzymana", "Wybierz", "Wznów"},               /* 16 Polish */
    {"Jogo pausado", "Escolher", "Continuar"},            /* 17 Portuguese (Brazil) */
    {"Game paused", "Choose", "Resume"},                  /* 18 English (UK) */
    {"Oyun duraklatıldı", "Seç", "Devam et"},             /* 19 Turkish */
};

typedef ScePvfLibId (*ArtNewLib)(ScePvfInitRec *, ScePvfError *);
typedef ScePvfError (*ArtDoneLib)(ScePvfLibId);
typedef ScePvfError (*ArtSetEM)(ScePvfLibId, ScePvfFloat32);
typedef ScePvfError (*ArtSetRes)(ScePvfLibId, ScePvfFloat32, ScePvfFloat32);
typedef ScePvfFontId (*ArtOpenDef)(ScePvfLibId, ScePvfError *);
typedef ScePvfFontId (*ArtOpen)(ScePvfLibId, ScePvfFontIndex, ScePvfU32, ScePvfError *);
typedef ScePvfError (*ArtClose)(ScePvfFontId);
typedef ScePvfError (*ArtCharSize)(ScePvfFontId, ScePvfFloat32, ScePvfFloat32);
typedef ScePvfError (*ArtEmbolden)(ScePvfFontId, ScePvfFloat32);
typedef ScePvfBool (*ArtIsElem)(ScePvfFontId, ScePvfCharCode);
typedef ScePvfError (*ArtCharInfo)(ScePvfFontId, ScePvfCharCode, ScePvfCharInfo *);
typedef ScePvfError (*ArtGlyph)(ScePvfFontId, ScePvfCharCode, ScePvfUserImageBufferRec *);

static struct {
  ArtNewLib newlib;
  ArtDoneLib donelib;
  ArtSetEM setem;
  ArtSetRes setres;
  ArtOpenDef open_latin, open_jpn;
  ArtOpen open;
  ArtClose close;
  ArtCharSize charsize;
  ArtEmbolden embolden;
  ArtIsElem iselem;
  ArtCharInfo charinfo;
  ArtGlyph glyph;
  int found;
} apvf;

#ifndef ART_IN_APP
static int art_find(uint32_t nid, void *out) {
  uintptr_t a = 0;
  if (taiGetModuleExportFunc("SceLibPvf", 0x68D59260, nid, &a) < 0 || !a)
    return 0;
  *(uintptr_t *)out = a;
  return 1;
}

static int art_pvf_lookup(void) {
  if (apvf.found == 13)
    return 1;
  int n = 0;
  n += art_find(0x72E58672, &apvf.newlib);
  n += art_find(0xE17717EC, &apvf.donelib);
  n += art_find(0xDFB677C5, &apvf.setem);
  n += art_find(0xC4444FB3, &apvf.setres);
  n += art_find(0x9CBC1A46, &apvf.open_latin);
  n += art_find(0xFEEE373A, &apvf.open_jpn);
  n += art_find(0xE35434BB, &apvf.open);
  n += art_find(0xD282C23C, &apvf.close);
  n += art_find(0xF17ADE4D, &apvf.charsize);
  n += art_find(0x6E787722, &apvf.embolden);
  n += art_find(0x9F018F25, &apvf.iselem);
  n += art_find(0xA88EEDB0, &apvf.charinfo);
  n += art_find(0x37DA496A, &apvf.glyph);
  apvf.found = n;
  return n == 13;
}
#endif

/* the font library's memory: a bump heap in the work block, reset per art */
static char *art_heap;
static unsigned art_heap_used;
static ScePvfPointer art_alloc(ScePvfPointer u, ScePvfU32 n) {
  (void)u;
  n = (n + 15) & ~15u;
  if (art_heap_used + n > ART_HEAP)
    return NULL;
  void *p = art_heap + art_heap_used;
  art_heap_used += n;
  return p;
}
static ScePvfPointer art_realloc(ScePvfPointer u, ScePvfPointer old, ScePvfU32 n) {
  void *p = art_alloc(u, n);
  if (p && old) {
    unsigned room = (unsigned)((char *)p - (char *)old);
    sceClibMemcpy(p, old, n < room ? n : room);
  }
  return p;
}
static void art_free(ScePvfPointer u, ScePvfPointer p) {
  (void)u;
  (void)p;
}

/* fonts, opened as needed: Latin, Japanese (shared), Korean, Chinese */
enum { F_LATIN, F_JPN, F_KR, F_CN, F_N };
static ScePvfLibId art_lib;
static ScePvfFontId art_font[2][F_N]; /* regular, bold */
static int art_tried[2][F_N];

/* The system's bold faces (the font list, measured: 8 ltn4 sans bold, 2
 * jpn2 sans bold, 14 kr2 sans bold); Chinese has none (16 cn0 sans), and a
 * bold face that won't open falls back to the regular one: those two are
 * made bold by the library (art_synth), which looks softer. */
static int art_synth[2][F_N];
static int art_used_synth; /* the log: some text was made bold by the library */
static ScePvfFontId art_get_font(int bold, int k) {
  static const int bold_index[F_N] = {8, 2, 14, -1};
  if (!art_tried[bold][k]) {
    art_tried[bold][k] = 1;
    ScePvfError e = 0;
    ScePvfFontId f = NULL;
    art_synth[bold][k] = 0;
    if (bold && bold_index[k] >= 0)
      f = apvf.open(art_lib, bold_index[k], SCE_PVF_FILEBASEDSTREAM, &e);
    if (!f) {
      art_synth[bold][k] = bold;
      e = 0;
      f = k == F_LATIN ? apvf.open_latin(art_lib, &e)
          : k == F_JPN ? apvf.open_jpn(art_lib, &e)
                       : apvf.open(art_lib, k == F_KR ? 12 : 16, SCE_PVF_FILEBASEDSTREAM, &e);
    }
    art_font[bold][k] = f;
  }
  return art_font[bold][k];
}

static int utf8_decode(const char *s, unsigned short *cp, int max) {
  const unsigned char *p = (const unsigned char *)s;
  int n = 0;
  while (*p && n < max) {
    unsigned c = *p++;
    if (c >= 0xF0) { /* outside the fonts' 16-bit codes */
      return -1;
    } else if (c >= 0xE0 && p[0] && p[1]) {
      c = ((c & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F);
      p += 2;
    } else if (c >= 0xC0 && p[0]) {
      c = ((c & 0x1F) << 6) | (p[0] & 0x3F);
      p += 1;
    } else if (c >= 0x80) {
      return -1;
    }
    cp[n++] = (unsigned short)(c == '\n' || c == '\r' || c == '\t' ? ' ' : c);
  }
  return n;
}

/* The first font (in an order that suits the system language) with every
 * character, or NULL; *synth: it is to be made bold. */
static ScePvfFontId art_pick(const unsigned short *cp, int n, int lang, int bold, int *synth) {
  int order[F_N] = {F_LATIN, F_JPN, F_KR, F_CN};
  if (lang == 9) {
    order[1] = F_KR;
    order[2] = F_JPN;
  } else if (lang == 10 || lang == 11) {
    order[1] = F_CN;
    order[3] = F_KR;
    order[2] = F_JPN;
  }
  for (int k = 0; k < F_N; k++) {
    ScePvfFontId f = art_get_font(bold, order[k]);
    if (!f)
      continue;
    int all = 1;
    for (int i = 0; i < n && all; i++)
      if (cp[i] != ' ' && !apvf.iselem(f, cp[i]))
        all = 0;
    if (all) {
      *synth = art_synth[bold][order[k]];
      return f;
    }
  }
  return NULL;
}

static int art_adv(ScePvfFontId f, unsigned short c) {
  ScePvfCharInfo ci;
  sceClibMemset(&ci, 0, sizeof(ci));
  if (apvf.charinfo(f, c, &ci) < 0)
    return 0;
  return (int)(ci.glyphMetrics.horizontalAdvance64 >> 6);
}

/* Draws `s` centred in an aw x ah 8-bit buffer (cleared first), on the
 * baseline, size in tenths; wider than maxw is cut with an ellipsis (maxw
 * 0: never cut). Its width, or < 0 (no font has it). ctx: the system
 * language (menu_draw.c, MdTextFn). */
static int art_text(void *ctx, const char *s, int size10, int bold, unsigned char *a, int aw, int ah, int base,
                    int maxw) {
  int lang = *(const int *)ctx, synth = 0;
  float size = size10 / 10.0f;
  unsigned short cp[160];
  int n = utf8_decode(s, cp, 156);
  if (n <= 0)
    return -1;
  sceClibMemset(a, 0, (SceSize)(aw * ah));
  ScePvfFontId f = art_pick(cp, n, lang, bold, &synth);
  if (!f)
    return -2;
  apvf.charsize(f, size, size);
  apvf.embolden(f, synth ? ART_BOLD : 0.0f);
  art_used_synth |= synth;
  int w = 0;
  for (int i = 0; i < n; i++)
    w += art_adv(f, cp[i]);
  if (maxw > 0 && w > maxw) { /* cut, and end with an ellipsis */
    unsigned short ell = apvf.iselem(f, 0x2026) ? 0x2026 : '.';
    int ew = art_adv(f, ell) * (ell == '.' ? 3 : 1);
    while (n > 0 && w + ew > maxw)
      w -= art_adv(f, cp[--n]);
    while (n > 0 && cp[n - 1] == ' ')
      w -= art_adv(f, cp[--n]);
    for (int k = 0; k < (ell == '.' ? 3 : 1) && n < 159; k++)
      cp[n++] = ell;
    w += ew;
  }
  int x = (aw - w) / 2;
  for (int i = 0; i < n; i++) {
    ScePvfUserImageBufferRec b;
    sceClibMemset(&b, 0, sizeof(b));
    b.pixelFormat = SCE_PVF_USERIMAGE_DIRECT8;
    b.xPos64 = x << 6;
    b.yPos64 = base << 6;
    b.rect.width = (ScePvfU16)aw;
    b.rect.height = (ScePvfU16)ah;
    b.bytesPerLine = (ScePvfU16)aw;
    b.buffer = a;
    if (cp[i] != ' ')
      apvf.glyph(f, cp[i], &b);
    x += art_adv(f, cp[i]);
  }
  /* steeper edges: the library's soft edge pixels (alpha 40..215) spread
   * over 0..255 (chosen on the Vita, 1.2.0-dev9: crisper than as drawn) */
  for (int i = 0; i < aw * ah; i++) {
    int v = a[i];
    if (v) {
      v = (v - 40) * 255 / 175;
      a[i] = (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
  }
  return w;
}

static int art_read(const char *path, unsigned char *buf, int cap) {
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return -1;
  int n = sceIoRead(fd, buf, (SceSize)cap);
  sceIoClose(fd);
  return n >= cap ? -1 : n; /* too big: not ours to guess */
}

/* The title from param.sfo: TITLE_<lang> if there is one, else TITLE. */
static int art_title(const char *id, int lang, unsigned char *buf, int cap, char *out, int outcap) {
  char path[64];
  sceClibSnprintf(path, sizeof(path), "ux0:app/%s/sce_sys/param.sfo", id);
  int n = art_read(path, buf, cap);
  if (n < 20 || buf[0] != 0 || buf[1] != 'P' || buf[2] != 'S' || buf[3] != 'F')
    return -1;
  unsigned kt = buf[8] | buf[9] << 8 | buf[10] << 16 | (unsigned)buf[11] << 24;
  unsigned dt = buf[12] | buf[13] << 8 | buf[14] << 16 | (unsigned)buf[15] << 24;
  unsigned cnt = buf[16] | buf[17] << 8 | buf[18] << 16 | (unsigned)buf[19] << 24;
  char want[12];
  sceClibSnprintf(want, sizeof(want), "TITLE_%02d", lang);
  int best = 0; /* 2: TITLE_<lang>, 1: TITLE */
  for (unsigned i = 0; i < cnt && 20 + 16 * (i + 1) <= (unsigned)n; i++) {
    const unsigned char *e = buf + 20 + 16 * i;
    unsigned ko = e[0] | e[1] << 8, len = e[4] | e[5] << 8 | e[6] << 16 | (unsigned)e[7] << 24;
    unsigned dof = e[12] | e[13] << 8 | e[14] << 16 | (unsigned)e[15] << 24;
    if (kt + ko >= (unsigned)n || dt + dof + len > (unsigned)n)
      continue;
    const char *key = (const char *)buf + kt + ko;
    int rank = !sceClibStrncmp(key, want, 9) && key[8] == 0 ? 2 : !sceClibStrncmp(key, "TITLE", 6) ? 1 : 0;
    if (rank > best) {
      best = rank;
      int l = (int)len < outcap - 1 ? (int)len : outcap - 1;
      sceClibMemcpy(out, buf + dt + dof, (SceSize)l);
      out[l] = 0;
    }
  }
  return best ? 0 : -1;
}


/* A PNG (at most 128 x 128) into the work area's second half, as RGBA. */
static int art_png(const char *path, unsigned char *file, unsigned char *work, int *w, int *h) {
  int n = art_read(path, file, ART_FILE);
  if (n <= 0)
    return -1;
  int r = png_decode(file, (unsigned)n, work, ART_WORK / 2, work + ART_WORK / 2, w, h);
  return r < 0 ? -10 + r : 0; /* -11 .. -18: the decoder's step */
}

/* The game's icon, S x S with round corners, premultiplied (the edge and
 * the icon's own transparency let the background through). */
static int art_icon(const char *id, unsigned char *file, unsigned char *work, uint32_t *icon, int S, int radius) {
  char path[64];
  sceClibSnprintf(path, sizeof(path), "ur0:appmeta/%s/icon0.png", id);
  int w = 0, h = 0, r = art_png(path, file, work, &w, &h);
  if (r < 0)
    return r;
  const unsigned char *rgba = work + ART_WORK / 2;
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
  return 0;
}

/* A theme's button icon, scaled to S x S (its shape kept), premultiplied. */
static int art_button_icon(const char *theme, const char *what, unsigned char *file, unsigned char *work,
                           uint32_t *out, int S) {
  char path[128];
  sceClibSnprintf(path, sizeof(path), "%s/%s/icon_%s.png", THEMES, theme, what);
  int w = 0, h = 0, r = art_png(path, file, work, &w, &h);
  if (r < 0)
    return r;
  const unsigned char *rgba = work + ART_WORK / 2;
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
  return 0;
}

/* Draws layer L or F a band at a time and hands each over; 0 or < 0. */
static int art_bands(int highlight, const MdArt *art, uint32_t *band, float *acc) {
  for (int y = 0; y < ML_H; y += ART_BAND) {
    int n = ML_H - y < ART_BAND ? ML_H - y : ART_BAND;
    md_band(band, y, n, highlight, art, acc);
    int r = rtlMenuLayer(highlight ? RTL_MENU_LAYER_F2 : RTL_MENU_LAYER_L2, y, n, band);
    if (r < 0)
      return r;
  }
  return 0;
}

/* Draws rest->theme for `id` and hands it over: 0, or < 0 with the reason
 * logged (the built-in English screen is then in place). name: for the log;
 * folder: where its icons are, or NULL. */
static int art_theme(const char *id, const char *name, const char *folder, unsigned char *m, ArtRest *rest, int lang) {
  static const char *const what[ML_ROWS] = {"resume", "quit", "livearea"};
  const Theme *t = &rest->theme;
  SceUInt64 t0 = now_ms();
  unsigned char *file = m + ART_HEAP, *work = file + ART_FILE;
  uint32_t *icon = (uint32_t *)(work + ART_WORK);
  const uint32_t *icons[ML_ROWS] = {NULL, NULL, NULL};
  if (rtlMenuLayer(RTL_MENU_LAYER_BUILTIN, 0, 0, NULL) < 0)
    return -1;
  int icon_r = 0;
  if (t->icon.show) {
    icon_r = art_icon(id, file, work, icon, t->icon.size, t->icon.radius);
    if (!icon_r)
      icon_r = rtlMenuLayer(RTL_MENU_LAYER_ICON, t->icon.size, 0, icon);
  }
  if (t->icons.show && folder)
    for (int k = 0; k < ML_ROWS; k++) {
      int r = art_button_icon(folder, what[k], file, work, rest->icons[k], t->icons.size);
      if (!r)
        icons[k] = rest->icons[k];
      else
        log_line("PS menu: theme %s: icon_%s.png not used (%d; a PNG of at most 128 x 128)", name, what[k], r);
    }
  char title[256];
  title[0] = 0;
  if (t->head.mode == TH_HEAD_GAME && (art_title(id, lang, work, ART_WORK, title, sizeof(title)) < 0 || !title[1]))
    title[0] = 0;

  art_heap = (char *)m;
  art_heap_used = 0;
  art_used_synth = 0;
  ScePvfInitRec init;
  sceClibMemset(&init, 0, sizeof(init));
  init.maxNumFonts = 2 * F_N;
  init.allocFunc = art_alloc;
  init.reallocFunc = art_realloc;
  init.freeFunc = art_free;
  ScePvfError e = 0;
  art_lib = art_pvf_lookup() ? apvf.newlib(&init, &e) : NULL;
  if (!art_lib) {
    log_line("PS menu: no fonts (%d of 13 functions): built-in English menu", apvf.found);
    return -2;
  }
  apvf.setem(art_lib, 72.0f / (10.0f * 25.4f));
  apvf.setres(art_lib, 72.0f, 72.0f);
  sceClibMemset(art_font, 0, sizeof(art_font));
  sceClibMemset(art_tried, 0, sizeof(art_tried));
  int assign = 1;
  if (sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "button_assign", &assign) < 0)
    assign = 1;
  const char *texts[6];
  for (int k = 0; k < 3; k++) {
    texts[k] = art_labels[lang][k];
    texts[3 + k] = art_min_text[lang][k];
  }
  int r = md_layout(&rest->art, t, title, texts, assign == 0, icons, art_text, &lang, work);
  for (int b = 0; b < 2; b++)
    for (int k = 0; k < F_N; k++)
      if (art_font[b][k])
        apvf.close(art_font[b][k]);
  apvf.donelib(art_lib);
  art_lib = NULL;
  if (r < 0) {
    log_line("PS menu: theme %s can't be used: %s", name, rest->art.why);
    return r;
  }
  if (icon_r < 0)
    rest->art.sc.icon[2] = 0;
  r = art_bands(0, &rest->art, (uint32_t *)file, rest->acc);
  if (r >= 0)
    r = art_bands(1, &rest->art, (uint32_t *)file, rest->acc);
  if (r >= 0)
    r = rtlMenuLayer(RTL_MENU_LAYER_SCENE, 0, sizeof(MlScene), &rest->art.sc);
  if (r < 0) {
    rtlMenuLayer(RTL_MENU_LAYER_BUILTIN, 0, 0, NULL); /* not half of one */
    log_line(r == -6 ? "PS menu: theme %s can't be used: too much detail to keep (icons not tinted, many colours)"
                     : "PS menu: theme %s not taken (%d)",
             name, r);
    return r;
  }
  log_line("PS menu: art for %s: theme %s, icon %s (%d), name %s, text size %d.%d%s (language %d, font memory %u KB, "
           "kept %d KB, %u ms)",
           id, name, !t->icon.show ? "off" : icon_r ? "none" : "yes", icon_r,
           t->head.mode != TH_HEAD_GAME ? "off" : rest->art.head.px ? "yes" : "none", rest->art.label_size / 10,
           rest->art.label_size % 10, art_used_synth ? ", made-up bold used" : "", lang, art_heap_used / 1024,
           (rtlMenuInfo(11) + 1023) / 1024, (unsigned)(now_ms() - t0));
  return 0;
}

/* The theme in this folder for `id`: 0, or < 0 if there is none or it can't
 * be used. must: say so when there is none. */
static int art_folder(const char *id, const char *name, int must, unsigned char *m, ArtRest *rest, int lang) {
  char path[96];
  sceClibSnprintf(path, sizeof(path), "%s/%s/theme.ini", THEMES, name);
  int n = read_text(path, rest->ini, TH_FILE_MAX), bad_line = 0;
  if (n < 0) {
    if (must)
      log_line("PS menu: no %s", path);
    return -1;
  }
  th_defaults(&rest->theme);
  rest->theme.lang = lang; /* for its text_xx */
  int bad = th_read(&rest->theme, rest->ini, n, &bad_line);
  if (bad)
    log_line("PS menu: theme %s: %d setting(s) not understood, the first in line %d", name, bad, bad_line);
  return art_theme(id, name, name, m, rest, lang);
}

#ifndef ART_IN_APP
/* Builds the art for `id` and hands it over. The first that can be used of:
 * the launcher's own theme (a folder named after `launcher`, "" for none
 * wanted), the one chosen (`theme`, "" for none), and the built-in ones,
 * style 1 Minimal, else Full. */
static void menu_art(const char *id, int style, const char *theme, const char *launcher) {
  int lang = 1;
  if (sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "language", &lang) < 0 || lang < 0 || lang > 19)
    lang = 1;
  SceUID mem = sceKernelAllocMemBlock("rtl_ps_menu_art", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, ART_MEM, NULL);
  void *base = NULL;
  if (mem < 0 || sceKernelGetMemBlockBase(mem, &base) < 0) {
    if (mem >= 0)
      sceKernelFreeMemBlock(mem);
    log_line("PS menu: no memory for %s's art (0x%08X)", id, (unsigned)mem);
    return;
  }
  ArtRest *rest = (ArtRest *)((unsigned char *)base + ART_HEAP + ART_FILE + ART_WORK + ART_ICON);
  if (th_same("Full", 4, theme) || th_same("Minimal", 7, theme)) { /* the built-in ones by name */
    style = !th_same("Full", 4, theme);
    theme = "";
  }
  int done = -1;
  if (launcher[0])
    done = art_folder(id, launcher, 0, base, rest, lang);
  if (done < 0 && theme[0])
    done = art_folder(id, theme, 1, base, rest, lang);
  if (done < 0) {
    style ? th_minimal(&rest->theme) : th_defaults(&rest->theme);
    art_theme(id, style ? "Minimal" : "Full", NULL, base, rest, lang);
  }
  sceKernelFreeMemBlock(mem);
}
#endif
