#ifndef GFXTERRAIN_H
#define GFXTERRAIN_H

#include <stddef.h>

typedef struct {
  float x, y, z;
  float nx, ny, nz;
} TV;

int terrload(const char *path, const char *args);
void terrunload();
int terrdrawdata(const TV **v, const unsigned int **idx, size_t *idxc);
int terrfloorat(float x, float fromy, float z, float *h);
int terrainpushout(float x, float feety, float z, float *pushy);

#endif /* GFXTERRAIN_H */
