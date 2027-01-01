#!/usr/bin/env python3
"""Memasang jalur Windows untuk Adreno 506 ke pohon sumber Mesa 25.0.7 yang masih asli. Aman dijalankan berulang: berkas asli disimpan di <pohon>/.ysl-asli.
Pakai: python -I pasang.py <pohon mesa>"""
import re, shutil, sys
from pathlib import Path
SINI = Path(__file__).resolve().parent; M = Path(sys.argv[1]).resolve(); A = M / '.ysl-asli'; berubah = 0
assert (M / 'VERSION').read_text().strip() == '25.0.7', 'hanya untuk Mesa 25.0.7'
HASIL = {}      # ditulis sekaligus di akhir, supaya berkas yang isinya sama tidak dibangun ulang
def tulis(p, s): HASIL[p] = s.encode('utf-8') if isinstance(s, str) else s
def baca(f): return HASIL[M / f].decode('utf-8') if M / f in HASIL else (M / f).read_text(encoding='utf-8')
def simpan():
    global berubah
    for s in A.rglob('*'):      # berkas yang dulu diubah tetapi sekarang tidak lagi: kembalikan ke aslinya
        if s.is_file() and M / s.relative_to(A) not in HASIL: HASIL[M / s.relative_to(A)] = s.read_bytes()
    for p, b in HASIL.items():
        if not p.exists() or p.read_bytes() != b: p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b); berubah += 1
def asli(f):
    s = A / f
    if not s.exists(): s.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(M / f, s)
    return s.read_bytes().decode('utf-8').replace('\r\n', '\n')
def ubah(f, *g):
    s = asli(f)
    for a, b in g:
        n = len(re.findall(a.pattern, s, a.flags)) if hasattr(a, 'pattern') else s.count(a)
        assert n == 1, (f, n, str(a)[:90]); s = a.sub(lambda m: b, s) if hasattr(a, 'pattern') else s.replace(a, b)
    tulis(M / f, s)

# ---- berkas baru ----
for f in (SINI / 'kmd').iterdir(): tulis(M / 'src/freedreno/drm/ysl' / f.name, f.read_bytes())
tulis(M / 'src/freedreno/drm/ysl/pintu.h', (SINI.parent / 'uji' / 'pintu.h').read_bytes())
for f in (SINI / 'cocok').rglob('*'):
    if f.is_file(): tulis(M / 'include/ysl_cocok' / f.relative_to(SINI / 'cocok'), f.read_bytes())

for f in (SINI / 'd3d').iterdir(): tulis(M / 'src/gallium/frontends/d3d10umd' / f.name, f.read_bytes())
for f in (SINI / 'sasaran').iterdir(): tulis(M / 'src/gallium/targets/ysl_d3d' / f.name, f.read_bytes())

# ---- meson ----
ubah('meson.build', ("\nsubdir('include')\n", "\nif with_platform_windows and with_gallium_freedreno\n  add_project_arguments('-I' + dir_source_root / 'include/ysl_cocok', language : ['c', 'cpp'])\n  add_project_arguments('-idirafter', get_option('ysl-sdk') / 'shared', '-idirafter', get_option('ysl-sdk') / 'um', '-idirafter', get_option('ysl-wdk') / 'um', '-idirafter', get_option('ysl-wdk') / 'shared', language : ['c', 'cpp'])\nendif\n\nsubdir('include')\n"))
ubah('meson_options.txt', (re.compile(r'\A'), "option('ysl-sdk', type : 'string', value : 'C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0', description : 'Windows SDK untuk d3dkmthk.h')\noption('ysl-wdk', type : 'string', value : '', description : 'WDK untuk d3d10umddi.h dan d3dumddi.h')\n\n"))
ubah('src/freedreno/meson.build', ("if system_has_kms_drm\n  subdir('drm')\nendif", "if system_has_kms_drm or with_platform_windows\n  subdir('drm')\nendif"))
ubah('src/freedreno/drm/meson.build',
     ("libfreedreno_drm_files += libfreedreno_drm_msm_files\n", "if with_platform_windows\n  libfreedreno_drm_files += files('ysl/ysl_drm.c', 'ysl/ysl_kmd_uji.c', 'ysl/ysl_kmd_palsu.c', 'ysl/ysl_kmd_wddm.c', 'ysl/ysl_tambal.c')\n  libfreedreno_drm_includes += include_directories('ysl')\n  libvdrm = []\nelse\n  libfreedreno_drm_files += libfreedreno_drm_msm_files\nendif\n"))
s = asli('src/gallium/drivers/freedreno/meson.build'); s = re.sub(r"^  'a[2346]xx/(?!fd\d_screen\.h|fd6_screen\.h|ir2\.h)[^']*',\n", '', s, flags=re.M)      # hanya A5xx: lebih kecil dan lebih cepat dibangun
tulis(M / 'src/gallium/drivers/freedreno/meson.build', s)

# ---- libfreedreno_drm ----
ubah('src/freedreno/drm/freedreno_device.c',
     ('#include "freedreno_priv.h"\n', '#include "freedreno_priv.h"\n#ifndef _WIN32\n'),
     ('out:\n   drmFreeVersion(version);\n\n   if (!dev)\n      return NULL;\n', 'out:\n   drmFreeVersion(version);\n\n   if (!dev)\n      return NULL;\n\n   return device_init(dev, fd, use_heap);\n}\n#endif\n'),
     (re.compile(r'\n   fd_drm_perfetto_init\(\);\n.*?\nfail:\n   fd_device_del\(dev\);\n   return NULL;\n\}\n', re.S), '\n'),
     ('struct fd_device *\nfd_device_new(int fd)\n{', '''static struct fd_device *device_init(struct fd_device *dev, int fd, bool use_heap);

struct fd_device *
fd_device_new(int fd)
{'''))
s = baca('src/freedreno/drm/freedreno_device.c'); o = asli('src/freedreno/drm/freedreno_device.c')
badan = re.search(r'\n   fd_drm_perfetto_init\(\);\n.*?\nfail:\n   fd_device_del\(dev\);\n   return NULL;\n\}\n', o, re.S).group(0)
s = s.replace('/* like fd_device_new() but', 'static struct fd_device *\ndevice_init(struct fd_device *dev, int fd, bool use_heap)\n{' + badan + '''
#ifdef _WIN32
/* Perangkatnya sudah dibuat pihak lain (ysl_device_new), tinggal disiapkan bagian umumnya. */
struct fd_device *
fd_device_siapkan(struct fd_device *dev)
{
   os_get_page_size(&os_page_size);
   return device_init(dev, -1, false);
}
#else

/* like fd_device_new() but''')
i = s.index('struct fd_device *\nfd_device_ref('); s = s[:i] + '#endif\n\n' + s[i:]
s = s.replace('if (dev->closefd)\n      close(dev->fd);', '#ifndef _WIN32\n   if (dev->closefd)\n      close(dev->fd);\n#endif') if 'if (dev->closefd)\n      close(dev->fd);' in s else s
tulis(M / 'src/freedreno/drm/freedreno_device.c', s)
ubah('src/freedreno/drm/freedreno_drmif.h', ('struct fd_device *fd_device_new(int fd);\n', 'struct fd_device *fd_device_new(int fd);\nstruct fd_device *fd_device_siapkan(struct fd_device *dev);\n'))
ubah('src/util/libsync.h', ('#include <assert.h>\n#include <errno.h>\n#include <poll.h>', '''#ifdef _WIN32
/* Windows tidak punya sync_file: pagar GPU ditunggu lewat driver kernelnya sendiri. */
#include <errno.h>
#include <stdbool.h>
static inline bool sync_valid_fd(int fd) { (void)fd; return false; }
static inline int sync_wait(int fd, int t) { (void)fd; (void)t; errno = ENOSYS; return -1; }
static inline int sync_merge(const char *n, int a, int b) { (void)n; (void)a; (void)b; errno = ENOSYS; return -1; }
static inline int sync_accumulate(const char *n, int *a, int b) { (void)n; (void)a; (void)b; errno = ENOSYS; return -1; }
#else
#include <assert.h>
#include <errno.h>
#include <poll.h>'''))
s = baca('src/util/libsync.h'); i = s.rindex('#endif'); tulis(M / 'src/util/libsync.h', s[:i] + '#endif /* _WIN32 */\n\n' + s[i:])

# ---- bagian yang hanya ada di Linux ----
P = '#ifdef _WIN32\n#include "ysl_posix.h"\n#endif\n'
ubah('src/compiler/isaspec/isaspec_decode_impl.c', ('#include "util/u_math.h"\n', '#include "util/u_math.h"\n' + P))
ubah('src/freedreno/ir3/ir3_lexer.l', ('#include "ir3_parser.h"\n', '#include "ir3_parser.h"\n' + P))
ubah('src/freedreno/common/freedreno_common.h', ('#include <tuple>\n', '#include <tuple>\n#include <type_traits>\n'))
ubah('src/freedreno/ir3/ir3_disk_cache.c', ('   const char *renderer = fd_dev_name(compiler->dev_id);\n', '#ifndef _WIN32      /* cache di disk dimatikan di Windows */\n   const char *renderer = fd_dev_name(compiler->dev_id);\n'), ('   compiler->disk_cache = disk_cache_create(renderer, timestamp, driver_flags);\n', '   compiler->disk_cache = disk_cache_create(renderer, timestamp, driver_flags);\n#endif\n'))
ubah('src/freedreno/common/freedreno_rd_output.h', ('#include <zlib.h>\n', '#ifndef _WIN32\n#include <zlib.h>\n#else\ntypedef void *gzFile;\n#endif\n'))
s = asli('src/freedreno/common/freedreno_rd_output.c'); i = s.index('#include <assert.h>')
tulis(M / 'src/freedreno/common/freedreno_rd_output.c', s[:i] + """#ifdef _WIN32
/* Rekaman perintah GPU ke berkas .rd tidak dipakai di Windows. */
struct fd_rd_dump_env fd_rd_dump_env;
void fd_rd_dump_env_init(void) {}
void fd_rd_output_init(struct fd_rd_output *output, const char *output_name) {}
void fd_rd_output_fini(struct fd_rd_output *output) {}
bool fd_rd_output_begin(struct fd_rd_output *output, uint32_t submit_idx) { return false; }
void fd_rd_output_write_section(struct fd_rd_output *output, enum rd_sect_type type, const void *buffer, int size) {}
void fd_rd_output_end(struct fd_rd_output *output) {}
#else
""" + s[i:] + '#endif\n')
ubah('src/gallium/drivers/freedreno/freedreno_util.h', ('#include <sys/syscall.h>\n', '#ifndef _WIN32\n#include <sys/syscall.h>\n#else\n__declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);\n#define SYS_gettid 0\n#define syscall(n) GetCurrentThreadId()\n#endif\n'))
ubah('src/gallium/auxiliary/renderonly/renderonly.h', ('   handle->handle = scanout->handle;\n', '#ifdef _WIN32\n   handle->handle = (HANDLE)(uintptr_t)scanout->handle;\n#else\n   handle->handle = scanout->handle;\n#endif\n'))
ubah('src/gallium/drivers/freedreno/freedreno_resource.c', ('      close(handle.handle);\n', '#ifndef _WIN32\n      close(handle.handle);\n#endif\n'),
     ('         for (unsigned i = 1; i < num_ubos; i++) {\n            if (cb->cb[i].buffer == prsc) {\n', '         for (unsigned i = 0; i < num_ubos; i++) {      /* Direct3D: slot 0 pun bufer sungguhan yang bisa diganti isinya (Map DISCARD) */\n            if (cb->cb[i].buffer == prsc) {\n'))

# ---- layar: pegangan memori di Windows adalah penunjuk ke struct ysl_mem ----
ubah('src/gallium/drivers/freedreno/freedreno_screen.c',
     ('#include "ir3/ir3_nir.h"\n', '#include "ir3/ir3_nir.h"\n#ifdef _WIN32\n#include "util/driconf.h"\n#include "drm/ysl/ysl_kmd.h"\n#endif\n'),
     ('   whandle->stride = stride;\n\n   if (whandle->type == WINSYS_HANDLE_TYPE_SHARED) {\n      return fd_bo_get_name', '   whandle->stride = stride;\n\n#ifdef _WIN32\n   (void)screen;\n   whandle->handle = (HANDLE)ysl_bo_mem(bo);\n   return true;\n#else\n   if (whandle->type == WINSYS_HANDLE_TYPE_SHARED) {\n      return fd_bo_get_name'),
     ('      whandle->handle = fd;\n      return true;\n   } else {\n      return false;\n   }\n}\n', '      whandle->handle = fd;\n      return true;\n   } else {\n      return false;\n   }\n#endif\n}\n'),
     ('   struct fd_bo *bo;\n\n   if (whandle->type == WINSYS_HANDLE_TYPE_SHARED) {\n      bo = fd_bo_from_name', '   struct fd_bo *bo;\n\n#ifdef _WIN32\n   bo = ysl_bo_dari_mem(screen->dev, (const struct ysl_mem *)whandle->handle);\n#else\n   if (whandle->type == WINSYS_HANDLE_TYPE_SHARED) {\n      bo = fd_bo_from_name'),
     ('      DBG("Attempt to import unsupported handle type %d", whandle->type);\n      return NULL;\n   }\n', '      DBG("Attempt to import unsupported handle type %d", whandle->type);\n      return NULL;\n   }\n#endif\n'),
     ('      DBG("ref name 0x%08x failed", whandle->handle);\n', '      DBG("ref name %p failed", (void *)(uintptr_t)whandle->handle);\n'),
     ('struct pipe_screen *\nfd_screen_create(int fd,\n                 const struct pipe_screen_config *config,\n                 struct renderonly *ro)\n{\n   struct fd_device *dev = fd_device_new_dup(fd);\n   if (!dev)\n      return NULL;\n',
      """#ifdef _WIN32
static struct pipe_screen *
screen_create(struct fd_device *dev, const struct pipe_screen_config *config,
              struct renderonly *ro);

struct pipe_screen *
ysl_screen_buat(struct ysl_kmd *k)
{
   struct fd_device *dev = ysl_device_new(k);
   if (dev)
      dev = fd_device_siapkan(dev);
   if (!dev)
      return NULL;

   static const driOptionDescription pilihan[] = {
#include "driinfo_freedreno.h"
   };
   static driOptionCache info, isi;
   static simple_mtx_t kunci = SIMPLE_MTX_INITIALIZER;
   static bool siap;
   simple_mtx_lock(&kunci);
   if (!siap) {
      driParseOptionInfo(&info, pilihan, ARRAY_SIZE(pilihan));
      driParseConfigFiles(&isi, &info, 0, "msm", NULL, NULL, NULL, 0, NULL, 0);
      siap = true;
   }
   simple_mtx_unlock(&kunci);

   const struct pipe_screen_config config = {.options = &isi, .options_info = &info};
   return screen_create(dev, &config, NULL);
}

static struct pipe_screen *
screen_create(struct fd_device *dev, const struct pipe_screen_config *config,
              struct renderonly *ro)
{
#else
struct pipe_screen *
fd_screen_create(int fd,
                 const struct pipe_screen_config *config,
                 struct renderonly *ro)
{
   struct fd_device *dev = fd_device_new_dup(fd);
   if (!dev)
      return NULL;
#endif
"""),
     ('   driParseConfigFiles(config->options, config->options_info, 0, "msm",\n                       NULL, fd_dev_name(screen->dev_id), NULL, 0, NULL, 0);\n', '#ifndef _WIN32      /* sudah dibaca ysl_screen_buat */\n   driParseConfigFiles(config->options, config->options_info, 0, "msm",\n                       NULL, fd_dev_name(screen->dev_id), NULL, 0, NULL, 0);\n#endif\n'))
s = asli('src/gallium/winsys/freedreno/drm/freedreno_drm_winsys.c'); i = s.index('#include')
tulis(M / 'src/gallium/winsys/freedreno/drm/freedreno_drm_winsys.c', s[:i] + '#ifndef _WIN32      /* di Windows layarnya dibuat ysl_screen_buat */\n' + s[i:].rstrip('\n') + '\n#endif\n')
s = asli('src/gallium/drivers/freedreno/freedreno_screen.c')      # generasi lain tidak ikut dibangun di Windows
t = baca('src/gallium/drivers/freedreno/freedreno_screen.c')
for n in ('2', '3', '4', '6'): assert t.count('      fd%s_screen_init(pscreen);\n' % n) == 1; t = t.replace('      fd%s_screen_init(pscreen);\n' % n, '#ifndef _WIN32\n      fd%s_screen_init(pscreen);\n#endif\n' % n)
tulis(M / 'src/gallium/drivers/freedreno/freedreno_screen.c', t)

# ---- OpenGL untuk Windows (opengl32.dll) memakai freedreno ----
ubah('src/gallium/targets/wgl/wgl.c',
     ('#ifdef GALLIUM_LLVMPIPE\nstatic bool use_llvmpipe = false;\n#endif\n', '#ifdef GALLIUM_FREEDRENO\n#include "drm/ysl/ysl_kmd.h"\n#include "ysl_tampil.h"\nstatic bool use_freedreno = false;\n#endif\n#ifdef GALLIUM_LLVMPIPE\nstatic bool use_llvmpipe = false;\n#endif\n'),
     ('   struct pipe_screen* screen = NULL;\n\n#ifdef GALLIUM_LLVMPIPE\n', '   struct pipe_screen* screen = NULL;\n\n#ifdef GALLIUM_FREEDRENO\n   if (strcmp(driver, "freedreno") == 0) {\n      struct ysl_kmd *k = ysl_kmd_buka();\n      if (k)\n         screen = ysl_screen_buat(k);\n      if (screen) {\n         ysl_tampil_mulai(k);\n         use_freedreno = true;\n      }\n   }\n#endif\n#ifdef GALLIUM_LLVMPIPE\n'),
     ('      debug_get_option("GALLIUM_DRIVER", ""),\n', '      debug_get_option("GALLIUM_DRIVER", ""),\n#ifdef GALLIUM_FREEDRENO\n      sw_only ? "" : "freedreno",\n#endif\n'),
     ('#if defined(HAVE_SWRAST)\n   struct sw_winsys *winsys = NULL;\n', '#ifdef GALLIUM_FREEDRENO\n   if (use_freedreno) {\n      ysl_tampil(ctx, res, hDC);\n      return;\n   }\n#endif\n\n#if defined(HAVE_SWRAST)\n   struct sw_winsys *winsys = NULL;\n'))
ubah('src/gallium/targets/wgl/meson.build', ("    driver_d3d12, driver_zink, winsys_d3d12_wgl\n", "    driver_d3d12, driver_zink, driver_freedreno, winsys_d3d12_wgl\n"), ("  ['wgl.c'],\n", "  ['wgl.c'] + (with_gallium_freedreno ? ['../../../freedreno/drm/ysl/ysl_tampil.c'] : []),\n"), ("inc_gallium_winsys_sw, inc_gallium_drivers,\n", "inc_gallium_winsys_sw, inc_gallium_drivers, inc_freedreno, include_directories('../../../freedreno/drm/ysl'),\n"))
s = asli('src/freedreno/ir3/ir3_shader.c'); assert s.count('open_memstream(&stream_data, &stream_size)') == 2 and s.count('fclose(stream);') == 2
s = s.replace('#include "isa/isa.h"\n', '#include "isa/isa.h"\n#ifdef _WIN32\n#include "ysl_posix.h"\n#define open_memstream(p, n) tmpfile()\n#define TUTUP_ALIRAN() ysl_tutup_aliran(stream, &stream_data, &stream_size)\n#else\n#define TUTUP_ALIRAN() fclose(stream)\n#endif\n', 1).replace('fclose(stream);', 'TUTUP_ALIRAN();').replace('#define TUTUP_ALIRAN() TUTUP_ALIRAN();', '#define TUTUP_ALIRAN() fclose(stream)')
tulis(M / 'src/freedreno/ir3/ir3_shader.c', s)
ubah('src/util/os_mman.h', ('#if DETECT_OS_POSIX\n#  include <sys/mman.h>\n', '#if DETECT_OS_POSIX || defined(_WIN32)      /* Windows: include/ysl_cocok/sys/mman.h */\n#  include <sys/mman.h>\n'),
     ('   static_assert(LARGE_OFF_T % 2147483629 == 721 &&\n                 LARGE_OFF_T % 2147483647 == 1, "");\n', '#ifndef _WIN32\n   static_assert(LARGE_OFF_T % 2147483629 == 721 &&\n                 LARGE_OFF_T % 2147483647 == 1, "");\n#endif\n'))
ubah('src/freedreno/perfcntrs/meson.build', ("  'freedreno_dt.c',\n  'freedreno_dt.h',\n", ""))
ubah('src/gallium/drivers/freedreno/ir3/ir3_gallium.c', ('   unsigned num_threads = sysconf(_SC_NPROCESSORS_ONLN) / 2;\n', '#ifdef _WIN32\n   unsigned num_threads = util_get_cpu_caps()->nr_cpus / 2;\n#else\n   unsigned num_threads = sysconf(_SC_NPROCESSORS_ONLN) / 2;\n#endif\n'), ('#include "util/u_memory.h"\n', '#include "util/u_cpu_detect.h"\n#include "util/u_memory.h"\n'))
t = baca('src/gallium/drivers/freedreno/meson.build'); a = "  compile_args : '-DGALLIUM_FREEDRENO',\n"; assert t.count(a) == 1
tulis(M / 'src/gallium/drivers/freedreno/meson.build', t.replace(a, a + "  link_args : with_platform_windows ? ['-lwinpthread', '-lgdi32'] : [],\n"))

# ---- tingkat tekstur: program Direct3D biasa memberi MaxLOD = FLT_MAX. Kali 256 lalu dijadikan uint32 hasilnya tidak ditentukan C: ARM mentok di atas (benar), x86 menjadi 0 (tekstur mengecil mati di program PC) ----
ubah('src/gallium/drivers/freedreno/a5xx/fd5_texture.c',
     ('   so->texsamp0 |= A5XX_TEX_SAMP_0_LOD_BIAS(cso->lod_bias);\n', '   const float ysl_min = CLAMP(cso->min_lod, 0.0f, 15.99f), ysl_max = CLAMP(cso->max_lod, 0.0f, 15.99f);\n   so->texsamp0 |= A5XX_TEX_SAMP_0_LOD_BIAS(CLAMP(cso->lod_bias, -15.99f, 15.99f));\n'),
     ('A5XX_TEX_SAMP_1_MIN_LOD(cso->min_lod) |', 'A5XX_TEX_SAMP_1_MIN_LOD(ysl_min) |'), ('A5XX_TEX_SAMP_1_MAX_LOD(cso->max_lod);', 'A5XX_TEX_SAMP_1_MAX_LOD(ysl_max);'),
     ('A5XX_TEX_SAMP_1_MIN_LOD(MIN2(cso->min_lod, 0.125f))', 'A5XX_TEX_SAMP_1_MIN_LOD(MIN2(ysl_min, 0.125f))'), ('A5XX_TEX_SAMP_1_MAX_LOD(MIN2(cso->max_lod, 0.125f))', 'A5XX_TEX_SAMP_1_MAX_LOD(MIN2(ysl_max, 0.125f))'))

# ---- gambar mana yang benar-benar ditulis tiap kiriman (bendera WriteOperation WDDM) ----
ubah('src/freedreno/drm/freedreno_ringbuffer_sp.h', ('struct fd_submit_sp {\n   struct fd_submit base;\n', '#define YSL_TULIS 32\nstruct fd_submit_sp {\n   struct fd_submit base;\n\n   unsigned ysl_n;      /* gambar yang dikenal Windows dan ditulisi, lihat ysl_drm.c */\n   struct fd_bo *ysl_tulis[YSL_TULIS];\n'))
ubah('src/gallium/drivers/freedreno/freedreno_batch.c',
     ('void\nfd_batch_resource_write(struct fd_batch *batch, struct fd_resource *rsc)\n{\n', 'void ysl_tandai_tulis(struct fd_submit *submit, struct fd_bo *bo);\n\nvoid\nfd_batch_resource_write(struct fd_batch *batch, struct fd_resource *rsc)\n{\n'),
     ('   DBG("%p: write %p", batch, rsc);\n', '   DBG("%p: write %p", batch, rsc);\n   ysl_tandai_tulis(batch->submit, rsc->bo);\n'))

# ---- Direct3D 10: memori, antrean, dan layar lewat runtime Windows ----
D = 'src/gallium/frontends/d3d10umd/'
ubah('src/gallium/meson.build', ("  subdir('targets/d3d10umd')\n", "  subdir('targets/ysl_d3d')\n"))
ubah(D + 'meson.build', ("    'D3DKMT.cpp',\n", "    'ysl_d3d.cpp',\n"), ("inc_include, inc_src, inc_gallium, inc_gallium_aux, inc_winddk,\n", "inc_include, inc_src, inc_gallium, inc_gallium_aux, inc_winddk, include_directories('../../../freedreno/drm/ysl'),\n"))
ubah(D + 'DriverIncludes.h', ('#ifdef _MSC_VER\n#include <d3d10_1.h>\n#endif\n', '#include <d3d10_1.h>\n'))
ubah(D + 'State.h', ('#define SUPPORT_MSAA 0\n', '#define SUPPORT_MSAA 1\n'), ('#define SUPPORT_D3D10_1 0\n', '#define SUPPORT_D3D10_1 1\n'),
     ('#include "DriverIncludes.h"\n', '#include "DriverIncludes.h"\n#include "ysl_d3d.h"\n'),
     ('struct Adapter\n{\n   struct pipe_screen *screen;\n};\n', 'struct Adapter\n{\n   struct ysl_adapter ysl;\n};\n'),
     ('struct Device\n{\n   struct pipe_context *pipe;\n', 'struct Device\n{\n   struct pipe_screen *screen;      /* satu untuk tiap perangkat: memorinya milik perangkat itu */\n   bool hilang, perlu_pasang;\n   struct ysl_halaman halaman;      /* driver WDDM 2.0: lihat ysl_wddm.h */\n   struct ysl_antre antre;          /* hanya mode CPU */\n   struct pipe_resource *nol;       /* 256 byte nol */\n   void *baku_blend, *baku_dsa, *baku_rast, *baku_sampler, *dsa, *dsa_mati;\n   struct pipe_context *pipe;\n'),
     ('   struct pipe_transfer **transfers;\n', '   struct pipe_transfer **transfers;\n   struct ysl_permukaan *permukaan;      /* memori yang dikenal Windows (layar, jendela, bersama) */\n'),
     ('      pDevice->UMCallbacks.pfnSetErrorCb(pDevice->hRTCoreLayer, hr);\n', '      if (hr != DXGI_DDI_ERR_WASSTILLDRAWING)\n         RINCI("kesalahan %08lx dilaporkan\\n", hr);\n      pDevice->UMCallbacks.pfnSetErrorCb(pDevice->hRTCoreLayer, hr);\n'),
     ('   struct pipe_query *handle;\n   INT SeqNo;\n', '   struct pipe_query *handle;\n   struct pipe_fence_handle *pagar;      /* D3D10DDI_QUERY_EVENT */\n   INT SeqNo;\n'))
ubah(D + 'Debug.cpp', ('   __asm("int3");\n', '   __builtin_trap();\n'), ('    OutputDebugStringA(buf);\n', '    OutputDebugStringA(buf);\n    static int layar = -1; if (layar < 0) layar = getenv("YSL_RINCI") != NULL; if (layar) { fputs(buf, stderr); fflush(stderr); }\n    if (berkas) { fprintf(berkas, "%llu %lu %s", GetTickCount64(), GetCurrentThreadId(), buf); fflush(berkas); }\n'),
     ('void\nDebugPrintf(const char *format, ...)\n', '/* Catatan rinci hanya kalau foldernya ada: satu berkas tiap program. */\nint ysl_rinci;\nstatic FILE *berkas;\nvoid\nysl_catat_mulai(void)\n{\n   static LONG sekali;\n   if (InterlockedExchange(&sekali, 1) || GetFileAttributesA("C:\\\\ysl\\\\gpu\\\\rinci") == INVALID_FILE_ATTRIBUTES) return;\n   char exe[MAX_PATH] = "", nama[2 * MAX_PATH];\n   GetModuleFileNameA(NULL, exe, sizeof exe);\n   const char *n = strrchr(exe, \'\\\\\');\n   snprintf(nama, sizeof nama, "C:\\\\ysl\\\\gpu\\\\rinci\\\\%s-%lu.txt", n ? n + 1 : exe, GetCurrentProcessId());\n   berkas = fopen(nama, "a");\n   snprintf(nama, sizeof nama, "MESA_LOG_FILE=C:\\\\ysl\\\\gpu\\\\rinci\\\\mesa-%s-%lu.txt", n ? n + 1 : exe, GetCurrentProcessId());\n   _putenv(nama);\n   ysl_rinci = !berkas ? 0 : GetFileAttributesA("C:\\\\ysl\\\\gpu\\\\rinci\\\\semua") != INVALID_FILE_ATTRIBUTES ? 2 : 1;\n}\n\nvoid\nDebugPrintf(const char *format, ...)\n'),
     ('#include <stdio.h>\n', '#include <stdio.h>\n#include <string.h>\n'))
ubah(D + 'Debug.h', ('#if 0 && !defined(NDEBUG)\n#define LOG_ENTRYPOINT() DebugPrintf("%s\\n", __func__)\n', 'extern int ysl_rinci;      /* 1 = gambar dan kesalahan, 2 = semua panggilan */\nvoid ysl_catat_mulai(void);\n#define RINCI(...) do { if (ysl_rinci) DebugPrintf(__VA_ARGS__); } while (0)\n#if 1\n#define LOG_ENTRYPOINT() do { if (ysl_rinci > 1) DebugPrintf("%s\\n", __func__); } while (0)\n'))
ubah(D + 'Adapter.cpp',
     ('   pAdaptor->screen = d3d10_create_screen();\n   if (!pAdaptor->screen) {\n      free(pAdaptor);\n      --numAdapters;\n      return E_OUTOFMEMORY;\n   }\n', '   if (FAILED(ysl_d3d_kartu(pAdaptor, pOpenData))) {\n      free(pAdaptor);\n      --numAdapters;\n      return E_FAIL;\n   }\n'),
     ('EXTERN_C struct pipe_screen *\nd3d10_create_screen(void);\n', ''),
     ('   struct pipe_screen *screen = pAdapter->screen;\n   screen->destroy(screen);\n', ''))
ubah(D + 'Device.cpp',
     ('   if (screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, 0, 0,\n                                   PIPE_BIND_RENDER_TARGET)) {\n', '   if (!util_format_is_depth_or_stencil(format) &&      /* freedreno juga menyebut format kedalaman bisa jadi sasaran warna */\n       screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, 0, 0,\n                                   PIPE_BIND_RENDER_TARGET)) {\n'),
     ('      if (screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, 4, 4,\n                                      PIPE_BIND_RENDER_TARGET)) {\n         *pFormatCaps |= D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET;\n',
      '      if (!ysl_ms_asli || screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, 4, 4,\n                                      PIPE_BIND_RENDER_TARGET)) {\n         *pFormatCaps |= D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET;\n'),
     ('      if (screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, 4, 4,\n                                      PIPE_BIND_RENDER_TARGET)) {\n         *pFormatCaps |= D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_LOAD;\n',
      '      if (!ysl_ms_asli || screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, 4, 4,\n                                      PIPE_BIND_SAMPLER_VIEW)) {\n         *pFormatCaps |= D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_LOAD;\n'),
     ('         *pFormatCaps |= D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_LOAD;\n      }\n#endif\n   }\n}\n', '         *pFormatCaps |= D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_LOAD;\n      }\n#endif\n   }\n\n   /* runtime menolak perangkat kalau format kedalaman mengaku bisa banyak sampel tanpa tanda ini */\n   if (ysl_dxgi_kedalaman(Format) && screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, ysl_ms_asli ? 4 : 0, ysl_ms_asli ? 4 : 0, PIPE_BIND_DEPTH_STENCIL))\n      *pFormatCaps |= D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET;\n}\n'),
     ('   /* XXX: Disable MSAA */\n   *pNumQualityLevels = 0;\n', """   struct pipe_screen *screen = CastPipeContext(hDevice)->screen;
   enum pipe_format format = FormatTranslate(Format, false);
   const unsigned n = SampleCount > 1 && ysl_ms_asli ? SampleCount : 0;

   *pNumQualityLevels = 0;
   if (format == PIPE_FORMAT_NONE || (SampleCount != 1 && SampleCount != 2 && SampleCount != 4))
      return;
   if (SampleCount > 1) {      /* kedua jawaban harus sejalan, kalau tidak runtime menolak perangkatnya */
      UINT sanggup = 0;
      CheckFormatSupport(hDevice, Format, &sanggup);
      if (!(sanggup & D3D10_DDI_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET))
         return;
   }
   if (util_format_is_depth_or_stencil(format) ? ysl_dxgi_kedalaman(Format) && screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, n, n, PIPE_BIND_DEPTH_STENCIL)
                                               : screen->is_format_supported(screen, format, PIPE_TEXTURE_2D, n, n, PIPE_BIND_RENDER_TARGET))
      *pNumQualityLevels = 1;
"""),
     ('   static struct pipe_sampler_view * sampler_views[PIPE_MAX_SHADER_SAMPLER_VIEWS];\n   memset(sampler_views, 0, sizeof sampler_views);\n   pipe->set_sampler_views(pipe, PIPE_SHADER_FRAGMENT, 0,\n                           PIPE_MAX_SHADER_SAMPLER_VIEWS, 0, false, sampler_views);\n   pipe->set_sampler_views(pipe, PIPE_SHADER_VERTEX, 0,\n                           PIPE_MAX_SHADER_SAMPLER_VIEWS, 0, false, sampler_views);\n   pipe->set_sampler_views(pipe, PIPE_SHADER_GEOMETRY, 0,\n                           PIPE_MAX_SHADER_SAMPLER_VIEWS, 0, false, sampler_views);\n', '   static struct pipe_sampler_view * sampler_views[PIPE_MAX_SHADER_SAMPLER_VIEWS];\n   memset(sampler_views, 0, sizeof sampler_views);\n   static const enum pipe_shader_type tahap[] = {PIPE_SHADER_FRAGMENT, PIPE_SHADER_VERTEX, PIPE_SHADER_GEOMETRY};\n   for (unsigned t = 0; t < 3; t++)\n      pipe->set_sampler_views(pipe, tahap[t], 0, ysl_d3d_batas(pDevice, tahap[t], PIPE_SHADER_CAP_MAX_SAMPLER_VIEWS, PIPE_MAX_SHADER_SAMPLER_VIEWS), 0, false, sampler_views);\n'),
     ('   pDevice->empty_vs = CreateEmptyShader(pDevice, PIPE_SHADER_VERTEX);\n', '   ysl_umd_uji_shader(pipe);\n   ysl_d3d_baku(pDevice);\n   pDevice->empty_vs = CreateEmptyShader(pDevice, PIPE_SHADER_VERTEX);\n'),
     ('   struct pipe_screen *screen = pAdapter->screen;\n', '   pDevice->hDevice = (HANDLE)pCreateData->hRTDevice.handle;\n   pDevice->KTCallbacks = *pCreateData->pKTCallbacks;\n   HRESULT hr = ysl_d3d_mulai(pDevice, pAdapter);\n   if (FAILED(hr)) {\n      ysl_d3d_selesai(pDevice);\n      return hr;\n   }\n   struct pipe_screen *screen = pDevice->screen;\n'),
     ('   pCreateData->DXGIBaseDDI.pDXGIDDIBaseFunctions->pfnBlt =\n      _Blt;\n', '   pCreateData->DXGIBaseDDI.pDXGIDDIBaseFunctions->pfnBlt =\n      _Blt;\n   if (IS_DXGI1_1_BASE_FUNCTIONS(pCreateData->Interface, pCreateData->Version))\n      pCreateData->DXGIBaseDDI.pDXGIDDIBaseFunctions2->pfnResolveSharedResource = _ResolveSharedResource;\n'),
     ('   if (0) {\n      return S_OK;\n   } else {\n', '   if (1) {      /* gambar bersama didukung, jadi DWM boleh memakainya langsung */\n      return S_OK;\n   } else {\n'),
     ('   pipe->destroy(pipe);\n}\n', '   pipe_resource_reference(&pDevice->nol, NULL);\n   ysl_d3d_baku_buang(pDevice);\n   pipe->destroy(pipe);\n   ysl_d3d_selesai(pDevice);\n}\n'),
     ('   struct pipe_context *pipe = CastPipeContext(hDevice);\n\n   pipe->flush(pipe, NULL, 0);\n}\n', '   ysl_d3d_dorong(CastDevice(hDevice));\n}\n'))
ubah(D + 'Resource.cpp',
     ('   templat.nr_samples = pCreateResource->SampleDesc.Count;\n   templat.nr_storage_samples = pCreateResource->SampleDesc.Count;\n', '   templat.nr_samples = ysl_ms_asli ? pCreateResource->SampleDesc.Count : 1;\n   templat.nr_storage_samples = templat.nr_samples;\n'),
     ("""                           DXGI_FORMAT ResolveFormat)       // IN
{
   LOG_UNSUPPORTED_ENTRYPOINT();
}
""", """                           DXGI_FORMAT ResolveFormat)       // IN
{
   LOG_ENTRYPOINT();

   struct pipe_context *pipe = CastPipeContext(hDevice);
   Resource *a = CastResource(hSrcResource), *b = CastResource(hDstResource);
   struct pipe_blit_info i;
   memset(&i, 0, sizeof i);
   i.src.resource = a->resource;
   i.src.level = SrcSubResource % a->MipLevels;
   i.src.box.z = SrcSubResource / a->MipLevels;
   i.src.box.width = u_minify(a->resource->width0, i.src.level);
   i.src.box.height = u_minify(a->resource->height0, i.src.level);
   i.src.box.depth = 1;
   i.dst.resource = b->resource;
   i.dst.level = DstSubResource % b->MipLevels;
   i.dst.box = i.src.box;
   i.dst.box.z = DstSubResource / b->MipLevels;
   i.src.format = i.dst.format = FormatTranslate(ResolveFormat, false);
   if (i.src.format == PIPE_FORMAT_NONE)
      i.src.format = i.dst.format = a->resource->format;
   i.mask = PIPE_MASK_RGBA;
   i.filter = PIPE_TEX_FILTER_NEAREST;
   pipe->blit(pipe, &i);
}
"""),
     ('   pResource->resource = screen->resource_create(screen, &templat);\n   if (!pResource) {\n', '   pResource->resource = ysl_d3d_perlu(CastDevice(hDevice), pCreateResource)\n      ? ysl_d3d_buat(CastDevice(hDevice), pCreateResource, &templat, hRTResource.handle, &pResource->permukaan)\n      : screen->resource_create(screen, &templat);\n   if (!pResource->resource) {\n'),
     ('   templat.bind       = translate_resource_flags(pCreateResource->BindFlags);\n', '   templat.bind       = translate_resource_flags(pCreateResource->BindFlags) & ~PIPE_BIND_DISPLAY_TARGET;\n'),
     ('   pResource->Format = pCreateResource->Format;\n', '   RINCI("gambar jenis %d %ux%ux%u format %s pakai %d ikat %x peta %x lain %x tingkat %u susun %u contoh %u%s\\n", pCreateResource->ResourceDimension, pCreateResource->pMipInfoList[0].TexelWidth, pCreateResource->pMipInfoList[0].TexelHeight, pCreateResource->pMipInfoList[0].TexelDepth, FormatToName(pCreateResource->Format), pCreateResource->Usage, pCreateResource->BindFlags, pCreateResource->MapFlags, pCreateResource->MiscFlags, pCreateResource->MipLevels, pCreateResource->ArraySize, pCreateResource->SampleDesc.Count, pCreateResource->pPrimaryDesc ? " LAYAR" : "");\n   pResource->Format = pCreateResource->Format;\n'),
     ('         debug_printf("%s: unsupported format %s\\n",\n                     __func__, util_format_name(templat.format));\n', '         DebugPrintf("%s: format %s ditolak\\n", __func__, util_format_name(templat.format));\n'),
     ('   LOG_UNSUPPORTED_ENTRYPOINT();\n   SetError(hDevice, E_OUTOFMEMORY);\n}\n', '   SetError(hDevice, ysl_d3d_buka(CastDevice(hDevice), pOpenResource, CastResource(hResource), hRTResource.handle));\n}\n'),
     ('   free(pResource->transfers);\n\n   pipe_resource_reference(&pResource->resource, NULL);\n}\n', '   free(pResource->transfers);\n\n   ysl_d3d_buang(CastDevice(hDevice), pResource);\n   pipe_resource_reference(&pResource->resource, NULL);\n}\n'))
ubah(D + 'Shader.cpp',
     ('      desc.u.tex.last_layer = 6*pCreateSRView->TexCube.NumCubes - 1 +\n                              pCreateSRView->TexCube.First2DArrayFace;\n', '      desc.u.tex.last_layer = 6*pCreateSRView->TexCube.NumCubes - 1 +\n                              pCreateSRView->TexCube.First2DArrayFace;\n      desc.target = pCreateSRView->TexCube.NumCubes > 1 ? PIPE_TEXTURE_CUBE_ARRAY : PIPE_TEXTURE_CUBE;\n'),
     ('   pSRView->handle = pipe->create_sampler_view(pipe, resource, &desc);\n}\n\n\n/*\n * ----------------------------------------------------------------------\n *\n * DestroyShaderResourceView --\n', '   if (pCreateSRView->ResourceDimension == D3D10DDIRESOURCE_TEXTURE2D && (desc.target == PIPE_TEXTURE_CUBE || desc.target == PIPE_TEXTURE_CUBE_ARRAY))\n      desc.target = PIPE_TEXTURE_2D_ARRAY;\n   pSRView->handle = pipe->create_sampler_view(pipe, resource, &desc);\n}\n\n\n/*\n * ----------------------------------------------------------------------\n *\n * DestroyShaderResourceView --\n'),
     ('   state.border_color.f[3] = pSamplerDesc->BorderColor[3];\n', '   state.border_color.f[3] = pSamplerDesc->BorderColor[3];\n   state.border_color_format = PIPE_FORMAT_R32G32B32A32_FLOAT;      /* tanpa ini hanya merahnya yang sampai ke GPU */\n'),      # GPU ini punya 16 tekstur dan 16 sampler tiap tahap, bukan 128
     ('      samplers[Offset + i] = CastPipeSamplerState(phSamplers[i]);\n', '      samplers[Offset + i] = CastPipeSamplerState(phSamplers[i]);\n      if (!samplers[Offset + i])\n         samplers[Offset + i] = pDevice->baku_sampler;\n'),
     ('   pipe->bind_sampler_states(pipe, shader_type, 0, PIPE_MAX_SAMPLERS, samplers);\n', '   pipe->bind_sampler_states(pipe, shader_type, 0, ysl_d3d_batas(pDevice, shader_type, PIPE_SHADER_CAP_MAX_TEXTURE_SAMPLERS, PIPE_MAX_SAMPLERS), samplers);\n'),
     ('   pipe->set_sampler_views(pipe, shader_type, 0, PIPE_MAX_SHADER_SAMPLER_VIEWS,\n                           0, false, sampler_views);\n', '   pipe->set_sampler_views(pipe, shader_type, 0, ysl_d3d_batas(pDevice, shader_type, PIPE_SHADER_CAP_MAX_SAMPLER_VIEWS, PIPE_MAX_SHADER_SAMPLER_VIEWS),\n                           0, false, sampler_views);\n'))
ubah(D + 'Rasterizer.cpp', ('   state.multisample = /* pRasterizerDesc->MultisampleEnable */ 0;\n', '   state.multisample = 1;      /* segitiga di gambar MSAA selalu per sampel; pilihannya hanya mengubah cara garis digambar */\n'), ('   pipe->bind_rasterizer_state(pipe, state);\n', '   pipe->bind_rasterizer_state(pipe, state ? state : CastDevice(hDevice)->baku_rast);\n'))
ubah(D + 'OutputMerger.cpp', ('   pipe->bind_blend_state(pipe, state);\n', '   pipe->bind_blend_state(pipe, state ? state : CastDevice(hDevice)->baku_blend);\n'), ('   pipe->bind_depth_stencil_alpha_state(pipe, state);\n', '   CastDevice(hDevice)->dsa = state;\n   ysl_d3d_dsa(CastDevice(hDevice));\n'), ('   pipe->set_framebuffer_state(pipe, &pDevice->fb);\n', '   pipe->set_framebuffer_state(pipe, &pDevice->fb);\n   ysl_d3d_dsa(pDevice);\n'))
ubah(D + 'Draw.cpp', ('      cso_set_vertex_buffers(pDevice->cso, PIPE_MAX_ATTRIBS, false, pDevice->vertex_buffers);\n', '      ysl_d3d_pasang_vb(pDevice);\n'))
ubah(D + 'Query.cpp',
     ('   if (pQuery->pipe_type < PIPE_QUERY_TYPES) {\n', '   if (pQuery->pipe_type < PIPE_QUERY_TYPES && pQuery->Type != D3D10DDI_QUERY_EVENT && pQuery->Type != D3D10DDI_QUERY_TIMESTAMPDISJOINT) {      /* EVENT memakai pagar, TIMESTAMPDISJOINT tetap */\n'),
     ('   if (pQuery->handle) {\n      pipe->destroy_query(pipe, pQuery->handle);\n   }\n', '   if (pQuery->handle) {\n      pipe->destroy_query(pipe, pQuery->handle);\n   }\n   pipe->screen->fence_reference(pipe->screen, &pQuery->pagar, NULL);\n'),
     ('   if (state) {\n      pipe->end_query(pipe, state);\n   }\n', '   if (state) {\n      pipe->end_query(pipe, state);\n   }\n   if (pQuery->Type == D3D10DDI_QUERY_EVENT) {\n      pipe->screen->fence_reference(pipe->screen, &pQuery->pagar, NULL);\n      pipe->flush(pipe, &pQuery->pagar, 0);\n   }\n'),
     ('   } else {\n      LOG_UNSUPPORTED(true);\n      ret = true;\n   }\n', '   } else if (pQuery->Type == D3D10DDI_QUERY_EVENT) {\n      ret = !pQuery->pagar || pipe->screen->fence_finish(pipe->screen, pipe, pQuery->pagar, 0);\n      result.b = ret;\n   } else {\n      if (pQuery->Type == D3D10DDI_QUERY_TIMESTAMPDISJOINT)\n         result.timestamp_disjoint.frequency = 1000000000;\n      ret = true;\n   }\n'))
# format 32 bit tanpa jenis: yang UNORM tidak ada di A5xx, jadi perangkat 10_1 ditolak dan gambarnya tidak bisa dibuat
ubah(D + 'Format.cpp', *[('      return PIPE_FORMAT_%s_UNORM;\n' % f, '      return PIPE_FORMAT_%s_FLOAT;\n' % f) for f in ('R32G32B32A32', 'R32G32B32', 'R32G32')])
ubah(D + 'DxgiFns.h', ('HRESULT APIENTRY _Blt( DXGI_DDI_ARG_BLT * );\n', 'HRESULT APIENTRY _Blt( DXGI_DDI_ARG_BLT * );\nHRESULT APIENTRY _ResolveSharedResource( DXGI_DDI_ARG_RESOLVESHAREDRESOURCE * );\n'))
s = asli(D + 'DxgiFns.cpp')
def badan(s, awal, baru):      # mengganti isi satu fungsi
    i = s.index(awal); j = s.index('\n{\n', i); k = s.index('\n}\n', j); return s[:j] + '\n{\n' + baru + s[k + 1:]
s = badan(s, '_Present(DXGI_DDI_ARG_PRESENT *pPresentData)', """   Device *d = CastDevice(pPresentData->hDevice);
   Resource *asal = CastResource(pPresentData->hSurfaceToPresent), *tujuan = CastResource(pPresentData->hDstResource);
   if (!asal || !asal->permukaan || (tujuan && !tujuan->permukaan)) {
      DebugPrintf("[yslumd] tampil: gambarnya bukan memori Windows\\n");
      return E_INVALIDARG;
   }
   /* softpipe memetakan gambar selama masih menjadi sasaran, jadi dilepas dulu sebelum kernel membacanya */
   struct pipe_framebuffer_state kosong;
   memset(&kosong, 0, sizeof kosong);
   d->pipe->set_framebuffer_state(d->pipe, &kosong);
   ysl_d3d_dorong(d);

   DXGIDDICB_PRESENT p;
   memset(&p, 0, sizeof p);
   p.hSrcAllocation = asal->permukaan->m.kmt;
   p.hDstAllocation = tujuan ? tujuan->permukaan->m.kmt : 0;
   p.pDXGIContext = pPresentData->pDXGIContext;
   p.hContext = d->hContext;
   ysl_halaman_tunggu(&d->halaman); HRESULT hr = d->pDXGIBaseCallbacks->pfnPresentCb(d->hDevice, &p);
   if (FAILED(hr))
      DebugPrintf("[yslumd] tampil: %08lx\\n", hr);
   d->pipe->set_framebuffer_state(d->pipe, &d->fb);
   return hr;
""")
s = badan(s, '_SetDisplayMode( DXGI_DDI_ARG_SETDISPLAYMODE *SetDisplayMode )', """   Device *d = CastDevice(SetDisplayMode->hDevice);
   Resource *r = CastResource(SetDisplayMode->hResource);
   if (!r || !r->permukaan)
      return E_INVALIDARG;
   ysl_d3d_dorong(d);
   D3DDDICB_SETDISPLAYMODE m;
   memset(&m, 0, sizeof m);
   m.hPrimaryAllocation = r->permukaan->m.kmt;
   return d->KTCallbacks.pfnSetDisplayModeCb(d->hDevice, &m);
""")
s = badan(s, '_RotateResourceIdentities( DXGI_DDI_ARG_ROTATE_RESOURCE_IDENTITIES *RotateResourceIdentities )', """   /* isi (memori) bergeser satu tempat: gambar 0 mendapat memori gambar 1, dan seterusnya. Tampilan yang sudah dibuat tetap berlaku. */
   Device *d = CastDevice(RotateResourceIdentities->hDevice);
   UINT n = RotateResourceIdentities->Resources;
   struct pipe_resource *r[16];
   if (n <= 1)
      return S_OK;
   if (n > 16)
      return E_INVALIDARG;
   struct pipe_framebuffer_state kosong;
   memset(&kosong, 0, sizeof kosong);
   d->pipe->set_framebuffer_state(d->pipe, &kosong);
   ysl_d3d_dorong(d);
   for (UINT i = 0; i < n; i++)
      r[i] = CastPipeResource(RotateResourceIdentities->pResources[i]);
   ysl_umd_tukar(d->pipe, r, n);
   struct ysl_permukaan *p0 = CastResource(RotateResourceIdentities->pResources[0])->permukaan;
   HANDLE h0 = p0 ? p0->hRT : NULL;
   for (UINT i = 0; i < n; i++) {
      Resource *a = CastResource(RotateResourceIdentities->pResources[i]);
      HANDLE h = a->permukaan ? a->permukaan->hRT : NULL;
      a->permukaan = i + 1 < n ? CastResource(RotateResourceIdentities->pResources[i + 1])->permukaan : p0;
      (void)h;
   }
   /* pegangan runtime tetap milik gambarnya, bukan milik memorinya */
   if (p0) {
      HANDLE akhir = CastResource(RotateResourceIdentities->pResources[n - 1])->permukaan->hRT;
      (void)akhir;
      HANDLE simpan[16];
      for (UINT i = 0; i < n; i++)
         simpan[i] = CastResource(RotateResourceIdentities->pResources[i])->permukaan->hRT;
      for (UINT i = 0; i < n; i++)
         CastResource(RotateResourceIdentities->pResources[i])->permukaan->hRT = i ? simpan[i - 1] : h0;
   }
   d->pipe->set_framebuffer_state(d->pipe, &d->fb);
   return S_OK;
""")
s = badan(s, '_Blt(DXGI_DDI_ARG_BLT *Blt)', """   Device *d = CastDevice(Blt->hDevice);
   Resource *a = CastResource(Blt->hSrcResource), *b = CastResource(Blt->hDstResource);
   if (!a || !b)
      return E_INVALIDARG;
   struct pipe_blit_info i;
   memset(&i, 0, sizeof i);
   i.src.resource = a->resource;
   i.src.level = Blt->SrcSubresource % a->MipLevels;
   i.src.box.z = Blt->SrcSubresource / a->MipLevels;
   i.src.box.width = u_minify(a->resource->width0, i.src.level);
   i.src.box.height = u_minify(a->resource->height0, i.src.level);
   i.src.box.depth = 1;
   i.src.format = a->resource->format;
   i.dst.resource = b->resource;
   i.dst.level = Blt->DstSubresource % b->MipLevels;
   i.dst.box.z = Blt->DstSubresource / b->MipLevels;
   i.dst.box.x = Blt->DstLeft;
   i.dst.box.y = Blt->DstTop;
   i.dst.box.width = Blt->DstRight - Blt->DstLeft;
   i.dst.box.height = Blt->DstBottom - Blt->DstTop;
   i.dst.box.depth = 1;
   i.dst.format = b->resource->format;
   i.mask = PIPE_MASK_RGBA;
   i.filter = i.src.box.width == i.dst.box.width && i.src.box.height == i.dst.box.height ? PIPE_TEX_FILTER_NEAREST : PIPE_TEX_FILTER_LINEAR;
   LOG_UNSUPPORTED(Blt->Rotate > DXGI_DDI_MODE_ROTATION_IDENTITY);
   d->pipe->blit(d->pipe, &i);
   if (Blt->Flags.Present || b->permukaan)
      ysl_d3d_dorong(d);
   return S_OK;
""")
s += """

/* Sebelum program lain memakai gambar bersama: semua gambar yang tertunda masuk ke kernel. Urutannya dijaga antrean GPU. */
HRESULT APIENTRY
_ResolveSharedResource(DXGI_DDI_ARG_RESOLVESHAREDRESOURCE *Resolve)
{
   ysl_d3d_dorong(CastDevice(Resolve->hDevice));
   return S_OK;
}
"""
tulis(M / (D + 'DxgiFns.cpp'), s.replace('#include "util/format/u_format.h"\n', '#include "util/format/u_format.h"\n#include "util/u_inlines.h"\n#include "util/u_math.h"\n', 1))
t = baca('src/gallium/drivers/freedreno/freedreno_resource.c')
if 'ysl_resource_tukar' not in t:
    tulis(M / 'src/gallium/drivers/freedreno/freedreno_resource.c', t.rstrip('\n') + """

#ifdef _WIN32
/* Swap chain Direct3D: isi r[0] <- r[1] <- ... <- r[0]. Pemanggil sudah mendorong semua gambar yang tertunda. */
void ysl_resource_tukar(struct pipe_context *pctx, struct pipe_resource **r, unsigned n);
void
ysl_resource_tukar(struct pipe_context *pctx, struct pipe_resource **r, unsigned n)
   in_dt
{
   struct fd_resource *a = fd_resource(r[0]);
   struct fd_bo *bo = a->bo;
   struct fdl_layout layout = a->layout;
   bool valid = a->valid;

   for (unsigned i = 0; i < n; i++)
      fd_bc_invalidate_resource(fd_resource(r[i]), false);
   for (unsigned i = 0; i < n; i++) {
      struct fd_resource *x = fd_resource(r[i]), *y = i + 1 < n ? fd_resource(r[i + 1]) : NULL;
      x->layout = y ? y->layout : layout;
      x->valid = y ? y->valid : valid;
      fd_resource_set_bo(x, y ? y->bo : bo);
   }
   for (unsigned i = 0; i < n; i++)
      rebind_resource(fd_resource(r[i]));
}
#endif
""")

# ---- dua warna asal (huruf ClearType memerlukannya). Letak bitnya di A5xx tidak terdokumentasi; dicari di Adreno 506 asli 1 Jan 2027: bekerja hanya kalau RB_BLEND_CNTL bit 9 DAN RB_FS_OUTPUT_CNTL bit 4 menyala (YSL_DUA=5, baku). 0 = tidak ditawarkan ----
F5 = 'src/gallium/drivers/freedreno/a5xx/'
ubah(F5 + 'fd5_blend.h', ('   uint32_t sp_blend_cntl;\n   bool lrz_write;\n};\n', '   uint32_t sp_blend_cntl;\n   bool lrz_write;\n   bool dua;      /* warna asal kedua dipakai */\n};\n\n/* 1: RB_BLEND_CNTL bit 9, 2: SP_BLEND_CNTL bit 9, 4: RB_FS_OUTPUT_CNTL bit 4, 8: SP_FS_OUTPUT_CNTL bit 4 */\nunsigned fd5_dua(void);\n'))
ubah(F5 + 'fd5_blend.c', ('#include "util/u_blend.h"\n', '#include "util/u_blend.h"\n#include "util/u_dual_blend.h"\n#include "util/u_debug.h"\n'),
     ('void *\nfd5_blend_state_create(', 'unsigned\nfd5_dua(void)\n{\n   static int d = -1;\n   if (d < 0)\n      d = debug_get_num_option("YSL_DUA", 5);\n   return d;\n}\n\nvoid *\nfd5_blend_state_create('),
     ('      COND(cso->alpha_to_coverage, A5XX_SP_BLEND_CNTL_ALPHA_TO_COVERAGE);\n\n   return so;\n', '      COND(cso->alpha_to_coverage, A5XX_SP_BLEND_CNTL_ALPHA_TO_COVERAGE);\n\n   so->dua = fd5_dua() && cso->rt[0].blend_enable && util_blend_state_is_dual(cso, 0);\n   if (so->dua) {\n      so->rb_blend_cntl |= COND(fd5_dua() & 1, 1 << 9);\n      so->sp_blend_cntl |= COND(fd5_dua() & 2, 1 << 9);\n   }\n\n   return so;\n'))
ubah(F5 + 'fd5_emit.c',
     ('   if ((dirty & FD_DIRTY_FRAMEBUFFER) && !emit->binning_pass) {\n      unsigned char mrt_comp[A5XX_MAX_RENDER_TARGETS] = {0};\n', '   const bool dua = ctx->blend && fd5_blend_stateobj(ctx->blend)->dua;\n\n   if ((dirty & (FD_DIRTY_FRAMEBUFFER | (fd5_dua() ? FD_DIRTY_BLEND : 0))) && !emit->binning_pass) {\n      unsigned char mrt_comp[A5XX_MAX_RENDER_TARGETS] = {0};\n'),
     ('         mrt_comp[i] = ((i < pfb->nr_cbufs) && pfb->cbufs[i]) ? 0xf : 0;\n      }\n\n      OUT_PKT4(ring, REG_A5XX_RB_RENDER_COMPONENTS, 1);\n', '         mrt_comp[i] = ((i < pfb->nr_cbufs) && pfb->cbufs[i]) ? 0xf : 0;\n      }\n      if (dua)\n         mrt_comp[1] = 0xf;\n\n      OUT_PKT4(ring, REG_A5XX_RB_RENDER_COMPONENTS, 1);\n'),
     ('   if (dirty & (FD_DIRTY_FRAMEBUFFER | FD_DIRTY_RASTERIZER | FD_DIRTY_PROG)) {\n      uint32_t posz_regid', '   if (dirty & (FD_DIRTY_FRAMEBUFFER | FD_DIRTY_RASTERIZER | FD_DIRTY_PROG | (fd5_dua() ? FD_DIRTY_BLEND : 0))) {\n      uint32_t posz_regid'),
     ('      else if (ctx->rasterizer->rasterizer_discard)\n         nr = 0;\n\n      OUT_PKT4(ring, REG_A5XX_RB_FS_OUTPUT_CNTL, 1);\n', '      else if (ctx->rasterizer->rasterizer_discard)\n         nr = 0;\n      else if (dua)\n         nr++;\n\n      OUT_PKT4(ring, REG_A5XX_RB_FS_OUTPUT_CNTL, 1);\n'),
     ('               A5XX_RB_FS_OUTPUT_CNTL_MRT(nr) |\n', '               A5XX_RB_FS_OUTPUT_CNTL_MRT(nr) | COND(dua && (fd5_dua() & 4), 1 << 4) |\n'),
     ('      OUT_RING(ring, A5XX_SP_FS_OUTPUT_CNTL_MRT(nr) |\n', '      OUT_RING(ring, A5XX_SP_FS_OUTPUT_CNTL_MRT(nr) | COND(dua && (fd5_dua() & 8), 1 << 4) |\n'),
     # A506 (dan A5xx lain berinti satu): kernel menyalakan bit 23 VPC_DBG_ECO_CNTL (kasus sudut VPC yang merusak keadaan dalam GPU) dan bit 9 RB_DBG_ECO_CNTL, tetapi Mesa menimpa keduanya. YSL_ECO: 1 = bit VPC, 2 = bit RB, 4 = SP seperti A540
     ('void\nfd5_emit_restore(struct fd_batch *batch, struct fd_ringbuffer *ring)\n{\n   struct fd_context *ctx = batch->ctx;\n', 'static unsigned\nfd5_eco(struct fd_context *ctx)\n{\n   static int e = -1;\n   if (e < 0)\n      e = debug_get_num_option("YSL_ECO", 3);\n   return ctx->screen->info->num_sp_cores == 1 ? e : 0;\n}\n\nvoid\nfd5_emit_restore(struct fd_batch *batch, struct fd_ringbuffer *ring)\n{\n   struct fd_context *ctx = batch->ctx;\n'),
     ('   OUT_RING(ring, 0x00100000); /* RB_DBG_ECO_CNTL */\n', '   OUT_RING(ring, 0x00100000 | COND(fd5_eco(ctx) & 2, 1 << 9)); /* RB_DBG_ECO_CNTL */\n'),
     ('      OUT_RING(ring, 0x40000800); /* SP_DBG_ECO_CNTL */\n', '      OUT_RING(ring, (fd5_eco(ctx) & 4) ? 0x800 : 0x40000800); /* SP_DBG_ECO_CNTL */\n'),
     ('   OUT_RING(ring, 0x00000400); /* VPC_DBG_ECO_CNTL */\n', '   OUT_RING(ring, 0x00000400 | COND(fd5_eco(ctx) & 1, 1 << 23)); /* VPC_DBG_ECO_CNTL */\n'))
# Biang GPU macet di A506 (terbukti di HP, 1 Jan 2027): kalau titik kumpul cabang jatuh tepat di perintah "end" ("(jp)end"), gelombangnya tamat tanpa mengosongkan tumpukan percabangan. Shader berulang berikutnya, juga milik program lain,
# kehilangan titik, menulis ke alamat sembarang, lalu GPU macet sampai diatur ulang. Jadi titik kumpulnya dipindah ke satu nop di depan "end"
ubah('src/freedreno/ir3/ir3_legalize.c',
     ('static void\nmark_xvergence_points(struct ir3 *ir)\n', """static void
ysl_jp_sebelum_end(struct ir3 *ir)
{
   if (ir->compiler->gen >= 6)
      return;
   foreach_block (block, &ir->block_list) {
      if (list_is_empty(&block->instr_list))
         continue;
      struct ir3_instruction *n =
         list_first_entry(&block->instr_list, struct ir3_instruction, node);
      if (n->opc != OPC_END && n->opc != OPC_CHMASK)
         continue;
      struct ir3_instruction *nop =
         ir3_instr_create_at(ir3_before_instr(n), OPC_NOP, 0, 0);
      nop->flags |= n->flags & IR3_INSTR_JP;
      n->flags &= ~IR3_INSTR_JP;
   }
}

static void
mark_xvergence_points(struct ir3 *ir)
"""),
     ('   ir3_insert_alias_tex(ir);\n   ir3_count_instructions(ir);\n   resolve_jumps(ir);\n', '   ir3_insert_alias_tex(ir);\n   ysl_jp_sebelum_end(ir);\n   ir3_count_instructions(ir);\n   resolve_jumps(ir);\n'))
# Saklar percobaan untuk mencari sebab galat shader di A506: YSL_TUMPUK = jatah tumpukan percabangan (satuan chip = 2 cabang; rumus Mesa pas: shader yang butuh 6 cabang salah dengan 2 dan benar dengan 3), YSL_INSTR = besar memori perintah dalam (satuan 16 perintah; 0 = selalu dari RAM),
# YSL_UJI: 1 tunggu sebelum program diganti, 2 cache program dikosongkan dulu, 4 tunggu sesudah program dimuat, 8 gelombang selalu tunggal, 16 tanpa pengosongan LRZ, 32 memori pribadi dan tumpukan chip selalu disediakan, 64 tulis jatah tumpukan tiap shader
ubah(F5 + 'fd5_emit.h', ('   /* TODO I think the extra writes to GRAS_LRZ_CNTL are probably\n', """   static int uji = -1;
   if (uji < 0)
      uji = (int)debug_get_num_option("YSL_UJI", 0);
   if (uji & 16)
      return;

   /* TODO I think the extra writes to GRAS_LRZ_CNTL are probably
"""), ('#include "pipe/p_context.h"\n', '#include "pipe/p_context.h"\n#include "util/u_debug.h"\n'))
ubah(F5 + 'fd5_program.c',
     ('#include "ir3_cache.h"\n', """#include "ir3_cache.h"
#include "util/log.h"
#include "util/u_debug.h"

static int
ysl_angka(const char *nama, int baku, int *simpan)
{
   if (*simpan == INT_MIN)
      *simpan = debug_get_num_option(nama, baku);
   return *simpan;
}
static int ysl_s_tumpuk = INT_MIN, ysl_s_instr = INT_MIN, ysl_s_uji = INT_MIN;
#define YSL_UJI()   ysl_angka("YSL_UJI", 0, &ysl_s_uji)
#define YSL_INSTR() ((unsigned)ysl_angka("YSL_INSTR", 64, &ysl_s_instr))

static unsigned
ysl_tumpuk(const struct ir3_shader_variant *v)
{
   unsigned n = ir3_shader_branchstack_hw(v);
   int t = ysl_angka("YSL_TUMPUK", -1, &ysl_s_tumpuk);
   if (YSL_UJI() & 64)
      mesa_logi("tumpukan percabangan %u (sanggup %u)", v->branchstack, n);
   return n && t >= 0 ? (unsigned)t : n;
}
"""),
     ('   if ((s[VS].instrlen + s[FS].instrlen) > 64) {\n', '   if ((s[VS].instrlen + s[FS].instrlen) > YSL_INSTR()) {\n'),
     ('   ir3_get_private_mem(ctx, so);\n\n   OUT_PKT4(ring, shader_obj_reg, 6);\n   OUT_RELOC(ring, so->bo, 0, 0, 0); /* SP_VS_OBJ_START_LO/HI */\n', """   ir3_get_private_mem(ctx, so);

   OUT_PKT4(ring, shader_obj_reg, 6);
   OUT_RELOC(ring, so->bo, 0, 0, 0); /* SP_VS_OBJ_START_LO/HI */

   if ((YSL_UJI() & 32) && !so->pvtmem_size) {
      static struct fd_bo *tumpukan;
      if (!tumpukan)
         tumpukan = fd_bo_new(ctx->screen->dev, 1 << 20, FD_BO_NOMAP, "tumpukan");
      OUT_RING(ring, A5XX_SP_VS_PVT_MEM_PARAM_MEMSIZEPERITEM(512) | A5XX_SP_VS_PVT_MEM_PARAM_HWSTACKOFFSET(1 << 19) | A5XX_SP_VS_PVT_MEM_PARAM_HWSTACKSIZEPERTHREAD(8));
      OUT_RELOC(ring, tumpukan, 0, 0, 0);
      fd_ringbuffer_attach_bo(ring, tumpukan);
      OUT_RING(ring, A5XX_SP_VS_PVT_MEM_SIZE_TOTALPVTMEMSIZE(1 << 19));
      return;
   }
"""),
     ('      if (s[FS].instrlen < 64) {\n', '      if (s[FS].instrlen < YSL_INSTR()) {\n'),
     ('      } else if (s[VS].instrlen < 64) {\n', '      } else if (s[VS].instrlen < YSL_INSTR()) {\n'),
     ('   s[FS].instroff = 64 - s[FS].instrlen;\n', '   s[FS].instroff = YSL_INSTR() - s[FS].instrlen;\n'),
     ('         A5XX_SP_VS_CTRL_REG0_BRANCHSTACK(ir3_shader_branchstack_hw(s[VS].v)) |\n', '         A5XX_SP_VS_CTRL_REG0_BRANCHSTACK(ysl_tumpuk(s[VS].v)) |\n'),
     ('         A5XX_SP_FS_CTRL_REG0_BRANCHSTACK(ir3_shader_branchstack_hw(s[FS].v)) |\n', '         A5XX_SP_FS_CTRL_REG0_BRANCHSTACK(ysl_tumpuk(s[FS].v)) |\n'),
     ('   fssz = (s[FS].i->double_threadsize) ? FOUR_QUADS : TWO_QUADS;\n', '   fssz = (s[FS].i->double_threadsize && !(YSL_UJI() & 8)) ? FOUR_QUADS : TWO_QUADS;\n'),
     ('   setup_stages(emit, s);\n', """   setup_stages(emit, s);

   if (YSL_UJI() & 3)
      OUT_WFI5(ring);
   if (YSL_UJI() & 2) {
      OUT_PKT4(ring, REG_A5XX_UCHE_CACHE_INVALIDATE_MIN_LO, 5);
      OUT_RING(ring, 0x00000000); /* UCHE_CACHE_INVALIDATE_MIN_LO */
      OUT_RING(ring, 0x00000000); /* UCHE_CACHE_INVALIDATE_MIN_HI */
      OUT_RING(ring, 0x00000000); /* UCHE_CACHE_INVALIDATE_MAX_LO */
      OUT_RING(ring, 0x00000000); /* UCHE_CACHE_INVALIDATE_MAX_HI */
      OUT_RING(ring, 0x00000012); /* UCHE_CACHE_INVALIDATE */
      OUT_WFI5(ring);
   }
"""),
     ('         fd5_emit_shader(ring, s[FS].v);\n', """         fd5_emit_shader(ring, s[FS].v);

   if (YSL_UJI() & 4)
      OUT_WFI5(ring);
"""))
ubah(F5 + 'fd5_query.c', ("""                            union pipe_query_result *result)
{
   struct fd5_query_sample *sp = fd5_query_sample(s);
   result->u64 = ticks_to_ns(sp->result);
}

static const struct fd_acc_sample_provider time_elapsed""", """                            union pipe_query_result *result)
{
   struct fd5_query_sample *sp = fd5_query_sample(s);
   result->u64 = ticks_to_ns(sp->start);      /* cap waktu, bukan selisihnya (yang selalu sekitar nol) */
}

static const struct fd_acc_sample_provider time_elapsed"""))
# Jalur petak (GMEM) belum diuji ulang di A506 sejak biang macetnya (jp di end) ketemu; setelan CCU Mesa berasal dari A530. Jalur langsung ke RAM lulus semua uji, jadi itu bakunya. YSL_PETAK=1 menyalakan jalur petak, YSL_CCU mencoba nilai RB_CCU_CNTL lain.
ubah(F5 + 'fd5_gmem.c', ('   OUT_RING(ring, 0x7c13c080); /* RB_CCU_CNTL */\n', '   static unsigned ccu;\n   if (!ccu)\n      ccu = (unsigned)debug_get_num_option("YSL_CCU", 0x7c13c080);\n   OUT_RING(ring, ccu); /* RB_CCU_CNTL */\n'))
t = baca('src/gallium/drivers/freedreno/freedreno_screen.c'); a = '   fd_mesa_debug = debug_get_option_fd_mesa_debug();\n'; assert t.count(a) == 1
tulis(M / 'src/gallium/drivers/freedreno/freedreno_screen.c', t.replace(a, a + '   if (!debug_get_bool_option("YSL_PETAK", false))\n      fd_mesa_debug |= FD_DBG_SYSMEM;\n'))
t = baca('src/gallium/drivers/freedreno/freedreno_screen.c'); a = '   caps->max_dual_source_render_targets = (is_a3xx(screen) || is_a6xx(screen)) ? 1 : 0;\n'; assert t.count(a) == 1
tulis(M / 'src/gallium/drivers/freedreno/freedreno_screen.c', t.replace(a, a.replace(') ? 1 : 0;', ' || (is_a5xx(screen) && debug_get_num_option("YSL_DUA", 5))) ? 1 : 0;')))

# ---- penerjemah shader: perintah Direct3D 10 ----
T = 'src/gallium/auxiliary/nir/tgsi_to_nir.c'
tulis(M / 'src/gallium/auxiliary/nir/ysl_ttn.h', (SINI / 'ttn' / 'ysl_ttn.h').read_bytes())
ubah(T,
     ('struct ttn_compile {\n   union tgsi_full_token *token;\n', """#define TTN_SWITCH_N 64
#define TTN_SWITCH_DALAM 8
#define TTN_KASUS_N 128
struct ttn_switch_info { unsigned n; struct { uint16_t index; uint8_t swz, imm; } kasus[TTN_KASUS_N]; };
struct ttn_switch { nir_def *sel, *tunggu; nir_variable *masuk, *lanjut; bool dalam_if, lanjut_dipakai; struct ttn_switch_info *info; };

struct ttn_compile {
   /* Direct3D 10, lihat ysl_ttn.h */
   uint8_t sview_target[128];      /* TGSI_TEXTURE_x + 1 */
   struct ttn_switch_info info_switch[TTN_SWITCH_N];
   struct ttn_switch sw[TTN_SWITCH_DALAM];
   unsigned n_switch, d_switch, d_putar, dalam;
   char putar[64];
   bool ada_ret, selesai, gagal;
   uint32_t (*imm_nilai)[4];
   bool txf_nomor_sama;      /* hanya softpipe: nomor sampler dipakai sebagai nomor tekstur */
   nir_variable *tabel;

   union tgsi_full_token *token;
"""),
     ('      for (i = 0; i < array_size; i++) {\n         c->samp_types[decl->Range.First + i] = type;\n      }\n', '      for (i = 0; i < array_size; i++) {\n         c->samp_types[decl->Range.First + i] = type;\n         if (decl->Range.First + i < ARRAY_SIZE(c->sview_target))\n            c->sview_target[decl->Range.First + i] = sview->Resource + 1;\n      }\n'),
     ('      src = nir_src_for_ssa(c->imm_defs[index]);\n      assert(!indirect);\n', """      if (indirect) {      /* tabel konstanta: menjadi larik tetap, dibaca dengan nomor dari register alamat */
         if (!c->tabel) {
            const unsigned n = c->next_imm;
            nir_constant *k = rzalloc(b->shader, nir_constant);
            k->num_elements = n;
            k->elements = ralloc_array(k, nir_constant *, n);
            for (unsigned i = 0; i < n; i++) {
               k->elements[i] = rzalloc(k, nir_constant);
               for (unsigned j = 0; j < 4; j++)
                  k->elements[i]->values[j].u32 = c->imm_nilai[i][j];
            }
            c->tabel = nir_local_variable_create(b->impl, glsl_array_type(glsl_uvec4_type(), n, 0), "tabel");
            c->tabel->constant_initializer = k;
         }
         src = nir_src_for_ssa(nir_load_deref(b, nir_build_deref_array(b, nir_build_deref_var(b, c->tabel), nir_iadd_imm(b, ttn_src_for_indirect(c, indirect), index))));
         break;
      }
      src = nir_src_for_ssa(c->imm_defs[index]);
"""),
     ('      load_const->value[i].u32 = tgsi_imm->u[i].Uint;\n', '      load_const->value[i].u32 = c->imm_nilai[c->next_imm - 1][i] = tgsi_imm->u[i].Uint;\n'),
     ('   } else if (tgsi_src->File == TGSI_FILE_SAMPLER ||\n', '   } else if (tgsi_src->File == TGSI_FILE_SAMPLER ||\n              tgsi_src->File == TGSI_FILE_SAMPLER_VIEW ||\n'),
     ('   c->cap_samplers_as_deref = screen->caps.nir_samplers_as_deref;\n', '   c->cap_samplers_as_deref = screen->caps.nir_samplers_as_deref;\n   c->txf_nomor_sama = !strcmp(screen->get_name(screen), "softpipe");\n'),
     ('static void\nttn_emit_instruction(struct ttn_compile *c)\n{\n', '#include "ysl_ttn.h"\n\nstatic void\nttn_emit_instruction(struct ttn_compile *c)\n{\n'),
     ('   if (tgsi_op == TGSI_OPCODE_END)\n      return;\n\n   nir_def *src[TGSI_FULL_MAX_SRC_REGISTERS];\n', '   if (tgsi_op == TGSI_OPCODE_END || ttn_kendali(c, tgsi_op))\n      return;\n\n   nir_def *src[TGSI_FULL_MAX_SRC_REGISTERS];\n'),
     ('   case TGSI_OPCODE_TXQ:\n      dst = ttn_txq(c, src);\n      break;\n', '   case TGSI_OPCODE_TXQ:\n      dst = ttn_txq(c, src);\n      break;\n\n   case TGSI_OPCODE_SAMPLE:\n   case TGSI_OPCODE_SAMPLE_B:\n   case TGSI_OPCODE_SAMPLE_C:\n   case TGSI_OPCODE_SAMPLE_C_LZ:\n   case TGSI_OPCODE_SAMPLE_D:\n   case TGSI_OPCODE_SAMPLE_I:\n   case TGSI_OPCODE_SAMPLE_I_MS:\n   case TGSI_OPCODE_SAMPLE_L:\n   case TGSI_OPCODE_GATHER4:\n   case TGSI_OPCODE_LOD:\n      dst = ttn_sample(c, src);\n      break;\n\n   case TGSI_OPCODE_SAMPLE_INFO:\n      dst = ttn_sampleinfo(c);\n      break;\n\n   case TGSI_OPCODE_SVIEWINFO:\n      dst = ttn_sviewinfo(c, src);\n      break;\n'),
     ('         fprintf(stderr, "unknown TGSI opcode: %s\\n",\n                 tgsi_get_opcode_name(tgsi_op));\n         abort();\n', '         fprintf(stderr, "unknown TGSI opcode: %s\\n",\n                 tgsi_get_opcode_name(tgsi_op));\n         c->gagal = true;\n'),
     ('   ttn_parse_tgsi(c, tgsi_tokens);\n', '   c->imm_nilai = rzalloc_array_size(c, 16, scan.file_max[TGSI_FILE_IMMEDIATE] + 1);\n   ttn_hitung_switch(c, tgsi_tokens);\n   ttn_parse_tgsi(c, tgsi_tokens);\n   if (c->ada_ret) {      /* return di tengah: hasilnya tetap harus ditulis di akhir */\n      nir_lower_returns(s);\n      c->build.cursor = nir_after_impl(c->build.impl);\n   }\n'),
     ('   NIR_PASS_V(nir, nir_lower_vars_to_ssa);\n   NIR_PASS_V(nir, nir_lower_reg_intrinsics_to_ssa);\n', '   if (c->tabel)\n      NIR_PASS_V(nir, nir_lower_variable_initializers, nir_var_function_temp);\n   NIR_PASS_V(nir, nir_lower_vars_to_ssa);\n   NIR_PASS_V(nir, nir_lower_reg_intrinsics_to_ssa);\n'))

# ---- softpipe: bagian Direct3D tidak mengisi label lompatan IF/ELSE; label 0 berarti "jalan terus dengan topeng kosong" ----
s = asli('src/gallium/auxiliary/tgsi/tgsi_exec.c'); a = 'if (!mach->CondMask)\n         *pc = inst->Label.Label;'; b = 'if (!mach->CondMask)\n            *pc = inst->Label.Label;'; assert s.count(a) == 2 and s.count(b) == 1
s = s.replace(a, a.replace('CondMask)', 'CondMask && inst->Label.Label)')).replace(b, b.replace('CondMask)', 'CondMask && inst->Label.Label)'))
for d in ('Indirect', 'DimIndirect'):      # Direct3D mengindeks langsung dengan register sementara, bukan hanya register alamat
    a = 'assert(reg->%s.File == TGSI_FILE_ADDRESS);' % d; b = '&mach->Addrs[reg->%s.Index].xyzw[reg->%s.Swizzle];' % (d, d); assert s.count(a) == 1 and s.count(b) == 1
    s = s.replace(a, a.replace('ADDRESS)', 'ADDRESS || reg->%s.File == TGSI_FILE_TEMPORARY)' % d)).replace(b, '&(reg->%s.File == TGSI_FILE_TEMPORARY ? mach->Temps : mach->Addrs)[reg->%s.Index].xyzw[reg->%s.Swizzle];' % (d, d, d))
a = '      mach->Switch.mask = 0x0;\n\n      UPDATE_EXEC_MASK(mach);\n   }\n}\n'; assert s.count(a) == 1; s = s.replace(a, a.replace('mask = 0x0', 'mask &= ~mach->ExecMask'))      # break bersyarat hanya untuk titik yang menjalankannya
a = '   dst = store_dest_dstret(mach, chan, reg, chan_index);\n   if (!dst)\n      return;\n\n   if (!inst->Instruction.Saturate) {\n'; assert s.count(a) == 1      # tulisan ke larik: tiap titik punya nomornya sendiri
s = s.replace(a, '''   if (reg->Register.Indirect && reg->Register.File == TGSI_FILE_TEMPORARY) {
      union tgsi_exec_channel n, o;
      for (i = 0; i < TGSI_QUAD_SIZE; i++)
         n.i[i] = reg->Indirect.Index;
      fetch_src_file_channel(mach, reg->Indirect.File, reg->Indirect.Swizzle, &n, &ZeroVec, &o);
      for (i = 0; i < TGSI_QUAD_SIZE; i++) {
         const int t = reg->Register.Index + o.i[i];
         if ((execmask & (1 << i)) && t >= 0 && t < TGSI_EXEC_NUM_TEMPS)
            mach->Temps[t].xyzw[chan_index].f[i] = inst->Instruction.Saturate ? fminf(fmaxf(chan->f[i], 0.0f), 1.0f) : chan->f[i];
      }
      return;
   }

''' + a)
tulis(M / 'src/gallium/auxiliary/tgsi/tgsi_exec.c', s)

# ---- larik sementara (dcl_indexableTemp) dinyatakan sebagai larik, supaya penerjemah ke GPU mengenalnya ----
ubah(D + 'ShaderTGSI.c', ('            for (i = 0; i < opcode.specific.dcl_indexable_temp.count; i++) {\n               sx.temps[sx.declared_temps + i] = ureg_DECL_temporary(ureg);\n            }\n', '            struct ureg_dst larik = ureg_DECL_array_temporary(ureg, opcode.specific.dcl_indexable_temp.count, false);\n            for (i = 0; i < opcode.specific.dcl_indexable_temp.count; i++) {\n               sx.temps[sx.declared_temps + i] = ureg_dst_array_offset(larik, i);\n            }\n'),
     # Direct3D 10.1: baca per sampel, gather4, lod, sampleinfo, samplepos. ysl_ms_asli = 0: gambar "MSAA" sebenarnya satu sampel (gambar oleh CPU)
     ('#include "Debug.h"\n#include "ShaderParse.h"\n', '#include "Debug.h"\n#include "ShaderParse.h"\n\nextern int ysl_ms_asli;\n'),
     ('   {D3D10_1_SB_OPCODE_LOD,                            OF_FLOAT, TGSI_LOG_UNSUPPORTED},\n   {D3D10_1_SB_OPCODE_GATHER4,                        OF_FLOAT, TGSI_LOG_UNSUPPORTED},\n   {D3D10_1_SB_OPCODE_SAMPLE_POS,                     OF_FLOAT, TGSI_LOG_UNSUPPORTED},\n   {D3D10_1_SB_OPCODE_SAMPLE_INFO,                    OF_FLOAT, TGSI_LOG_UNSUPPORTED}\n',
      '   {D3D10_1_SB_OPCODE_LOD,                            OF_FLOAT, TGSI_EXPAND},\n   {D3D10_1_SB_OPCODE_GATHER4,                        OF_FLOAT, TGSI_EXPAND},\n   {D3D10_1_SB_OPCODE_SAMPLE_POS,                     OF_FLOAT, TGSI_EXPAND},\n   {D3D10_1_SB_OPCODE_SAMPLE_INFO,                    OF_UINT, TGSI_EXPAND}\n'),
     ('      return TGSI_TEXTURE_2D_MSAA;\n', '      return ysl_ms_asli ? TGSI_TEXTURE_2D_MSAA : TGSI_TEXTURE_2D;\n'),
     ('      return TGSI_TEXTURE_2D_ARRAY_MSAA;\n', '      return ysl_ms_asli ? TGSI_TEXTURE_2D_ARRAY_MSAA : TGSI_TEXTURE_2D_ARRAY;\n'),
     ("""      case D3D10_SB_OPCODE_LD_MS:
         /* XXX: We don't support multi-sampling yet, but we need to parse
          * this opcode regardless, so we just ignore sample index operand
          * for now */
      case D3D10_SB_OPCODE_LD:
""", """      case D3D10_SB_OPCODE_LD_MS: {
         struct ureg_dst letak = ureg_DECL_temporary(ureg);
         struct ureg_src srcreg[3];
         ureg_MOV(ureg, letak, translate_src_operand(&sx, &opcode.src[0], OF_INT));
         ureg_MOV(ureg, ureg_writemask(letak, TGSI_WRITEMASK_W), ureg_imm1i(ureg, 0));      /* tidak ada tingkat mip */
         srcreg[0] = ureg_src(letak);
         srcreg[1] = translate_src_operand(&sx, &opcode.src[1], OF_INT);
         srcreg[2] = translate_src_operand(&sx, &opcode.src[2], OF_INT);
         sample_ureg_emit(ureg, ysl_ms_asli ? TGSI_OPCODE_SAMPLE_I_MS : TGSI_OPCODE_SAMPLE_I, ysl_ms_asli ? 3 : 2, &opcode,
                          translate_dst_operand(&sx, &opcode.dst[0], opcode.saturate), srcreg);
         ureg_release_temporary(ureg, letak);
         break;
      }

      case D3D10_1_SB_OPCODE_LOD:
      case D3D10_1_SB_OPCODE_GATHER4: {
         struct ureg_src srcreg[3];
         for (unsigned q = 0; q < 3; q++)
            srcreg[q] = translate_src_operand(&sx, &opcode.src[q], OF_FLOAT);
         sample_ureg_emit(ureg, opcode.type == D3D10_1_SB_OPCODE_LOD ? TGSI_OPCODE_LOD : TGSI_OPCODE_GATHER4, 3, &opcode,
                          translate_dst_operand(&sx, &opcode.dst[0], opcode.saturate), srcreg);
         break;
      }

      case D3D10_1_SB_OPCODE_SAMPLE_INFO: {      /* banyaknya sampel; untuk sasaran gambar sendiri ("rasterizer") tidak diketahui shader: dijawab 1 */
         struct ureg_dst n = ureg_DECL_temporary(ureg);
         struct ureg_src h;
         if (ysl_ms_asli && opcode.src[0].base.type == D3D10_SB_OPERAND_TYPE_RESOURCE) {
            struct ureg_src a[2] = {ureg_imm1u(ureg, 0), translate_src_operand(&sx, &opcode.src[0], OF_UINT)};
            a[1].SwizzleX = TGSI_SWIZZLE_X;
            a[1].SwizzleY = TGSI_SWIZZLE_Y;
            a[1].SwizzleZ = TGSI_SWIZZLE_Z;
            a[1].SwizzleW = TGSI_SWIZZLE_W;
            ureg_insn(ureg, TGSI_OPCODE_SAMPLE_INFO, &n, 1, a, 2, 0);
         } else {
            ureg_MOV(ureg, n, ureg_imm4u(ureg, 1, 0, 0, 0));
         }
         if (opcode.specific.resinfo_ret_type == 0)      /* 0 = pecahan, 1 = bilangan bulat */
            ureg_U2F(ureg, n, ureg_src(n));
         h = ureg_src(n);
         h.SwizzleX = opcode.src[0].swizzle[0];
         h.SwizzleY = opcode.src[0].swizzle[1];
         h.SwizzleZ = opcode.src[0].swizzle[2];
         h.SwizzleW = opcode.src[0].swizzle[3];
         ureg_MOV(ureg, translate_dst_operand(&sx, &opcode.dst[0], false), h);
         ureg_release_temporary(ureg, n);
         break;
      }

      case D3D10_1_SB_OPCODE_SAMPLE_POS: {      /* pola baku Direct3D untuk 4 sampel */
         static const float P[4][2] = {{-0.125f, -0.375f}, {0.375f, -0.125f}, {-0.375f, 0.125f}, {0.125f, 0.375f}};
         struct ureg_dst n = ureg_DECL_temporary(ureg), t = ureg_DECL_temporary(ureg), u = ureg_DECL_temporary(ureg);
         struct ureg_src h;
         ureg_AND(ureg, n, translate_src_operand(&sx, &opcode.src[1], OF_UINT), ureg_imm1u(ureg, 3));
         ureg_MOV(ureg, t, ureg_imm4f(ureg, ysl_ms_asli ? P[0][0] : 0, ysl_ms_asli ? P[0][1] : 0, 0, 0));
         for (unsigned q = 1; ysl_ms_asli && q < 4; q++) {
            ureg_USEQ(ureg, u, ureg_scalar(ureg_src(n), TGSI_SWIZZLE_X), ureg_imm1u(ureg, q));
            ureg_UCMP(ureg, t, ureg_src(u), ureg_imm4f(ureg, P[q][0], P[q][1], 0, 0), ureg_src(t));
         }
         h = ureg_src(t);
         h.SwizzleX = opcode.src[0].swizzle[0];
         h.SwizzleY = opcode.src[0].swizzle[1];
         h.SwizzleZ = opcode.src[0].swizzle[2];
         h.SwizzleW = opcode.src[0].swizzle[3];
         ureg_MOV(ureg, translate_dst_operand(&sx, &opcode.dst[0], opcode.saturate), h);
         ureg_release_temporary(ureg, n);
         ureg_release_temporary(ureg, t);
         ureg_release_temporary(ureg, u);
         break;
      }

      case D3D10_SB_OPCODE_LD:
"""),
     ("""               sx.output_depth = ureg_writemask(sx.output_depth, TGSI_WRITEMASK_Z);
            } else {
               /* Color outputs. */
""", """               sx.output_depth = ureg_writemask(sx.output_depth, TGSI_WRITEMASK_Z);
            } else if (opcode.dst[0].base.type == D3D10_SB_OPERAND_TYPE_OUTPUT_COVERAGE_MASK) {
               /* A5xx tidak punya jalurnya: diabaikan, semua sampel yang tertutup ditulis */
            } else {
               /* Color outputs. */
"""),
     ("""   if (dcl_siv_name == D3D10_SB_NAME_POSITION) {
      ureg_property(ureg,
                    TGSI_PROPERTY_FS_COORD_ORIGIN,
""", """   if (dcl_siv_name == D3D10_SB_NAME_SAMPLE_INDEX) {      /* shader jalan sekali tiap titik, bukan tiap sampel */
      dcl_base_input(sx, ureg, dst, ureg_imm4u(ureg, 0, 0, 0, 0), dst->base.index[0].imm, dcl_siv_name);
      return;
   }

   if (dcl_siv_name == D3D10_SB_NAME_POSITION) {
      ureg_property(ureg,
                    TGSI_PROPERTY_FS_COORD_ORIGIN,
"""))

ubah(D + 'ShaderParse.c', ('   {_(D3D10_1_SB_OPCODE_LOD),                            0, 0, OP_NOT_DONE},\n   {_(D3D10_1_SB_OPCODE_GATHER4),                        0, 0, OP_NOT_DONE},\n   {_(D3D10_1_SB_OPCODE_SAMPLE_POS),                     0, 0, OP_NOT_DONE},\n   {_(D3D10_1_SB_OPCODE_SAMPLE_INFO),                    0, 0, OP_NOT_DONE}\n',
     '   {_(D3D10_1_SB_OPCODE_LOD),                            1, 3, 0},\n   {_(D3D10_1_SB_OPCODE_GATHER4),                        1, 3, 0},\n   {_(D3D10_1_SB_OPCODE_SAMPLE_POS),                     1, 2, 0},\n   {_(D3D10_1_SB_OPCODE_SAMPLE_INFO),                    1, 1, OP_RESINFO_RET_TYPE}\n'))

# ---- nir_to_tgsi hanya untuk pemeriksaan (YSL_NIR=1): tekstur dan sampler dengan nomor berbeda ----
ubah('src/gallium/auxiliary/nir/nir_to_tgsi.c', ('   struct ureg_dst dst = ntt_get_dest(c, &instr->def);\n   enum tgsi_texture_type target = tgsi_texture_type_from_sampler_dim(instr->sampler_dim, instr->is_array, instr->is_shadow);\n   unsigned tex_opcode;\n', '''   struct ureg_dst dst = ntt_get_dest(c, &instr->def);
   enum tgsi_texture_type target = tgsi_texture_type_from_sampler_dim(instr->sampler_dim, instr->is_array, instr->is_shadow);
   unsigned tex_opcode;

   if (instr->texture_index != instr->sampler_index && (instr->op == nir_texop_tex || instr->op == nir_texop_txb || instr->op == nir_texop_txl)) {
      const int i1 = nir_tex_instr_src_index(instr, nir_tex_src_backend1), i2 = nir_tex_instr_src_index(instr, nir_tex_src_backend2), io = nir_tex_instr_src_index(instr, nir_tex_src_offset);
      const unsigned banding = MAX2(instr->coord_components, 2), tingkat = MAX2(banding + instr->is_shadow, 3);
      struct ureg_src k1 = ntt_get_src(c, instr->src[i1].src), k2 = i2 >= 0 ? ntt_get_src(c, instr->src[i2].src) : ureg_src_undef(), tambahan = ureg_src_undef();
      const enum tgsi_return_type rt = instr->dest_type == nir_type_int32 ? TGSI_RETURN_TYPE_SINT : instr->dest_type == nir_type_uint32 ? TGSI_RETURN_TYPE_UINT : TGSI_RETURN_TYPE_FLOAT;
      const enum tgsi_texture_type polos = tgsi_texture_type_from_sampler_dim(instr->sampler_dim, instr->is_array, false);
      struct ureg_src sv = ureg_DECL_sampler_view(c->ureg, instr->texture_index, polos, rt, rt, rt, rt), sa = ureg_DECL_sampler(c->ureg, instr->sampler_index);
      const unsigned op = instr->is_shadow ? instr->op == nir_texop_txl ? TGSI_OPCODE_SAMPLE_C_LZ : TGSI_OPCODE_SAMPLE_C : instr->op == nir_texop_tex ? TGSI_OPCODE_SAMPLE : instr->op == nir_texop_txb ? TGSI_OPCODE_SAMPLE_B : TGSI_OPCODE_SAMPLE_L;
      const unsigned n = instr->is_shadow ? banding : tingkat;
      if (op != TGSI_OPCODE_SAMPLE)
         tambahan = n < 4 ? ureg_scalar(k1, n) : ureg_scalar(k2, n - 4);
      struct ntt_insn *insn = ntt_insn(c, op, dst, k1, sv, sa, tambahan);
      insn->tex_target = polos;
      insn->tex_return_type = rt;
      insn->is_tex = true;
      if (io >= 0) {
         struct ureg_src o = ntt_get_src(c, instr->src[io].src);
         insn->tex_offset[0].File = o.File;
         insn->tex_offset[0].Index = o.Index;
         insn->tex_offset[0].SwizzleX = o.SwizzleX;
         insn->tex_offset[0].SwizzleY = o.SwizzleY;
         insn->tex_offset[0].SwizzleZ = o.SwizzleZ;
      }
      return;
   }
'''))
simpan(); print('berkas berubah:', berubah)
