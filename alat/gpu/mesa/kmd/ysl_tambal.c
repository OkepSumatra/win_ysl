/* Fungsi yang disebut kode bersama tetapi tidak pernah dipakai di Windows (layar lewat DRM lain, generasi GPU lain). SPDX-License-Identifier: MIT */
#include <stddef.h>
#include <stdint.h>
struct renderonly; struct renderonly_scanout; struct pipe_resource; struct winsys_handle;
void renderonly_scanout_destroy(struct renderonly_scanout *s, struct renderonly *ro);
struct renderonly_scanout *renderonly_create_gpu_import_for_resource(struct pipe_resource *r, struct renderonly *ro, struct winsys_handle *h);
const struct nir_shader_compiler_options *ir2_get_compiler_options(void);
uint64_t os_page_size = 4096;
void renderonly_scanout_destroy(struct renderonly_scanout *s, struct renderonly *ro) { (void)s; (void)ro; }
struct renderonly_scanout *renderonly_create_gpu_import_for_resource(struct pipe_resource *r, struct renderonly *ro, struct winsys_handle *h) { (void)r; (void)ro; (void)h; return NULL; }
const struct nir_shader_compiler_options *ir2_get_compiler_options(void) { return NULL; }
