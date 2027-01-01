/* Pengganti kosong untuk libdrm: di Windows tidak ada jalur DRM. Hanya supaya kode bersama Mesa bisa dibangun. SPDX-License-Identifier: MIT */
#ifndef YSL_XF86DRM_H
#define YSL_XF86DRM_H
#include <errno.h>
#include <fcntl.h>
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#include <stdint.h>
#include "drm-uapi/drm.h"
typedef struct _drmVersion { int version_major, version_minor, version_patchlevel, name_len; char *name; int date_len; char *date; int desc_len; char *desc; } drmVersion, *drmVersionPtr;
static inline int drmIoctl(int fd, unsigned long r, void *a) { (void)fd; (void)r; (void)a; errno = ENOSYS; return -1; }
static inline int drmCommandWrite(int fd, unsigned long i, void *d, unsigned long n) { (void)fd; (void)i; (void)d; (void)n; return -ENOSYS; }
static inline int drmCommandWriteRead(int fd, unsigned long i, void *d, unsigned long n) { (void)fd; (void)i; (void)d; (void)n; return -ENOSYS; }
static inline int drmGetCap(int fd, uint64_t c, uint64_t *v) { (void)fd; (void)c; *v = 0; return -1; }
static inline int drmPrimeHandleToFD(int fd, uint32_t h, uint32_t f, int *p) { (void)fd; (void)h; (void)f; *p = -1; return -1; }
static inline int drmPrimeFDToHandle(int fd, int p, uint32_t *h) { (void)fd; (void)p; *h = 0; return -1; }
static inline int drmSyncobjCreate(int fd, uint32_t f, uint32_t *h) { (void)fd; (void)f; *h = 0; return -1; }
static inline int drmSyncobjDestroy(int fd, uint32_t h) { (void)fd; (void)h; return -1; }
static inline int drmSyncobjFDToHandle(int fd, int o, uint32_t *h) { (void)fd; (void)o; *h = 0; return -1; }
static inline int drmSyncobjExportSyncFile(int fd, uint32_t h, int *o) { (void)fd; (void)h; *o = -1; return -1; }
static inline int drmSyncobjSignal(int fd, const uint32_t *h, uint32_t n) { (void)fd; (void)h; (void)n; return -1; }
static inline int drmSyncobjReset(int fd, const uint32_t *h, uint32_t n) { (void)fd; (void)h; (void)n; return -1; }
static inline int drmSyncobjImportSyncFile(int fd, uint32_t h, int s) { (void)fd; (void)h; (void)s; return -1; }
#endif
