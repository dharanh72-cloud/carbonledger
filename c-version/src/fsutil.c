#include <stdio.h>
#include "fsutil.h"

int fs_replace(const char *tmp, const char *dst) {
#ifdef _WIN32
    remove(dst);
#endif
    return rename(tmp, dst) == 0;
}
