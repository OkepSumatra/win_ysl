/* Windows tidak punya mmap; buffer GPU dipetakan oleh driver kernelnya sendiri. SPDX-License-Identifier: MIT */
#pragma once
#include <errno.h>
#include <stddef.h>
#include <sys/types.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED ((void *)-1)
static inline void *mmap(void *a, size_t n, int p, int f, int fd, long long o) { (void)a; (void)n; (void)p; (void)f; (void)fd; (void)o; errno = ENOSYS; return MAP_FAILED; }
static inline int munmap(void *a, size_t n) { (void)a; (void)n; errno = ENOSYS; return -1; }
