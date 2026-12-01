#include <AL/al.h>
#include <AL/alc.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#pragma GCC diagnostic pop

#include "sfxal.h"

#define OALSAMPLERATE 44100
/* TODO: Can't we anchor this to M_PI instead? */
#define OALTWOPI 6.283185307179586f
/* TODO: We should have per-object or per-sound distances in the future. */
#define SFXREFDIST 2.0f
#define SFXROLLOFF 1.0f

static ALCdevice *dev;
static ALCcontext *ctx;

typedef struct {
  ALuint buffer;
  ALuint source;
  int loaded;
} Loopvoice;

#define SFXMAXVOICES 32

static Loopvoice bgm;
static Loopvoice voices[SFXMAXVOICES];
static int voicecnt;
static int playbgm;

static int loadoggbuffer(const char *path, ALuint *outbuf);
static int loopvoiceload(Loopvoice *v, const char *path);
static void loopvoiceunload(Loopvoice *v);
static void almusicapply();

static int
alcheckerror(const char *where) {
  ALenum err;
  err = alGetError();
  if (err == AL_NO_ERROR) { return 0; }
  fprintf(stderr, "OpenAL error at %s: %s\n", where, alGetString(err));
  return 1;
}

static int
alccheckerror(ALCdevice *d, const char *where) {
  ALenum err;
  err = alcGetError(d);
  if (err == ALC_NO_ERROR) { return 0; }
  fprintf(stderr, "OpenAL ALC error at %s: %s\n", where, alcGetString(d, err));
  return 1;
}

int
alinit() {
  dev = NULL; ctx = NULL;
  playbgm = 0;
  dev = alcOpenDevice(NULL);
  if (!dev) {
    fprintf(stderr, "alinit: alcOpenDevice found no device\n");
    return 0;
  }
  ctx = alcCreateContext(dev, NULL);
  if (alccheckerror(dev, "alcCreateContext") || !ctx) {
    alcCloseDevice(dev);
    dev = NULL;
    return 0;
  }
  if (!alcMakeContextCurrent(ctx)) {
    alccheckerror(dev, "alcMakeContextCurrent");
    alcDestroyContext(ctx);
    alcCloseDevice(dev);
    ctx = NULL; dev = NULL;
    return 0;
  }
  alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
  return 1;
}

void
alkill() {
  alcMakeContextCurrent(NULL);
  if (ctx) {
    alcDestroyContext(ctx);
    ctx = NULL;
  }
  if (dev) {
    alcCloseDevice(dev);
    dev = NULL;
  }
}

int
playtesttone(float freq, float duration) {
  size_t samplecnt;
  int16_t *samples;
  size_t i;
  float t, s;
  ALuint buffer;
  ALuint source;
  ALint state;
  struct timespec polldelay;

  samplecnt = (size_t)(duration * (float)OALSAMPLERATE);
  samples = calloc(samplecnt, sizeof(int16_t));
  if (!samples) {
    fprintf(stderr, "playtesttone: couldn't get memory for test tone!\n");
    return 0;
  }

  for (i = 0; i < samplecnt; i++) {
    t = (float)i / (float)OALSAMPLERATE;
    s = sinf(OALTWOPI * freq * t);
    samples[i] = (int16_t)(s * 32767.0f * 0.5f);
  }

  alGenBuffers(1, &buffer);
  if (alcheckerror("alGenBuffers")) {
    free(samples);
    return 0;
  }

  alBufferData(buffer, AL_FORMAT_MONO16, samples,
      (ALsizei)(samplecnt * sizeof(int16_t)), OALSAMPLERATE);
  free(samples);
  if (alcheckerror("alBufferData")) {
    alDeleteBuffers(1, &buffer);
    return 0;
  }
  alGenSources(1, &source);
  if (alcheckerror("alGenSources")) {
    alDeleteBuffers(1, &buffer);
    return 0;
  }

  alSourcei(source, AL_BUFFER, (ALint)buffer);
  alSourcePlay(source);
  if (alcheckerror("alSourcePlay")) {
    alDeleteSources(1, &source);
    alDeleteBuffers(1, &buffer);
    return 0;
  }

  polldelay.tv_sec = 0;
  polldelay.tv_nsec = 10000000;

  do {
    nanosleep(&polldelay, NULL);
    alGetSourcei(source, AL_SOURCE_STATE, &state);
  } while (state == AL_PLAYING);
  
  alDeleteSources(1, &source);
  alDeleteBuffers(1, &buffer);
  return 1;
}

static int
loadoggbuffer(const char *path, ALuint *outbuf) {
  int channels, samplerate, samples;
  short *pcm;
  ALenum format;

  pcm = NULL;
  samples = stb_vorbis_decode_filename(path, &channels, &samplerate, &pcm);
  if (samples < 0 || !pcm) {
    fprintf(stderr, "loadoggbuffer: failed to decode file at %s\n", path);
    return 0;
  }
  format = (channels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
  if (channels > 1) {
    fprintf(stderr,
        "loadoggbuffer: %s has %d-many channels and OpenAL cannot "
        "apply distance attenuation or panning to non-mono buffers.\n",
        path, channels);
  }
  alGenBuffers(1, outbuf);
  if (alcheckerror("alGenBuffers")) {
    free(pcm);
    return 0;
  }

  /* XXX: stb_vorbis_decode_filename returns frames not shorts,
   * multiply by channel count for the correct byte size to feed
   * alBufferData. If the audio is garbled, this is the likely
   * culprit. */
  alBufferData(*outbuf, format, pcm,
      (ALsizei)((size_t)samples * (size_t)channels * sizeof(short)),
      samplerate);
  free(pcm);
  if (alcheckerror("alBufferData")) {
    alDeleteBuffers(1, outbuf);
    return 0;
  }
  return 1;
}

static int
loopvoiceload(Loopvoice *v, const char *path) {
  if (!loadoggbuffer(path, &v->buffer)) { return 0; }
  alGenSources(1, &v->source);
  if (alcheckerror("alGenSources")) {
    alDeleteBuffers(1, &v->buffer);
    return 0;
  }
  alSourcei(v->source, AL_BUFFER, (ALint)v->buffer);
  alSourcei(v->source, AL_LOOPING, AL_TRUE);
  v->loaded = 1;
  return 1;
}

static void
loopvoiceunload(Loopvoice *v) {
  if (!v->loaded) { return; }
  alSourceStop(v->source);
  alDeleteSources(1, &v->source);
  alDeleteBuffers(1, &v->buffer);
  v->loaded = 0;
}

int
almusicload(const char *path) {
  if (!loopvoiceload(&bgm, path)) { return 0; }
  alSourcei(bgm.source, AL_SOURCE_RELATIVE, AL_TRUE);
  alSource3f(bgm.source, AL_POSITION, 0.0f, 0.0f, 0.0f);
  almusicapply();
  return 1;
}

void
almusicunload() {
  loopvoiceunload(&bgm);
}

void
almusictoggle() {
  playbgm = !playbgm;
  almusicapply();
}

static void
almusicapply() {
  if (!bgm.loaded) { return; }
  if (playbgm) { alSourcePlay(bgm.source); }
  else { alSourcePause(bgm.source); }
}

int
alsfxload(const char *path) {
  int handle, i;
  handle = -1;
  for (i = 0; i < voicecnt; i++) {
    if (!voices[i].loaded) { handle = i; break; }
  }
  if (handle < 0) {
    if (voicecnt >= SFXMAXVOICES) {
      fprintf(stderr, "alsfxload: voice table full (have %d, max %d)\n",
          voicecnt, SFXMAXVOICES);
      return -1;
    }
    handle = voicecnt++;
  }
  handle = voicecnt;
  if (!loopvoiceload(&voices[handle], path)) { return -1; }
  alSourcef(voices[handle].source, AL_REFERENCE_DISTANCE, SFXREFDIST);
  alSourcef(voices[handle].source, AL_ROLLOFF_FACTOR, SFXROLLOFF);
  return handle;
}

void
alsfxunload(int handle) {
  if (handle < 0 || handle >= voicecnt) { return; }
  loopvoiceunload(&voices[handle]);
}


void
alsfxunloadall() {
  int i;
  for (i = 0; i < voicecnt; i++) { loopvoiceunload(&voices[i]); }
  voicecnt = 0;
}

void
alsfxplay(int handle, float x, float y, float z) {
  ALint state;
  if (handle < 0 || handle >= voicecnt ||
      !voices[handle].loaded) { return; }
  alSource3f(voices[handle].source, AL_POSITION, x, y, z);
  alGetSourcei(voices[handle].source, AL_SOURCE_STATE, &state);
  if (state != AL_PLAYING) { alSourcePlay(voices[handle].source); }
}

void
alsfxstop(int handle) {
  if (handle < 0 || handle >= voicecnt ||
      !voices[handle].loaded) { return; }
  alSourceStop(voices[handle].source);
}

void
alsetlistener(float x, float y, float z, float yaw, float pitch) {
  ALfloat orient[6];

  /* Derive the forward vector the same way gfxgl does */
  /* If this sounds like it's panned backwards, negate fx/fz */
  orient[0] = -sinf(yaw) * cosf(pitch);
  orient[1] = sinf(pitch);
  orient[2] = -cosf(yaw) * cosf(pitch);
  orient[3] = 0.0f; orient[4] = 1.0f; orient[5] = 0.0f;

  alListener3f(AL_POSITION, x, y, z);
  alListenerfv(AL_ORIENTATION, orient);
}
