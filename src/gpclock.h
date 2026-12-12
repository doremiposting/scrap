#ifndef GPCLOCK_H
#define GPCLOCK_H

#include <stddef.h>

#define MINSPERHOUR 60u
#define MINSPERDAY (24u * MINSPERHOUR)
#define MINSPERWEEK (7u * MINSPERDAY)

/* NOTE: Clock starts at Monday 6am */
#define CLOCKSTART ((double)(1u * MINSPERDAY + 6u * MINSPERHOUR))
/* XXX: This is minutes-per-real-second, NOT seconds-per-real-minute */
/* For example: MM w/ SoIT is 2.5 secs per min, but 0.4 mins per sec */
/* Leave it alone so every in-game day is one real hour long */
#define CLOCKSCALE 0.4 
#define CLOCKFFSCALE 60.0

void clockinit(double startmin);
void clockupdate (double dt);
void clockskip(double mins);
void clocksetscale(double s);
void clockresetscale();
void clockset(double mins);
double clockscale();
double clocknow();
double clockweekmin();
int clockday();
const char * clockdayname(int day);
int clockdaybyname(const char *nm);
void clockfmt(char *buf, size_t n);

#endif /* GPCLOCK_H */
