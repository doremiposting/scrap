#ifndef GPMOVE_H
#define GPMOVE_H

#include "scrapgame.h"

void movekeydown(Scrapkey k);
void movestep(float dt);
void movecamfollow();
void moveshoulder(float dx, float dy, float dz);

#endif /* GPMOVE_H */
