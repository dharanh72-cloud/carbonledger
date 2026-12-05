#ifndef FSUTIL_H
#define FSUTIL_H

/* Replace dst with tmp. On POSIX rename() is atomic: a crash leaves either the
   old file or the new one, never half of each. Windows' rename() refuses to
   overwrite, so there the old file is removed first (not atomic there). */
int fs_replace(const char *tmp, const char *dst);

#endif
