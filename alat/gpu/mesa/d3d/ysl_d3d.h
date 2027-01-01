/* Penghubung Direct3D 10 milik Mesa ke driver layar yslgpu.sys lewat runtime Direct3D. SPDX-License-Identifier: MIT */
#ifndef YSL_D3D_H
#define YSL_D3D_H
#include "DriverIncludes.h"
#include "bersama.h"
#include "ysl_wddm.h"
#include "ysl_umd.h"
#include "Debug.h"

struct Adapter; struct Device; struct Resource;
/* format yang boleh jadi sasaran kedalaman, atau induk tanpa jenisnya; yang hanya untuk dibaca shader (R24_UNORM_X8 dan sejenisnya) tidak termasuk */
static inline bool ysl_dxgi_kedalaman(DXGI_FORMAT f) { switch (f) { case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: case DXGI_FORMAT_D32_FLOAT: case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: case DXGI_FORMAT_D16_UNORM: return true; default: return false; } }
extern "C" int ysl_ms_asli;      /* 1: gambar MSAA benar-benar banyak sampel; 0: satu sampel yang mengaku banyak (gambar oleh CPU, atau YSL_MSAA=0) */
/* memori yang dikenal Windows: gambar layar, jendela, dan gambar yang dibagi antar program. m harus paling depan (winsys_handle.handle menunjuk ke sini) */
struct ysl_permukaan { struct ysl_mem m; struct ysl_alokasi a; Device *d; HANDLE hRT; void *cpu; unsigned kunci; bool terkunci; void *ganti; uint32_t jejak; D3DKMT_HANDLE bayangan; /* salinan milik sendiri dari gambar program lain, hanya mode CPU */ };
/* data pribadi tiap sumber daya bersama, dibaca pembukanya */
struct ysl_sumber { uint32_t tanda, format /* DXGI_FORMAT */, lebar, tinggi, bind, sifat; };

HRESULT ysl_d3d_kartu(Adapter *a, const D3D10DDIARG_OPENADAPTER *o);
HRESULT ysl_d3d_mulai(Device *d, Adapter *a);
void ysl_d3d_selesai(Device *d);
void ysl_d3d_dorong(Device *d);                                      /* semua gambar yang tertunda masuk ke kernel */
bool ysl_d3d_perlu(Device *d, const D3D10DDIARG_CREATERESOURCE *c);
struct pipe_resource *ysl_d3d_buat(Device *d, const D3D10DDIARG_CREATERESOURCE *c, struct pipe_resource *t, HANDLE hRT, ysl_permukaan **p);
HRESULT ysl_d3d_buka(Device *d, const D3D10DDIARG_OPENRESOURCE *o, Resource *r, HANDLE hRT);
void ysl_d3d_buang(Device *d, Resource *r);
void ysl_d3d_baku(Device *d);                                        /* keadaan baku Direct3D 10, dipakai kalau program tidak menetapkannya */
void ysl_d3d_baku_buang(Device *d);
unsigned ysl_d3d_batas(Device *d, enum pipe_shader_type t, enum pipe_shader_cap c, unsigned paling);
void ysl_d3d_dsa(Device *d);                                         /* uji kedalaman; mati selama tidak ada bufer kedalaman */
void ysl_d3d_pasang_vb(Device *d);                                   /* bufer titik; yang kosong diganti bufer berisi nol */
#endif
