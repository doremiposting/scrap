#include <stdio.h>
#include <string.h>
#include <errno.h>

#include "scrapplat.h"

int
platreplacefile(const char *src, const char *dst) {
  if (rename(src, dst) != 0) {
    fprintf(stderr, "platreplacefile: %s -> %s: %s\n",
        src, dst, strerror(errno));
    return 0;
  }
  return 1;
}
