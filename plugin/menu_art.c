/* 1.7+: the PS menu's art for the tracked game, included by main.c.
 *
 * The kernel plugin shows the game's picture (blurred, darkened) under
 * layers (../hide-livearea/menu_layers.h); until the plugin draws its own,
 * built-in English ones. When a game from the launcher is tracked, this
 * draws them (menu_draw.c) and hands them over (rtlMenuLayer): the game's
 * icon in a circle, its name, and the rows Resume game, Quit game, Go to
 * LiveArea in the system language, never cut (the rows widen instead). Text is drawn with the Vita's own
 * fonts (ScePvf, already loaded in SceShell: measured on hardware), so any
 * language works; the icon is ur0:appmeta/<id>/icon0.png. Whatever fails
 * stays as the built-in screen draws it.
 *
 * Every ScePvf function is looked up by taiGetModuleExportFunc and only
 * called if found. Work memory: one 1 MB block for the time it takes
 * (SceShell allowed 1 MB on hardware; 2.7 MB was refused). */
#include <psp2/kernel/sysmem.h>
#include <psp2/pvf.h>
#include <psp2/registrymgr.h>
/* gcc turns some loops and initialisers into memset/memcpy calls; this
 * plugin has no C library, so they go to SceLibKernel's. */
void *memset(void *d, int c, unsigned int n) { return sceClibMemset(d, c, n); }
void *memcpy(void *d, const void *s, unsigned int n) { return sceClibMemcpy(d, s, n); }

#define PNG_MAX_W 128 /* icons are 128 x 128; the output area holds that */
#define PNG_MAX_H 128
#include "png.c"
#include "menu_draw.c"

#define ART_MEM   0x100000
#define ART_HEAP  0x90000 /* the font library's (two fonts took 472 KB) */
#define ART_FILE  0x18000
#define ART_WORK  0x30000
#define ART_ICON  ML_ICON_BYTES
/* heap + file + work + icon = 928 KB. Once the icon is handed over, the
 * work area holds the name and the three labels (151 KB) and the file area
 * a band of a layer at a time (40 rows, 77 KB). */
#define ART_BAND  40
#define NAME_SIZE  22.0f /* measured: size 14 drew 11 px capitals */
#define NAME_BOLD  6.0f /* only where there is no bold face */
#define LABEL_SIZE 21.0f
#define LABEL_BOLD 6.0f
#define HINT_SIZE  17.5f /* 1.2.0 minimal style: the button hints */
#define TITLE_SIZE 25.0f /* and its title */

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

/* 1.2.0 minimal style: the title, then the button hints (confirm, back:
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
static int art_lib_ok;
static ScePvfFontId art_font[F_N];
static int art_tried[F_N];

/* The system's bold faces (the font list, measured: 8 ltn4 sans bold, 2
 * jpn2 sans bold, 14 kr2 sans bold); Chinese has none (16 cn0 sans), and a
 * bold face that won't open falls back to the regular one: those two are
 * made bold by the library (art_synth), which looks softer. */
static int art_synth[F_N];
static int art_used_synth; /* the log: some text was made bold by the library */
static ScePvfFontId art_get_font(int k) {
  static const int bold_index[F_N] = {8, 2, 14, -1};
  if (!art_tried[k]) {
    art_tried[k] = 1;
    ScePvfError e = 0;
    art_font[k] = NULL;
    art_synth[k] = 0;
    if (bold_index[k] >= 0)
      art_font[k] = apvf.open(art_lib, bold_index[k], SCE_PVF_FILEBASEDSTREAM, &e);
    if (!art_font[k]) {
      art_synth[k] = 1;
      e = 0;
      art_font[k] = k == F_LATIN ? apvf.open_latin(art_lib, &e)
                  : k == F_JPN   ? apvf.open_jpn(art_lib, &e)
                                 : apvf.open(art_lib, k == F_KR ? 12 : 16, SCE_PVF_FILEBASEDSTREAM, &e);
    }
  }
  return art_font[k];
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
 * character, or NULL. */
static ScePvfFontId art_pick(const unsigned short *cp, int n, int lang) {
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
    ScePvfFontId f = art_get_font(order[k]);
    if (!f)
      continue;
    int all = 1;
    for (int i = 0; i < n && all; i++)
      if (cp[i] != ' ' && !apvf.iselem(f, cp[i]))
        all = 0;
    if (all)
      return f;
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
 * baseline; wider than maxw is cut with an ellipsis (maxw 0: never cut).
 * Its width, or < 0 (no font has it). */
static int art_text(const char *s, float size, float bold, int lang, unsigned char *a, int aw, int ah, int base,
                    int maxw) {
  unsigned short cp[160];
  int n = utf8_decode(s, cp, 156);
  if (n <= 0)
    return -1;
  sceClibMemset(a, 0, (SceSize)(aw * ah));
  ScePvfFontId f = art_pick(cp, n, lang);
  if (!f)
    return -2;
  apvf.charsize(f, size, size);
  int synth = 1;
  for (int k = 0; k < F_N; k++)
    if (art_font[k] == f)
      synth = art_synth[k];
  apvf.embolden(f, synth ? bold : 0.0f);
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


/* The icon in a circle, 128 x 128, premultiplied (the circle's edge and
 * the icon's own transparency let the background through). */
static int art_icon(const char *id, unsigned char *file, unsigned char *work, uint32_t *icon) {
  char path[64];
  sceClibSnprintf(path, sizeof(path), "ur0:appmeta/%s/icon0.png", id);
  int n = art_read(path, file, ART_FILE);
  if (n <= 0)
    return -1;
  int w = 0, h = 0;
  /* the decoded image goes in the work area's second half */
  unsigned char *rgba = work + ART_WORK / 2;
  int pr = png_decode(file, (unsigned)n, work, ART_WORK / 2, rgba, &w, &h);
  if (pr < 0)
    return -10 + pr; /* -11 .. -18: the decoder's step */
  const int S = ML_ICON_S;
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      int in = 0; /* 4 x 4 samples inside the circle */
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          int dx = (x * 4 + sx) * 2 + 1 - S * 4, dy = (y * 4 + sy) * 2 + 1 - S * 4;
          in += dx * dx + dy * dy <= S * S * 16;
        }
      const unsigned char *p = rgba + ((y * h / S) * w + (x * w / S)) * 4;
      unsigned a = (unsigned)p[3] * (unsigned)in / 16;
      icon[y * S + x] = (a << 24) | ((p[2] * a / 255) << 16) | ((p[1] * a / 255) << 8) | (p[0] * a / 255);
    }
  return 0;
}

static int art_layer(int which, int y, int rows, const void *px) {
  return rtlMenuLayer(which, y, rows, px);
}

/* Draws layer L or F a band at a time and hands each over; 0 or < 0. */
static int art_bands(int which, const MdArt *art, unsigned char *band) {
  int y0 = which == RTL_MENU_LAYER_L ? ML_L_Y0 : ML_F_Y0, h = which == RTL_MENU_LAYER_L ? ML_L_H : ML_F_H;
  for (int y = 0; y < h; y += ART_BAND) {
    int n = h - y < ART_BAND ? h - y : ART_BAND;
    (art->style ? md_band_min : md_band)(band, y0 + y, n, which == RTL_MENU_LAYER_F, art);
    int r = art_layer(which, y0 + y, n, band);
    if (r < 0)
      return r;
  }
  return 0;
}

/* Builds the art for `id` and hands it over; logs what it got. style 1:
 * the minimal one (no icon or name, one row, hints), if the kernel plugin
 * has it (0x010F) and the labels fit on one row; else the usual one. */
static void menu_art(const char *id, int style) {
  SceUInt64 t0 = now_ms();
  if (art_layer(RTL_MENU_LAYER_BUILTIN, 0, 0, NULL) < 0) /* the built-in screen again */
    return;
  int lang = 1;
  if (sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "language", &lang) < 0 || lang < 0 || lang > 19)
    lang = 1;
  SceUID mem = sceKernelAllocMemBlock("rtl_ps_menu_art", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, ART_MEM, NULL);
  void *base = NULL;
  if (mem < 0 || sceKernelGetMemBlockBase(mem, &base) < 0) {
    log_line("PS menu: no memory for %s's art (0x%08X)", id, (unsigned)mem);
    return;
  }
  unsigned char *m = base;
  art_heap = (char *)m;
  unsigned char *file = m + ART_HEAP, *work = file + ART_FILE;
  uint32_t *icon = (uint32_t *)(work + ART_WORK);
  int icon_r = style ? -100 : art_icon(id, file, work, icon), icon_p = -100, name_w = -100;
  int lab_w[3] = {-100, -100, -100}, hint_w[2] = {-100, -100};
  int l_r = -100, f_r = -100, span_r = -100, items_r = 0;
  if (!icon_r)
    icon_p = art_layer(RTL_MENU_LAYER_ICON, 0, 0, icon);

  char title[256];
  title[0] = 0;
  MdArt art;
  sceClibMemset(&art, 0, sizeof(art));
  if (art_pvf_lookup()) {
    ScePvfInitRec init;
    sceClibMemset(&init, 0, sizeof(init));
    init.maxNumFonts = F_N;
    init.allocFunc = art_alloc;
    init.reallocFunc = art_realloc;
    init.freeFunc = art_free;
    art_heap_used = 0;
    ScePvfError e = 0;
    art_lib = apvf.newlib(&init, &e);
    art_lib_ok = art_lib != NULL;
    art_used_synth = 0;
    if (art_lib) {
      apvf.setem(art_lib, 72.0f / (10.0f * 25.4f));
      apvf.setres(art_lib, 72.0f, 72.0f);
      for (int k = 0; k < F_N; k++) {
        art_font[k] = NULL;
        art_tried[k] = 0;
      }
      /* the icon is handed over: work now holds the name and labels */
      unsigned char *name = work, *lab = work + ML_W * ML_NAME_H;
      unsigned char *hint = lab + ML_ROWS * MD_LABEL_W * MD_LABEL_H; /* 2 x 400 x 32 after the labels */
      if (!style && !art_title(id, lang, work, ART_WORK, title, sizeof(title)) && title[0] && title[1]) {
        name_w = art_text(title, NAME_SIZE, NAME_BOLD, lang, name, ML_W, ML_NAME_H, 29, 880);
        if (name_w >= 0)
          art.name = name;
      }
      int widest = -1;
      for (int r = 0; r < ML_ROWS; r++) {
        unsigned char *a = lab + r * MD_LABEL_W * MD_LABEL_H;
        lab_w[r] = art_text(art_labels[lang][r], LABEL_SIZE, LABEL_BOLD, lang, a, MD_LABEL_W, MD_LABEL_H, 28, 0);
        if (lab_w[r] >= 0) {
          art.label[r] = a;
          if (lab_w[r] > widest)
            widest = lab_w[r];
        }
      }
      if (style) {
        int a = 1;
        if (sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "button_assign", &a) < 0)
          a = 1;
        art.confirm_circle = a == 0;
        for (int k = 0; k < 2; k++) {
          unsigned char *h = hint + k * MD_HINT_W * ML_MIN_HINT_H;
          hint_w[k] = art_text(art_min_text[lang][1 + k], HINT_SIZE, LABEL_BOLD, lang, h, MD_HINT_W, ML_MIN_HINT_H, 24, 0);
          if (hint_w[k] >= 0) {
            art.hint[k] = h;
            art.hw[k] = hint_w[k];
          }
        }
        name_w = art_text(art_min_text[lang][0], TITLE_SIZE, NAME_BOLD, lang, name, ML_W, ML_NAME_H, 29, 880);
        if (name_w >= 0)
          art.name = name; /* the title, where the name goes in the usual style */
        for (int r = 0; r < ML_ROWS; r++)
          art.lw[r] = lab_w[r];
        art.style = 1;
        if (!art.label[0] || !art.label[1] || !art.label[2] || md_min_layout(&art) < 0) {
          art.style = 0; /* the usual rows, without icon or name */
          art.name = NULL;
        }
      }
      for (int k = 0; k < F_N; k++)
        if (art_font[k])
          apvf.close(art_font[k]);
      apvf.donelib(art_lib);
      art_lib = NULL;
      /* every label, or the built-in English rows stay */
      if (art.label[0] && art.label[1] && art.label[2]) {
        if (!art.style)
          md_row_span(widest, &art.x0, &art.x1);
        l_r = art_bands(RTL_MENU_LAYER_L, &art, file);
        f_r = l_r < 0 ? -100 : art_bands(RTL_MENU_LAYER_F, &art, file);
        if (art.style && f_r >= 0)
          items_r = art_layer(RTL_MENU_LAYER_ITEMS, 1, 0, art.ix);
        span_r = f_r < 0 || items_r < 0 ? -100 : art_layer(RTL_MENU_LAYER_SPAN, art.x0, art.x1, NULL);
        if (l_r < 0 || f_r < 0 || span_r < 0)
          art_layer(RTL_MENU_LAYER_BUILTIN, 0, 0, NULL); /* not half of one */
      }
    }
  }
  sceKernelFreeMemBlock(mem);
  /* the steps only when something was not drawn, for a bug report */
  if (icon_p != 0 || name_w < 0 || l_r != 0 || span_r != 0 || !art_lib_ok)
    log_line("PS menu: art steps: icon %d/%d; title \"%.60s\" width %d; labels %d/%d/%d; layers %d/%d/%d "
           "(rows %d..%d); fonts %d (newlib %s)%s",
           icon_r, icon_p, title, name_w, lab_w[0], lab_w[1], lab_w[2], l_r, f_r, span_r, art.x0, art.x1,
           apvf.found, art_lib_ok ? "ok" : "failed", art_used_synth ? "; made-up bold used" : "");
  if (style && (!art.style || items_r != 0))
    log_line("PS menu: minimal style not drawn (hints %d/%d, one row %s, kernel %d): usual rows", hint_w[0],
             hint_w[1], art.style ? "fits" : "too wide", items_r);
  log_line("PS menu: art for %s: %s, icon %s, name %s, rows %s (language %d, font memory %u KB, %u ms)", id,
           art.style && span_r == 0 ? "minimal" : "full", icon_p == 0 ? "yes" : "none",
           name_w >= 0 && l_r == 0 ? "yes" : "none", span_r == 0 ? "yes" : "built-in English", lang,
           art_heap_used / 1024, (unsigned)(now_ms() - t0));
}
