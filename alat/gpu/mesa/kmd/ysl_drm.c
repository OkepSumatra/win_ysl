/*
 * Penghubung libfreedreno_drm ke Windows: buffer, antrean, dan pagar lewat struct ysl_kmd (ysl_kmd.h). Susunannya mengikuti drm/msm/ milik Mesa.
 * SPDX-License-Identifier: MIT
 */
#include <assert.h>
#include <errno.h>
#include "util/os_time.h"
#include "util/u_process.h"
#include "drm/freedreno_ringbuffer_sp.h"
#include "freedreno_priv.h"
#include "ysl_kmd.h"

struct ysl_device { struct fd_device base; struct ysl_kmd *k; struct ysl_info info; };
struct ysl_bo { struct fd_bo base; struct ysl_mem m; bool asing; };
FD_DEFINE_CAST(fd_device, ysl_device);
FD_DEFINE_CAST(fd_bo, ysl_bo);

/* ---- buffer ---- */
static uint64_t bo_iova(struct fd_bo *bo) { return to_ysl_bo(bo)->m.gva; }
static void *bo_map(struct fd_bo *bo) { struct ysl_mem *m = &to_ysl_bo(bo)->m; if (!m->va && m->peta) m->va = m->peta(m->milik); return m->va; }
static int bo_offset(struct fd_bo *bo, uint64_t *o) { *o = 0; return -EINVAL; }
static int bo_madvise(struct fd_bo *bo, int perlu) { return 1; }      /* isinya tidak pernah dibuang diam-diam */
static int bo_cpu_prep(struct fd_bo *bo, struct fd_pipe *pipe, uint32_t op) { return 0; }      /* pagar milik proses ini sudah ditunggu pemanggil; memori bersama disinkronkan Windows */
static void bo_set_name(struct fd_bo *bo, const char *f, va_list v) {}
static int bo_dmabuf(struct fd_bo *bo) { return -1; }
static void bo_destroy(struct fd_bo *bo) { bo->map = NULL; fd_bo_fini_common(bo); }      /* petanya milik kernel, jadi bukan os_munmap yang melepasnya */
static const struct fd_bo_funcs bo_funcs = {.offset = bo_offset, .map = bo_map, .cpu_prep = bo_cpu_prep, .madvise = bo_madvise, .iova = bo_iova, .set_name = bo_set_name, .dmabuf = bo_dmabuf, .destroy = bo_destroy};

static struct fd_bo *bungkus(struct fd_device *dev, const struct ysl_mem *m, uint32_t n, bool asing) {
   struct ysl_bo *b = calloc(1, sizeof *b); if (!b) return NULL;
   b->m = *m; b->asing = asing; b->base.size = n; b->base.handle = m->no; b->base.funcs = &bo_funcs; fd_bo_init_common(&b->base, dev); return &b->base;
}
static struct fd_bo *bo_new(struct fd_device *dev, uint32_t n, uint32_t flags) {
   struct ysl_kmd *k = to_ysl_device(dev)->k; struct ysl_mem m = {0}; uint32_t s = 0;
   if (flags & FD_BO_GPUREADONLY) s |= YSL_BACA_GPU;
   if (flags & FD_BO_HINT_COMMAND) s |= YSL_PERINTAH;
   if (flags & FD_BO_SCANOUT) s |= YSL_LAYAR;
   if (k->minta(k, n, s, &m)) return NULL;
   struct fd_bo *bo = bungkus(dev, &m, n, false); if (!bo) k->lepas(k, &m);
   return bo;
}
static struct fd_bo *bo_from_handle(struct fd_device *dev, uint32_t n, uint32_t h) { return NULL; }
static uint32_t handle_from_dmabuf(struct fd_device *dev, int fd) { return 0; }
static struct fd_bo *bo_from_dmabuf(struct fd_device *dev, int fd) { return NULL; }
static void bo_close_handle(struct fd_bo *bo) { struct ysl_bo *b = to_ysl_bo(bo); struct ysl_kmd *k = to_ysl_device(bo->dev)->k; if (!b->asing) k->lepas(k, &b->m); }
const struct ysl_mem *ysl_bo_mem(struct fd_bo *bo) { return &to_ysl_bo(bo)->m; }
struct fd_bo *ysl_bo_dari_mem(struct fd_device *dev, const struct ysl_mem *m) { struct fd_bo *bo = bungkus(dev, m, m->n, true); if (bo) { bo->alloc_flags |= FD_BO_SHARED; bo->bo_reuse = NO_CACHE; } return bo; }

/* ---- antrean ---- */
/* Dipanggil fd_batch_resource_write: gambar yang dikenal Windows (layar, jendela, milik program lain) dan ditulisi kiriman ini. Memori pribadi tidak perlu dicatat. */
void ysl_tandai_tulis(struct fd_submit *submit, struct fd_bo *bo);
void ysl_tandai_tulis(struct fd_submit *submit, struct fd_bo *bo) {
   struct fd_submit_sp *s = to_fd_submit_sp(submit); if (!bo || !to_ysl_bo(bo)->m.peta) return;
   for (unsigned i = 0; i < s->ysl_n; i++) if (s->ysl_tulis[i] == bo) return; if (s->ysl_n < YSL_TULIS) s->ysl_tulis[s->ysl_n] = bo; s->ysl_n++;      /* melebihi YSL_TULIS: semuanya dianggap ditulis */
}
static int kirim_daftar(struct list_head *daftar) {
   struct fd_submit_sp *s = to_fd_submit_sp(last_submit(daftar)); struct fd_pipe *pipe = s->base.pipe; struct ysl_kmd *k = to_ysl_device(pipe->dev)->k; unsigned n = 0, i = 0;
   foreach_submit (x, daftar) n += to_fd_ringbuffer_sp(x->primary)->u.nr_cmds;
   struct ysl_ib *ib = malloc(n * sizeof *ib);
   foreach_submit_safe (x, daftar) {
      struct fd_ringbuffer_sp *p = to_fd_ringbuffer_sp(x->primary);
      for (unsigned j = 0; j < p->u.nr_cmds; j++, i++) { struct fd_bo *bo = p->u.cmds[j].ring_bo; fd_submit_append_bo(s, bo); ib[i].gva = bo->iova + p->offset; ib[i].kata = p->u.cmds[j].size / 4; }
      if (x == last_submit(daftar)) break;
      struct fd_submit_sp *l = to_fd_submit_sp(x); for (unsigned j = 0; j < l->nr_bos; j++) fd_submit_append_bo(s, l->bos[j]);
      for (unsigned j = 0; j < l->ysl_n && j < YSL_TULIS; j++) ysl_tandai_tulis(&s->base, l->ysl_tulis[j]); if (l->ysl_n > YSL_TULIS) s->ysl_n = YSL_TULIS + 1;
      list_del(&x->node); fd_submit_del(x);
   }
   const struct ysl_mem **m = malloc(s->nr_bos * sizeof *m); for (unsigned j = 0; j < s->nr_bos; j++) m[j] = &to_ysl_bo(s->bos[j])->m;
   uint8_t *w = malloc(s->nr_bos); for (unsigned j = 0; j < s->nr_bos; j++) { w[j] = !m[j]->peta || s->ysl_n > YSL_TULIS; for (unsigned q = 0; !w[j] && q < s->ysl_n; q++) w[j] = s->ysl_tulis[q] == s->bos[j]; }
   int r = k->kirim(k, ib, n, m, w, s->nr_bos, &s->out_fence->kfence); if (r) ERROR_MSG("kiriman ke GPU gagal: %d", r);
   free(w); free(m); free(ib); return r;
}
static struct fd_submit *submit_new(struct fd_pipe *pipe) { return fd_submit_sp_new(pipe, kirim_daftar); }

static int get_param(struct fd_pipe *pipe, enum fd_param_id p, uint64_t *v) {
   struct ysl_device *d = to_ysl_device(pipe->dev);
   switch (p) {
   case FD_DEVICE_ID: case FD_GPU_ID: *v = d->info.gpu_id; return 0;
   case FD_CHIP_ID: *v = d->info.chip_id; return 0;
   case FD_GMEM_SIZE: *v = d->info.gmem; return 0;
   case FD_GMEM_BASE: *v = 0x100000; return 0;
   case FD_MAX_FREQ: *v = (uint64_t)d->info.mhz * 1000000; return 0;
   case FD_TIMESTAMP: *v = d->k->waktu(d->k) * 24 / 1250; return 0;      /* 19,2 MHz, sama dengan penghitung GPU */
   case FD_NR_PRIORITIES: *v = 1; return 0;
   case FD_CTX_FAULTS: case FD_GLOBAL_FAULTS: case FD_SUSPEND_COUNT: *v = 0; return 0;
   case FD_VA_SIZE: *v = 1ull << 32; return 0;
   default: return -1;
   }
}
static int set_param(struct fd_pipe *pipe, enum fd_param_id p, uint64_t v) { return -1; }
static int pipe_wait(struct fd_pipe *pipe, const struct fd_fence *f, uint64_t t) {
   struct ysl_kmd *k = to_ysl_device(pipe->dev)->k; int r = k->tunggu(k, f->kfence, t); if (r == -2) ERROR_MSG("GPU tidak menjawab");
   return r == 0 ? 0 : r == -1 ? -ETIMEDOUT : -EIO;
}
static void pipe_destroy(struct fd_pipe *pipe) { fd_pipe_sp_ringpool_fini(pipe); free(pipe); }
static const struct fd_pipe_funcs pipe_funcs = {.ringbuffer_new_object = fd_ringbuffer_sp_new_object, .submit_new = submit_new, .flush = fd_pipe_sp_flush, .get_param = get_param, .set_param = set_param, .wait = pipe_wait, .destroy = pipe_destroy};
static struct fd_pipe *pipe_new(struct fd_device *dev, enum fd_pipe_id id, unsigned prio) { struct fd_pipe *p = calloc(1, sizeof *p); if (!p) return NULL; p->dev = dev; p->funcs = &pipe_funcs; fd_pipe_sp_ringpool_init(p); return p; }

/* ---- perangkat ---- */
static void dev_destroy(struct fd_device *dev) { struct ysl_device *d = to_ysl_device(dev); d->k->tutup(d->k); }
static const struct fd_device_funcs dev_funcs = {.bo_new = bo_new, .bo_from_handle = bo_from_handle, .handle_from_dmabuf = handle_from_dmabuf, .bo_from_dmabuf = bo_from_dmabuf, .bo_close_handle = bo_close_handle, .pipe_new = pipe_new, .destroy = dev_destroy};
struct fd_device *ysl_device_new(struct ysl_kmd *k) {
   struct ysl_device *d = calloc(1, sizeof *d); if (!d) { k->tutup(k); return NULL; }
   d->k = k; if (k->info(k, &d->info)) { k->tutup(k); free(d); return NULL; }
   d->base.funcs = &dev_funcs; d->base.version = FD_VERSION_SOFTPIN; d->base.bo_size = sizeof(struct ysl_bo); return &d->base;
}
