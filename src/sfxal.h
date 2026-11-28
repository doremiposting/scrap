#ifndef SFXAL_H
#define SFXAL_H

int alinit();
void alkill();
int playtesttone(float freq, float duration);

int almusicload(const char *path);
void almusicunload();
void almusictoggle();
int alsfxload(const char *path);
void alsfxunload(int handle);
void alsfxunloadall();
void alsfxplay(int handle, float x, float y, float z);
void alsfxstop(int handle);

void alsetlistener(float x, float y, float z, float yaw, float pitch);

#endif /* SFXAL_H */
