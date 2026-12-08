#ifndef GPNPC_H
#define GPNPC_H

#include "gplevel.h"

#define MINSPERWEEK (7 * 24 * 60)
#define MAXSCHEDPATH 8
#define MAXSCHEDENTS 48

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
} Npc;

#endif /* GPNPC_H */
