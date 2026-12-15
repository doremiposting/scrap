#include <stdio.h>
#include <string.h>
#include <math.h>

#include "gplevel.h"
#include "gfxobj.h"
#include "gfxprim.h"
#include "gpinteractable.h"
#include "gpworldspawn.h"
#include "gpinventory.h"
#include "gfxterrain.h"

#define DEG2RAD ((float)(M_PI/180.0))
#define LINELEN 256

typedef int (*Lvlhandler)(const char *args, int lineno);

static char zone[LVLNAMELEN];
static char title[LVLTITLELEN];
static Lvlent ents[MAXLVLENTS];
static int entcnt;
static Lvlmarker markers[MAXMARKERS];
static int markercnt;
static Lvllight lights[MAXLVLLIGHTS];
static int lightcnt;
static Lvlexit exits[MAXLVLEXITS];
static int exitcnt;
static int terrainset;
static const char *curfn;

static int levelzone(const char *args, int lineno);
static int leveltitle(const char *args, int lineno);
static int levelmarker(const char *args, int lineno);
static int lvlstatic(const char *args, int lineno);
static int lvlinteract(const char *args, int lineno);
static int lvlitem(const char *args, int lineno);
static int levelbox(const char *args, int lineno);
static int levelcollide(const char *args, int lineno);
static int levellight(const char *args, int lineno);
static int levelexit(const char *args, int lineno);
static int levelterrain(const char *args, int lineno);

static const struct {
  const char *kw;
  Lvlhandler fn;
} handlers[] = {
  { "zone", levelzone },
  { "title", leveltitle },
  { "marker", levelmarker },
  { "static", lvlstatic },
  { "interact", lvlinteract },
  { "item", lvlitem },
  { "box", levelbox },
  { "collide", levelcollide },
  { "light", levellight },
  { "exit", levelexit },
  { "terrain", levelterrain },
};
#define NHANDLERS (sizeof handlers / sizeof handlers[0])

static int
lvlerr(int lineno, const char *msg) {
  fprintf(stderr, "%s:%d: %s\n", curfn, lineno, msg);
  return -1;
}

static int
namecheck(const char *name, int lineno) {
  int i;
  for (i = 0; i < entcnt; i++) {
    if (!strcmp(ents[i].name, name)) {
      return lvlerr(lineno, "duplicate entity name");
    }
  }
  for (i = 0; i < markercnt; i++) {
    if (!strcmp(markers[i].name, name)) {
      return lvlerr(lineno, "duplicate marker name");
    }
  }
  for (i = 0; i < exitcnt; i++) {
    if (!strcmp(exits[i].name, name)) {
      return lvlerr(lineno, "duplicate exit name");
    }
  }
  return 0;
}

static int
addent(const char *name, Lvlentkind kind, Visent *v, int lineno) {
  if (entcnt >= MAXLVLENTS) {
    return lvlerr(lineno, "too many entities");
  }
  strncpy(ents[entcnt].name, name, LVLNAMELEN - 1);
  ents[entcnt].name[LVLNAMELEN - 1] = '\0';
  ents[entcnt].kind = kind;
  ents[entcnt].ntt = v;
  entcnt++;
  return 0;
}

static Mesh *
loadassetobj(const char *rel, int lineno) {
  char full[sizeof(LVLASSETDIR) + LVLPATHLEN];
  Mesh *m;
  snprintf(full, sizeof(full), LVLASSETDIR "%s", rel);
  m = loadobj(full);
  if (!m) {
    lvlerr(lineno, "failed to load mesh");
  }
  return m;
}

static Visent *
placemesh(Mesh *m, float x, float y, float z,
    float p, float yaw, float r, int lineno) {
  Visent *v;
  float mn[3], mx[3];
  if (!m) {
    lvlerr(lineno, "cannot place an invalid mesh");
    return NULL;
  }
  if (entcnt >= MAXLVLENTS) {
    killmesh(m);
    lvlerr(lineno, "too many entities");
    return NULL;
  }
  v = newnttfrommesh(m);
  if (!v) {
    killmesh(m);
    lvlerr(lineno, "failed to create entity");
    return NULL;
  }
  p *= DEG2RAD; yaw *= DEG2RAD; r *= DEG2RAD;
  if (p != 0.0f || r != 0.0f) {
    fprintf(stderr, "placemesh: %s:%d: warning: pitch/roll not reflected in collision box\n",
        curfn, lineno);
  }
  meshyawbounds(m, yaw, mn, mx);
  nttmove2(v, x, y - mn[1], z);
  nttrot2(v, p, yaw, r);
  v->shape.kind = SHAPE_AABB;
  v->shape.offx = (mn[0] + mx[0]) * 0.5f;
  v->shape.offy = (mn[1] + mx[1]) * 0.5f;
  v->shape.offz = (mn[2] + mx[2]) * 0.5f;
  v->shape.aabb.hx = (mx[0] - mn[0]) * 0.5f;
  v->shape.aabb.hy = (mx[1] - mn[1]) * 0.5f;
  v->shape.aabb.hz = (mx[2] - mn[2]) * 0.5f;
  if (!(regstatic(v))) {
    killntt(v);
    lvlerr(lineno, "static table full (MAX_STATICS)");
    return NULL;
  }
  return v;
}

static int
levelzone(const char *args, int lineno) {
  if (sscanf(args, NAMEFMT, zone) != 1) {
    return lvlerr(lineno, "usage: zone <name>");
  }
  return 0;
}

static int
leveltitle(const char *args, int lineno) {
  size_t len;
  while (*args == ' ' || *args == '\t') { args++; }
  len = strcspn(args, "\r\n");
  while (len > 0 && (args[len-1] == ' ' || args[len-1] == '\t')) { len--; }
  if (len == 0) {
    return lvlerr(lineno, "usage: title <display name>");
  }
  if (len >= LVLTITLELEN) {
    lvlerr(lineno, "title too long, truncating");
    len = LVLTITLELEN - 1;
  }
  memcpy(title, args, len);
  title[len] = '\0';
  return 0;
}

static int
levelmarker(const char *args, int lineno) {
  Lvlmarker *m;

  if (markercnt >= MAXMARKERS) {
    return lvlerr(lineno, "too many markers");
  }
  m = &markers[markercnt];
  if (sscanf(args, NAMEFMT " %f %f %f %f", m->name, &m->x, &m->y, &m->z, &m->yaw) != 5) {
    return lvlerr(lineno, "usage: marker <name> x y z yaw");
  }
  if (namecheck(m->name, lineno) < 0) {
    return -1;
  }
  m->yaw *= DEG2RAD;
  markercnt++;
  return 0;
}

static int
lvlstatic(const char *args, int lineno) {
  char name[LVLNAMELEN], mesh[LVLPATHLEN];
  float x, y, z, p, yw, r;
  Mesh *m;
  Visent *v;
  if (sscanf(args, NAMEFMT " " PATHFMT " %f %f %f %f %f %f",
        name, mesh, &x, &y, &z, &p, &yw, &r) != 8) {
    return lvlerr(lineno, "usage: static <name> <mesh> x y z p y r");
  }
  if (namecheck(name, lineno) < 0) {
    return -1;
  }
  m = loadassetobj(mesh, lineno);
  if (!m) {
    return -1;
  }
  v = placemesh(m, x, y, z, p, yw, r, lineno);
  if (!v) {
    return -1;
  }
  return addent(name, LENT_STATIC, v, lineno);
}

static int
lvlinteract(const char *args, int lineno) {
  char name[LVLNAMELEN], flvrnm[LVLNAMELEN], mesh[LVLPATHLEN];
  float x, y, z, p, yw, r;
  int flvr;
  Mesh *m;
  Visent *v;

  if (sscanf(args, NAMEFMT " " NAMEFMT " " PATHFMT " %f %f %f %f %f %f",
        name, flvrnm, mesh, &x, &y, &z, &p, &yw, &r) != 9) {
    return lvlerr(lineno, "usage: interact <name> <flavor> <mesh> x y z p y r");
  }
  if (namecheck(name, lineno) < 0) {
    return -1;
  }
  flvr = ntrctflvrbyname(flvrnm);
  if (flvr < 0) {
    return lvlerr(lineno, "unknown interactable flavor");
  }
  m = loadassetobj(mesh, lineno);
  if (!m) {
    return -1;
  }
  v = placemesh(m, x, y, z, p, yw, r, lineno);
  if (!v) {
    return -1;
  }
  if (!regntrct(v, (Interactflvr)flvr)) {
    unregstatic(v);
    killntt(v);
    return lvlerr(lineno, "failed to register interactable");
  }
  return addent(name, LENT_INTERACT, v, lineno);
}

static int
lvlitem(const char *args, int lineno) {
  char name[LVLNAMELEN], itemnm[LVLNAMELEN];
  unsigned qty;
  float x, y, z;
  unsigned int id;

  if (sscanf(args, NAMEFMT " " NAMEFMT " %u %f %f %f",
        name, itemnm, &qty, &x, &y, &z) != 6) {
    return lvlerr(lineno, "usage: item <name> <itemname> qty x y z");
  }
  if (!(itemidfromname(itemnm, &id))) {
    return lvlerr(lineno, "unknown item");
  }
  if (!spawnworlditem((unsigned)id, qty, x, y, z)) {
    return lvlerr(lineno, "failed to spawn world item");
  }
  /* TODO: name unused for now, reserved for per-zone pickup persistance */
  (void)name;
  return 0;
}

static int
levelbox(const char *args, int lineno) {
  char name[LVLNAMELEN];
  float x, y, z, hx, hy, hz;
  Mesh *m;
  Visent *v;
  if (sscanf(args, NAMEFMT " %f %f %f %f %f %f",
        name, &x, &y, &z, &hx, &hy, &hz) != 7) {
    return lvlerr(lineno, "usage: box <name> x y z hx hy hz");
  }
  if (namecheck(name, lineno) < 0) {
    return -1;
  }
  m = buildabox(hx, hy, hz);
  if (!m) {
    return lvlerr(lineno, "failed to build a box");
  }
  v = placemesh(m, x, y, z, 0.0f, 0.0f, 0.0f, lineno);
  if (!v) {
    return -1;
  }
  return addent(name, LENT_STATIC, v, lineno);
}

static int
levelcollide(const char *args, int lineno) {
  char name[LVLNAMELEN];
  float hx, hy, hz, ox, oy, oz;
  Visent *v;
  if (sscanf(args, NAMEFMT " %f %f %f %f %f %f",
        name, &hx, &hy, &hz, &ox, &oy, &oz) != 7) {
    return lvlerr(lineno, "usage: collide <name> hx hy hz offx offy offz");
  }
  v = lvlent(name);
  if (!v) {
    return lvlerr(lineno, "collide: no such entity");
  }
  v->shape.kind = SHAPE_AABB;
  v->shape.aabb.hx = hx; v->shape.aabb.hy = hy; v->shape.aabb.hz = hz;
  v->shape.offx = ox; v->shape.offy = oy; v->shape.offz = oz;
  return 0;
}

static int
levellight(const char *args, int lineno) {
  char name[LVLNAMELEN];
  Lvllight *l;
  Visent *v;
  if (lightcnt >= MAXLVLLIGHTS) {
    fprintf(stderr, "levellight: %d: too many lights (have %d, max %d)\n",
        lineno, lightcnt, MAXLVLLIGHTS);
    return -1;
  }
  l = &lights[lightcnt];
  if (sscanf(args, NAMEFMT " %f %f %f %f %f %f %f %f", name,
        &l->ox, &l->oy, &l->oz, &l->col[0], &l->col[1], &l->col[2],
        &l->lin, &l->quad) != 9) {
    return lvlerr(lineno, "usage: light <entity> ox oy oz r g b lin quad");
  }
  if (l->lin < 0.0f || l->quad < 0.0f) {
    return lvlerr(lineno, "light attenuation must be >= 0");
  }
  v = lvlent(name);
  if (!v) {
    return lvlerr(lineno, "light no such entity (define it first)");
  }
  l->ntt = v;
  l->col[3] = 1.0f;
  lightcnt++;
  return 0;
}

static int
levelexit(const char *args, int lineno) {
  Lvlexit *e;
  if (exitcnt >= MAXLVLEXITS) {
    fprintf(stderr, "levelexit: %d: too many exits (have %d, max %d)\n",
        lineno, exitcnt, MAXLVLEXITS);
    return -1;
  }
  e = &exits[exitcnt];
  if (sscanf(args, NAMEFMT " %f %f %f %f %f %f " NAMEFMT " " NAMEFMT,
        e->name, &e->x, &e->y, &e->z, &e->box.hx, &e->box.hy, &e->box.hz,
        e->zone, e->marker) != 9) {
    return lvlerr(lineno, "usage: exit <name> x y z hx hy hz <zone> <marker>");
  }
  if (namecheck(e->name, lineno) < 0) {
    fprintf(stderr, "levelexit: %d: name %s rejected by namecheck()\n",
        lineno, e->name);
    return -1;
  }
  if (e->box.hx <= 0.0f || e->box.hy <= 0.0f || e->box.hz <= 0.0f) {
    return lvlerr(lineno, "lvlexit: half-extents cannot be must be > 0");
  }
  e->y += e->box.hy;
  exitcnt++;
  return 0;
}

static int
levelterrain(const char *args, int lineno) {
  char file[LVLPATHLEN], full[sizeof(LVLASSETDIR) + LVLPATHLEN];
  int n;
  if (terrainset) {
    return lvlerr(lineno, "terrain: already have a terrain for this map, "
        "only one terrain allowed per zone");
  }
  if (sscanf(args, " " PATHFMT "%n", file, &n) != 1) {
    return lvlerr(lineno, "usage: terrain <file> [args...]");
  }
  snprintf(full, sizeof(full), LVLASSETDIR "%s", file);
  if (!terrload(full, args + n)) {
    fprintf(stderr, "levelterrain: %d: failed to load terrain file at '%s' "
        "(was '%s')\n", lineno, full, file);
    return -1;
  }
  terrainset = 1;
  return 0;
}

int
lvlload(const char *fn) {
  FILE *f;
  char line[LINELEN], kw[LVLNAMELEN];
  char *hash;
  int lineno, ver, n, rc;
  size_t i;

  f = fopen(fn, "r");
  if (!f) {
    fprintf(stderr, "lvlload: couldn't load level file at %s!\n", fn);
    return -1;
  }
  lvlunload();
  curfn = fn;
  rc = 0;
  lineno = 1;

  if (!fgets(line, sizeof(line), f) ||
      sscanf(line, "scrap-level %d", &ver) != 1 || ver != LVLVERSION) {
    lvlerr(lineno, "missing or unsupported version header");
    fclose(f);
    return -1;
  }

  while (fgets(line, sizeof(line), f)) {
    lineno++;
    if (!strchr(line, '\n') && !feof(f)) {
      lvlerr(lineno, "line too long, truncated...");
    }
    hash = strchr(line, '#');
    if (hash) { *hash = '\0'; }
    /* blank or comment-only */
    if (sscanf(line, " " NAMEFMT "%n", kw, &n) != 1) { continue; }
    for (i = 0; i < NHANDLERS; i++) {
      if (!strcmp(kw, handlers[i].kw)) { break; }
    }
    if (i == NHANDLERS) {
      fprintf(stderr, "lvlload: %s:%d: unknown keyword '%s', skipped\n",
          fn, lineno, kw);
      continue;
    }
    /* keep going while reporting every error */
    if (handlers[i].fn(line+n, lineno) < 0) { rc = -1; }
  }
  fclose(f);
  if (zone[0] == '\0') {
    fprintf(stderr, "lvlload: %s has no zone record\n", fn);
    rc = -1;
  }
  if (!terrainset) {
    fprintf(stderr, "lvlload: %s has no terrain record: "
        "only statics to stand on\n", fn);
  }
  return rc;
}

void
lvlunload() {
  int i;
  lightcnt = 0;
  exitcnt = 0;
  terrunload();
  terrainset = 0;
  ntrctclear();
  worlditemclear();
  for (i = 0; i < entcnt; i++) {
    unregstatic(ents[i].ntt);
    killntt(ents[i].ntt);
  }
  entcnt = 0;
  markercnt = 0;
  zone[0] = '\0';
  title[0] = '\0';
}

const char * lvlzone() { return zone; }

const char * lvltitle() { return title; }

const Lvlmarker *
lvlmarker(const char *name) {
  int i;
  for (i = 0; i < markercnt; i++) {
    if (!strcmp(markers[i].name, name)) {
      return &markers[i];
    }
  }
  return NULL;
}

Visent *
lvlent(const char *name) {
  int i;
  for (i = 0; i < entcnt; i++) {
    if (!strcmp(ents[i].name, name)) {
      return ents[i].ntt;
    }
  }
  return NULL;
}

int lvllightcnt() { return lightcnt; }

const Lvllight *
lvllightat(int idx) {
  if (idx < 0 || idx >= lightcnt) { return NULL; }
  return &lights[idx];
}

int lvlexitcnt() { return exitcnt; }

const Lvlexit *
lvlexitat(int idx) {
  if (idx < 0 || idx >= exitcnt) { return NULL; }
  return &exits[idx];
}
