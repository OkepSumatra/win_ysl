/* Fungsi POSIX kecil yang tidak ada di pustaka C Windows, dipakai kode bersama freedreno. SPDX-License-Identifier: MIT */
#ifndef YSL_POSIX_H
#define YSL_POSIX_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "util/u_string.h"
#ifndef strndup
static inline char *ysl_strndup(const char *s, size_t n) { size_t l = strnlen(s, n); char *p = (char *)malloc(l + 1); if (p) { memcpy(p, s, l); p[l] = 0; } return p; }
#define strndup ysl_strndup
#endif
static inline ssize_t ysl_getline(char **b, size_t *n, FILE *f) {
   size_t l = 0; if (!*b || !*n) { *n = 256; *b = (char *)realloc(*b, *n); }
   for (;;) { if (!*b || !fgets(*b + l, (int)(*n - l), f)) return l ? (ssize_t)l : -1; l += strlen(*b + l); if (l && (*b)[l - 1] == '\n') return (ssize_t)l; if (l + 1 < *n) return (ssize_t)l; *n *= 2; *b = (char *)realloc(*b, *n); }
}
#define getline ysl_getline
/* pengganti open_memstream: berkas sementara yang dibaca kembali saat ditutup */
static inline void ysl_tutup_aliran(FILE *f, char **p, size_t *n) {
   long l; fflush(f); fseek(f, 0, SEEK_END); l = ftell(f); rewind(f); *p = (char *)malloc((size_t)l + 1); *n = *p ? fread(*p, 1, (size_t)l, f) : 0; if (*p) (*p)[*n] = 0; fclose(f);
}
#endif
