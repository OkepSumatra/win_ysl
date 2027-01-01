/* Batas antara bagian Direct3D (C++) dan penyusun layar Mesa (C). SPDX-License-Identifier: MIT */
#ifndef YSL_UMD_H
#define YSL_UMD_H
#ifdef __cplusplus
extern "C" {
#endif
struct ysl_kmd; struct pipe_screen; struct pipe_context; struct pipe_resource;
struct pipe_screen *ysl_umd_screen_gpu(struct ysl_kmd *k);          /* Adreno 506; mengambil alih k */
struct pipe_screen *ysl_umd_screen_cpu(void);                        /* softpipe, untuk menguji tanpa GPU */
void ysl_umd_tukar(struct pipe_context *p, struct pipe_resource **r, unsigned n);      /* isi r[0] <- r[1] <- ... <- r[0], tanpa menyalin */
void ysl_umd_uji_shader(struct pipe_context *p);                     /* hanya berpengaruh kalau YSL_SHADER atau YSL_NIR diatur */
/* memori layar atau memori bersama: dipetakan lewat runtime Direct3D */
void *ysl_permukaan_peta(void *permukaan);
void ysl_permukaan_lepas(void *permukaan);
#ifdef __cplusplus
}
#endif
#endif
