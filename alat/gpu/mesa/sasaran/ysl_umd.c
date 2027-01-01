/* yslumd.dll: driver Direct3D 10 untuk Adreno 506. Penyusun layar: GPU sungguhan (freedreno) atau CPU (softpipe, untuk Windows tiruan). SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pipe/p_screen.h"
#include "pipe/p_context.h"
#include "pipe/p_state.h"
#include "frontend/sw_winsys.h"
#include "frontend/winsys_handle.h"
#include "compiler/glsl_types.h"
#include "compiler/nir/nir.h"
#include "nir/tgsi_to_nir.h"
#include "tgsi/tgsi_dump.h"
#include "softpipe/sp_public.h"
#include "softpipe/sp_texture.h"
#include "freedreno/freedreno_util.h"
#undef dt      /* penanda utas milik freedreno, bentrok dengan softpipe_resource.dt */
#include "ysl_kmd.h"
#include "ysl_umd.h"

void ysl_resource_tukar(struct pipe_context *pctx, struct pipe_resource **r, unsigned n);      /* freedreno_resource.c */

/* ---- gambar jendela untuk softpipe: memorinya milik Windows, dipetakan saat dipakai ---- */
struct gbrw { void *permukaan; unsigned pitch; };
static bool f_didukung(struct sw_winsys *w, unsigned u, enum pipe_format f) { return true; }
static struct sw_displaytarget *f_buat(struct sw_winsys *w, unsigned u, enum pipe_format f, unsigned l, unsigned t, unsigned rata, const void *p, unsigned *pitch) { return NULL; }
static struct sw_displaytarget *f_dari(struct sw_winsys *w, const struct pipe_resource *t, struct winsys_handle *h, unsigned *pitch) { struct gbrw *d = calloc(1, sizeof *d); if (!d) return NULL; d->permukaan = h->handle; *pitch = d->pitch = h->stride; return (struct sw_displaytarget *)d; }
static bool f_pegangan(struct sw_winsys *w, struct sw_displaytarget *d, struct winsys_handle *h) { return false; }
static void *f_peta(struct sw_winsys *w, struct sw_displaytarget *d, unsigned s) { return ysl_permukaan_peta(((struct gbrw *)d)->permukaan); }
static void f_lepas(struct sw_winsys *w, struct sw_displaytarget *d) { ysl_permukaan_lepas(((struct gbrw *)d)->permukaan); }
static void f_tampil(struct sw_winsys *w, struct sw_displaytarget *d, void *k, unsigned n, struct pipe_box *b) {}
static void f_buang(struct sw_winsys *w, struct sw_displaytarget *d) { free(d); }
static void f_selesai(struct sw_winsys *w) { free(w); }
struct pipe_screen *ysl_umd_screen_cpu(void) {
   struct sw_winsys *w = calloc(1, sizeof *w); if (!w) return NULL; w->destroy = f_selesai; w->is_displaytarget_format_supported = f_didukung; w->displaytarget_create = f_buat; w->displaytarget_from_handle = f_dari; w->displaytarget_get_handle = f_pegangan;
   w->displaytarget_map = f_peta; w->displaytarget_unmap = f_lepas; w->displaytarget_display = f_tampil; w->displaytarget_destroy = f_buang; struct pipe_screen *s = softpipe_create_screen(w); if (!s) free(w); return s;
}
struct pipe_screen *ysl_umd_screen_gpu(struct ysl_kmd *k) { static LONG sekali; if (!InterlockedExchange(&sekali, 1)) glsl_type_singleton_init_or_ref();      /* tabel jenis untuk penerjemah shader; hidup selama proses */
   struct pipe_screen *s = ysl_screen_buat(k); fd_mesa_debug |= FD_DBG_SERIALC; return s; }      /* memori hanya boleh diminta dari utas yang sedang dilayani runtime, jadi shader dikompilasi di utas itu juga */
void ysl_umd_tukar(struct pipe_context *p, struct pipe_resource **r, unsigned n) {
   if (strcmp(p->screen->get_name(p->screen), "softpipe")) { ysl_resource_tukar(p, r, n); return; }
   struct softpipe_resource a = *softpipe_resource(r[0]); for (unsigned i = 0; i < n; i++) { struct softpipe_resource *x = softpipe_resource(r[i]), *y = i + 1 < n ? softpipe_resource(r[i + 1]) : &a; x->dt = y->dt; x->data = y->data; memcpy(x->stride, y->stride, sizeof x->stride); x->timestamp++; }
}
/* ---- untuk menguji: YSL_SHADER=1 mencetak shader (TGSI) ke stderr, YSL_NIR=1 memutar shader lewat tgsi_to_nir walau penggambarnya CPU ---- */
typedef void *(*buat_shader)(struct pipe_context *, const struct pipe_shader_state *); static buat_shader asli[3]; static bool cetak, nir;
static void *lewat(struct pipe_context *p, const struct pipe_shader_state *s, int t) {
   if (cetak) { fprintf(stderr, "---- shader %s\n", t == 0 ? "titik" : t == 1 ? "warna" : "geometri"); tgsi_dump_to_file(s->tokens, 0, stderr); fflush(stderr); } if (!nir) return asli[t](p, s);
   struct pipe_shader_state n = *s; n.type = PIPE_SHADER_IR_NIR; n.ir.nir = tgsi_to_nir(s->tokens, p->screen, false); if (cetak) { nir_print_shader(n.ir.nir, stderr); fflush(stderr); } return asli[t](p, &n);
}
static void *l_vs(struct pipe_context *p, const struct pipe_shader_state *s) { return lewat(p, s, 0); }
static void *l_fs(struct pipe_context *p, const struct pipe_shader_state *s) { return lewat(p, s, 1); }
static void *l_gs(struct pipe_context *p, const struct pipe_shader_state *s) { return lewat(p, s, 2); }
void ysl_umd_uji_shader(struct pipe_context *p) {
   cetak = getenv("YSL_SHADER") != NULL; nir = getenv("YSL_NIR") != NULL; if (!cetak && !nir) return; if (nir) { static LONG sekali; if (!InterlockedExchange(&sekali, 1)) glsl_type_singleton_init_or_ref(); }
   asli[0] = p->create_vs_state; asli[1] = p->create_fs_state; asli[2] = p->create_gs_state; p->create_vs_state = l_vs; p->create_fs_state = l_fs; if (p->create_gs_state) p->create_gs_state = l_gs;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD s, LPVOID p) { if (s == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h); return TRUE; }
