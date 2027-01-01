/* langkah.exe: memanggil kernel layar langkah demi langkah dan mencetak kode balasan tiap langkah. Dipakai mencari aturan WDDM yang dilanggar. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef LONG NTSTATUS;
#include <d3dkmthk.h>
#include "bersama.h"
#define C(n, e) ((s = (e)), printf("%-34s %08lx\n", n, (unsigned long)s), s)
int main(int n, char **v) {      /* langkah.exe -r : MakeResident sebelum kiriman pertama */
   int dulu = n > 1;
   NTSTATUS s; setvbuf(stdout, NULL, _IONBF, 0); D3DKMT_ADAPTERINFO ai[8]; D3DKMT_ENUMADAPTERS2 e = {.NumAdapters = 8, .pAdapters = ai}; C("daftar kartu", D3DKMTEnumAdapters2(&e)); D3DKMT_HANDLE kartu = 0; struct ysl_adapter y;
   for (unsigned i = 0; i < e.NumAdapters; i++) { memset(&y, 0, sizeof y); D3DKMT_QUERYADAPTERINFO q = {.hAdapter = ai[i].hAdapter, .Type = KMTQAITYPE_UMDRIVERPRIVATE, .pPrivateDriverData = &y, .PrivateDriverDataSize = sizeof y}; NTSTATUS r = D3DKMTQueryAdapterInfo(&q); D3DKMT_DRIVERVERSION v = 0; D3DKMT_QUERYADAPTERINFO w = {.hAdapter = ai[i].hAdapter, .Type = KMTQAITYPE_DRIVERVERSION, .pPrivateDriverData = &v, .PrivateDriverDataSize = sizeof v}; D3DKMTQueryAdapterInfo(&w); printf("kartu %u: sumber %lu, tanya %08lx, tanda %x, versi WDDM %d, palsu %u\n", i, ai[i].NumOfSources, (unsigned long)r, y.tanda, (int)v, y.palsu); if (r >= 0 && y.tanda == YSL_TANDA) kartu = ai[i].hAdapter; }
   if (!kartu) { printf("yslgpu tidak ada\n"); return 1; }
   D3DKMT_CREATEDEVICE d = {.hAdapter = kartu}; if (C("perangkat", D3DKMTCreateDevice(&d)) < 0) return 1;
   D3DKMT_CREATECONTEXT x = {.hDevice = d.hDevice, .ClientHint = D3DKMT_CLIENTHINT_OPENGL}; if (C("konteks", D3DKMTCreateContext(&x)) < 0) return 1; printf("  perintah %p %u, daftar %p %u, tambal %p %u\n", x.pCommandBuffer, x.CommandBufferSize, (void *)x.pAllocationList, x.AllocationListSize, (void *)x.pPatchLocationList, x.PatchLocationListSize);
   D3DKMT_HANDLE h[2]; for (int i = 0; i < 2; i++) { struct ysl_alokasi a = {YSL_TANDA, YA_CPU, 64 * 64 * 4, 0, 64, 64, 256, 21, 0}; D3DDDI_ALLOCATIONINFO2 p = {.pPrivateDriverData = &a, .PrivateDriverDataSize = sizeof a}; D3DKMT_CREATEALLOCATION c = {.hDevice = d.hDevice, .NumAllocations = 1, .pAllocationInfo2 = &p}; C("memori", D3DKMTCreateAllocation(&c)); h[i] = p.hAllocation; printf("  %x gva %x\n", h[i], a.gva); }
   D3DKMT_LOCK l = {.hDevice = d.hDevice, .hAllocation = h[0], .Flags.LockEntire = 1}; if (C("kunci (Lock)", D3DKMTLock(&l)) >= 0) { for (int i = 0; i < 4096; i++) ((unsigned *)l.pData)[i] = 0x1000 + i; D3DKMT_UNLOCK u = {.hDevice = d.hDevice, .NumAllocations = 1, .phAllocations = &h[0]}; C("lepas kunci (Unlock)", D3DKMTUnlock(&u)); }
   D3DKMT_LOCK2 l2 = {.hDevice = d.hDevice, .hAllocation = h[0]}; if (C("kunci (Lock2)", D3DKMTLock2(&l2)) >= 0) { printf("  isi %x\n", ((unsigned *)l2.pData)[5]); D3DKMT_UNLOCK2 u = {.hDevice = d.hDevice, .hAllocation = h[0]}; C("lepas kunci (Unlock2)", D3DKMTUnlock2(&u)); }
   for (int k = 0; k < 3; k++) {
      struct ysl_render *u = x.pCommandBuffer; u->tanda = YSL_TANDA_SALIN; u->n = 0; u->ib[0].gva = u->ib[0].kata = 0; D3DDDI_ALLOCATIONLIST *q = x.pAllocationList; q[0].hAllocation = h[0]; q[0].Value = 0; q[1].hAllocation = h[1]; q[1].Value = 0; q[1].WriteOperation = 1;
      D3DKMT_RENDER r = {.hContext = x.hContext, .CommandLength = sizeof *u, .AllocationCount = 2, .NewCommandBufferSize = x.CommandBufferSize, .NewAllocationListSize = x.AllocationListSize, .NewPatchLocationListSize = x.PatchLocationListSize};
      if (k == !dulu) { D3DDDI_MAKERESIDENT m = {0}; D3DKMT_CREATEPAGINGQUEUE pq = {.hDevice = d.hDevice, .Priority = D3DDDI_PAGINGQUEUE_PRIORITY_NORMAL}; if (C("antrean halaman", D3DKMTCreatePagingQueue(&pq)) >= 0) { m.hPagingQueue = pq.hPagingQueue; m.NumAllocations = 2; m.AllocationList = h; C("pasang memori (MakeResident)", D3DKMTMakeResident(&m)); printf("  pagar halaman %llu, sekarang %llu\n", (unsigned long long)m.PagingFenceValue, (unsigned long long)*(volatile UINT64 *)pq.FenceValueCPUVirtualAddress); for (int i = 0; i < 2000 && *(volatile UINT64 *)pq.FenceValueCPUVirtualAddress < m.PagingFenceValue; i++) Sleep(1); printf("  sesudah ditunggu %llu\n", (unsigned long long)*(volatile UINT64 *)pq.FenceValueCPUVirtualAddress); } }
      if (k == 2) { r.NewCommandBufferSize = r.NewAllocationListSize = r.NewPatchLocationListSize = 0; }
      C(k == 0 ? "kirim" : k == 1 ? "kirim sesudah MakeResident" : "kirim tanpa minta daftar baru", D3DKMTRender(&r)); if (s >= 0) { x.pCommandBuffer = r.pNewCommandBuffer; x.pAllocationList = r.pNewAllocationList; printf("  antre %lu\n", (unsigned long)r.QueuedBufferCount); }
   }
   D3DKMT_GETDEVICESTATE g = {.hDevice = d.hDevice, .StateType = D3DKMT_DEVICESTATE_EXECUTION}; C("keadaan perangkat", D3DKMTGetDeviceState(&g)); printf("  %d\n", g.ExecutionState); Sleep(200);
   D3DKMT_LOCK l3 = {.hDevice = d.hDevice, .hAllocation = h[1], .Flags.LockEntire = 1}; if (C("kunci hasil salinan", D3DKMTLock(&l3)) >= 0) { int b = 0; for (int i = 0; i < 4096; i++) b += ((unsigned *)l3.pData)[i] == (unsigned)(0x1000 + i); printf("  %d dari 4096 titik benar\n", b); }
   return 0;
}
