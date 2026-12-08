

#include "gpnpc.h"

static const
Schedent *
schedactive(const Npc *n, unsigned now) {
  int i;
  for (i = n->schedcnt-1; i >= 0; i--) {
    if (n->sched[i].start <= now) {
      return &n->sched[i];
    }
  }
  return &n->sched[n->schedcnt-1];
}

static float
schedprogress(const Schedent *e, unsigned now) {
  unsigned elapsed;
  if (e->dur == 0) { return 1.0f; }
  elapsed = (now + MINSPERWEEK - e->start) % MINSPERWEEK;
  return (elapsed >= e->dur ? 1.0f : (float)elapsed / e->dur);
}
