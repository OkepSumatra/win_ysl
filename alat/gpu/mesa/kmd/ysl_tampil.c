/* Menampilkan hasil gambar OpenGL ke jendela. Jalur cepat: GPU menyalin gambarnya ke memori jendela, lalu kernel grafis Windows meneruskannya ke desktop (D3DKMTPresent).
   Kalau tidak bisa (driver percobaan, atau kernel menolak): lewat GDI. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdlib.h>
#include "pipe/p_context.h"
#include "pipe/p_screen.h"
#include "pipe/p_state.h"
#include "frontend/winsys_handle.h"
#include "util/box.h"
#include "util/format/u_format.h"
#include "util/u_inlines.h"
#include "drm-uapi/drm_fourcc.h"
#include "ysl_kmd.h"
#include "ysl_tampil.h"

static struct ysl_kmd *kmd; static SRWLOCK kunci = SRWLOCK_INIT;
static struct layar { HWND h; unsigned l, t; struct ysl_mem m; struct pipe_resource *r; ULONGLONG pakai; } L[16];
void ysl_tampil_mulai(struct ysl_kmd *k) { kmd = k; }

static void buang(struct layar *y) { if (y->r) pipe_resource_reference(&y->r, NULL); if (y->m.no) kmd->lepas(kmd, &y->m); memset(y, 0, sizeof *y); }
static struct layar *cari(struct pipe_context *ctx, HWND h, unsigned l, unsigned t) {
   struct layar *y = NULL, *tua = &L[0]; for (unsigned i = 0; i < ARRAYSIZE(L); i++) { if (L[i].h && !IsWindow(L[i].h)) buang(&L[i]); if (L[i].h == h) y = &L[i]; if (L[i].pakai < tua->pakai) tua = &L[i]; }
   if (y && (y->l != l || y->t != t)) { buang(y); } if (!y) { y = tua; if (y->h) buang(y); } if (y->r) return y;
   unsigned pitch = ((l + 63) & ~63u) * 4; if (kmd->minta_layar(kmd, l, t, pitch, 22 /* D3DDDIFMT_X8R8G8B8 */, &y->m)) return NULL;
   struct pipe_resource b = {.target = PIPE_TEXTURE_2D, .format = PIPE_FORMAT_B8G8R8X8_UNORM, .width0 = l, .height0 = t, .depth0 = 1, .array_size = 1, .bind = PIPE_BIND_RENDER_TARGET | PIPE_BIND_LINEAR, .usage = PIPE_USAGE_DEFAULT}; struct winsys_handle w = {.type = WINSYS_HANDLE_TYPE_FD, .handle = (HANDLE)&y->m, .stride = pitch, .modifier = DRM_FORMAT_MOD_LINEAR, .format = b.format};
   y->r = ctx->screen->resource_from_handle(ctx->screen, &b, &w, PIPE_HANDLE_USAGE_FRAMEBUFFER_WRITE); if (!y->r) { buang(y); return NULL; } y->h = h; y->l = l; y->t = t; return y;
}
static int langsung(struct pipe_context *ctx, struct pipe_resource *res, HDC dc) {
   HWND h = WindowFromDC(dc); if (!kmd || !kmd->tampilkan || !h || res->target != PIPE_TEXTURE_2D) return -1; AcquireSRWLockExclusive(&kunci); int r = -1; struct layar *y = cari(ctx, h, res->width0, res->height0);
   if (y) {
      y->pakai = GetTickCount64(); struct pipe_blit_info b = {0}; b.src.resource = res; b.src.format = res->format; b.dst.resource = y->r; b.dst.format = y->r->format; u_box_2d(0, 0, y->l, y->t, &b.src.box); u_box_2d(0, 0, y->l, y->t, &b.dst.box); b.mask = PIPE_MASK_RGBA; b.filter = PIPE_TEX_FILTER_NEAREST; ctx->blit(ctx, &b);
      struct pipe_fence_handle *f = NULL; ctx->flush(ctx, &f, 0); if (f) { ctx->screen->fence_finish(ctx->screen, NULL, f, 0); ctx->screen->fence_reference(ctx->screen, &f, NULL); } r = kmd->tampilkan(kmd, &y->m, h, y->l, y->t); if (r) { static LONG gagal; if (InterlockedIncrement(&gagal) > 3) kmd->tampilkan = NULL; }
   }
   ReleaseSRWLockExclusive(&kunci); return r;
}
void ysl_tampil(struct pipe_context *ctx, struct pipe_resource *res, HDC dc) {
   if (!langsung(ctx, res, dc)) return; struct pipe_box kotak; struct pipe_transfer *t = NULL; u_box_2d(0, 0, res->width0, res->height0, &kotak);
   void *p = ctx->texture_map(ctx, res, 0, PIPE_MAP_READ, &kotak, &t); if (!p) return;
   unsigned bpp = util_format_get_blocksize(res->format); struct { BITMAPINFOHEADER h; DWORD m[3]; } b = {.h = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = (LONG)(t->stride / bpp), .biHeight = -(LONG)res->height0, .biPlanes = 1, .biBitCount = (WORD)(bpp * 8), .biCompression = BI_BITFIELDS}};
   switch (res->format) {
   case PIPE_FORMAT_R8G8B8A8_UNORM: case PIPE_FORMAT_R8G8B8X8_UNORM: case PIPE_FORMAT_R8G8B8A8_SRGB: b.m[0] = 0xFF; b.m[1] = 0xFF00; b.m[2] = 0xFF0000; break;
   case PIPE_FORMAT_B5G6R5_UNORM: b.m[0] = 0xF800; b.m[1] = 0x7E0; b.m[2] = 0x1F; break;
   default: b.m[0] = 0xFF0000; b.m[1] = 0xFF00; b.m[2] = 0xFF;
   }
   SetDIBitsToDevice(dc, 0, 0, res->width0, res->height0, 0, 0, 0, res->height0, p, (const BITMAPINFO *)&b, DIB_RGB_COLORS); ctx->texture_unmap(ctx, t);
}
