#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "main.h"
#include "gfxterrain.h"

#define TERRSTEP 0.5f
#define TERRMAXDIM 4097

typedef enum { TERR_NONE, TERR_HEIGHTFIELD } Terrkind;

static Terrkind kind;
static TV *verts;
static unsigned int *idx;
static size_t idxc;

static int hfw, hfh;
static float hfcell, hfox, hfoz;
static float *hts;

void
terrunload() {
  free(verts); verts = NULL;
  free(idx); idx = NULL;
  free(hts); hts = NULL;
  idxc = 0;
  hfw = hfh = 0;
  kind = TERR_NONE;
}

static int
pgmskip(FILE *f) {
  int c;
  for (;;) {
    c = fgetc(f);
    if (c == '#') {
      while (c != '\n' && c != EOF) { c = fgetc(f); }
    } else if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
      return c;
    }
  }
}

static int
pgmint(FILE *f, int *out) {
  int c, v;
  c = pgmskip(f);
  if (c < '0' || c > '9') { return 0; }
  v = 0;
  while (c >= '0' && c <= '9') {
    if (v > 1000000) { return 0; }
    v = v * 10 + (c - '0');
    c = fgetc(f);
  }
  if (c != ' ' && c != '\t' && c != '\n' && c != '\r') { return 0; }
  *out = v;
  return 1;
}

static float *
loadpgm(const char *path, int *w, int *h) {
  FILE *f;
  char magic[2];
  unsigned char *raw;
  float *out;
  int maxv, bpp;
  size_t n, i;
  f = fopen(path, "rb");
  if (!f) {
    fprintf(stderr, "loadpgm: couldn't open %s\n", path);
    return NULL;
  }
  raw = NULL;
  out = NULL;
  if (fread(magic, 1, 2, f) != 2 || magic[0] != 'P' || magic[1] != '5') {
    fprintf(stderr, "loadpgm: %s isn't a binary PGM (P5)\n", path);
    goto done;
  }
  if (!pgmint(f, w) || !pgmint(f, h) || !pgmint(f, &maxv)) {
    fprintf(stderr, "loadpgm: %s has a malformed header\n", path);
    goto done;
  }
  if (*w < 2 || *h < 2 || *w > TERRMAXDIM || *h > TERRMAXDIM ||
      maxv < 1 || maxv > 65535) {
    fprintf(stderr, "loadpgm: %s: unsupported size %dx%d or maxval %d\n",
        path, *w, *h, maxv);
    goto done;
  }
  bpp = (maxv > 255) ? 2 : 1;
  n = (size_t)*w * (size_t)*h;
  raw = calloc(n, (size_t)bpp);
  if (!raw) {
    fprintf(stderr, "loadpgm: memory allocation failed for %s\n", path);
    goto done;
  }
  out = calloc(n, sizeof(float));
  if (!out) {
    fprintf(stderr, "loadpgm: memory allocation failed for %s\n", path);
    /* free(out); out = NULL; */
    goto done;
  }
  if (fread(raw, (size_t)bpp, n, f) != n) {
    fprintf(stderr, "loadpgm: %s truncated\n", path);
    free(out); out = NULL;
    goto done;
  }
  for (i = 0; i < n; i++) {
    out[i] = (bpp == 2 ? (float)((raw[2*i] << 8) | raw[2*i+1])
          : (float)raw[i]) / (float)maxv;
  }
done:
  free(raw);
  fclose(f);
  return out;
}

static int
buildheightfield(const float *n01, int w, int h,
    float cell, float scale, float base) {
  int r, c, k;
  size_t q;
  float hl, hr, hd, hu, dx, dz, len;
  hts = calloc((size_t)w * (size_t)h, sizeof(float));
  verts = calloc((size_t)w * (size_t)h, sizeof(TV));
  idx = calloc((size_t)(w-1) * (size_t)(h-1) * 6, sizeof(unsigned int));
  if (!hts || !verts || !idx) {
    fprintf(stderr, "buildheightfield: failed to allocate memory\n");
    terrunload();
    return 0;
  }
  hfw = w; hfh = h; hfcell = cell;
  hfox = -0.5f * (float)(w-1) * cell;
  hfoz = -0.5f * (float)(h-1) * cell;
  for (k = 0; k < w * h; k++) { hts[k] = base + n01[k] * scale; }

  for (r = 0; r < h; r++) {
    for (c = 0; c < w; c++) {
      k = r * w + c;
      verts[k].x = hfox + (float)c * cell;
      verts[k].z = hfoz + (float)r * cell;
      verts[k].y = hts[k];
      hl = hts[r*w + (c > 0 ? c - 1 : c)];
      hr = hts[r*w + (c < w-1 ? c + 1 : c)];
      hd = hts[(r > 0 ? r - 1 : r) * w + c];
      hu = hts[(r < h-1 ? r + 1 : r) * w + c];
      dx = (hr - hl) / ((float)((c > 0) + (c < w - 1)) * cell);
      dz = (hu - hd) / ((float)((r > 0) + (r < h - 1)) * cell);
      len = sqrtf(dx*dx + 1.0f + dz*dz);
      verts[k].nx = -dx / len;
      verts[k].ny = 1.0f / len;
      verts[k].nz = -dz / len;
    }
  }

  q = 0;
  for (r = 0; r < h-1; r++) {
    for (c = 0; c < w-1; c++) {
      k = r * w + c;
      /* C->B->A->C->D->B */
      idx[q++] = (unsigned int)(k+w);
      idx[q++] = (unsigned int)(k+1);
      idx[q++] = (unsigned int)k;
      idx[q++] = (unsigned int)(k+w);
      idx[q++] = (unsigned int)(k+w+1);
      idx[q++] = (unsigned int)(k+1);
    }
  }
  idxc = q;
  kind = TERR_HEIGHTFIELD;
  return 1;
}

static int
hffloor(float x, float z, float *out) {
  int cx, cz, k;
  float fx, fz, h00, h10, h01, h11;
  fx = (x - hfox) / hfcell;
  fz = (z - hfoz) / hfcell;
  cx = (int)floorf(fx);
  cz = (int)floorf(fz);
  if (cx < 0 || cx > hfw - 2 || cz < 0 || cz > hfh - 2) { return 0; }
  fx -= (float)cx;
  fz -= (float)cz;
  k = cz * hfw + cx;
  h00 = hts[k];
  h10 = hts[k+1];
  h01 = hts[k+hfw];
  h11 = hts[k+hfw+1];
  if (fx + fz <= 1.0f) {
    /* triange A-B-C */
    *out = h00 + fx * (h10-h00) + fz * (h01-h00);
  } else {
    /* triangle B-D-C */
    *out = h11 + (1.0f - fx) * (h01-h11) + (1.0f - fz) * (h10-h11);
  }
  return 1;
}

int
terrload(const char *path, const char *args) {
  const char *ext;
  float cell, scale, base, *n01;
  int w, h, ok;
  terrunload();
  ext = strrchr(path, '.');
  if (ext && !strcmp(ext, ".pgm")) {
    if (sscanf(args, "%f %f %f", &cell, &scale, &base) != 3 || cell <= 0.0f) {
      fprintf(stderr, "terrload: %s: expected <cell size> <height scale> "
          "<base height>\n", path);
      return 0;
    }
    n01 = loadpgm(path, &w, &h);
    if (!n01) { return 0; }
    ok = buildheightfield(n01, w, h, cell, scale, base);
    free(n01);
    return ok;
  }
  fprintf(stderr, "terrload: %s: unsupported terrain type\n", path);
  return 0;
}

int
terrdrawdata(const TV **v, const unsigned int **ix, size_t *n) {
  if (kind == TERR_NONE) { return 0; }
  *v = verts;
  *ix = idx;
  *n = idxc;
  return 1;
}

int
terrfloorat(float x, float fromy, float z, float *h) {
  UNUSED(fromy);
  if (kind == TERR_HEIGHTFIELD) { return hffloor(x, z, h); }
  return 0;
}

int
terrainpushout(float x, float feety, float z, float *pushy) {
  float ground;
  if (!terrfloorat(x, feety, z, &ground)) { return 0; }
  if (feety >= ground) { return 0; }
  *pushy = ground - feety;
  return 1;
}
