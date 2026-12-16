#include <windows.h>
#include <stdio.h>

#include "scrapplat.h"

int
platreplacefile(const char *src, const char *dst) {
  if (!MoveFileExA(src, dst,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    fprintf(stderr, "platreplacefile: %s -> %s: %lu\n",
        src, dst, (unsigned long)GetLastError());
    return 0;
  }
  return 1;
}
