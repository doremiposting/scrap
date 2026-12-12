#include <stdio.h>
#include <string.h>
#include <math.h>

#include "gpsave.h"
#include "gpgame.h"
#include "gplevel.h"
#include "gpclock.h"
#include "gpplayer.h"
#include "gpinventory.h"
#include "scrapplat.h"

#define SAVEMAGIC "SCRP"
#define SAVEVERSION 2u
#define MAXCHUNK 64

/* XXX: We need to start standardizing our numeric types against stdint.h */
static_assert(sizeof(double) == 8 && sizeof(unsigned long long) == 8,
    "save format stores doubles as 8 raw bytes");

static void putu8(FILE *f, unsigned char v) { fputc(v, f); }

static void
putu32(FILE *f, unsigned int v) {
  putu8(f, (unsigned char)(v & 0xff));
  putu8(f, (unsigned char)((v >> 8) & 0xff));
  putu8(f, (unsigned char)((v >> 16) & 0xff));
  putu8(f, (unsigned char)((v >> 24) & 0xff));
}

static void
putu64(FILE *f, unsigned long long v) {
  putu32(f, (unsigned int)(v & 0xffffffffu));
  putu32(f, (unsigned int)(v >> 32));
}

static void
putf32(FILE *f, float v) {
  unsigned int u;
  memcpy(&u, &v, sizeof(u));
  putu32(f, u);
}

static void
putf64(FILE *f, double v) {
  unsigned long long u;
  memcpy(&u, &v, sizeof(u));
  putu64(f, u);
}

static void
putchunkhdr(FILE *f, const char *tag, unsigned int len) {
  fwrite(tag, 1, 4, f);
  putu32(f, len);
}

static unsigned int
rdu32(const unsigned char *b) {
  return (unsigned int)b[0] | ((unsigned int)b[1] << 8) |
    ((unsigned int)b[2] << 16) | ((unsigned int)b[3] << 24);
}

static float
rdf32(const unsigned char *b) {
  unsigned int u;
  float v;
  u = rdu32(b);
  memcpy(&v, &u, sizeof(v));
  return v;
}

static double
rdf64(const unsigned char *b) {
  unsigned long long u;
  double v;
  u = (unsigned long long)rdu32(b) | ((unsigned long long)rdu32(b+4) << 32);
  memcpy(&v, &u, sizeof(v));
  return v;
}

typedef struct {
  int havezone, havepos, haverot, haveclock;
  char zone[LVLNAMELEN];
  float pos[3], rot[3];
  double clock;
  int havestat[PLEVEL_END];
  unsigned int xp[PLEVEL_END];
  unsigned char cl[PLEVEL_END], ml[PLEVEL_END];
  Inventoryslot inv[MAXINVSLOTS];
  int invcnt;
} Savestate;

static int
validzone(const unsigned char *b, unsigned int len) {
  unsigned int i;
  if (len == 0 || len > LVLNAMEMAX) { return 0; }
  for (i = 0; i < len; i++) {
    if (!((b[i] >= 'a' && b[i] <= 'z') || (b[i] >= 'A' && b[i] <= 'Z') ||
          (b[i] >= '0' && b[i] <= '9') || b[i] == '_' || b[i] == '-')) {
      return 0;
    }
  }
  return 1;
}

static int
readsave(const char *fn, Savestate *st) {
  FILE *f;
  unsigned char hdr[8], buf[MAXCHUNK];
  unsigned int version, len, id;
  int i, ok;
  memset(st, 0, sizeof(*st));
  f = fopen(fn, "rb");
  if (!f) {
    fprintf(stderr, "loadgame: couldn't open %s\n", fn);
    return 0;
  }
  ok = 0;
  if (fread(hdr, 1, 8, f) != 8 || memcmp(hdr, SAVEMAGIC, 4) != 0) {
    fprintf(stderr, "loadgame: %s isn't a scrap save file "
        "(have '%.4s', want '%s')\n", fn, hdr, SAVEMAGIC);
    goto done;
  }
  version = rdu32(hdr + 4);
  if (version != SAVEVERSION) {
    fprintf(stderr, "loadgame: %s uses save version %u, this build "
        "expects version %u instead.\n", fn, version, SAVEVERSION);
    goto done;
  }
  for (;;) {
    if (fread(hdr, 1, 8, f) != 8) {
      fprintf(stderr, "loadgame: %s truncated, no END chunk\n", fn);
      goto done;
    }
    len = rdu32(hdr+4);
    if (!memcmp(hdr, "END ", 4)) { break; }
    if (len > MAXCHUNK) {
      if (fseek(f, (long)len, SEEK_CUR) != 0) {
        fprintf(stderr, "loadgame: %s truncated inside a chunk\n", fn);
        goto done;
      }
      continue;
    }
    if (fread(buf, 1, len, f) != len) {
      fprintf(stderr, "loadgame: %s truncated inside a chunk\n", fn);
      goto done;
    }
    if (!memcmp(hdr, "ZONE", 4)) {
      if (!validzone(buf, len)) {
        fprintf(stderr, "loadgame: %s has an invalid zone name\n", fn);
        goto done;
      }
      memcpy(st->zone, buf, len);
      st->zone[len] = '\0';
      st->havezone = 1;
    } else if (!memcmp(hdr, "POSN", 4) && len == 12) {
      for (i = 0; i < 3; i++) { st->pos[i] = rdf32(buf+4*i); }
      st->havepos = 1;
    } else if (!memcmp(hdr, "ROTN", 4) && len == 12) {
      for (i = 0; i < 3; i++) { st->rot[i] = rdf32(buf+4*i); }
      st->haverot = 1;
    } else if (!memcmp(hdr, "CLCK", 4) && len == 8) {
      st->clock = rdf64(buf);
      st->haveclock = 1;
    } else if (!memcmp(hdr, "STAT", 4) && len == 7) {
      id = buf[0];
      if (id < PLEVEL_END) {
        st->xp[id] = rdu32(buf+1);
        st->cl[id] = buf[5];
        st->ml[id] = buf[6];
        st->havestat[id] = 1;
      }
    } else if (!memcmp(hdr, "INVT", 4) && len == 8) {
      if (st->invcnt < MAXINVSLOTS) {
        st->inv[st->invcnt].itemid = rdu32(buf);
        st->inv[st->invcnt].quantity = rdu32(buf+4);
        st->invcnt++;
      }
    }
  }
  if (!st->havezone || !st->havepos || !st->haverot || !st->haveclock) {
    if (!st->havezone) {
      fprintf(stderr, "loadgame: %s is missing a zone chunk\n", fn);
    }
    if (!st->havepos) {
      fprintf(stderr, "loadgame: %s is missing a pos chunk\n", fn);
    }
    if (!st->haverot) {
      fprintf(stderr, "loadgame: %s is missing a rotation chunk\n", fn);
    }
    if (!st->haveclock) {
      fprintf(stderr, "loadgame: %s is missing a clock chunk\n", fn);
    }
    goto done;
  }
  for (i = 0; i < 3; i++) {
    if (!isfinite(st->pos[i]) || !isfinite(st->rot[i])) {
      fprintf(stderr, "loadgame: %s has a non-finite position or rotation\n",
          fn);
      goto done;
    }
  }
  if (!isfinite(st->clock) || st->clock < 0.0) {
    fprintf(stderr, "loadgame: %s has invalid clock value\n", fn);
    goto done;
  }
  ok = 1;
done:
  fclose(f);
  return ok;
}

static void
applysave(const Savestate *st) {
  int i;
  if (gameenter(st->zone, 0) < 0) {
    fprintf(stderr, "loadgame: zone '%s' unusable, falling back\n",
        st->zone);
    gamerespawn();
  } else {
    playermove2(st->pos[0], st->pos[1], st->pos[2]);
    playerrot2(st->rot[0], st->rot[1], st->rot[2]);
  }
  P->dx = P->dy = P->dz = 0.0f;
  P->fallacc = 0.0f;
  P->mv = PLAYER_STANDING;
  for (i = 0; i < PLEVEL_END; i++) {
    if (!st->havestat[i]) { continue; }
    P->S[i] = st->xp[i];
    P->Cl[i] = st->cl[i];
    P->Ml[i] = st->ml[i];
  }
  invclear(P->inv);
  for (i = 0; i < st->invcnt; i++) {
    if (!invadditem(P->inv, st->inv[i].itemid, st->inv[i].quantity)) {
      fprintf(stderr, "loadgame: couldn't restore item %u x%u "
          "(unknown item or inventoryfull)\n",
          st->inv[i].itemid, st->inv[i].quantity);
    }
  }
  clockset(st->clock);
}

int
loadgame(const char *fn) {
  Savestate st;
  if (!P) { return 0; }
  if (!readsave(fn, &st)) { return 0; }
  applysave(&st);
  return 1;
}

int
savegame(const char *fn) {
  FILE *f;
  char tmp[256];
  const char *zone;
  size_t zlen;
  int i, n, ok;
  if (!P) { return 0; }
  zone = lvlzone();
  zlen = strlen(zone);
  if (zlen == 0) {
    fprintf(stderr, "savegame: no zone loaded, nothing to save\n");
    return 0;
  }
  n = snprintf(tmp, sizeof(tmp), "%s.tmp", fn);
  if (n < 0 || (size_t)n >= sizeof(tmp)) {
    fprintf(stderr, "savegame: save path too long\n");
    return 0;
  }
  f = fopen(tmp, "wb");
  if (!f) {
    fprintf(stderr, "savegame: couldn't open %s for writing\n", tmp);
    return 0;
  }
  fwrite(SAVEMAGIC, 1, 4, f);
  putu32(f, SAVEVERSION);
  putchunkhdr(f, "ZONE", (unsigned int)zlen);
  fwrite(zone, 1, zlen, f);
  putchunkhdr(f, "POSN", 12);
  putf32(f, P->x); putf32(f, P->y); putf32(f, P->z);
  putchunkhdr(f, "ROTN", 12);
  putf32(f, P->pitch); putf32(f, P->yaw); putf32(f, P->roll);
  putchunkhdr(f, "CLCK", 8);
  putf64(f, clocknow());
  for (i = 0; i < PLEVEL_END; i++) {
    putchunkhdr(f, "STAT", 7);
    putu8(f, (unsigned char)i);
    putu32(f, P->S[i]);
    putu8(f, P->Cl[i]);
    putu8(f, P->Ml[i]);
  }
  for (i = 0; i < MAXINVSLOTS; i++) {
    if (P->inv[i].itemid == ITEMID_NONE) { continue; }
    putchunkhdr(f, "INVT", 8);
    putu32(f, P->inv[i].itemid);
    putu32(f, P->inv[i].quantity);
  }
  putchunkhdr(f, "END ", 0);

  ok = !ferror(f);
  if (fclose(f) != 0) { ok = 0; }
  if (!ok) {
    fprintf(stderr, "savegame: write to %s failed, previous save untouched\n",
        tmp);
    remove(tmp);
    return 0;
  }
  if (!platreplacefile(tmp, fn)) {
    fprintf(stderr, "savegame: previous file untouched, new one left in %s\n",
        tmp);
    return 0;
  }
  return 1;
}
