#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stddef.h>

#include "main.h"

/* TODO: This will need to be a md3 later on for animation support... */
#include "gfxobj.h"
#include "gpchar.h"
#include "gfxterrain.h"
#include "gpplayer.h"
#include "gptable.h"
#include "gpinventory.h"
/* TODO: If we ever have multiplayer support, this will need to be an array of... */
Player *P;

#define MAXPLAYERLEVEL 120
#define XPREFLEVEL 99

static const char *statnames[PLEVEL_END] = {
#define X(id, nm) nm,
  PLEVEL_TYPELIST
#undef X
};

int
statfromname(const char *name) {
  int i;
  for (i = 0; i < PLEVEL_END; i++) {
    if (!strcmp(statnames[i], name)) { return i; }
  }
  return -1;
}

typedef struct {
  unsigned softcap;
  unsigned levelsperdouble;
  unsigned targetxp;
  unsigned maxxp;
} Xpcurvedef;

static const Fielddef xpcurvefields[] = {
  { "softcap", FIELD_UINT, offsetof(Xpcurvedef, softcap), 0 },
  { "levelsperdouble", FIELD_UINT, offsetof(Xpcurvedef, levelsperdouble), 0 },
  { "targetxp", FIELD_UINT, offsetof(Xpcurvedef, targetxp), 0 },
  { "maxxp", FIELD_UINT, offsetof(Xpcurvedef, maxxp), 0 },
};

static unsigned xpthresh[MAXPLAYERLEVEL + 1];
static unsigned xpcurvesoftcap = MAXPLAYERLEVEL;
static unsigned xpcurvemaxxp = 0xffffffffu;

static
void
xpcurvefallback(Xpcurvedef *def) {
  def->softcap = 99;
  def->levelsperdouble = 10;
  def->targetxp = 10000000u;
  def->maxxp = 200000000u;
}

int
loadxpcurve(const char *fn) {
  Xpcurvedef def;
  double r, denom, base, acc;
  unsigned n;
  int ok;
  ok = (loadtable(fn, xpcurvefields, FIELDCOUNT(xpcurvefields), &def,
          sizeof(def), 1) == 1);
  if (ok) {
    if (def.softcap < 2 || def.softcap > MAXPLAYERLEVEL) {
      fprintf(stderr, "%s: levelcap %u doesn't match compiled MAXPLAYERLEVEL (%d)\n",
          fn, def.softcap, MAXPLAYERLEVEL);
      ok = 0;
    } else if (def.levelsperdouble < 1) {
      fprintf(stderr, "%s: levelsperdouble must be at least 1\n", fn);
      ok = 0;
    } else if (def.maxxp < def.targetxp) {
      fprintf(stderr, "%s: maxxp (%u) is below targetxp (%u) -- softcap unreachable\n",
          fn, def.maxxp, def.targetxp);
      ok = 0;
    }
  }
  if (!ok) {
    fprintf(stderr, "%s: using built-in fallback xp curve\n", fn);
    xpcurvefallback(&def);
  }
  xpcurvesoftcap = def.softcap;
  xpcurvemaxxp = def.maxxp;
  r = pow(2.0, 1.0 / (double)def.levelsperdouble);
  denom = r * (pow(r, (double)(XPREFLEVEL - 1)) - 1.0) / (r - 1.0);
  base = (double)def.targetxp / denom;
  xpthresh[1] = 0;
  acc = 0.0;
  for (n = 1; n < def.softcap; n++) {
    acc += base * pow(r, (double)n);
    xpthresh[n+1] = (unsigned)(acc + 0.5);
  }
  return ok;
}

static
unsigned char
levelforxp(unsigned xp) {
  unsigned lvl;
  lvl = 1;
  while (lvl < xpcurvesoftcap && xp >= xpthresh[lvl+1]) { lvl++; }
  return (unsigned char)lvl;
}

void
playergivexp(Playerstatistics stat, unsigned amount) {
  unsigned char newmax, delta;
  unsigned long long newxp;
  newxp = (unsigned long long)P->S[stat] + amount;
  if (newxp > xpcurvemaxxp) { newxp = xpcurvemaxxp; }
  P->S[stat] = (unsigned)newxp;
  newmax = levelforxp(P->S[stat]);
  if (newmax > P->Ml[stat]) {
    delta = (unsigned char)(newmax - P->Ml[stat]);
    P->Ml[stat] = newmax;
    P->Cl[stat] = (unsigned char)(P->Cl[stat] + delta);
    fprintf(stdout, "stat %d leveled up to %d\n", stat, newmax);
  }
}

unsigned int
playerbuildup(const char *meshfp) {
  int i;
  /* TODO: If we ever have multiplayer support, this will need to be a
   * pointer to a new struct of. For now, just make a player with id 0
   * using the global *P */
  P = calloc(1, sizeof(Player));
  P->id = 0;
  /* TODO: This will need to be a md3 later on for animation support... */
  P->m = loadobj(meshfp);
  P->foot = meshfootoffset(P->m);
  P->mv = PLAYER_STANDING;
  /* TODO: When this fails to load, 0 gets passed to drawm and then segfault.
   * We need a way to fail loudly... */
  P->view = buildupcam(0, 3, 5, 0, 0, 0, CAMERA_FREECAM);
  P->view->cm = CAMERA_FOLLOW;
  /* P->x = P->y = P->z = 0; */
  P->x = P->z = 0; P->y = 3;
  P->pitch = 0; P->yaw = 0; P->roll = 0;
  /* XXX: Placeholder AABB, remove me later */
  P->shape.kind = SHAPE_AABB;
  P->shape.aabb.hx = 0.4f;
  P->shape.aabb.hy = 0.9f;
  P->shape.aabb.hz = 0.4f;
  P->shape.offx = 0.0f;
  P->shape.offy = P->shape.aabb.hy - P->foot;
  P->shape.offz = 0.0f;
  for (i = 0; i < PLEVEL_END; i++) {
    P->Cl[i] = P->Ml[i] = 1;
  }
  P->inv = buildupinventory();
  return P->id;
}
void
playerteardown(unsigned int id) {
  /* TODO: If we ever have multiplayer support, this will need to be a
   * pointer to a new struct of. For now, ignore id, because it'll always
   * be 0, and teardown the global player struct *P */
  (void)(id);
  teardowncam(P->view);
  free(P->inv);
  killmesh(P->m);
  free(P);
}
void
playermove2(float x, float y, float z) {
  P->x = x; P->y = y; P->z = z;
  P->prevy = y; /* this is a teleport, don't search floors from old height */
}
void
playermovealong(float dx, float dy, float dz) {
  P->x += dx; P->y += dy; P->z += dz;
}
void playerheight(float y) { P->y = y; P->prevy = y; }
#define MAXCOLLPASSES 4
static void
applypush(float pushx, float pushy, float pushz) {
  float len, nx, ny, nz, vn;
  len = sqrtf(pushx*pushx + pushy*pushy + pushz*pushz);
  if (len <= 0.0f) { return; }
  P->x += pushx; P->y += pushy; P->z += pushz;
  nx = pushx / len; ny = pushy / len; nz = pushz / len;
  /* when moving into a surface,
   * you should cancel V such that you slide along it */
  vn = P->dx*nx + P->dy*ny + P->dz*nz;
  if (vn < 0.0f) {
    P->dx -= vn * nx; P->dy -= vn * ny; P->dz -= vn * nz;
  }
  if (ny >= TERRWALKABLE && P->dy <= 0.0f) {
    P->fallacc = 0.0f;
    P->mv = PLAYER_STANDING;
  }
}
void
playercollide() {
  int i, j, hit, s;
  float px, py, pz, sx, sy, sz, pushx, pushy, pushz, feet, r, cy;
  for (j = 0; j < MAXCOLLPASSES; j++) {
    hit = 0;
    if (P->shape.kind == SHAPE_AABB) {
      for (i = 0; i < staticnttcnt; i++) {
        if (staticentities[i]->shape.kind != SHAPE_AABB) { continue; }
        px = P->x + P->shape.offx;
        py = P->y + P->shape.offy;
        pz = P->z + P->shape.offz;
        sx = staticentities[i]->x + staticentities[i]->shape.offx;
        sy = staticentities[i]->y + staticentities[i]->shape.offy;
        sz = staticentities[i]->z + staticentities[i]->shape.offz;
        if (aabbcomp(px, py, pz, &P->shape.aabb,
              sx, sy, sz, &staticentities[i]->shape.aabb,
              &pushx, &pushy, &pushz)) {
          applypush(pushx, pushy, pushz);
          hit = 1;
        }
      }
    }
    if (terrainpushout(P->x, P->y - P->foot, P->prevy - P->foot,
          P->z, &pushy)) {
      applypush(0.0f, pushy, 0.0f);
      hit = 1;
    }
    /* for terrain walls and ceilings: two spheres stacked in the body;
     * lower one sits TERRSTEP up so short ledges are stepped on to */
    r = P->shape.aabb.hx;
    for (s = 0; s < 2; s++) {
      feet = P->y - P->foot;
      cy = feet + (s == 0 ? TERRSTEP + r : 2.0f * P->shape.aabb.hy - r);
      if (terrpushsphere(P->x, cy, P->z, r, &pushx, &pushy, &pushz)) {
        applypush(pushx, pushy, pushz);
        hit = 1;
      }
    }
    if (!hit) { break; }
  }
}
void
playerintegrate(float dt, float ax, float ay, float az) {
  float speed, scale, damp;
  const float MAX = 280.0f, FRICTION = 10.0f;
  P->prevy = P->y;
  P->dx += ax; P->dy += ay; P->dz += az;
  speed = sqrtf(P->dx*P->dx + P->dy*P->dy + P->dz*P->dz);
  if (speed > MAX) {
    scale = MAX / speed;
    P->dx *= scale; P->dy *= scale; P->dz *= scale;
  }
  P->x += P->dx * dt; P->y += P->dy * dt; P->z += P->dz * dt;
  damp = fmaxf(0, 1-FRICTION*dt);
  P->dx *= damp; P->dz *= damp;
  if (P->dy <= 0.0f) {
    P->fallacc += 0.1f;
    P->dy -= 0.5f * P->fallacc;
  } else {
    P->dy -= 0.5f;
  }
}
void
playerrot2(float p, float y, float r) {
  P->pitch = p; P->yaw = y; P->roll = r;
}
void
playerrotalong(float dp, float dy, float dr) {
  P->pitch += dp; P->yaw += dy; P->roll += dr;
}
float
projectorg() {
  return atan2f(P->z, P->x);
}
Camera *
buildupcam(float x, float y, float z, float p, float yaw, float r, Cameramode cm) {
  Camera *c;
  c = calloc(1, sizeof(Camera));
  c->cm = cm;
  c->x = x; c->y = y; c->z = z;
  c->pitch = p; c->yaw = yaw; c->roll = r;
  return c;
}
void teardowncam(Camera *c) { free(c); }
void
cammove2(Camera *c, float x, float y, float z) {
  c->x = x; c->y = y; c->z = z;
}
void
cammovealong(Camera *c, float dx, float dy, float dz) {
  c->x += dx; c->y += dy; c->z += dz;
}
void
camlookat(Camera *c, float x, float y, float z) {
  float dx, dy, dz, hypo;
  dx = x - c->x; dy = y - c->y; dz = z - c->z;
  c->yaw = atan2f(dx, dz);
  hypo = sqrtf(dx*dx + dz*dz);
  c->pitch = atan2f(-dy, hypo);
}
void
orbitcam(Camera *c, float dth, float r) {
  UNUSED(c);
  P->view->yaw += dth;
  P->view->x = P->x + cosf(P->view->yaw) * r;
  P->view->y = P->y + 3.0f;
  P->view->z = P->z + sinf(P->view->yaw) * r;
  camlookat(P->view, P->x, P->y, P->z);
}
void
camrot2(Camera *c, float p, float y, float r) {
  c->pitch = p; c->yaw = y; c->roll = r;
}
void
camrotalong(Camera *c, float dp, float dy, float dr) {
  c->pitch += dp; c->yaw += dy; c->roll += dr;
}
