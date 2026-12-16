#ifndef GPGAME_H
#define GPGAME_H

#define STARTZONE "field01"
//#define STARTZONE "meshtest"
#define DEVZONE "devroom"
#define SPAWNMARKER "start"

int gameinit(int audiook);
void gamekill();
int gameenter(const char *zone, int respawn);
int gamespawnat(const char *marker);
void gamerespawn();
void gamereload();
const char *gamezone();

#endif /* GPGAME_H */
