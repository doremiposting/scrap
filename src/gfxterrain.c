#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>

#include "main.h"
#include "gfxterrain.h"
#include "gfxobj.h"

#define TERRMAXDIM 4097
#define TERRBIN 4.0f
#define TERRMAXBINS (1u << 20)

typedef enum { TERR_NONE, TERR_HEIGHTFIELD, TERR_MESH } Terrkind;

static Terrkind kind;
static TV *verts;
static unsigned int *idx;
static size_t idxc;

static int hfw, hfh;
static float hfcell, hfox, hfoz;
static float *hts;

static int ntris;
static float *trin;
static float mbx0, mbz0, mbcell;
static int mbw, mbh;
static unsigned int *binstart;
static unsigned int *bintri;
static unsigned int *tristamp;
static unsigned int curstamp;

void
terrunload() {
  free(verts); verts = NULL;
  free(idx); idx = NULL;
  free(hts); hts = NULL;
  free(trin); trin = NULL;
  free(binstart); binstart = NULL;
  free(bintri); bintri = NULL;
  free(tristamp); tristamp = NULL;
  ntris = 0;
  mbw = mbh = 0;
  curstamp = 0;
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

static int
bincoord(float v, float origin, int n) {
  int b;
  b = (int)floorf((v - origin) / mbcell);
  if (b < 0) { b = 0; }
  if (b > n - 1) { b = n - 1; }
  return b;
}

static void
tribins(int t, int *bx0, int *bx1, int *bz0, int *bz1) {
  const TV *a, *b, *c;
  float x0, x1, z0, z1;
  a = &verts[idx[3*t]]; b = &verts[idx[3*t+1]]; c = &verts[idx[3*t+2]];
  x0 = fminf(a->x, fminf(b->x, c->x)); x1 = fmaxf(a->x, fmaxf(b->x, c->x));
  z0 = fminf(a->z, fminf(b->z, c->z)); z1 = fmaxf(a->z, fmaxf(b->z, c->z));
  *bx0 = bincoord(x0, mbx0, mbw); *bx1 = bincoord(x1, mbx0, mbw);
  *bz0 = bincoord(z0, mbz0, mbh); *bz1 = bincoord(z1, mbz0, mbh);
}

static int
buildmesh(const char *path, float scale) {
  Mesh *m;
  TV *a, *b, *c, *cv[3];
  float minx, maxx, minz, maxz, e1[3], e2[3], n[3], len;
  unsigned int *cursor;
  size_t nb, k;
  int t, i, bx, bz, bx0, bx1, bz0, bz1;
  m = loadobj(path);
  if (!m) { 
    fprintf(stderr, "buildmesh: couldn't load %s\n", path);
    return 0;
  }
  if (m->cnt < 3 || m->idxc < 3) {
    fprintf(stderr, "buildmesh: %s has no triangles and cannot be a level "
        "(verts: %d, indidces: %d)\n",
        path, m->cnt, m->idxc);
    killmesh(m);
    return 0;
  }
  for (k = 0; k < (size_t)m->idxc; k++) {
    if (m->idx[k] >= m->cnt) {
      fprintf(stderr, "buildmesh: %s has an out-of-range index: "
          "%u must be less than: %u\n",
          path, m->idx[k], m->cnt);
      killmesh(m);
      return 0;
    }
  }
  ntris = (int)(m->idxc / 3);
  verts = calloc((size_t)m->cnt, sizeof(TV));
  idx = calloc((size_t)ntris * 3, sizeof(unsigned int));
  trin = calloc((size_t)ntris * 3, sizeof(float));
  tristamp = calloc((size_t)ntris, sizeof(unsigned int));
  if (!verts || !idx || !trin || !tristamp) {
    fprintf(stderr, "buildmesh: error during memory allocation, maybe OOM\n");
    killmesh(m);
    /* TODO: Can we? Should we? */
    /* free(verts); free(idx); free(trin); free(tristamp); */
    terrunload();
    return 0;
  }
  for (i = 0; i < (int)m->cnt; i++) {
    verts[i].x = m->v[i].x * scale;
    verts[i].y = m->v[i].y * scale;
    verts[i].z = m->v[i].z * scale;
    verts[i].nx = m->v[i].nx;
    verts[i].ny = m->v[i].ny;
    verts[i].nz = m->v[i].nz;
  }
  memcpy(idx, m->idx, (size_t)ntris * 3 * sizeof(unsigned int));
  idxc = (size_t)ntris * 3;
  killmesh(m);
  /* File normals are smoothed for shading and lie about the actual surface.
   * Use geometric normals instead. */
  for (t = 0; t < ntris; t++) {
    a = &verts[idx[3*t]]; b = &verts[idx[3*t+1]]; c = &verts[idx[3*t+2]];
    e1[0] = b->x - a->x; e1[1] = b->y - a->y; e1[2] = b->z - a->z;
    e2[0] = c->x - a->x; e2[1] = c->y - a->y; e2[2] = c->z - a->z;
    n[0] = e1[1]*e2[2] - e1[2]*e2[1];
    n[1] = e1[2]*e2[0] - e1[0]*e2[2];
    n[2] = e1[0]*e2[1] - e1[1]*e2[0];
    len = sqrtf(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
    if (len > 1e-12f) { n[0] /= len; n[1] /= len; n[2] /=len; }
    else { n[0] = n[1] = n[2] = 0.0f; }
    trin[3*t] = n[0]; trin[3*t+1] = n[1]; trin[3*t+2] = n[2];
    /* OBJ w/o vn lines => shade flat per face normal */
    cv[0] = a; cv[1] = b; cv[2] = c;
    for (i = 0; i < 3; i++) {
      if (cv[i]->nx == 0.0f && cv[i]->ny == 0.0f && cv[i]->nz == 0.0f) {
        cv[i]->nx = n[0]; cv[i]->ny = n[1]; cv[i]->nz = n[2];
      }
    }
  }

  minx = minz = FLT_MAX; maxx = maxz = -FLT_MAX;
  for (k = 0; k < idxc; k++) {
    minx = fminf(minx, verts[idx[k]].x); maxx = fmaxf(maxx, verts[idx[k]].x);
    minz = fminf(minz, verts[idx[k]].z); maxz = fmaxf(maxz, verts[idx[k]].z);
  }
  mbx0 = minx; mbz0 = minz; mbcell = TERRBIN;
  for (;;) {
    mbw = (int)((maxx - minx) / mbcell) + 1;
    mbh = (int)((maxz - minz) / mbcell) + 1;
    if ((size_t)mbw * (size_t)mbh <= TERRMAXBINS) { break; }
    mbcell *= 2.0f;
  }
  nb = (size_t)mbw * (size_t)mbh;
  binstart = calloc(nb+1, sizeof(unsigned int));
  cursor = calloc(nb, sizeof(unsigned int));
  if (!binstart || !cursor) {
    fprintf(stderr, "buildmesh: cursor or binstart failed to allocate, "
        "maybe OOM\n");
    free(cursor);
    terrunload();
    return 0;
  }
  for (t = 0; t < ntris; t++) {
    tribins(t, &bx0, &bx1, &bz0, &bz1);
    for (bz = bz0; bz <= bz1; bz++) {
      for (bx = bx0; bx <= bx1; bx++) {
        binstart[(size_t)bz * (size_t)mbw + (size_t)bx + 1]++;
      }
    }
  }
  for (k = 0; k < nb; k++) {
    binstart[k+1] += binstart[k];
  }
  bintri = calloc((size_t)binstart[nb], sizeof(unsigned int));
  if (!bintri) {
    fprintf(stderr, "buildmesh: failed to allocate bintri, maybe OOM\n");
    free(cursor);
    terrunload();
    return 0;
  }
  memcpy(cursor, binstart, nb * sizeof(unsigned int));
  for (t = 0; t < ntris; t++) {
    tribins(t, &bx0, &bx1, &bz0, &bz1);
    for (bz = bz0; bz <= bz1; bz++) {
      for (bx = bx0; bx <= bx1; bx++) {
        bintri[cursor[(size_t)bz * (size_t)mbw + (size_t)bx]++]
          = (unsigned int)t;
      }
    }
  }
  free(cursor);
  kind = TERR_MESH;
  return 1;
}

static int
meshfloor(float x, float fromy, float z, float *out) {
  const TV *a, *b, *c;
  const float *n;
  float d0, d1, d2, y, best;
  unsigned int k, t, cell;
  int found;
  if (x < mbx0 || z < mbz0 ||
      x > mbx0 + (float)mbw * mbcell || z > mbz0 + (float)mbh * mbcell) {
    return 0;
  }
  cell = (unsigned int)(bincoord(z, mbz0, mbh) * mbw
      + bincoord(x, mbx0, mbw));
  found = 0;
  best = 0.0f;
  for (k = binstart[cell]; k < binstart[cell+1]; k++) {
    t = bintri[k];
    n = &trin[3*t];
    if (n[1] < TERRWALKABLE) { continue; }
    a = &verts[idx[3*t]]; b = &verts[idx[3*t+1]]; c = &verts[idx[3*t+2]];
    /* test performed as seen from above, but either winding is accepted */
    d0 = (b->x - a->x) * (z - a->z) - (b->z - a->z) * (x - a->x);
    d1 = (c->x - b->x) * (z - b->z) - (c->z - b->z) * (x - b->x);
    d2 = (a->x - c->x) * (z - c->z) - (a->z - c->z) * (x - c->x);
    if (!((d0 >= 0.0f && d1 >= 0.0f && d2 >= 0.0f) ||
          (d0 <= 0.0f && d1 <= 0.0f && d2 <= 0.0f))) {
      continue;
    }
    y = a->y - (n[0] * (x - a->x) + n[2] * (z - a->z)) / n[1];
    if (y <= fromy + TERRSTEP && (!found || y > best)) {
      best = y;
      found = 1;
    }
  }
  *out = best;
  return found;
}

/* Closest point on a triangle ABC to point P */
/* Which of seven Voronoi regions does p fall within? */
/* See: Ericson, Real-Time Collision Detection, 5.1.5 */
/* TODO: This could be rewritte with helper functions that make things
 * clearer when we're doing dot products and such. But not today. */
static void
closestpttri(const float p[3], const float a[3], const float b[3],
    const float c[3], float out[3]) {
  float ab[3], ac[3], ap[3], bp[3], cp[3];
  float d1, d2, d3, d4, d5, d6, va, vb, vc, v, w, den;
  int i;
  for (i = 0; i < 3; i++) {
    ab[i] = b[i] - a[i]; ac[i] = c[i] - a[i]; ap[i] = p[i] - a[i];
  }
  d1 = ab[0]*ap[0] + ab[1]*ap[1] + ab[2]*ap[2];
  d2 = ac[0]*ap[0] + ac[1]*ap[1] + ac[2]*ap[2];
  if (d1 <= 0.0f && d2 <= 0.0f) { /* corner a */
    for (i = 0; i < 3; i++) { out[i] = a[i]; }
    return;
  }
  for (i = 0; i < 3; i++) { bp[i] = p[i] - b[i]; }
  d3 = ab[0]*bp[0] + ab[1]*bp[1] + ab[2]*bp[2];
  d4 = ac[0]*bp[0] + ac[1]*bp[1] + ac[2]*bp[2];
  if (d3 >= 0.0f && d4 <= d3) { /* corner b */
    for (i = 0; i < 3; i++) { out[i] = b[i]; }
    return;
  }
  vc = d1*d4 - d3*d2;
  if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) { /* edge ab */
    v = d1 / (d1 - d3);
    for (i = 0; i < 3; i++) { out[i] = a[i] + v * ab[i]; }
    return;
  }
  for (i = 0; i < 3; i++) { cp[i] = p[i] - c[i]; }
  d5 = ab[0]*cp[0] + ab[1]*cp[1] + ab[2]*cp[2];
  d6 = ac[0]*cp[0] + ac[1]*cp[1] + ac[2]*cp[2];
  if (d6 >= 0.0f && d5 <= d6) { /* corner c */
    for (i = 0; i < 3; i++) { out[i] = c[i]; }
    return;
  }
  vb = d5*d2 - d1*d6;
  if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) { /* edge ac */
    w = d2 / (d2 - d6);
    for (i = 0; i < 3; i++) { out[i] = a[i] + w * ac[i]; }
    return;
  }
  va = d3*d6 - d5*d4;
  if (va <= 0.0f && (d4-d3) >= 0.0f && (d5-d6) >= 0.0f) { /* edge bc */
    w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
    for (i = 0; i < 3; i++) { out[i] = b[i] + w * (c[i] - b[i]); }
    return;
  }
  /* face */
  den = 1.0f / (va + vb + vc);
  v = vb * den;
  w = vc * den;
  for (i = 0; i < 3; i++) { out[i] = a[i] + ab[i] * v + ac[i] * w; }
}

int
terrpushsphere(float x, float y, float z, float r,
    float *px, float *py, float *pz) {
  const TV *tv[3];
  const float *n;
  float p[3], tri[3][3], q[3], d[3], push[3], dist, hl, depth;
  unsigned int k, t, cell;
  int bx, bz, bx0, bx1, bz0, bz1, i, j, hit;
  *px = *py = *pz = 0.0f;
  if (kind != TERR_MESH) { return 0; }
  p[0] = x; p[1] = y; p[2] = z;
  hit = 0;
  if (++curstamp == 0) {
    memset(tristamp, 0, (size_t)ntris * sizeof(unsigned int));
    curstamp = 1;
  }
  bx0 = bincoord(x-r, mbx0, mbw); bx1 = bincoord(x+r, mbx0, mbw);
  bz0 = bincoord(z-r, mbz0, mbh); bz1 = bincoord(z+r, mbz0, mbh);
  for (bz = bz0; bz <= bz1; bz++) {
    for (bx = bx0; bx <= bx1; bx++) {
      cell = (unsigned int)(bz * mbw + bx);
      for (k = binstart[cell]; k < binstart[cell+1]; k++) {
        t = bintri[k];
        if (tristamp[t] == curstamp) { continue; }
        tristamp[t] = curstamp;
        n = &trin[3*t];
        if (n[1] >= TERRWALKABLE) { continue; }
        if (n[0] == 0.0f && n[1] == 0.0f && n[2] == 0.0f) { continue; }
        for (j = 0; j < 3; j++) {
          tv[j] = &verts[idx[3*t + (unsigned int)j]];
          tri[j][0] = tv[j]->x; tri[j][1] = tv[j]->y; tri[j][2] = tv[j]->z;
        }
        closestpttri(p, tri[0], tri[1], tri[2], q);
        for (i = 0; i < 3; i++) { d[i] = p[i] - q[i]; }
        dist = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
        if (dist >= r) { continue; }
        depth = r - dist;
        if (n[1] > -TERRWALKABLE) {
          /* wall or too-steep slope */
          hl = sqrtf(d[0]*d[0] + d[2]*d[2]);
          if (hl < 1e-6f) {
            d[0] = n[0]; d[2] = n[2];
            hl = sqrtf(d[0]*d[0] + d[2]*d[2]);
            if (hl < 1e-6f) { continue; }
          }
          push[0] = d[0] / hl * depth; push[2] = d[2] / hl * depth;
          push[1] = 0.0f;
        } else {
          /* ceiling */
          if (dist < 1e-6f) {
            for (i = 0; i < 3; i++) { push[i] = n[i] * r; }
          } else {
            for (i = 0; i < 3; i++) { push[i] = d[i] / dist * depth; }
          }
        }
        for (i = 0; i < 3; i++) { p[i] += push[i]; }
        *px += push[0]; *py += push[1]; *pz += push[2];
        hit = 1;
      }
    }
  }
  return hit;
}

int                                                        
terrload(const char *path, const char *args) {             
  const char *ext;                                         
  float cell, scale, base, *n01;                           
  int w, h, ok;                                            
  terrunload();                                            
  ext = strrchr(path, '.');                                
  if (ext && !strcmp(ext, ".pgm")) {                       
    if (sscanf(args, "%f %f %f", &cell, &scale, &base) !=   3 || cell <= 0.0f) {
      fprintf(stderr, "terrload: %s: expected <cell size>   <height scale> "
          "<base height>\n", path);                        
      return 0;                                            
    }                                                      
    n01 = loadpgm(path, &w, &h);                           
    if (!n01) { return 0; }                                
    ok = buildheightfield(n01, w, h, cell, scale, base);   
    free(n01);                                             
    return ok;                                             
  }                                                        
  if (ext && !strcmp(ext, ".obj")) {
    scale = 1.0f;
    if (sscanf(args, "%f", &scale) == 1 && scale <= 0.0f) {
      fprintf(stderr, "terrload: %s: scale must be > 0 "
          "continuing with default scale of 1\n", path);
      scale = 1.0f;
    }
    return buildmesh(path, scale);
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
  if (kind == TERR_HEIGHTFIELD) { return hffloor(x, z, h); }
  if (kind == TERR_MESH) { return meshfloor(x, fromy, z, h); }
  return 0;
}

int
terrainpushout(float x, float feety, float pfeety, float z, float *pushy) {
  float ground;
  if (!terrfloorat(x, fmaxf(feety, pfeety), z, &ground)) { return 0; }
  if (feety >= ground) { return 0; }
  *pushy = ground - feety;
  return 1;
}
