#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "main.h"
#include "gpnpc.h"
#include "gfxobj.h"

#define LINELEN 256

typedef int (*Npchandler)(const char *args, int lineno);

static Npc npcs[MAXNPCS];
static int npccount;
static Npc *cur;
static const char *curfn;

static int npcbeginkw(const char *args, int lineno);
static int npcmeshkw(const char *args, int lineno);
static int npcatkw(const char *args, int lineno);
static int npcendkw(const char *args, int lineno);

static const struct {
  const char *kw;
  Npchandler fn;
} handlers[] = {
  { "npc", npcbeginkw },
  { "mesh", npcmeshkw },
  { "at", npcatkw },
  { "end", npcendkw},
};
#define NHANDLERS (sizeof(handlers) / sizeof(handlers[0]))

static int
npcerr(int lineno, const char *msg) {
  fprintf(stderr, "gpnpc.c: %s: %d: %s\n", curfn, lineno, msg);
  return -1;
}

static int
schedcmp(const void *a, const void *b) {
  const Schedent *x, *y;
  x = a; y = b;
  return (int)x->start - (int)y->start;
}

static int
npcfinish(int lineno) {
  Npc *n;
  int i, rc;
  unsigned st, next;
  n = cur;
  cur = NULL;
  rc = 0;
  if (n->mesh[0] == '\0') { npcerr(lineno, "npc has no mesh"); rc = -1; }
  if (n->schedcnt == 0) {
    npcerr(lineno, "npc has no schedule entries");
    rc = -1;
  }
  if (rc < 0) { return rc; }
  qsort(n->sched, (size_t)n->schedcnt, sizeof(Schedent), schedcmp);
  for (i = 0; i < n->schedcnt; i++) {
    st = n->sched[i].start;
    next = (i + 1 < n->schedcnt) ? n->sched[i+1].start
                                : n->sched[0].start + MINSPERWEEK;
    if (next == st) {
      fprintf(stderr, "npcfinish: %s: npc '%s': two entries start %s %02u:%02u\n",
          curfn, n->name, clockdayname((int)(st / MINSPERDAY)),
          (st % MINSPERDAY) / MINSPERHOUR, st % MINSPERHOUR);
      rc = -1;
    } else if (n->sched[i].dur > next - st) {
      fprintf(stderr, "npcfinish: %s: npc '%s': warning: move at %s %02u:%02u "
          "runs past next entry and will be cut short.\n",
          curfn, n->name, clockdayname((int)(st / MINSPERDAY)),
          (st % MINSPERDAY) / MINSPERHOUR, st % MINSPERHOUR);
    }
  }
  if (rc == 0) {
    n->lastent = -1;
    npccount++;
  }
  return rc;
}

static int
npcbeginkw(const char *args, int lineno) {
  char name[LVLNAMELEN];
  int i, rc;
  rc = 0;
  if (cur) {
    npcerr(lineno, "npc: previous block missing 'end', close it out first");
    npcfinish(lineno);
    rc = -1;
  }
  if (sscanf(args, NAMEFMT, name) != 1) {
    return npcerr(lineno, "usage: npc <name>");
  }
  if (npccount >= MAXNPCS) {
    fprintf(stderr, "npcbeginkw: %s:%d: adding another NPC would exceed "
        "MAXNPCS (have %d, max %d)\n", curfn, lineno, npccount, MAXNPCS);
    return -1;
  }
  for (i = 0; i < npccount; i++) {
    /* TODO: There's a world in which this is desireable. Re-evaluate later. */
    if (!strcmp(npcs[i].name, name)) {
      return npcerr(lineno, "duplicate npc name");
    }
  }
  cur = &npcs[npccount];
  memset(cur, 0, sizeof(*cur));
  memcpy(cur->name, name, sizeof(cur->name));
  return rc;
}

static int
npcmeshkw(const char *args, int lineno) {
  if (!cur) { return npcerr(lineno, "mesh: outside npc block"); }
  if (sscanf(args, PATHFMT, cur->mesh) != 1) {
    return npcerr(lineno, "usage: mesh <path>");
  }
  return 0;
}

/* examples include "Mon", "Mon-Fri", ranges can wrap e.g. "Fri-Mon" */
/* "Wildcard" entry is Sun-Sat */
static int
parsedays(const char *s, int *d0, int *d1) {
  char a[4], b[4];
  size_t len;
  int n;
  len = strlen(s);
  if (len != 3 && len != 7) { return -1; }
  n = sscanf(s, "%3[A-Za-z]-%3[A-Za-z]", a, b);
  if (n < 1 || (len == 7 && n != 2)) { return -1; }
  *d0 = clockdaybyname(a);
  *d1 = (n == 2) ? clockdaybyname(b) : *d0;
  return (*d0 < 0 || *d1 < 0) ? -1 : 0;
}

static int
npcatkw(const char *args, int lineno) {
  char days[16], zone[LVLNAMELEN], mk[LVLNAMELEN];
  unsigned hh, mm, dur;
  int d0, d1, d, n, off;
  const char *p;
  Schedent tmp;
  if (!cur) { return npcerr(lineno, "at: outside npc block"); }
  if (sscanf(args, " %15s %u:%u %u " NAMEFMT "%n",
        days, &hh, &mm, &dur, zone, &n) != 5) {
    return npcerr(lineno, "usage: at <Day|Day-Day> HH:MM dur zone marker [marker...]");
  }
  if (hh > 23 || mm > 59) { return npcerr(lineno, "at: bad time"); }
  if (dur >= MINSPERWEEK) {
    return npcerr(lineno, "at duration longer than a week");
  }
  if (parsedays(days, &d0, &d1) < 0) {
    return npcerr(lineno, "at: bad day or day range");
  }
  memset(&tmp, 0, sizeof(tmp));
  tmp.dur = (unsigned short)dur;
  memcpy(tmp.zone, zone, sizeof(tmp.zone));
  p = args + n;
  while (sscanf(p, NAMEFMT "%n", mk, &off) == 1) {
    if (tmp.pathlen >= MAXSCHEDPATH) {
      fprintf(stderr, "npcatkw: at: %d: schedule path too long, have %d, max %d\n",
          lineno, tmp.pathlen, MAXSCHEDPATH);
      return -1;
    } 
    memcpy(tmp.path[tmp.pathlen], mk, sizeof(mk));
    tmp.pathlen++;
    p += off;
  }
  if (tmp.pathlen == 0) {
    return npcerr(lineno, "at: needs at least one marker");
  }
  d = d0;
  for (;;) {
    if (cur->schedcnt >= MAXSCHEDENTS) {
      fprintf(stderr, "npcatkw: at: %d: too many schedule entries, have %d, max %d\n",
          lineno, cur->schedcnt, MAXSCHEDENTS);
      return -1;
    }
    tmp.start = (unsigned short)((unsigned)d * MINSPERDAY + hh * MINSPERHOUR + mm);
    cur->sched[cur->schedcnt++] = tmp;
    if (d == d1) { break; }
    d = (d + 1) % 7;
  }
  return 0;
}

static int
npcendkw(const char *args, int lineno) {
  UNUSED(args);
  if (!cur) { return npcerr(lineno, "end: outside npc block"); }
  return npcfinish(lineno);
}

static int
schedactive(const Npc *n, unsigned now) {
  int i;
  for (i = n->schedcnt-1; i >= 0; i--) {
    if (n->sched[i].start <= now) {
      return i;
    }
  }
  return n->schedcnt - 1;
}

static float
schedprogress(const Schedent *e, double now) {
  double elapsed;
  if (e->dur == 0) { return 1.0f; }
  elapsed = fmod((now - (double)e->start + (double)MINSPERWEEK),
        (double)MINSPERWEEK);
  return (elapsed >= (double)e->dur ? 1.0f
    : (float)(elapsed / (double)e->dur));
}

int
npcload(const char *fn) {
  FILE *f;
  char line[LINELEN], kw[LVLNAMELEN];
  char *hash;
  int lineno, ver, n, rc;
  size_t i;
  f = fopen(fn, "r");
  if (!f) {
    fprintf(stderr, "npcload: couldn't open %s\n", fn);
    return -1;
  }
  npcunload();
  curfn = fn;
  rc = 0;
  lineno = 1;
  ver = -1;
  if (!fgets(line, sizeof(line), f) ||
      sscanf(line, "scrap-npcs %d", &ver) != 1 || ver != NPCVERSION) {
    fprintf(stderr, "npcload: missing or unsupported version header "
        "in file %s (have %d, require %d)\n",
        fn, ver, NPCVERSION);
    fclose(f);
    return -1;
  }
  while (fgets(line, sizeof(line), f)) {
    lineno++;
    if (!strchr(line, '\n') && !feof(f)) {
      npcerr(lineno, "line too long, truncated");
    }
    hash = strchr(line, '#');
    if (hash) { *hash = '\0'; }
    if (sscanf(line, " " NAMEFMT "%n", kw, &n) != 1) { continue; }
    for (i = 0; i < NHANDLERS; i++) {
      if (!strcmp(kw, handlers[i].kw)) { break; }
    }
    if (i == NHANDLERS) {
      fprintf(stderr, "npcload: %s:%d: unknown keyword '%s', skipped\n",
          fn, lineno, kw);
      continue;
    }
    if (handlers[i].fn(line+n, lineno) < 0) { rc = -1; }
  }
  if (cur) {
    npcerr(lineno, "missing 'end' at EOF");
    npcfinish(lineno);
    rc = -1;
  }
  fclose(f);
  return rc;
}

void
npcunload() {
  int i;
  for (i = 0; i < npccount; i++) {
    if (npcs[i].ntt) {
      killntt(npcs[i].ntt);
      npcs[i].ntt = NULL;
    }
  }
  npccount = 0;
  cur = NULL;
}

int
npccnt() {
  return npccount;
}

const Npc *
npcat(int idx) {
  if (idx < 0 || idx >= npccount) { return NULL; }
  return &npcs[idx];
}

static int
pathpos(const Schedent *e, float t, float *x, float *y, float *z, float *yaw) {
  const Lvlmarker *m[MAXSCHEDPATH];
  float seg[MAXSCHEDPATH];
  float total, d, f, dx, dy, dz;
  int i, last;
  for (i = 0; i < e->pathlen; i++) {
    m[i] = lvlmarker(e->path[i]);
    if (!m[i]) { return 0; }
  }
  last = e->pathlen - 1;
  total = 0.0f;
  for (i = 0; i < last; i++) {
    dx = m[i+1]->x - m[i]->x;
    dy = m[i+1]->y - m[i]->y;
    dz = m[i+1]->z - m[i]->z;
    seg[i] = sqrtf(dx*dx + dy*dy + dz*dz);
    total += seg[i];
  }
  if (last == 0 || t >= 1.0f || total <= 0.0f) {
    *x = m[last]->x; *y = m[last]->y; *z = m[last]->z;
    *yaw = m[last]->yaw;
    return 1;
  }
  d = t * total;
  for (i = 0; i < last; i++) {
    if (d <= seg[i] || i == last - 1) {
      f = (seg[i] > 0.0f) ? d / seg[i] : 1.0f;
      if (f > 1.0f) { f = 1.0f; }
    dx = m[i+1]->x - m[i]->x;
    dz = m[i+1]->z - m[i]->z;
    *x = m[i]->x + dx * f;
    *y = m[i]->y + (m[i+1]->y - m[i]->y) * f;
    *z = m[i]->z + dz * f;
    *yaw = (dx != 0.0f || dz != 0.0f) ? atan2f(dx, dz) : m[i+1]->yaw;
    return 1;
    }
    d -= seg[i];
  }
  fprintf(stderr, "pathpos: You weren't supposed to reach this part.\n");
  return 1; /* Unreachable */
}

static void
npcdespawn(Npc *n) {
  if (n->ntt) {
    killntt(n->ntt);
    n->ntt = NULL;
  }
}

void
npcupdate() {
  Npc *n;
  const Schedent *e;
  Mesh *m;
  double wm;
  float t, x, y, z, yaw, mn[3], mx[3];
  int i, ei;
  char path[sizeof(LVLASSETDIR) + LVLPATHLEN];
  wm = clockweekmin();
  for (i = 0; i < npccount; i++) {
    n = &npcs[i];
    ei = schedactive(n, (unsigned)wm);
    e = &n->sched[ei];
    if (ei != n->lastent) {
      n->lastent = ei;
      n->warned = 0;
      /* New entry gets a fresh attempt */
    }
    if (strcmp(e->zone, lvlzone()) != 0) {
      npcdespawn(n);
      continue;
    }
    if (n->warned) { continue; }
    t = schedprogress(e, wm);
    if (!pathpos(e, t, &x, &y, &z, &yaw)) {
      fprintf(stderr, "npcupdate: npc '%s': path marker missing from zone '%s'\n",
          n->name, e->zone);
      n->warned = 1;
      npcdespawn(n);
      continue;
    }
    if (!n->ntt) {
      snprintf(path, sizeof(path), LVLASSETDIR "%s", n->mesh);
      m = loadobj(path);
      if (!m) {
        fprintf(stderr, "npcupdate: npc '%s': failed to load mesh %s\n",
            n->name, path);
        n->warned = 1;
        continue;
      }
      n->ntt = newnttfrommesh(m);
      if (!n->ntt) {
        fprintf(stderr, "npcupdate: npc '%s': failed to initialize entity from valid mesh\n", n->name);
        killmesh(m);
        n->warned = 1;
        continue;
      }
      meshyawbounds(m, 0.0f, mn, mx);
      n->foot = -mn[1];
    }
    nttmove2(n->ntt, x, y + n->foot, z);
    nttrot2(n->ntt, 0.0f, yaw, 0.0f);
  }
}

void
npcdump() {
  int i, j;
  unsigned st;
  const Schedent *e;
  for (i = 0; i < npccount; i++) {
    fprintf(stderr, "npcdump: npc '%s' (%d entries)\n",
        npcs[i].name, npcs[i].schedcnt);
    for (j = 0; j < npcs[i].schedcnt; j++) {
      e = &npcs[i].sched[j];
      st = e->start;
      fprintf(stderr, "npcdump:"
          " %s %02u:%02u dur %u zone %s, %d markers\n",
          clockdayname((int)(st / MINSPERDAY)),
          (st % MINSPERDAY) / MINSPERHOUR, st % MINSPERHOUR,
          (unsigned)e->dur, e->zone, e->pathlen);
    }
  }
}
