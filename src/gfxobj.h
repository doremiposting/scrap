#ifndef GFXOBJ_H
#define GFXOBJ_H

#include "gfxmesh.h"

Mesh *loadobj(const char *fn);
float meshfootoffset(Mesh *m);
void meshyawbounds(const Mesh *m, float yaw, float mn[3], float mx[3]);

#endif /* GFXOBJ_H */
