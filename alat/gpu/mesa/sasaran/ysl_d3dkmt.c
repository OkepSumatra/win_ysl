/* Kernel grafis tiruan di dalam proses: dipakai runtime Direct3D kalau yslumd_uji.dll dimuat dengan D3D_DRIVER_TYPE_SOFTWARE. Memori, kunci, kiriman, berbagi, dan tampil ke jendela
   berperilaku seperti driver layar yslgpu.sys, jadi jalur WDDM bisa diuji di PC mana pun. Perintah GPU ditelusuri ysl_kmd_palsu.c. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef LONG NTSTATUS;
#include <d3dkmthk.h>
#include "bersama.h"
#include "ysl_wddm.h"
#define BAIK ((NTSTATUS)0)
#define TIDAK_ADA ((NTSTATUS)0xC0000002)
#define SALAH ((NTSTATUS)0xC000000D)
#define NA 16384
static struct { bool ada; void *va; bool punya; struct ysl_mem m; struct ysl_alokasi a; unsigned sumber; int kunci; } A[NA]; static struct { bool ada; unsigned n; unsigned char p[256]; } R[1024];      /* pegangan = nomor + 0x40000000 (memori) atau 0x80000000 (sumber daya) */
static CRITICAL_SECTION C; static struct ysl_kmd *K; static bool rinci; static unsigned n_tampil, n_kirim;
static void siap(void) { static LONG s; if (InterlockedCompareExchange(&s, 1, 0) == 0) { InitializeCriticalSection(&C); K = ysl_kmd_palsu_buka(); rinci = getenv("YSL_RINCI") != NULL; InterlockedExchange(&s, 2); } while (s != 2) Sleep(0); }
#define L(...) do { if (rinci) { fprintf(stderr, "[kernel tiruan] " __VA_ARGS__); fflush(stderr); } } while (0)
static int nomor(D3DKMT_HANDLE h) { unsigned i = h - 0x40000000u; return i < NA && A[i].ada ? (int)i : -1; }
static unsigned lebar_info; /* D3DDDI_ALLOCATIONINFO atau ...INFO2 */

static NTSTATUS buat(D3DKMT_CREATEALLOCATION *c, unsigned besar) {
   siap(); EnterCriticalSection(&C); NTSTATUS s = BAIK; unsigned r = 0; lebar_info = besar;
   if (c->Flags.CreateResource) { r = 1; while (r < 1024 && R[r].ada) r++; if (r == 1024) s = SALAH; else { R[r].ada = true; R[r].n = c->PrivateDriverDataSize < 256 ? c->PrivateDriverDataSize : 256; if (R[r].n) memcpy(R[r].p, c->pPrivateDriverData, R[r].n); c->hResource = 0x80000000u + r; if (c->Flags.CreateShared) c->hGlobalShare = 0xC0000000u + r; } } else if (c->hResource) r = c->hResource - 0x80000000u;
   for (unsigned i = 0; i < c->NumAllocations && !s; i++) {
      D3DDDI_ALLOCATIONINFO *f = (void *)((char *)c->pAllocationInfo + i * besar); struct ysl_alokasi *p = f->pPrivateDriverData; if (!p || f->PrivateDriverDataSize < sizeof *p || p->tanda != YSL_TANDA) { L("data pribadi memori salah (%u byte)\n", f->PrivateDriverDataSize); s = SALAH; break; }
      int n = 1; while (n < NA && A[n].ada) n++; memset(&A[n], 0, sizeof A[n]); A[n].va = (void *)f->pSystemMem; if (!A[n].va) { A[n].va = VirtualAlloc(NULL, p->ukuran, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); A[n].punya = true; }
      ysl_palsu_kenalkan(K, A[n].va, p->ukuran, &A[n].m); p->gva = A[n].m.gva; A[n].a = *p; A[n].sumber = r; A[n].ada = true; f->hAllocation = 0x40000000u + n; L("memori %x: %llu byte%s, sifat %x, %ux%u, gpu %08x\n", f->hAllocation, (unsigned long long)p->ukuran, A[n].punya ? "" : " milik aplikasi", p->sifat, p->lebar, p->tinggi, p->gva);
   }
   LeaveCriticalSection(&C); return s;
}
NTSTATUS APIENTRY D3DKMTCreateAllocation(D3DKMT_CREATEALLOCATION *c) { return buat(c, sizeof(D3DDDI_ALLOCATIONINFO)); }
NTSTATUS APIENTRY D3DKMTCreateAllocation2(D3DKMT_CREATEALLOCATION *c) { return buat(c, sizeof(D3DDDI_ALLOCATIONINFO2)); }
static void hapus(int n) { ysl_palsu_lupakan(K, &A[n].m); if (A[n].punya) VirtualFree(A[n].va, 0, MEM_RELEASE); A[n].ada = false; }
NTSTATUS APIENTRY D3DKMTDestroyAllocation(CONST D3DKMT_DESTROYALLOCATION *d) {
   siap(); EnterCriticalSection(&C); NTSTATUS s = BAIK; if (d->hResource) { unsigned r = d->hResource - 0x80000000u; for (int i = 1; i < NA; i++) if (A[i].ada && A[i].sumber == r) hapus(i); if (r < 1024) R[r].ada = false; }
   for (unsigned i = 0; i < d->AllocationCount; i++) { int n = nomor(d->phAllocationList[i]); if (n < 0) { L("melepas memori %x yang tidak ada\n", d->phAllocationList[i]); s = SALAH; } else hapus(n); } LeaveCriticalSection(&C); return s;
}
NTSTATUS APIENTRY D3DKMTQueryResourceInfo(D3DKMT_QUERYRESOURCEINFO *q) { unsigned r = q->hGlobalShare - 0xC0000000u; if (r >= 1024 || !R[r].ada) return SALAH; q->PrivateRuntimeDataSize = 0; q->TotalPrivateDriverDataSize = sizeof(struct ysl_alokasi); q->ResourcePrivateDriverDataSize = R[r].n; q->NumAllocations = 1; return BAIK; }
NTSTATUS APIENTRY D3DKMTOpenResource(D3DKMT_OPENRESOURCE *o) { return TIDAK_ADA; }
NTSTATUS APIENTRY D3DKMTOpenResource2(D3DKMT_OPENRESOURCE *o) { return TIDAK_ADA; }
NTSTATUS APIENTRY D3DKMTLock(D3DKMT_LOCK *l) { int n = nomor(l->hAllocation); if (n < 0) return SALAH; A[n].kunci++; l->pData = A[n].va; return BAIK; }
NTSTATUS APIENTRY D3DKMTUnlock(CONST D3DKMT_UNLOCK *u) { for (unsigned i = 0; i < u->NumAllocations; i++) { int n = nomor(u->phAllocations[i]); if (n < 0 || !A[n].kunci) { L("membuka kunci memori %x yang tidak terkunci\n", u->phAllocations[i]); return SALAH; } A[n].kunci--; } return BAIK; }

/* ---- perangkat, konteks, kiriman ---- */
struct konteks { unsigned char perintah[65536]; D3DDDI_ALLOCATIONLIST daftar[1024]; D3DDDI_PATCHLOCATIONLIST tambal[16]; }; static struct konteks *X[64];
NTSTATUS APIENTRY D3DKMTCreateDevice(D3DKMT_CREATEDEVICE *c) { siap(); static LONG n; c->hDevice = 0x10000000 + (unsigned)InterlockedIncrement(&n); return BAIK; }
NTSTATUS APIENTRY D3DKMTDestroyDevice(CONST D3DKMT_DESTROYDEVICE *d) { return BAIK; }
NTSTATUS APIENTRY D3DKMTCreateContext(D3DKMT_CREATECONTEXT *c) { siap(); int i = 1; while (i < 64 && X[i]) i++; if (i == 64) return SALAH; struct konteks *k = X[i] = calloc(1, sizeof *k); c->hContext = 0x20000000 + i; c->pCommandBuffer = k->perintah; c->CommandBufferSize = sizeof k->perintah; c->pAllocationList = k->daftar; c->AllocationListSize = 1024; c->pPatchLocationList = k->tambal; c->PatchLocationListSize = 16; return BAIK; }
NTSTATUS APIENTRY D3DKMTDestroyContext(CONST D3DKMT_DESTROYCONTEXT *d) { unsigned i = d->hContext - 0x20000000; if (i < 64) { free(X[i]); X[i] = NULL; } return BAIK; }
NTSTATUS APIENTRY D3DKMTRender(D3DKMT_RENDER *r) {
   unsigned i = r->hContext - 0x20000000; if (i >= 64 || !X[i]) return SALAH; struct konteks *k = X[i]; const struct ysl_render *u = (void *)(k->perintah + r->CommandOffset); NTSTATUS s = BAIK; EnterCriticalSection(&C); n_kirim++;
   if (r->CommandLength < 8 || u->tanda != YSL_TANDA || !u->n || u->n > YSL_IB_MAKS || r->CommandLength < 8 + 8 * u->n) { L("isi kiriman salah\n"); s = SALAH; }
   const struct ysl_mem *m[1024]; for (unsigned j = 0; j < r->AllocationCount && !s; j++) { int n = nomor(k->daftar[j].hAllocation); if (n < 0) { L("kiriman menyebut memori %x yang tidak ada\n", k->daftar[j].hAllocation); s = SALAH; } else m[j] = &A[n].m; }
   static uint8_t w[1024]; for (unsigned j = 0; j < r->AllocationCount && !s; j++) { w[j] = k->daftar[j].WriteOperation; if (rinci && A[nomor(k->daftar[j].hAllocation)].a.sifat & (YA_BERSAMA | YA_LAYAR)) fprintf(stderr, "[kernel tiruan] kiriman %ld memakai gambar %x: %s\n", (long)n_kirim, k->daftar[j].hAllocation, w[j] ? "DITULIS" : "dibaca"); }
   uint32_t pagar; if (!s) K->kirim(K, (const struct ysl_ib *)u->ib, u->n, m, w, r->AllocationCount, &pagar); LeaveCriticalSection(&C);
   r->pNewCommandBuffer = k->perintah; r->NewCommandBufferSize = sizeof k->perintah; r->pNewAllocationList = k->daftar; r->NewAllocationListSize = 1024; r->pNewPatchLocationList = k->tambal; r->NewPatchLocationListSize = 16; return s;
}
NTSTATUS APIENTRY D3DKMTPresent(D3DKMT_PRESENT *p) {
   int n = nomor(p->hSource); if (n < 0) { L("tampil tanpa sumber (%x)\n", p->hSource); return SALAH; } n_tampil++; L("tampil %x ke jendela %p, %ldx%ld, sifat %x\n", p->hSource, (void *)p->hWindow, p->SrcRect.right, p->SrcRect.bottom, p->Flags.Value); if (A[n].kunci) L("  sumbernya masih terkunci!\n");
   struct ysl_alokasi *a = &A[n].a; if (!p->hWindow || a->format == D3DDDIFMT_UNKNOWN) return BAIK; RECT q; GetClientRect(p->hWindow, &q); HDC h = GetDC(p->hWindow);
   struct { BITMAPINFOHEADER h; DWORD w[3]; } b = {{sizeof b.h, a->pitch / 4, -(LONG)a->tinggi, 1, 32, BI_BITFIELDS}, {0xFF0000, 0xFF00, 0xFF}}; if (a->format == D3DDDIFMT_A8B8G8R8) { b.w[0] = 0xFF; b.w[2] = 0xFF0000; }
   StretchDIBits(h, 0, 0, q.right, q.bottom, 0, 0, a->lebar, a->tinggi, A[n].va, (BITMAPINFO *)&b, DIB_RGB_COLORS, SRCCOPY); ReleaseDC(p->hWindow, h); return BAIK;
}
NTSTATUS APIENTRY D3DKMTSetDisplayMode(CONST D3DKMT_SETDISPLAYMODE *s) { return BAIK; }
NTSTATUS APIENTRY D3DKMTGetDeviceState(D3DKMT_GETDEVICESTATE *g) {
   switch (g->StateType) { case D3DKMT_DEVICESTATE_EXECUTION: g->ExecutionState = D3DKMT_DEVICEEXECUTION_ACTIVE; return BAIK; case D3DKMT_DEVICESTATE_PRESENT: memset(&g->PresentState, 0, sizeof g->PresentState); return BAIK; case D3DKMT_DEVICESTATE_RESET: g->ResetState.Value = 0; return BAIK; default: return SALAH; }
}

/* ---- kartu ---- */
NTSTATUS APIENTRY D3DKMTQueryAdapterInfo(CONST D3DKMT_QUERYADAPTERINFO *q) {
   siap(); void *p = q->pPrivateDriverData;
   switch (q->Type) {
   case KMTQAITYPE_UMDRIVERPRIVATE: { struct ysl_adapter a = {YSL_TANDA, YSL_VERSI, 1, 0x22000, 400, 0, 0x05000600}; const char *e = getenv("YSL_D3D"); if (e && !strcmp(e, "gpu")) a.palsu = 1; if (q->PrivateDriverDataSize < sizeof a) return SALAH; memcpy(p, &a, sizeof a); return BAIK; }
   case KMTQAITYPE_UMDRIVERNAME: { D3DKMT_UMDFILENAMEINFO *u = p; if (u->Version != KMTUMDVERSION_DX10 && u->Version != KMTUMDVERSION_DX11) return SALAH; HMODULE h = NULL; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void *)D3DKMTQueryAdapterInfo, &h); GetModuleFileNameW(h, u->UmdFileName, MAX_PATH); return BAIK; }
   case KMTQAITYPE_GETSEGMENTSIZE: { D3DKMT_SEGMENTSIZEINFO *s = p; s->DedicatedVideoMemorySize = s->DedicatedSystemMemorySize = 0; s->SharedSystemMemorySize = 1ull << 30; return BAIK; }
   case KMTQAITYPE_CHECKDRIVERUPDATESTATUS: case KMTQAITYPE_XBOX: *(BOOL *)p = FALSE; return BAIK;
   case KMTQAITYPE_DRIVERVERSION: *(D3DKMT_DRIVERVERSION *)p = KMT_DRIVERVERSION_WDDM_1_2; return BAIK;
   case KMTQAITYPE_PHYSICALADAPTERCOUNT: *(UINT *)p = 1; return BAIK;
   case KMTQAITYPE_PHYSICALADAPTERDEVICEIDS: memset(p, 0, q->PrivateDriverDataSize); return BAIK;
   default: L("pertanyaan kartu %u (%u byte) tidak dijawab\n", q->Type, q->PrivateDriverDataSize); memset(p, 0, q->PrivateDriverDataSize); return TIDAK_ADA;
   }
}
NTSTATUS APIENTRY D3DKMTOpenAdapterFromGdiDisplayName(D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME *o) { o->hAdapter = 1; o->AdapterLuid.LowPart = 0; o->AdapterLuid.HighPart = 0; o->VidPnSourceId = 1; return BAIK; }
NTSTATUS APIENTRY D3DKMTOpenAdapterFromDeviceName(D3DKMT_OPENADAPTERFROMDEVICENAME *o) { o->hAdapter = 1; o->AdapterLuid.LowPart = 0; o->AdapterLuid.HighPart = 0; return BAIK; }
NTSTATUS APIENTRY D3DKMTCloseAdapter(CONST D3DKMT_CLOSEADAPTER *c) { return BAIK; }
NTSTATUS APIENTRY D3DKMTWaitForVerticalBlankEvent(CONST D3DKMT_WAITFORVERTICALBLANKEVENT *w) { Sleep(16); return BAIK; }
#define BELUM(n, t) NTSTATUS APIENTRY n(t *p) { L(#n " belum ada\n"); return TIDAK_ADA; }
BELUM(D3DKMTAcquireKeyedMutex, D3DKMT_ACQUIREKEYEDMUTEX) BELUM(D3DKMTConfigureSharedResource, CONST D3DKMT_CONFIGURESHAREDRESOURCE) BELUM(D3DKMTCreateKeyedMutex, D3DKMT_CREATEKEYEDMUTEX) BELUM(D3DKMTCreateSynchronizationObject2, D3DKMT_CREATESYNCHRONIZATIONOBJECT2) BELUM(D3DKMTCreateSynchronizationObject, D3DKMT_CREATESYNCHRONIZATIONOBJECT)
BELUM(D3DKMTDestroyKeyedMutex, CONST D3DKMT_DESTROYKEYEDMUTEX) BELUM(D3DKMTDestroySynchronizationObject, CONST D3DKMT_DESTROYSYNCHRONIZATIONOBJECT) BELUM(D3DKMTEscape, CONST D3DKMT_ESCAPE) BELUM(D3DKMTGetContextSchedulingPriority, D3DKMT_GETCONTEXTSCHEDULINGPRIORITY) BELUM(D3DKMTGetDisplayModeList, D3DKMT_GETDISPLAYMODELIST)
BELUM(D3DKMTGetMultisampleMethodList, D3DKMT_GETMULTISAMPLEMETHODLIST) BELUM(D3DKMTGetRuntimeData, CONST D3DKMT_GETRUNTIMEDATA) BELUM(D3DKMTGetSharedPrimaryHandle, D3DKMT_GETSHAREDPRIMARYHANDLE) BELUM(D3DKMTOpenKeyedMutex, D3DKMT_OPENKEYEDMUTEX) BELUM(D3DKMTOpenSynchronizationObject, D3DKMT_OPENSYNCHRONIZATIONOBJECT)
BELUM(D3DKMTQueryAllocationResidency, CONST D3DKMT_QUERYALLOCATIONRESIDENCY) BELUM(D3DKMTReleaseKeyedMutex, D3DKMT_RELEASEKEYEDMUTEX) BELUM(D3DKMTSetAllocationPriority, CONST D3DKMT_SETALLOCATIONPRIORITY) BELUM(D3DKMTSetContextSchedulingPriority, CONST D3DKMT_SETCONTEXTSCHEDULINGPRIORITY) BELUM(D3DKMTSetDisplayPrivateDriverFormat, CONST D3DKMT_SETDISPLAYPRIVATEDRIVERFORMAT)
BELUM(D3DKMTSetGammaRamp, CONST D3DKMT_SETGAMMARAMP) BELUM(D3DKMTSetVidPnSourceOwner, CONST D3DKMT_SETVIDPNSOURCEOWNER) BELUM(D3DKMTSignalSynchronizationObject2, CONST D3DKMT_SIGNALSYNCHRONIZATIONOBJECT2) BELUM(D3DKMTSignalSynchronizationObject, CONST D3DKMT_SIGNALSYNCHRONIZATIONOBJECT) BELUM(D3DKMTWaitForSynchronizationObject2, CONST D3DKMT_WAITFORSYNCHRONIZATIONOBJECT2) BELUM(D3DKMTWaitForSynchronizationObject, CONST D3DKMT_WAITFORSYNCHRONIZATIONOBJECT)
