#ifndef GPNPC_H
#define GPNPC_H

#include "gpchar.h"
#include "gplevel.h"
#include "gpclock.h"

#define NPCVERSION 1
#define MAXSCHEDPATH 8
#define MAXSCHEDPATH 8
#define MAXSCHEDENTS 48
#define MAXNPCS 32

typedef struct {
  unsigned short start;
  unsigned short dur;
  char zone[LVLNAMELEN];
  char path[MAXSCHEDPATH][LVLNAMELEN];
  int pathlen;
} Schedent;

typedef struct {
  char name[LVLNAMELEN];
  char mesh[LVLPATHLEN];
  Schedent sched[MAXSCHEDENTS];
  int schedcnt;
  Visent *ntt;
  float foot;
  int lastent; /* active entry index last frame, -1 means none */
  int warned; /* unplaceable this entry; reset on entry change */
} Npc;

int npcload(const char *fn);
void npcunload();
void npcupdate();
int npccnt();
const Npc * npcat(int idx);

#endif /* GPNPC_H */
