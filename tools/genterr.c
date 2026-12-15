/* genterr(1) @ scrap engine
 * Copyright (C) 2026
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>. */
/* gcc -std=c2y -O2 -Wall -Wextra -o genterr tools/genterr.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define TAU 6.28318531f

static int
writepgm(const char *path, const float *h01, int32_t w, int32_t h) {
  FILE *f;
  int i, n;
  float s;
  uint32_t v;
  f = fopen(path, "wb");
  if (!f) { perror(path); return 0; }
  fprintf(f, "P5\n%d %d\n65535\n", w, h);
  n = (int)(w*h);
  for (i = 0; i < n; i++) {
    s = h01[i] < 0.0f ? 0.0f : (h01[i] > 1.0f ? 1.0f : h01[i]);
    v = (uint32_t)(s * 65535.0f + 0.5f);
    fputc((int)(v>>8), f);
    fputc((int)(v & 0xff), f);
  }
  if (ferror(f)) { fclose(f); return 0; }
  return fclose(f) == 0;
}

static void
usage(FILE *f) {
  fprintf(f, "genterr: write a 16-bit binary PGM heightmap.\n"
      "usage: ./genterr sine <size> <freqx> <freqz> <out.pgm> "
      "[cellsize] [heightscale]\n"
      "  size: samples per side, 2..4097, ends up creating a 2^n+1 image "
      "(12, 257, 513)\n"
      "  freqx / freqz: radians per sample along x (cols) or z (rows)\n"
      "                one wave carries TAU/freq samples\n"
      "                0 => flat along that axis\n"
      "  size: world units between samples (default: 1.0)\n"
      "        map will span across (size-1)*cellsize, centered on origin\n"
      "  heightscale: world units from lowest to heighest point (default 2.0)\n"
      "level line: terrain <some.pgm> <cellsize> <heightscale> <baseheight>\n"
      "  (where baseheight = (-heightscale / 2))\n"
      "e.g.: ./genterr sine 257 0.1 0.1 assets/sine.pgm 1.0 2.0\n"
      "  --> terrain sine.pgm 1 2 -1\n"
      "Note: Level files will always check assets/ for any given filename.\n"
      );
}

static int
parsef(const char *s, float *out) {
  char *end;
  *out = strtof(s, &end);
  return end != s && *end == '\0' && isfinite(*out);
}

int
main(int argc, char *argv[]) {
  int32_t size, half;
  int r, c, ok;
  float fx, fz, cell, scale, *h;
  const char *name;
  if (argc >= 2 && (!strcmp(argv[1], "--help") || !strcmp(argv[1], "help"))) {
    usage(stderr);
    return 0;
  }
  if (argc < 6 || argc > 8 || strcmp(argv[1], "sine") != 0) {
    usage(stderr);
    return 1;
  }
  size = (int32_t)atoi(argv[2]);
  if (size < 2 || size > 4097) {
    fprintf(stderr, "genterr: size must be between 2 and 4097 inclusive\n");
    return 1;
  }
  if (!parsef(argv[3], &fx) || !parsef(argv[4], &fz)) {
    fprintf(stderr, "genterr: freqx and freqz must be numbers\n");
    return 1;
  }
  cell = 1.0f;
  scale = 2.0f;
  if (argc > 6 && (!parsef(argv[6], &cell) || cell <= 0.0f)) {
    fprintf(stderr, "genterr: cellsize must be a number > 0\n");
    return 1;
  }
  if (argc > 7 && (!parsef(argv[7], &scale) || scale <= 0.0f)) {
    fprintf(stderr, "genterr: heightscale must be a number > 0\n");
    return 1;
  }
  h = calloc((size_t)size * (size_t)size, sizeof(float));
  if (!h) { fprintf(stderr, "genterr: unable to allocate memory\n"); return 1; }
  half = size / 2;
  for (r = 0; r < size; r++) {
    for (c = 0; c < size; c++) {
      h[r * size + c] = 0.5f + 0.5f * sinf(fz * (float)(r - half))
        * cosf(fx * (float)(c - half));
    }
  }
  ok = writepgm(argv[5], h, size, size);
  free(h);
  if (!ok) { return 1; }

  fprintf(stderr, "genterr: wrote %s: %dx%d samples, expect %g x %g "
      "world units, y %g..%g\n",
      argv[5], (int)size, (int)size,
      (double)((float)(size-1)*cell), (double)((float)(size-1)*cell),
      (double)(-0.5f*scale), (double)(0.5f * scale));
  if (fx != 0.0f) {
    fprintf(stderr, " x wavelength %g world units\n",
        (double)(TAU * cell / fabsf(fx)));
  }
  if (fz != 0.0f) {
    fprintf(stderr, " z wavelength %g world units\n",
        (double)(TAU * cell / fabsf(fz)));
  }
  name = strrchr(argv[5], '/');
  name = name ? name+1 : argv[5];
  fprintf(stdout, "terrain  %s  %g %g %g\n", name,
      (double)cell, (double)scale, (double)(-0.5f * scale));
  return 0;
}
