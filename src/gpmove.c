#include <math.h>

#include "gpmove.h"
#include "gpplayer.h"
#include "gpinteractable.h"

#define WALKACCEL 100.0f

static float shx = 12.0f, shy = 12.0f, shz = 12.0f;


void
movekeydown(Scrapkey k) {
  if (k == SK_W || k == SK_A || k == SK_S || k == SK_D) {
    ntrctcancel();
  }
}

void
movestep(float dt) {
  float ax, az, fx, fz, a;
  ax = az = 0.0f;
  fx = sinf(P->yaw);
  fz = cosf(P->yaw);
  a = WALKACCEL * dt;
  if (inputheld(SK_W)) { ax += fx * a; az += fz * a; }
  if (inputheld(SK_S)) { ax -= fx * a; az -= fz * a; }
  if (inputheld(SK_A)) { ax += fz * a; az -= fx * a; }
  if (inputheld(SK_D)) { ax -= fz * a; az += fx * a; }
  playerintegrate(dt, ax, 0.0f, az);
  playercollide();
  ntrctupdate(dt);
}

void
movecamfollow() {
  static int synced = 0;
  if (P->view->cm != CAMERA_FOLLOW) {
    synced = 0;
    return;
  }
  if (!synced) {
    P->view->yaw = P->yaw + (float)M_PI;
    synced = 1;
  }
  cammove2(P->view,
      P->x - sinf(P->view->yaw) * shx,
      P->y + tanf(P->view->pitch) * shy,
      P->z + cosf(P->view->yaw) * shz);
}

void
moveshoulder(float dx, float dy, float dz) {
  shx += dx; shy += dy; shz += dz;
}
