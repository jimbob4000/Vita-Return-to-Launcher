/* Mac preview of the 1.7 PS menu, through the same code the Vita runs:
 * md_band (../menu_draw.c) draws L and F, ml_grid_* and ml_compose
 * (../../hide-livearea/menu_layers.h) make the background and the screen.
 * Inputs (written by menu_preview.py): bg.rgba (960 x 544 RGBA), icon.rgba
 * (128 x 128, premultiplied, circle), name.a (960 x 40), label0..2.a
 * (940 x 40), widest.txt. Output: screen<focus>.rgba for focus 0..2.
 * With "layers" after the folder: writes L.la and F.la only (the kernel
 * plugin's built-in screen, made by ../../hide-livearea/menu/make_menu.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../menu_draw.c"

static void *load(const char *dir, const char *f, size_t n) {
  char p[1024];
  snprintf(p, sizeof(p), "%s/%s", dir, f);
  FILE *fp = fopen(p, "rb");
  if (!fp)
    return NULL; /* optional: no background, icon or name */
  void *b = calloc(1, n);
  if (fread(b, 1, n, fp) != n) { fprintf(stderr, "short %s\n", p); exit(1); }
  fclose(fp);
  return b;
}

int main(int argc, char **argv) {
  const char *d = argc > 1 ? argv[1] : ".";
  int layers_only = argc > 2 && !strcmp(argv[2], "layers");
  uint32_t *bg = load(d, "bg.rgba", ML_W * ML_H * 4);
  uint32_t *icon = load(d, "icon.rgba", ML_ICON_BYTES);
  MdArt art;
  art.name = load(d, "name.a", ML_W * ML_NAME_H);
  char f[32];
  for (int i = 0; i < ML_ROWS; i++) {
    snprintf(f, sizeof(f), "label%d.a", i);
    art.label[i] = load(d, f, MD_LABEL_W * MD_LABEL_H);
  }
  char p[1024];
  snprintf(p, sizeof(p), "%s/widest.txt", d);
  FILE *fp = fopen(p, "r");
  int widest = 0;
  if (fscanf(fp, "%d", &widest) != 1) return 1;
  fclose(fp);
  md_row_span(widest, &art.x0, &art.x1);
  unsigned char *L = calloc(1, ML_L_BYTES), *F = calloc(1, ML_F_BYTES);
  for (int y = 0; y < ML_L_H; y += 40) /* in bands, as the plugin does */
    md_band(L + y * ML_W * 2, ML_L_Y0 + y, ML_L_H - y < 40 ? ML_L_H - y : 40, 0, &art);
  for (int y = 0; y < ML_F_H; y += 40)
    md_band(F + y * ML_W * 2, ML_F_Y0 + y, ML_F_H - y < 40 ? ML_F_H - y : 40, 1, &art);
  if (layers_only) {
    snprintf(p, sizeof(p), "%s/L.la", d);
    fp = fopen(p, "wb"); fwrite(L, 1, ML_L_BYTES, fp); fclose(fp);
    snprintf(p, sizeof(p), "%s/F.la", d);
    fp = fopen(p, "wb"); fwrite(F, 1, ML_F_BYTES, fp); fclose(fp);
    printf("layers: rows %d..%d\n", art.x0, art.x1);
    return 0;
  }
  static uint16_t sums[ML_GW * ML_GH * 3];
  static uint8_t grid[ML_GW * ML_GH * 3], tmp[ML_GW * ML_GH * 3];
  if (bg) {
    for (int gy = 0; gy < ML_GH; gy++)
      for (int k = 0; k < 2; k++)
        ml_grid_add(sums, gy, bg + ml_src_row(gy, k, ML_H) * ML_W, ML_W, 0);
    ml_grid_finish(sums, grid, tmp);
  }
  uint32_t *fb = calloc(ML_W * ML_H, 4);
  for (int focus = 0; focus < ML_ROWS; focus++) {
    static uint32_t scratch[ML_SCRATCH_BYTES / 4 + 1];
    ml_compose(fb, NULL, 0, ML_H, 0, ML_W, bg ? grid : NULL, L, F, icon, focus, scratch);
    snprintf(p, sizeof(p), "%s/screen%d.rgba", d, focus);
    fp = fopen(p, "wb");
    fwrite(fb, 4, ML_W * ML_H, fp);
    fclose(fp);
  }
  printf("rows %d..%d (widest label %d)\n", art.x0, art.x1, widest);
  return 0;
}
