#include <stdio.h>
#define NOB_IMPLEMENTATION
#define NOB_STRIP_PREFIX
#include "nob.h"

#if defined(__APPLE__)
  #define CC "/opt/homebrew/opt/llvm@20/Toolchains/LLVM20.1.8.xctoolchain/usr/bin/clang"
  #define forceinline inline __attribute__((__always_inline__))
/*
#elif defined(_MSC_VER)
  #define CC "msvc"
  #define forceinline __forceinline
*/
#elif defined(__linux__)
  #define CC "gcc"
  #define forceinline inline __attribute__((__always_inline__))
#endif

Cmd cmd = {0};
int release;

static forceinline
int
boilerplate() {
	cmd_append(&cmd, CC, "-Wall", "-Wextra", "-Wformat", "-Wformat=2",
		"-Wconversion", "-Wsign-conversion", "-Werror=format-security",
		"-Wimplicit-fallthrough", "-Werror=implicit",
		"-Werror=incompatible-pointer-types", "-Werror=int-conversion",
    #if defined(__linux__)
		"-Wtrampolines", "-fzero-init-padding-bits=all", "-Wbidi-chars=any",
    "-D_POSIX_C_SOURCE=200809L", "-D_GNU_SOURCE"
		#endif
	);
}

static forceinline
int
compilefile(const char *fn, const char *out) {
  cmd_append(&cmd,
		"-std=c2y", release ? "-O2" : "-g", "-c", "-o", out, fn
  );
	if (!cmd_run(&cmd)) { return 1; }
}

int
main(int argc, char *argv[]) {
	GO_REBUILD_URSELF(argc, argv); 

  release = 0;

  if (!mkdir_if_not_exists("./build/")) { return 1; }

  boilerplate();
  cmd_append(&cmd, "-lGL");
  cmd_append(&cmd, "-lGLX");
  cmd_append(&cmd, "-lGLU");
  compilefile("src/gfxgl.c", "build/gfxgl.o");

  boilerplate();
  compilefile("src/event.c", "build/event.o");

  boilerplate();
  compilefile("src/gpplayer.c", "build/gpplayer.o");

  boilerplate();
  compilefile("src/gpinteractable.c", "build/gpinteractable.o");

  boilerplate();
  compilefile("src/gpworldspawn.c", "build/gpworldspawn.o");

  boilerplate();
  compilefile("src/gpinventory.c", "build/gpinventory.o");

  boilerplate();
  compilefile("src/gptable.c", "build/gptable.o");

  boilerplate();
  compilefile("src/gpsave.c", "build/gpsave.o");

  boilerplate();
  compilefile("src/gplevel.c", "build/gplevel.o");

  boilerplate();
  compilefile("src/gpchar.c", "build/gpchar.o");

  boilerplate();
  compilefile("src/gpgame.c", "build/gpgame.o");

  boilerplate();
  compilefile("src/scrapgame.c", "build/scrapgame.o");

  boilerplate();
  compilefile("src/gpmove.c", "build/gpmove.o");

  boilerplate();
  cmd_append(&cmd, "-lm");
  compilefile("src/gpnpc.c", "build/gpnpc.o");

  boilerplate();
  compilefile("src/gpclock.c", "build/gpclock.o");

  boilerplate();
  compilefile("src/gfxprim.c", "build/gfxprim.o");

  boilerplate();
  cmd_append(&cmd, "-Icontrib/stb");
  compilefile("src/gfxttf.c", "build/gfxttf.o");

  boilerplate();
  compilefile("src/gpcoll.c", "build/gpcoll.o");

  boilerplate();
  cmd_append(&cmd, "-lGL");
  cmd_append(&cmd, "-Icontrib/stb");
  compilefile("src/gfxtex.c", "build/gfxtex.o");

  boilerplate();
  cmd_append(&cmd, "-lGL");
  cmd_append(&cmd, "-lGLX");
  compilefile("src/gfxobj.c", "build/gfxobj.o");

  boilerplate();
  cmd_append(&cmd, "-lGL");
  cmd_append(&cmd, "-lGLX");
  compilefile("src/gfxterrain.c", "build/gfxterrain.o");

  boilerplate();
  cmd_append(&cmd, "-Icontrib/stb");
#if defined(__APPLE__)
  cmd_append(&cmd, "-I/opt/homebrew/opt/openal-soft/include");
#endif
  compilefile("src/sfxal.c", "build/sfxal.o");

#if defined(__linux__)
  boilerplate();
  cmd_append(&cmd, "-lX11");
  compilefile("src/linmain.c", "build/linmain.o");
#endif

#if defined(__linux__)
	cmd_append(&cmd, CC, "-g", "-fPIE", "-pie", "-o", "scrap",
    "-lX11", "-L/opt/X11/lib/", "-lm", "-lGL", "-lGLX", "-lGLU",
    "-lopenal",
   /* "-lasound", "-lmpg123", "-lpthread", */\
   "build/gpnpc.o", "build/gpclock.o",
    "build/gfxgl.o", "build/gpplayer.o", "build/gfxobj.o", "build/gpchar.o",
    "build/gfxterrain.o", "build/linmain.o", "build/gfxprim.o", "build/gpcoll.o",
    "build/gfxttf.o", "build/gpinteractable.o", "build/gpsave.o", "build/gplevel.o",
    "build/gptable.o", "build/gpinventory.o", "build/gfxtex.o", 
    "build/gpworldspawn.o", "build/sfxal.o", "build/gpgame.o", "build/gpmove.o",
    "build/scrapgame.o"
    );
	if (!cmd_run(&cmd)) { return 1; }
#elif defined(__APPLE__)
  /* TODO: Fix wcocoa & opengl on mac
	cmd_append(&cmd, CC, "-g", "-fPIE", "-pie", "-o", "scrap-cocoa",
    "-lX11", "-L/opt/X11/lib/", "-lm", "-lGL", "-framework", "OpenGL", "-framework", "Cocoa", "-lpthread",
    "-framework", "AudioToolbox", "-framework", "AudioUnit", "-framework", "CoreAudio",
    "build/main.o", "build/gfxgl.o", "build/game.o", "build/gfx.o", "build/event.o", "build/sfxcore.o",
    "build/gfxobj.o", "build/wcocoa.o");
  */
	cmd_append(&cmd, CC, "-g", "-fPIE", "-pie", "-o", "scrap-cocoa",
    "-L/opt/X11/lib", "-lX11", "-lm", "-lpthread", "-L/opt/homebrew/lib",
    "-lmpg123",
    "-framework", "AudioToolbox", "-framework", "AudioUnit", "-framework", "CoreAudio",
    "build/main.o", "build/game.o", "build/gfx.o", "build/event.o",
    "build/gfxobj.o", "build/wquartz.o", "build/gfxsw.o", "build/vm.o",
    "build/sfxca.o");
	if (!cmd_run(&cmd)) { return 1; }
  cmd_append(&cmd, CC, "-g", "-fPIE", "-pie", "-o", "scc-darwin", "build/scc.o");
	if (!cmd_run(&cmd)) { return 1; }
#endif
}
