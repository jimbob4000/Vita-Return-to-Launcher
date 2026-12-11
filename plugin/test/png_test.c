/* Host test of ../png.c: decodes each PNG given and writes its RGBA next to
 * it as <file>.rgba (w, h as two 4-byte ints, then pixels). Run by
 * test/png_test.sh, which compares the result with PIL. */
#include <stdio.h>
#include <stdlib.h>
#include "../png.c"

int main(int argc, char **argv) {
  static unsigned char file[1 << 20], work[1 << 20], out[PNG_MAX_W * PNG_MAX_H * 4];
  int fails = 0;
  for (int i = 1; i < argc; i++) {
    FILE *f = fopen(argv[i], "rb");
    if (!f) { printf("cannot open %s\n", argv[i]); fails++; continue; }
    unsigned n = (unsigned)fread(file, 1, sizeof(file), f);
    fclose(f);
    int w = 0, h = 0;
    int r = png_decode(file, n, work, 256 * 1024, out, &w, &h);
    if (r < 0) { printf("FAIL decode %s: %d\n", argv[i], r); fails++; continue; }
    char o[1024];
    snprintf(o, sizeof(o), "%s.rgba", argv[i]);
    f = fopen(o, "wb");
    fwrite(&w, 4, 1, f); fwrite(&h, 4, 1, f); fwrite(out, 4, (size_t)(w * h), f);
    fclose(f);
  }
  return fails;
}
