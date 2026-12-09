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
#define LVLASSETDIR "assets/"
/* some helper macros for string lengths in sscanf() */
/* XXX: two levels of macro argument expands before # stringifies */
#define STR(x) #x
#define XSTR(x) STR(x)
#define NAMEFMT "%" XSTR(LVLNAMEMAX) "s"
#define PATHFMT "%" XSTR(LVLPATHMAX) "s"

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

int lvlload(const char *fn);
void lvlunload();
const char * lvlzone();
const char * lvltitle();
const Lvlmarker * lvlmarker(const char *name);
Visent * lvlent(const char *name);

#endif /* GPLEVEL_H */
