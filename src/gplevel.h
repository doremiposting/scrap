#ifndef GPLEVEL_H
#define GPLEVEL_H

#include "gpchar.h"

#define LVLVERSION 1
#define LVLNAMEMAX 31
#define LVLNAMELEN (LVLNAMEMAX+1)
#define LVLPATHMAX 63
#define LVLPATHLEN (LVLPATHMAX+1)
#define LVLTITLELEN 64
#define MAXLVLENTS 128
#define MAXMARKERS 32
#define MAXLVLLIGHTS 32
#define MAXLVLEXITS 16
#define LVLASSETDIR "assets/"
/* some helper macros for string lengths in sscanf() */
/* XXX: two levels of macro argument expands before # stringifies */
#define LVLSTR(x) #x
#define LVLXSTR(x) LVLSTR(x)
#define NAMEFMT "%" LVLXSTR(LVLNAMEMAX) "s"
#define PATHFMT "%" LVLXSTR(LVLPATHMAX) "s"

typedef enum {
  LENT_STATIC,
  LENT_INTERACT
} Lvlentkind;

typedef struct {
  char name[LVLNAMELEN];
  Lvlentkind kind;
  Visent *ntt;
} Lvlent;

typedef struct {
  char name[LVLNAMELEN];
  float x, y, z, yaw;
} Lvlmarker;

typedef struct {
  Visent *ntt;
  float ox, oy, oz;
  float col[4];
  float lin, quad;
} Lvllight;

typedef struct {
  char name[LVLNAMELEN];
  float x, y, z;
  Aabbshape box;
  char zone[LVLNAMELEN];
  char marker[LVLNAMELEN];
} Lvlexit;

int lvlload(const char *fn);
void lvlunload();
const char * lvlzone();
const char * lvltitle();
const Lvlmarker * lvlmarker(const char *name);
Visent * lvlent(const char *name);
int lvllightcnt();
const Lvllight * lvllightat(int idx);
int lvlexitcnt();
const Lvlexit * lvlexitat(int idx);

#endif /* GPLEVEL_H */
