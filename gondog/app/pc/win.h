// Lo que MinGW no trae de POSIX. Se incluye antes que todo (-include).
#pragma once
#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#define fsync _commit
#define mkdir(p, m) _mkdir(p)
static inline long long pread(int f, void* b, size_t n, long long at) {
    return _lseeki64(f, at, SEEK_SET) == at ? _read(f, b, (unsigned)n) : -1;
}
static inline long long pwrite(int f, const void* b, size_t n, long long at) {
    return _lseeki64(f, at, SEEK_SET) == at ? _write(f, b, (unsigned)n) : -1;
}
#endif
