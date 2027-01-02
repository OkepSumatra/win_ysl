/* Lihat ysl_d3d.h. SPDX-License-Identifier: MIT */
#include "ysl_d3d.h"
#include "State.h"
#include "Format.h"
#include "Debug.h"
#include "drm-uapi/drm_fourcc.h"
#include "frontend/winsys_handle.h"
#include "util/format/u_format.h"
#include "util/u_inlines.h"
#include "util/u_math.h"

#define LAPOR(...) DebugPrintf("[yslumd] " __VA_ARGS__)

/* ---- jalur kernel lewat panggilan balik runtime; semuanya dipanggil dari dalam panggilan Direct3D, di utas yang sama ---- */
static long d_alokasi(void *a, void *v, void *p, unsigned n, unsigned *h) {
   Device *d = (Device *)a; D3DDDI_ALLOCATIONINFO2 i; memset(&i, 0, sizeof i); i.pSystemMem = v; i.pPrivateDriverData = p; i.PrivateDriverDataSize = n;
   D3DDDICB_ALLOCATE c; memset(&c, 0, sizeof c); c.NumAllocations = 1; c.pAllocationInfo2 = &i; HRESULT r = d->KTCallbacks.pfnAllocateCb(d->hDevice, &c); *h = i.hAllocation; if (FAILED(r)) LAPOR("memori %u KiB ditolak: %08lx\n", (unsigned)(((ysl_alokasi *)p)->ukuran >> 10), r); return r;
}
static long d_bebas(void *a, unsigned h) { Device *d = (Device *)a; D3DKMT_HANDLE g = h; D3DDDICB_DEALLOCATE c; memset(&c, 0, sizeof c); c.NumAllocations = 1; c.HandleList = &g; return d->KTCallbacks.pfnDeallocateCb(d->hDevice, &c); }
static long d_pasang(void *a, unsigned g) {      /* driver WDDM 2.0: memori harus dipasang sendiri; yang belum dipasang dianggap salah alamat dan perangkatnya dimatikan Windows */
   Device *d = (Device *)a; if (!d->perlu_pasang) return 0; D3DKMT_HANDLE h = g; HRESULT r;
   if (!d->halaman.antrean) { D3DDDICB_CREATEPAGINGQUEUE q; memset(&q, 0, sizeof q); r = d->KTCallbacks.pfnCreatePagingQueueCb && d->KTCallbacks.pfnMakeResidentCb ? d->KTCallbacks.pfnCreatePagingQueueCb(d->hDevice, &q) : E_NOTIMPL; if (FAILED(r)) { LAPOR("antrean halaman ditolak: %08lx\n", r); return r; } d->halaman.antrean = q.hPagingQueue; d->halaman.pagar = (volatile uint32_t *)q.FenceValueCPUVirtualAddress; }
   D3DDDI_MAKERESIDENT m; memset(&m, 0, sizeof m); m.hPagingQueue = d->halaman.antrean; m.NumAllocations = 1; m.AllocationList = &h; m.Flags.CantTrimFurther = 1; r = d->KTCallbacks.pfnMakeResidentCb(d->hDevice, &m);
   if (FAILED(r) && r != E_PENDING) { LAPOR("memori tidak bisa dipasang: %08lx, kurang %llu KiB\n", r, (unsigned long long)m.NumBytesToTrim >> 10); return r; } if (m.PagingFenceValue > d->halaman.perlu) d->halaman.perlu = m.PagingFenceValue; return 0;
}
static long d_jalankan(void *a, unsigned p, unsigned n, struct ysl_antre *q) {
   Device *d = (Device *)a; ysl_halaman_tunggu(&d->halaman); D3DDDICB_RENDER r; memset(&r, 0, sizeof r); r.CommandLength = p; r.NumAllocations = n; r.hContext = d->hContext; r.NewCommandBufferSize = q->n_perintah; r.NewAllocationListSize = q->n_daftar; r.NewPatchLocationListSize = q->n_tambal;
   HRESULT s = d->KTCallbacks.pfnRenderCb(d->hDevice, &r); if (FAILED(s)) { LAPOR("kiriman ditolak: %08lx\n", s); if (s == D3DDDIERR_DEVICEREMOVED) d->hilang = true; return s; }
   q->perintah = r.pNewCommandBuffer; q->n_perintah = r.NewCommandBufferSize; q->daftar = r.pNewAllocationList; q->n_daftar = r.NewAllocationListSize; q->tambal = r.pNewPatchLocationList; q->n_tambal = r.NewPatchLocationListSize; return 0;
}
static int d_hilang(void *a) { return ((Device *)a)->hilang; }
static void d_tutup(void *a) {}

/* ---- kartu dan perangkat ---- */
int ysl_ms_asli;
static void keluhan(const char *t) { DebugPrintf("%s", t); }
HRESULT ysl_d3d_kartu(Adapter *a, const D3D10DDIARG_OPENADAPTER *o) {
   ysl_catat_mulai(); memset(&a->ysl, 0, sizeof a->ysl); D3DDDICB_QUERYADAPTERINFO q = {&a->ysl, sizeof a->ysl}; HRESULT r = o->pAdapterCallbacks->pfnQueryAdapterInfoCb(o->hRTAdapter.handle, &q);
   if (FAILED(r) || a->ysl.tanda != YSL_TANDA || a->ysl.versi != YSL_VERSI) { LAPOR("driver layarnya bukan yslgpu (%08lx, %08x)\n", r, a->ysl.tanda); return E_FAIL; } RINCI("kartu dibuka: %s, palsu %u\n", GetCommandLineA(), a->ysl.palsu); return S_OK;
}
HRESULT ysl_d3d_mulai(Device *d, Adapter *a) {
   D3DDDICB_CREATECONTEXT c; memset(&c, 0, sizeof c); HRESULT r = d->KTCallbacks.pfnCreateContextCb(d->hDevice, &c); if (FAILED(r)) { LAPOR("konteks ditolak: %08lx\n", r); return r; } d->hContext = c.hContext; d->perlu_pasang = a->ysl.pasang != 0;
   const char *e = getenv("YSL_D3D"), *ms = getenv("YSL_MSAA"); bool cpu = e ? !strcmp(e, "cpu") : a->ysl.palsu == 1; ysl_ms_asli = !cpu && !(ms && *ms == '0');      /* Palsu=2: jalur GPU penuh, perintahnya hanya tidak dijalankan */
   if (getenv("YSL_KATA")) { fprintf(stderr, "YSL: digambar %s\n", cpu ? "CPU" : "GPU"); fflush(stderr); }      /* supaya program uji tidak salah sangka sesudah driver mundur ke CPU */
   RINCI("perangkat baru, digambar %s\n", cpu ? "CPU" : "GPU"); if (cpu) { ysl_antre q = {c.pCommandBuffer, c.CommandBufferSize, c.pAllocationList, c.AllocationListSize, c.pPatchLocationList, c.PatchLocationListSize}; d->antre = q; d->screen = ysl_umd_screen_cpu(); return d->screen ? S_OK : E_OUTOFMEMORY; }
   struct ysl_jalur j; memset(&j, 0, sizeof j); j.a = d; j.alokasi = d_alokasi; j.bebas = d_bebas; j.jalankan = d_jalankan; j.pasang = d->perlu_pasang ? d_pasang : NULL; j.hilang = d_hilang; j.tutup = d_tutup; j.palsu = a->ysl.palsu; j.mhz = a->ysl.mhz;
   j.q.perintah = c.pCommandBuffer; j.q.n_perintah = c.CommandBufferSize; j.q.daftar = c.pAllocationList; j.q.n_daftar = c.AllocationListSize; j.q.tambal = c.pPatchLocationList; j.q.n_tambal = c.PatchLocationListSize;
   ysl_keluhan = keluhan; struct ysl_kmd *k = ysl_kmd_wddm(&j); if (k) d->screen = ysl_umd_screen_gpu(k); return d->screen ? S_OK : E_OUTOFMEMORY;
}
void ysl_d3d_selesai(Device *d) {
   if (d->screen) d->screen->destroy(d->screen); d->screen = NULL;
   if (d->halaman.antrean) { D3DDDI_DESTROYPAGINGQUEUE q; memset(&q, 0, sizeof q); q.hPagingQueue = d->halaman.antrean; d->KTCallbacks.pfnDestroyPagingQueueCb(d->hDevice, &q); memset(&d->halaman, 0, sizeof d->halaman); }
   if (d->hContext) { D3DDDICB_DESTROYCONTEXT c; memset(&c, 0, sizeof c); c.hContext = d->hContext; d->KTCallbacks.pfnDestroyContextCb(d->hDevice, &c); d->hContext = NULL; }
}
void ysl_d3d_dorong(Device *d) { struct pipe_fence_handle *f = NULL; d->pipe->flush(d->pipe, &f, 0); if (f) { d->screen->fence_finish(d->screen, NULL, f, 0); d->screen->fence_reference(d->screen, &f, NULL); } }

void ysl_d3d_pasang_vb(Device *d) {      /* driver GPU ini tidak menerima bufer kosong atau bufer milik CPU */
   struct pipe_vertex_buffer vb[PIPE_MAX_ATTRIBS]; unsigned n = 0; for (unsigned i = 0; i < PIPE_MAX_ATTRIBS; i++) if (!d->vertex_buffers[i].is_user_buffer && d->vertex_buffers[i].buffer.resource) n = i + 1;
   if (d->element_layout) for (unsigned i = 0; i < d->element_layout->state.count; i++) n = MAX2(n, d->element_layout->state.velems[i].vertex_buffer_index + 1u);
   if (!d->nol) { static const char nol[256] = {0}; d->nol = pipe_buffer_create_with_data(d->pipe, PIPE_BIND_VERTEX_BUFFER, PIPE_USAGE_DEFAULT, sizeof nol, nol); }
   for (unsigned i = 0; i < n; i++) { vb[i] = d->vertex_buffers[i]; if (vb[i].is_user_buffer || !vb[i].buffer.resource) { vb[i].is_user_buffer = false; vb[i].buffer_offset = 0; vb[i].buffer.resource = d->nol; } }
   cso_set_vertex_buffers(d->cso, n, false /* acuannya ditambah sendiri oleh cso */, vb);
}

unsigned ysl_d3d_batas(Device *d, enum pipe_shader_type t, enum pipe_shader_cap c, unsigned paling) { int n = d->screen->get_shader_param(d->screen, t, c); return n > 0 && (unsigned)n < paling ? n : paling > 16 && n <= 0 ? 16 : paling; }
void ysl_d3d_baku(Device *d) {
   struct pipe_context *p = d->pipe; struct pipe_blend_state b; memset(&b, 0, sizeof b); for (unsigned i = 0; i < PIPE_MAX_COLOR_BUFS; i++) b.rt[i].colormask = PIPE_MASK_RGBA;
   struct pipe_depth_stencil_alpha_state z; memset(&z, 0, sizeof z); z.depth_enabled = z.depth_writemask = 1; z.depth_func = PIPE_FUNC_LESS;
   struct pipe_rasterizer_state r; memset(&r, 0, sizeof r); r.flatshade_first = r.half_pixel_center = r.clip_halfz = r.depth_clip_near = r.depth_clip_far = r.depth_clamp = r.point_quad_rasterization = r.point_line_tri_clip = 1; r.cull_face = PIPE_FACE_BACK; r.fill_front = r.fill_back = PIPE_POLYGON_MODE_FILL; r.point_size = r.line_width = 1;
   d->baku_blend = p->create_blend_state(p, &b); d->baku_dsa = p->create_depth_stencil_alpha_state(p, &z); d->baku_rast = p->create_rasterizer_state(p, &r); p->bind_blend_state(p, d->baku_blend); memset(&z, 0, sizeof z); d->dsa_mati = p->create_depth_stencil_alpha_state(p, &z); p->bind_depth_stencil_alpha_state(p, d->dsa_mati); p->bind_rasterizer_state(p, d->baku_rast); p->set_sample_mask(p, ~0u);
   struct pipe_sampler_state t; memset(&t, 0, sizeof t); t.wrap_s = t.wrap_t = t.wrap_r = PIPE_TEX_WRAP_CLAMP_TO_EDGE; t.min_img_filter = t.mag_img_filter = PIPE_TEX_FILTER_LINEAR; t.min_mip_filter = PIPE_TEX_MIPFILTER_LINEAR; t.max_lod = 1000; t.compare_func = PIPE_FUNC_NEVER; t.seamless_cube_map = 1; d->baku_sampler = p->create_sampler_state(p, &t);
   static const enum pipe_shader_type tahap[] = {PIPE_SHADER_VERTEX, PIPE_SHADER_FRAGMENT}; for (unsigned i = 0; i < 2; i++) { for (unsigned j = 0; j < 16; j++) d->samplers[tahap[i]][j] = d->baku_sampler; p->bind_sampler_states(p, tahap[i], 0, 16, d->samplers[tahap[i]]); }
}
void ysl_d3d_dsa(Device *d) { d->pipe->bind_depth_stencil_alpha_state(d->pipe, !d->fb.zsbuf ? d->dsa_mati : d->dsa ? d->dsa : d->baku_dsa); }
void ysl_d3d_baku_buang(Device *d) { struct pipe_context *p = d->pipe; p->bind_blend_state(p, NULL); p->bind_depth_stencil_alpha_state(p, NULL); p->bind_rasterizer_state(p, NULL); p->delete_blend_state(p, d->baku_blend); p->delete_depth_stencil_alpha_state(p, d->baku_dsa); p->delete_depth_stencil_alpha_state(p, d->dsa_mati); p->delete_rasterizer_state(p, d->baku_rast); void *kosong[16] = {}; p->bind_sampler_states(p, PIPE_SHADER_VERTEX, 0, 16, kosong); p->bind_sampler_states(p, PIPE_SHADER_FRAGMENT, 0, 16, kosong); p->delete_sampler_state(p, d->baku_sampler); }

/* ---- memori yang dikenal Windows ---- */
static uint32_t format_layar(DXGI_FORMAT f) {
   switch (f) {
   case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return D3DDDIFMT_A8R8G8B8;
   case DXGI_FORMAT_B8G8R8X8_UNORM: case DXGI_FORMAT_B8G8R8X8_TYPELESS: case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return D3DDDIFMT_X8R8G8B8;
   case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return D3DDDIFMT_A8B8G8R8;
   case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R10G10B10A2_TYPELESS: return D3DDDIFMT_A2B10G10R10;
   case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R16G16B16A16_TYPELESS: return D3DDDIFMT_A16B16G16R16F;
   case DXGI_FORMAT_B5G6R5_UNORM: return D3DDDIFMT_R5G6B5;
   default: return D3DDDIFMT_UNKNOWN;
   }
}
static DXGI_FORMAT format_dxgi(uint32_t f) {      /* memori yang dibuat Windows sendiri, misalnya permukaan GDI */
   switch (f) { case D3DDDIFMT_X8R8G8B8: return DXGI_FORMAT_B8G8R8X8_UNORM; case D3DDDIFMT_A8B8G8R8: case D3DDDIFMT_X8B8G8R8: return DXGI_FORMAT_R8G8B8A8_UNORM; case D3DDDIFMT_A2B10G10R10: return DXGI_FORMAT_R10G10B10A2_UNORM; case D3DDDIFMT_A16B16G16R16F: return DXGI_FORMAT_R16G16B16A16_FLOAT; case D3DDDIFMT_R5G6B5: return DXGI_FORMAT_B5G6R5_UNORM; case D3DDDIFMT_A8: return DXGI_FORMAT_A8_UNORM; default: return DXGI_FORMAT_B8G8R8A8_UNORM; }
}
bool ysl_d3d_perlu(Device *d, const D3D10DDIARG_CREATERESOURCE *c) {
   if (!c->pPrimaryDesc && !(c->MiscFlags & (D3D10_DDI_RESOURCE_MISC_SHARED | 0x100 /* SHARED_KEYEDMUTEX */ | 0x200 /* GDI_COMPATIBLE */)) && !(c->BindFlags & D3D10_DDI_BIND_PRESENT)) return false;
   if (c->ResourceDimension == D3D10DDIRESOURCE_TEXTURE2D && c->MipLevels == 1 && c->ArraySize == 1 && c->SampleDesc.Count <= 1) return true;
   LAPOR("gambar bersama bertingkat tidak didukung: jenis %d, %d tingkat, %d susun\n", c->ResourceDimension, c->MipLevels, c->ArraySize); return false;
}
static struct pipe_resource *jadikan(Device *d, ysl_permukaan *p, struct pipe_resource *t) {
   struct winsys_handle w; memset(&w, 0, sizeof w); w.type = WINSYS_HANDLE_TYPE_FD; w.handle = (HANDLE)p; w.stride = p->a.pitch; w.modifier = DRM_FORMAT_MOD_LINEAR; w.format = t->format; t->bind |= PIPE_BIND_LINEAR; t->nr_samples = t->nr_storage_samples = 0; t->usage = PIPE_USAGE_DEFAULT;
   return d->screen->resource_from_handle(d->screen, t, &w, PIPE_HANDLE_USAGE_FRAMEBUFFER_WRITE);
}
static void *peta_gpu(void *p) { return ysl_permukaan_peta(p); }
static ysl_permukaan *baru(Device *d, HANDLE hRT) { ysl_permukaan *p = (ysl_permukaan *)calloc(1, sizeof *p); if (p) { p->d = d; p->hRT = hRT; p->jejak = 1; } return p; }
static long lengkapi(ysl_permukaan *p, D3DKMT_HANDLE h) { alignas(16) static LONG no = 0x40000000;      /* rata 16: emulator x64 Windows memakai LDXP + STXR di alamat 16n+4, yang di QEMU tidak pernah berhasil */
   p->m.no = (uint32_t)InterlockedIncrement(&no); p->m.gva = p->a.gva; p->m.n = p->a.ukuran; p->m.kmt = h; p->m.milik = p; p->m.peta = peta_gpu; return d_pasang(p->d, h); }

struct pipe_resource *ysl_d3d_buat(Device *d, const D3D10DDIARG_CREATERESOURCE *c, struct pipe_resource *t, HANDLE hRT, ysl_permukaan **hasil) {
   ysl_permukaan *p = baru(d, hRT); if (!p) return NULL; uint32_t b = util_format_get_blocksize(t->format), bl = util_format_get_nblocksx(t->format, t->width0), bt = util_format_get_nblocksy(t->format, t->height0);
   /* Gambar untuk layar tidak langsung (Remote Desktop) hanya dibaca driver layar jarak jauh, tidak pernah dipindai pengatur layar HP. Jadi bukan "primary" (dxgkrnl hanya menuntut gambar yang dibagi)
      dan tempatnya memori biasa. Kalau dianggap gambar layar HP: RAM layar (21 MB) tidak muat untuk dua layar, penjadwal menahan gambar dwm selamanya, layar jarak jauh hitam lalu sesinya diputus. */
   const bool dipindai = c->pPrimaryDesc && !(c->pPrimaryDesc->Flags & 0x8 /* DXGI_DDI_PRIMARY_INDIRECT */);
   p->a.tanda = YSL_TANDA; p->a.sifat = YA_CPU | (c->MiscFlags & (D3D10_DDI_RESOURCE_MISC_SHARED | 0x100) ? YA_BERSAMA : 0) | (dipindai ? YA_LAYAR : 0); p->a.lebar = t->width0; p->a.tinggi = t->height0; p->a.pitch = align(bl * b, 64 * b); p->a.ukuran = (uint64_t)p->a.pitch * align(bt, 4); p->a.format = format_layar(c->Format);
   if (c->pPrimaryDesc) { const DXGI_DDI_RATIONAL &s = c->pPrimaryDesc->ModeDesc.RefreshRate; p->a.segar = s.Denominator ? (s.Numerator + s.Denominator / 2) / s.Denominator : 60; }
   ysl_sumber u = {YSL_TANDA, (uint32_t)c->Format, t->width0, t->height0, c->BindFlags, p->a.sifat};
   D3DDDI_ALLOCATIONINFO2 i; memset(&i, 0, sizeof i); i.pPrivateDriverData = &p->a; i.PrivateDriverDataSize = sizeof p->a; if (dipindai) { i.VidPnSourceId = c->pPrimaryDesc->VidPnSourceId; i.Flags.Primary = 1; }
   D3DDDICB_ALLOCATE k; memset(&k, 0, sizeof k); k.pPrivateDriverData = &u; k.PrivateDriverDataSize = sizeof u; k.hResource = hRT; k.NumAllocations = 1; k.pAllocationInfo2 = &i;
   HRESULT r = d->KTCallbacks.pfnAllocateCb(d->hDevice, &k); if (FAILED(r)) { LAPOR("gambar %ux%u ditolak: %08lx\n", t->width0, t->height0, r); free(p); return NULL; }
   if (!p->a.gva) LAPOR("alamat GPU gambar %ux%u tidak dikembalikan kernel\n", t->width0, t->height0);
   struct pipe_resource *h = lengkapi(p, i.hAllocation) ? NULL : jadikan(d, p, t); if (!h) { LAPOR("gambar %ux%u format %d tidak diterima Mesa\n", t->width0, t->height0, c->Format); D3DDDICB_DEALLOCATE x; memset(&x, 0, sizeof x); x.hResource = hRT; d->KTCallbacks.pfnDeallocateCb(d->hDevice, &x); free(p); return NULL; }
   RINCI("  memori Windows %08x: %ux%u baris %u format %u sifat %x gva %llx\n", i.hAllocation, p->a.lebar, p->a.tinggi, p->a.pitch, p->a.format, p->a.sifat, p->a.gva); *hasil = p; return h;
}
HRESULT ysl_d3d_buka(Device *d, const D3D10DDIARG_OPENRESOURCE *o, Resource *r, HANDLE hRT) {
   if (o->NumAllocations != 1 || o->pOpenAllocationInfo[0].PrivateDriverDataSize < sizeof(ysl_alokasi)) { LAPOR("gambar bersama aneh: %u memori\n", o->NumAllocations); return E_INVALIDARG; }
   ysl_permukaan *p = baru(d, hRT); if (!p) return E_OUTOFMEMORY; memcpy(&p->a, o->pOpenAllocationInfo[0].pPrivateDriverData, sizeof p->a); if (p->a.tanda != YSL_TANDA) { free(p); return E_INVALIDARG; }
   if (!p->a.gva) LAPOR("gambar bersama %ux%u tanpa alamat GPU\n", p->a.lebar, p->a.tinggi);
   const ysl_sumber *u = o->PrivateDriverDataSize >= sizeof *u && ((const ysl_sumber *)o->pPrivateDriverData)->tanda == YSL_TANDA ? (const ysl_sumber *)o->pPrivateDriverData : NULL; DXGI_FORMAT f = u ? (DXGI_FORMAT)u->format : format_dxgi(p->a.format);
   if (lengkapi(p, o->pOpenAllocationInfo[0].hAllocation)) { free(p); return E_OUTOFMEMORY; } struct pipe_resource t; memset(&t, 0, sizeof t); t.target = PIPE_TEXTURE_2D; t.format = FormatTranslate(f, false); t.width0 = p->a.lebar; t.height0 = p->a.tinggi; t.depth0 = t.array_size = 1; t.bind = PIPE_BIND_SAMPLER_VIEW | PIPE_BIND_RENDER_TARGET;
   memset(r, 0, sizeof *r); r->Format = f; r->MipLevels = r->NumSubResources = 1; r->resource = jadikan(d, p, &t); if (!r->resource) { free(p); return E_OUTOFMEMORY; }
   r->transfers = (struct pipe_transfer **)calloc(1, sizeof *r->transfers); r->permukaan = p; RINCI("buka gambar %ux%u baris %u format %u -> %s sifat %x gva %llx, catatan %u byte\n", p->a.lebar, p->a.tinggi, p->a.pitch, p->a.format, FormatToName(f), p->a.sifat, p->a.gva, o->PrivateDriverDataSize); return S_OK;
}
void ysl_d3d_buang(Device *d, Resource *r) {      /* gambar yang memakainya harus sudah masuk ke kernel sebelum memorinya dilepas */
   ysl_permukaan *p = r->permukaan; if (!p) return; ysl_d3d_dorong(d); pipe_resource_reference(&r->resource, NULL); if (p->kunci) { p->kunci = 1; ysl_permukaan_lepas(p); }
   D3DDDICB_DEALLOCATE x; memset(&x, 0, sizeof x); x.hResource = p->hRT; if (p->bayangan) d_bebas(d, p->bayangan); HRESULT h = d->KTCallbacks.pfnDeallocateCb(d->hDevice, &x); if (FAILED(h)) LAPOR("melepas gambar %ux%u: %08lx\n", p->a.lebar, p->a.tinggi, h); free(p->ganti); free(p); r->permukaan = NULL;
}
static void *lewat_kernel(ysl_permukaan *p) {      /* mode CPU: gambar milik program lain tidak boleh dikunci, jadi disalin kernel dulu ke memori sendiri, lewat antrean GPU */
   Device *d = p->d; if (!d->antre.perintah) return NULL;
   if (!p->bayangan) { ysl_alokasi a = p->a; a.sifat = YA_CPU; a.gva = 0; D3DDDI_ALLOCATIONINFO2 i; memset(&i, 0, sizeof i); i.pPrivateDriverData = &a; i.PrivateDriverDataSize = sizeof a; D3DDDICB_ALLOCATE c; memset(&c, 0, sizeof c); c.NumAllocations = 1; c.pAllocationInfo2 = &i; if (FAILED(d->KTCallbacks.pfnAllocateCb(d->hDevice, &c))) return NULL; p->bayangan = i.hAllocation; d_pasang(d, p->bayangan); }
   ysl_render *u = (ysl_render *)d->antre.perintah; u->tanda = YSL_TANDA_SALIN; u->n = 0; u->ib[0].gva = u->ib[0].kata = 0; D3DDDI_ALLOCATIONLIST *l = (D3DDDI_ALLOCATIONLIST *)d->antre.daftar; l[0].hAllocation = p->m.kmt; l[0].Value = 0; l[1].hAllocation = p->bayangan; l[1].Value = 0; l[1].WriteOperation = 1;
   if (d_jalankan(d, sizeof *u, 2, &d->antre)) return NULL; D3DDDICB_LOCK k; memset(&k, 0, sizeof k); k.hAllocation = p->bayangan; k.Flags.LockEntire = 1; HRESULT r = d->KTCallbacks.pfnLockCb(d->hDevice, &k); if (FAILED(r)) { LAPOR("mengunci salinan %ux%u: %08lx\n", p->a.lebar, p->a.tinggi, r); return NULL; } return k.pData;
}
static void *intip(ysl_permukaan *p, const char *jalur) {      /* catatan rinci: seberapa penuh gambarnya */
   if (ysl_rinci && p->cpu) { unsigned n = 0, t = 0; uint32_t b = 0; for (unsigned y = 0; y < p->a.tinggi; y += 8) for (unsigned x = 0; x < p->a.pitch / 4 && x < p->a.lebar; x += 8) { uint32_t w = ((const uint32_t *)((const char *)p->cpu + (size_t)y * p->a.pitch))[x]; t++; n += w != 0; b = b * 31 + w; } if (b != p->jejak) { p->jejak = b; RINCI("isi gva %x %ux%u lewat %s: %u dari %u titik terisi, tengah %08x\n", p->a.gva, p->a.lebar, p->a.tinggi, jalur, n, t, ((const uint32_t *)((const char *)p->cpu + (size_t)(p->a.tinggi / 2) * p->a.pitch))[p->a.lebar / 2]); } } return p->cpu;
}
extern "C" void *ysl_permukaan_peta(void *v) {
   ysl_permukaan *p = (ysl_permukaan *)v; if (p->kunci++) return p->cpu; D3DDDICB_LOCK l; memset(&l, 0, sizeof l); l.hAllocation = p->m.kmt; l.Flags.LockEntire = 1;
   HRESULT r = p->d->KTCallbacks.pfnLockCb(p->d->hDevice, &l); if (FAILED(r)) { if ((p->cpu = lewat_kernel(p))) return intip(p, "kernel"); LAPOR("mengunci gambar %ux%u: %08lx\n", p->a.lebar, p->a.tinggi, r); if (!p->ganti) p->ganti = calloc(1, (size_t)p->a.ukuran); return p->cpu = p->ganti; } p->terkunci = true; p->cpu = l.pData; return intip(p, "kunci");      /* gagal: gambarnya hilang, programnya tetap hidup */
}
extern "C" void ysl_permukaan_lepas(void *v) {
   ysl_permukaan *p = (ysl_permukaan *)v; if (!p->kunci || --p->kunci) return; bool asli = p->terkunci; void *c = p->cpu; p->cpu = NULL; p->terkunci = false; if (!asli && (!p->bayangan || c == p->ganti)) return; D3DKMT_HANDLE h = asli ? p->m.kmt : p->bayangan; D3DDDICB_UNLOCK u; memset(&u, 0, sizeof u); u.NumAllocations = 1; u.phAllocations = &h; p->d->KTCallbacks.pfnUnlockCb(p->d->hDevice, &u);
}
