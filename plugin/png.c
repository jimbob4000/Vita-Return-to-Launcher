/* A small PNG decoder for the PS menu's game icon (ur0:appmeta/<id>/icon0.png):
 * 8-bit greyscale, RGB, palette (with tRNS), grey+alpha and RGBA, plain or
 * interlaced (Adam7). Output: RGBA, 4 bytes a pixel. No allocation: the
 * caller passes the work buffers. Plain C, so it is tested on the host
 * against real icons (test/png_test.c). Returns 0, or < 0 on anything it
 * does not handle (the menu then shows no icon). */

#ifndef PNG_MAX_W
#define PNG_MAX_W 256 /* out must hold PNG_MAX_W x PNG_MAX_H x 4 */
#define PNG_MAX_H 256
#endif

/* ---- inflate (RFC 1951), into a fixed output buffer */
typedef struct {
  const unsigned char *in;
  unsigned in_len, pos, bit, nbits;
  unsigned char *out;
  unsigned out_len, out_pos;
  int err;
} Inf;

static unsigned inf_bits(Inf *s, int n) {
  while ((int)s->nbits < n) {
    if (s->pos >= s->in_len) {
      s->err = 1;
      return 0;
    }
    s->bit |= (unsigned)s->in[s->pos++] << s->nbits;
    s->nbits += 8;
  }
  unsigned v = s->bit & ((1u << n) - 1);
  s->bit >>= n;
  s->nbits -= n;
  return v;
}

typedef struct {
  unsigned short count[16];
  unsigned short sym[320];
} Huff;

static int huff_build(Huff *h, const unsigned char *len, int n) {
  unsigned short offs[16];
  for (int i = 0; i < 16; i++)
    h->count[i] = 0;
  for (int i = 0; i < n; i++)
    h->count[len[i]]++;
  h->count[0] = 0;
  offs[1] = 0;
  for (int i = 1; i < 15; i++)
    offs[i + 1] = offs[i] + h->count[i];
  for (int i = 0; i < n; i++)
    if (len[i])
      h->sym[offs[len[i]]++] = (unsigned short)i;
  return 0;
}

static int huff_decode(Inf *s, const Huff *h) {
  int code = 0, first = 0, index = 0;
  for (int len = 1; len < 16; len++) {
    code |= (int)inf_bits(s, 1);
    int count = h->count[len];
    if (code - count < first)
      return h->sym[index + (code - first)];
    index += count;
    first += count;
    first <<= 1;
    code <<= 1;
    if (s->err)
      return -1;
  }
  s->err = 1;
  return -1;
}

static const unsigned short len_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                            35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const unsigned char len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                            2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const unsigned short dist_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
                                             193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
                                             6145, 8193, 12289, 16385, 24577};
static const unsigned char dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
                                             6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static int inf_codes(Inf *s, const Huff *lit, const Huff *dist) {
  for (;;) {
    int sym = huff_decode(s, lit);
    if (s->err || sym < 0)
      return -1;
    if (sym < 256) {
      if (s->out_pos >= s->out_len)
        return -1;
      s->out[s->out_pos++] = (unsigned char)sym;
    } else if (sym == 256) {
      return 0;
    } else {
      sym -= 257;
      if (sym >= 29)
        return -1;
      unsigned len = len_base[sym] + inf_bits(s, len_extra[sym]);
      int ds = huff_decode(s, dist);
      if (s->err || ds < 0 || ds >= 30)
        return -1;
      unsigned d = dist_base[ds] + inf_bits(s, dist_extra[ds]);
      if (s->err || d > s->out_pos || s->out_pos + len > s->out_len)
        return -1;
      for (unsigned i = 0; i < len; i++, s->out_pos++)
        s->out[s->out_pos] = s->out[s->out_pos - d];
    }
  }
}

static int inflate_raw(Inf *s) {
  static Huff lit, dist; /* one decode at a time (the worker thread) */
  unsigned char lens[320];
  int last;
  do {
    last = (int)inf_bits(s, 1);
    int type = (int)inf_bits(s, 2);
    if (s->err)
      return -1;
    if (type == 0) {
      s->bit = 0;
      s->nbits = 0; /* to a byte boundary */
      if (s->pos + 4 > s->in_len)
        return -1;
      unsigned len = s->in[s->pos] | (s->in[s->pos + 1] << 8);
      s->pos += 4;
      if (s->pos + len > s->in_len || s->out_pos + len > s->out_len)
        return -1;
      for (unsigned i = 0; i < len; i++)
        s->out[s->out_pos++] = s->in[s->pos++];
      continue;
    }
    if (type == 1) {
      int i = 0;
      for (; i < 144; i++) lens[i] = 8;
      for (; i < 256; i++) lens[i] = 9;
      for (; i < 280; i++) lens[i] = 7;
      for (; i < 288; i++) lens[i] = 8;
      huff_build(&lit, lens, 288);
      for (i = 0; i < 30; i++) lens[i] = 5;
      huff_build(&dist, lens, 30);
    } else if (type == 2) {
      static const unsigned char order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
      int nlen = (int)inf_bits(s, 5) + 257, ndist = (int)inf_bits(s, 5) + 1, ncode = (int)inf_bits(s, 4) + 4;
      if (s->err || nlen > 286 || ndist > 30)
        return -1;
      for (int i = 0; i < 19; i++)
        lens[i] = 0;
      for (int i = 0; i < ncode; i++)
        lens[order[i]] = (unsigned char)inf_bits(s, 3);
      Huff code;
      huff_build(&code, lens, 19);
      int n = 0;
      while (n < nlen + ndist) {
        int sym = huff_decode(s, &code);
        if (s->err || sym < 0)
          return -1;
        if (sym < 16) {
          lens[n++] = (unsigned char)sym;
        } else {
          int rep, val = 0;
          if (sym == 16) {
            if (!n)
              return -1;
            val = lens[n - 1];
            rep = 3 + (int)inf_bits(s, 2);
          } else if (sym == 17) {
            rep = 3 + (int)inf_bits(s, 3);
          } else {
            rep = 11 + (int)inf_bits(s, 7);
          }
          if (s->err || n + rep > nlen + ndist)
            return -1;
          while (rep--)
            lens[n++] = (unsigned char)val;
        }
      }
      huff_build(&lit, lens, nlen);
      huff_build(&dist, lens + nlen, ndist);
    } else {
      return -1;
    }
    if (inf_codes(s, &lit, &dist) < 0)
      return -1;
  } while (!last);
  return 0;
}

/* ---- PNG */
static int tag4(const unsigned char *t, const char *n) {
  return t[0] == n[0] && t[1] == n[1] && t[2] == n[2] && t[3] == n[3];
}

static unsigned be32(const unsigned char *p) {
  return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) | ((unsigned)p[2] << 8) | p[3];
}

static int paeth(int a, int b, int c) {
  int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
  return (pa <= pb && pa <= pc) ? a : pb <= pc ? b : c;
}

/* Un-filters one (sub)image of w x h, `bpp` bytes a pixel, in place at raw;
 * returns the bytes it used, or -1. */
static int png_unfilter(unsigned char *raw, unsigned avail, int w, int h, int bpp) {
  unsigned stride = (unsigned)(w * bpp);
  if ((stride + 1) * (unsigned)h > avail)
    return -1;
  for (int y = 0; y < h; y++) {
    unsigned char *row = raw + y * (stride + 1);
    unsigned char *prev = y ? raw + (y - 1) * (stride + 1) + 1 : 0;
    int f = row[0];
    unsigned char *px = row + 1;
    for (unsigned i = 0; i < stride; i++) {
      int a = i >= (unsigned)bpp ? px[i - bpp] : 0, b = prev ? prev[i] : 0;
      int c = prev && i >= (unsigned)bpp ? prev[i - bpp] : 0;
      switch (f) {
      case 0: break;
      case 1: px[i] = (unsigned char)(px[i] + a); break;
      case 2: px[i] = (unsigned char)(px[i] + b); break;
      case 3: px[i] = (unsigned char)(px[i] + ((a + b) >> 1)); break;
      case 4: px[i] = (unsigned char)(px[i] + paeth(a, b, c)); break;
      default: return -1;
      }
    }
  }
  return (int)((stride + 1) * (unsigned)h);
}

typedef struct {
  int ctype, ch;
  unsigned char pal[256][4];
} PngFmt;

static void png_px(const PngFmt *f, const unsigned char *s, unsigned char *d) {
  switch (f->ctype) {
  case 0: d[0] = d[1] = d[2] = s[0]; d[3] = 255; break;
  case 2: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255; break;
  case 3: d[0] = f->pal[s[0]][0]; d[1] = f->pal[s[0]][1]; d[2] = f->pal[s[0]][2]; d[3] = f->pal[s[0]][3]; break;
  case 4: d[0] = d[1] = d[2] = s[0]; d[3] = s[1]; break;
  default: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; break;
  }
}

/* png: the file; work: a buffer for the compressed and raw data (both
 * placed in it); out: w x h RGBA. */
static int png_decode(const unsigned char *png, unsigned len, unsigned char *work, unsigned work_len,
                      unsigned char *out, int *w_out, int *h_out) {
  static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  for (int i = 0; i < 8; i++)
    if (len < 8 || png[i] != sig[i])
      return -1;
  static PngFmt f;
  int w = 0, h = 0, depth = 0, interlace = 0;
  unsigned zlen = 0;
  for (int i = 0; i < 256; i++) {
    f.pal[i][0] = f.pal[i][1] = f.pal[i][2] = 0;
    f.pal[i][3] = 255;
  }
  unsigned pos = 8;
  /* compressed data first in work, the raw image after it */
  while (pos + 12 <= len) {
    unsigned n = be32(png + pos);
    const unsigned char *type = png + pos + 4, *d = png + pos + 8;
    if (n > len - pos - 12)
      return -2;
    if (tag4(type, "IHDR") && n >= 13) {
      w = (int)be32(d);
      h = (int)be32(d + 4);
      depth = d[8];
      f.ctype = d[9];
      interlace = d[12];
    } else if (tag4(type, "PLTE")) {
      for (unsigned i = 0; i < n / 3 && i < 256; i++) {
        f.pal[i][0] = d[3 * i];
        f.pal[i][1] = d[3 * i + 1];
        f.pal[i][2] = d[3 * i + 2];
      }
    } else if (tag4(type, "tRNS") && f.ctype == 3) {
      for (unsigned i = 0; i < n && i < 256; i++)
        f.pal[i][3] = d[i];
    } else if (tag4(type, "IDAT")) {
      if (zlen + n > work_len / 2)
        return -3;
      for (unsigned i = 0; i < n; i++)
        work[zlen + i] = d[i];
      zlen += n;
    } else if (tag4(type, "IEND")) {
      break;
    }
    pos += n + 12;
  }
  if (w <= 0 || h <= 0 || w > PNG_MAX_W || h > PNG_MAX_H || depth != 8 || interlace > 1 || zlen < 2)
    return -4;
  f.ch = f.ctype == 0 ? 1 : f.ctype == 2 ? 3 : f.ctype == 3 ? 1 : f.ctype == 4 ? 2 : f.ctype == 6 ? 4 : 0;
  if (!f.ch)
    return -5;
  if ((work[0] & 0x0F) != 8 || (work[1] & 0x20))
    return -6; /* not deflate, or a preset dictionary */
  Inf s;
  s.pos = s.bit = s.nbits = s.out_pos = 0;
  s.err = 0;
  s.in = work + 2;
  s.in_len = zlen - 2;
  s.out = work + zlen;
  s.out_len = work_len - zlen;
  if (inflate_raw(&s) < 0)
    return -7;
  unsigned char *raw = s.out;
  unsigned avail = s.out_pos;
  if (!interlace) {
    if (png_unfilter(raw, avail, w, h, f.ch) < 0)
      return -8;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        png_px(&f, raw + y * (w * f.ch + 1) + 1 + x * f.ch, out + (y * w + x) * 4);
  } else {
    static const int x0[7] = {0, 4, 0, 2, 0, 1, 0}, y0[7] = {0, 0, 4, 0, 2, 0, 1};
    static const int dx[7] = {8, 8, 4, 4, 2, 2, 1}, dy[7] = {8, 8, 8, 4, 4, 2, 2};
    for (int p = 0; p < 7; p++) {
      int pw = (w - x0[p] + dx[p] - 1) / dx[p], ph = (h - y0[p] + dy[p] - 1) / dy[p];
      if (pw <= 0 || ph <= 0)
        continue;
      int used = png_unfilter(raw, avail, pw, ph, f.ch);
      if (used < 0)
        return -8;
      for (int y = 0; y < ph; y++)
        for (int x = 0; x < pw; x++)
          png_px(&f, raw + y * (pw * f.ch + 1) + 1 + x * f.ch,
                 out + ((y0[p] + y * dy[p]) * w + x0[p] + x * dx[p]) * 4);
      raw += used;
      avail -= (unsigned)used;
    }
  }
  *w_out = w;
  *h_out = h;
  return 0;
}
