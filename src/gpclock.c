#include <stdio.h>
#include <string.h>
#include <math.h>

#include "gpclock.h"

/* XXX: Can we just make now/scale extern scope instead? */
static double now;
static double scale;

static const char *daynames[7] = {
  "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
};

void
clockinit(double startmin) {
  now = startmin;
  scale = CLOCKSCALE;
}

void clockupdate(double dt) { now += dt * scale; }
void clockskip(double mins) { if (mins > 0.0) { now += mins; } }
void clocksetscale(double s) { scale = s; }
void clockresetscale() { scale = CLOCKSCALE; }
/* XXX: Only set the time when loading, since loading replaces
 * all the time-dependent values at once. */
void clockset(double mins) { if (mins >= 0.0) { now = mins; } }
/* XXX: Can we just make now/scale extern scope instead? */
double clockscale() { return scale; }
double clocknow() { return now; }

double
clockweekmin() {
  return fmod(now, (double)MINSPERWEEK);
}

int
clockday() {
  return (int)(clockweekmin() / (double)MINSPERDAY);
}

const char *
clockdayname(int day) {
  if (day < 0 || day > 6) { return "???"; }
  return daynames[day];
}

int
clockdaybyname(const char *nm) {
  int i;
  for (i = 0; i < 7; i++) {
    if (!strcmp(nm, daynames[i])) { return i; }
  }
  return -1;
}

void
clockfmt(char *buf, size_t n) {
  unsigned m;
  m = (unsigned)clockweekmin();
  snprintf(buf, n, "%s %02u:%02u",
      clockdayname((int)(m / MINSPERDAY)),
      (m % MINSPERDAY) / MINSPERHOUR,
      m % MINSPERHOUR);
}
