#include <stdio.h>
#include <string.h>
#include <math.h>

#include "gpgame.h"
#include "gplevel.h"
#include "gpnpc.h"
#include "gpclock.h"
#include "gpplayer.h"
#include "gpinventory.h"
#include "gpworldspawn.h"
#include "gpinteractable.h"
#include "scrapgame.h"
#include "gpmove.h"
#include "gpsave.h"

#define NPCFILE LVLASSETDIR "npcs.def"
#define PLAYERMESH LVLASSETDIR "pill.obj"
#define SAVEFILE "save0.scr"

#define DROPOFFSET 1.5f

static char curzone[LVLNAMELEN];
static int exitarmed;

void dropselecteditem();
static void exitcheck();

static void
gamekeydown(Scrapkey k) {
  movekeydown(k);
  switch (k) {
    case SK_E:
      if (!ntrctisactive() && pickupnearest()) { break; }
      ntrcttoggle();
      break;
    case SK_SPACE:
      if (P->mv != PLAYER_JUMPING) {
        P->mv = PLAYER_JUMPING;
        P->dy = 20.0f;
        ntrctcancel();
      }
      break;
    case SK_TAB: invtoggle(); break;
    case SK_UP: if (invisopen()) { invcursormove(-1); } break;
    case SK_DOWN: if (invisopen()) { invcursormove(1); } break;
    case SK_X: if (invisopen()) { dropselecteditem(); } break;
    case SK_F1: gamereload(); break;
    case SK_F3: clockskip(60.0); break;
    case SK_F12:
      clocksetscale(clockscale() == CLOCKSCALE ? CLOCKFFSCALE : CLOCKSCALE);
      break;
    case SK_F5:
      if (savegame(SAVEFILE)) {
        fprintf(stderr, "saved to %s\n", SAVEFILE);
      }
      break;
    case SK_F9:
      if (loadgame(SAVEFILE)) {
        fprintf(stderr, "loaded from %s\n", SAVEFILE);
      }
      break;
    default: break;
  }
}

static void
gameframe(double dt) {
  exitcheck();
  movecamfollow();
  clockupdate(dt);
  npcupdate();
}

static const Gameapi api = {
  .title = "scrap",
  .init = gameinit,
  .kill = gamekill,
  .keydown = gamekeydown,
  .fixedstep = movestep,
  .frame = gameframe,
};

const Gameapi *gameapi() { return &api; }

static int
loadzonefile(const char *zone) {
  char path[sizeof(LVLASSETDIR) + LVLNAMELEN + sizeof(".lvl")];
  snprintf(path, sizeof(path), LVLASSETDIR "%s.lvl", zone);
  if (lvlload(path) < 0 && lvlzone()[0] == '\0') { return -1; }
  if (strcmp(lvlzone(), zone) != 0) {
    /* XXX: Must it? */
    fprintf(stderr, "loadzonefile: %s declares zone '%s', expected '%s' "
        "(zone ID must match filename)\n", path, lvlzone(), zone);
  }
  return 0;
}

static void
exitcheck() {
  const Lvlexit *e;
  char zone[LVLNAMELEN], marker[LVLNAMELEN];
  float px, py, pz;
  int i, hit;
  px = P->x + P->shape.offx;
  py = P->y + P->shape.offy;
  pz = P->z + P->shape.offz;
  hit = -1;
  for (i = 0; i < lvlexitcnt(); i++) {
    e = lvlexitat(i);
    if (aabbovlp(px, py, pz, &P->shape.aabb, e->x, e->y, e->z, &e->box)) {
      hit = i;
      break;
    }
  }
  if (hit < 0) { exitarmed = 1; return; }
  if (!exitarmed) { return; }
  e = lvlexitat(hit);
  snprintf(zone, sizeof(zone), "%s", e->zone);
  snprintf(marker, sizeof(marker), "%s", e->marker);
  if (gameenter(zone, 0) < 0) {
    gamerespawn();
  } else if (!gamespawnat(marker)) {
    fprintf(stderr, "exitcheck: zone '%s' has no marker '%s', "
        "using default '%s'\n",
        zone, marker, SPAWNMARKER);
    gamerespawn();
  }
}

void
dropselecteditem() {
  unsigned int itemid, qty;
  float dx, dz;
  Visent *ntt;
  if (!invtakeselected(P->inv, &itemid, &qty)) { return; }
  dx = sinf(P->yaw) * DROPOFFSET;
  dz = cosf(P->yaw) * DROPOFFSET;
  ntt = spawnworlditem(itemid, qty, P->x+dx, P->y, P->z+dz);
  if (!ntt) {
    /* Something went wrong loading worldspawn item, put it back */
    invadditem(P->inv, itemid, qty);
  }
}

int
gameinit(int audiook) {
  int rc;
  rc = 0;
  if (!loadxpcurve(LVLASSETDIR "xpcurve.def")) {
    fprintf(stderr, "gameinit: xp curve load reported failure "
        "(used fallback)\n");
  }
  if (!itemloadtable(LVLASSETDIR "items.def", PACKID_BASE)) {
    fprintf(stderr, "gameinit: failed to load item definitions\n");
    rc = -1;
  }
  if (!loadinteractdefs(LVLASSETDIR "interact.def")) {
    fprintf(stderr, "gameinit: failed to load interactable definitions\n");
    rc = -1;
  }
  if (audiook) { ntrctloadsfx(); }
  playerbuildup(PLAYERMESH);
  playermove2(0,0,0);
  clockinit(CLOCKSTART);
  if (gameenter(STARTZONE, 1) < 0) { rc = -1; }
  /* if (gameenter(DEVZONE, 1) < 0) { rc = -1; } */
  if (npcload(NPCFILE) < 0) {
    fprintf(stderr, "gameinit: %s loaded with errors\n", NPCFILE);
    rc = -1;
  }
  return rc;
}

void
gamekill() {
  npcunload();
  lvlunload();
  if (P) { playerteardown(P->id); }
}

int
gameenter(const char *zone, int respawn) {
  int rc;
  if (zone != curzone) {
    snprintf(curzone, sizeof(curzone), "%s", zone);
  }
  exitarmed = 0;
  rc = 0;
  if (loadzonefile(curzone) < 0) {
    rc = -1;
    if (strcmp(curzone, DEVZONE) != 0) {
      fprintf(stderr, "gameenter: zone '%s' unusable, falling back to '%s'\n",
          curzone, DEVZONE);
      loadzonefile(DEVZONE);
    }
  }
  if (respawn) {
    gamerespawn();
  }
  return rc;
}

int
gamespawnat(const char *marker) {
  const Lvlmarker *m;
  m = lvlmarker(marker);
  if (!m) { return 0; }
  playermove2(m->x, m->y + P->foot, m->z);
  P->yaw = m->yaw;
  P->dx = P->dy = P->dz = 0.0f;
  P->fallacc = 0.0f;
  P->mv = PLAYER_STANDING;
  if (P->view->cm == CAMERA_FOLLOW) {
    P->view->yaw = P->yaw + (float)M_PI;
  }
  return 1;
}

void
gamerespawn() {
  gamespawnat(SPAWNMARKER);
}

void
gamereload() {
  gameenter(curzone, 0);
  if (npcload(NPCFILE) < 0) {
    fprintf(stderr, "gamereload: %s reloaded with errors\n", NPCFILE);
  }
}

const char *gamezone() { return curzone; }
