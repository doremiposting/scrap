#include <stdio.h>
#include <string.h>
#define NOB_IMPLEMENTATION
#define NOB_STRIP_PREFIX
#include "nob.h"

#if defined(_WIN32)
#define WINCC "gcc"
#define WINAR "ar"
#else
#define WINCC "x86_64-w64-mingw32-gcc"
#define WINAR "x86_64-w64-mingw32-ar"
#endif
#define OPENALWIN "contrib/openal-soft"

typedef enum { TGT_ZERO = 0, TGT_LINUX, TGT_WIN } Target;

typedef struct {
  Target tgt;
  int release;
  const char *cc, *ar;
  const char *platform;
  const char *platsupport;
  const char *exe;
  const char *dir;
} Build;

typedef struct {
  const char *src;
  int engine;
  const char *extra;
} Unit;

static const Unit units[] = {
  /* engine side */
  { "gfxgl.c",          1, NULL },
  { "gfxobj.c",         1, NULL },
  { "gfxprim.c",        1, NULL },
  { "gfxterrain.c",     1, NULL,},
  { "gfxtex.c",         1, "-Icontrib/stb" },
  { "gfxttf.c",         1, "-Icontrib/stb" },
  { "sfxal.c",          1, "-Icontrib/stb" },
  { "gpcoll.c",         1, NULL },
  { "gpchar.c",         1, NULL },
  { "gptable.c",        1, NULL },
  { "gplevel.c",        1, NULL },
  { "scrapgame.c",      1, NULL },
  /* game side */
  { "gpgame.c",         0, NULL },
  { "gpmove.c",         0, NULL },
  { "gpplayer.c",       0, NULL },
  { "gpinventory.c",    0, NULL },
  { "gpinteractable.c", 0, NULL },
  { "gpworldspawn.c",   0, NULL },
  { "gpsave.c",         0, NULL },
  { "gpnpc.c",          0, NULL },
  { "gpclock.c",        0, NULL },

};
#define NUNITS (sizeof(units) / sizeof(units[0]))

static Cmd cmd = {0};

static void
cflags(const Build *b) {
  cmd_append(&cmd, b->cc, "-std=c2y", "-pedantic",
      "-Wall", "-Wextra", "-Wformat", "-Wformat=2",
      "-Wconversion", "-Wsign-conversion", "-Werror=format-security",
      "-Wimplicit-fallthrough", "-Werror=implicit",
      "-Werror=incompatible-pointer-types", "-Werror=int-conversion",
      "-Werror=format", "-Werror=float-conversion",
  /*  "-Wdouble-promotion", */
      "-Werror=stringop-overread", "-Werror=stringop-overflow");
  if (b->release) { cmd_append(&cmd, "-O2", "-DNDEBUG"); }
  else {
    cmd_append(&cmd, "-g", "-Og");
    if (b->tgt == TGT_LINUX) {
      cmd_append(&cmd, "-fsanitize=address,undefined",
          "-fno-omit-frame-pointer");
    }
  }
  if (b->tgt == TGT_LINUX) {
    cmd_append(&cmd, "-Wtrampolines", "-fzero-init-padding-bits=all",
        "-Wbidi-chars=any", "-D_POSIX_C_SOURCE=200809L", "-D_GNU_SOURCE");
  } else {
    /* ask for M_PI on mingw or it may be hidden by c2y */
    cmd_append(&cmd, "-D_USE_MATH_DEFINES", "-I" OPENALWIN "/include");
    if (!b->release) { cmd_append(&cmd, "-gdwarf-4"); }  /* Wine's dbghelp reads DWARF 4 reliably */
    #ifndef _WIN32
    cmd_append(&cmd, "-D__USE_MINGW_ANSI_STDIO=1");
    #endif
  }
}

static const char *
objpath(const Build *b, const char *src) {
  return temp_sprintf("%s/%.*s.o", b->dir, (int)(strlen(src)-2), src);
}

static bool
compile(const Build *b, const char *src, const char *extra, const char *obj) {
  cflags(b);
  if (extra) { cmd_append(&cmd, extra); }
  cmd_append(&cmd, "-c", "-o", obj, temp_sprintf("src/%s", src));
  return cmd_run(&cmd);
}

int
main(int argc, char **argv) {
  Build b;
  const char *engobjs[NUNITS+1], *gameobjs[NUNITS], *obj, *lib, *platobj;
  size_t i, neng, ngame;
  int a;

  GO_REBUILD_URSELF(argc, argv);

  memset(&b, 0, sizeof(b));
#if defined(_WIN32)
  b.tgt = TGT_WIN;
#else
  b.tgt = TGT_LINUX;
#endif
  for (a = 1; a < argc; a++) {
    if      (!strcmp(argv[a], "release")) { b.release = 1; }
    else if (!strcmp(argv[a], "debug")) { b.release = 0; }
    else if (!strcmp(argv[a], "linux")) {
      b.tgt = TGT_LINUX;
    }
    else if (!strcmp(argv[a], "win")) {
      b.tgt = TGT_WIN;
    }
    /*
    else if (!strcmp(argv[a], "debug") && (b.release != 1)) { b.release = 0; }
    else if (!strcmp(argv[a], "linux") && (b.tgt != TGT_WIN)) {
      b.tgt = TGT_LINUX;
    }
    else if (!strcmp(argv[a], "win") && (b.tgt != TGT_LINUX)) {
      b.tgt = TGT_WIN;
    }
    */
    /*
    else if (!strcmp(argv[a], "linux") && (b.tgt == TGT_WIN)) {
      fprintf(stderr, "main: You can't have a build target GNU/Linux and "
          "Windows at the same time! What were you thinking?!\n");
          return 1;
    }
    else if (!strcmp(argv[a], "win") && (b.tgt == TGT_LINUX)) {
      fprintf(stderr, "main: You can't have a build target GNU/Linux and "
          "Windows at the same time! What were you thinking?!\n");
          return 1;
    }
    else if (!strcmp(argv[a], "debug") && (b.release == 1)) {
      fprintf(stderr, "main: You can't have a build be 'release' and 'debug' "
          "at the same time! What were you thinking?!\n");
          return 1;
    }
    */
  }
  if (b.tgt == TGT_LINUX) {
    b.cc = "gcc"; b.ar = "ar";
    b.platform = "linmain.c"; b.platsupport = "platposix.c"; b.exe = "scrap";
  }
  else {
    b.cc = WINCC; b.ar = WINAR;
    b.platform = "winmain.c"; b.platsupport = "platwin.c"; b.exe = "scrap.exe";
  }
  b.dir = temp_sprintf("build/%s-%s",
    b.tgt == TGT_LINUX? "linux" : "win",
    b.release ? "release" : "debug");
  if (!mkdir_if_not_exists("build")) { return 1; }
  if (!mkdir_if_not_exists(b.dir)) { return 1; }

  neng = ngame = 0;
  for (i = 0; i < NUNITS; i++) {
    obj = objpath(&b, units[i].src);
    if (!compile(&b, units[i].src, units[i].extra, obj)) { return 1; }
    if (units[i].engine) { engobjs[neng++] = obj; }
    else { gameobjs[ngame++] = obj; }
  }
  platobj = objpath(&b, b.platform);
  if (!compile(&b, b.platform, NULL, platobj)) { return 1; }
  obj = objpath(&b, b.platsupport);
  if (!compile(&b, b.platsupport, NULL, obj)) { return 1; }
  engobjs[neng++] = obj;

  /* archive the engine, remove old archive so old sources don't linger */
  lib = temp_sprintf("%s/libscrap.a", b.dir);
  remove(lib);
  cmd_append(&cmd, b.ar, "rcs", lib);
  for (i = 0; i < neng; i++) { cmd_append(&cmd, engobjs[i]); }
  if (!cmd_run(&cmd)) { return 1; }

  cmd_append(&cmd, b.cc, "-o", b.exe);
  if (!b.release) {
    cmd_append(&cmd, "-g");
    if (b.tgt == TGT_LINUX) {
      cmd_append(&cmd, "-fsanitize=address,undefined",
          "-fno-omit-frame-pointer");
    }
  }
  cmd_append(&cmd, platobj);
  for (i = 0; i < ngame; i++) { cmd_append(&cmd, gameobjs[i]); }
  cmd_append(&cmd, lib);
  if (b.tgt == TGT_LINUX) {
    cmd_append(&cmd, "-fPIE", "-pie",
        "-lX11", "-lGL", "-lGLX", "-lGLU", "-lopenal", "-lm");
  } else {
    cmd_append(&cmd, "-L" OPENALWIN "/libs/Win64", "-lOpenAL32",
        "-lglu32", "-lopengl32", "-lgdi32", "-lwinmm");
    if (b.release) { cmd_append(&cmd, "-mwindows"); }
  }
  if (!cmd_run(&cmd)) { return 1; }
  return 0;
}
