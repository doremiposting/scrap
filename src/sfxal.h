#ifndef SFXAL_H
#define SFXAL_H

int alinit();
void alkill();
int playtesttone(float freq, float duration);

int almusicload(const char *path);
void almusicunload();
void almusictoggle();
int alsfxload(const char *path);
int alsfxunload();
void alsfxplay(float x, float y, float z);
void alsfxstop();

void alsetlistener(float x, float y, float z, float yaw, float pitch);

#endif /* SFXAL_H */
