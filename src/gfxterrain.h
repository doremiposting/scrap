#ifndef GFXTERRAIN_H
#define GFXTERRAIN_H

#include <stddef.h>

#define TERRSTEP 0.5f
#define TERRWALKABLE 0.7f

typedef struct {
  float x, y, z;
  float nx, ny, nz;
} TV;

int terrload(const char *path, const char *args);
void terrunload();
int terrdrawdata(const TV **v, const unsigned int **idx, size_t *idxc);
int terrfloorat(float x, float fromy, float z, float *h);
int terrainpushout(float x, float feety, float pfeety, float z, float *pushy);
int terrpushsphere(float x, float y, float z, float r,
    float *px, float *py, float *pz);

#endif /* GFXTERRAIN_H */
