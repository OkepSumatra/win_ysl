/* SPDX-License-Identifier: MIT */
#pragma once
#include <windows.h>
struct pipe_context; struct pipe_resource; struct ysl_kmd;
void ysl_tampil_mulai(struct ysl_kmd *k);      /* dipanggil sekali sesudah layar Mesa jadi */
void ysl_tampil(struct pipe_context *ctx, struct pipe_resource *res, HDC dc);
