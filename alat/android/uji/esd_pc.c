/* Bagian "mesin esd" (isi_esd dan tolak) dipotong dari mesin.c oleh uji_esd.py lalu dibangun untuk PC dengan wimlib yang sama, supaya bisa diuji tanpa HP */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <wimlib.h>
#define BUILD_MIN 22000
#define BUILD_MAKS 25900
static int buka(const char *j, WIMStruct **w) { wimlib_tchar t[600]; mbstowcs(t, j, 600); return wimlib_open_wim(t, 0, w); }
static const char *utf8(const wimlib_tchar *s) { static char b[8][300]; static int k; if (!s) return NULL; char *t = b[k = (k + 1) & 7]; size_t i = 0; for (; s[i] && i < 299; i++) t[i] = s[i] < 128 ? (char)s[i] : '?'; t[i] = 0; return t; }
static const char *sifat_pc(WIMStruct *w, int g, const char *n) { wimlib_tchar t[100]; mbstowcs(t, n, 100); return utf8(wimlib_get_image_property(w, g, t)); }
static const char *galat_pc(int r) { return utf8(wimlib_get_error_string((enum wimlib_error_code)r)); }
#include "esd_potong.h"
/* berkas .wim kecil dengan keterangan pilihan sendiri: buat <berkas> <folder> <arsitektur|jenis|edisi|build|sp|bahasa|nama>... */
static int buat(int n, char **a)
{
    static const char *const kunci[] = {"WINDOWS/ARCH", "WINDOWS/INSTALLATIONTYPE", "WINDOWS/EDITIONID", "WINDOWS/VERSION/BUILD", "WINDOWS/VERSION/SPBUILD", "WINDOWS/LANGUAGES/DEFAULT", "DISPLAYNAME"}; WIMStruct *w; wimlib_tchar f[600], d[600], k[100], v[200]; mbstowcs(f, a[0], 600); mbstowcs(d, a[1], 600);
    int r = wimlib_global_init(0); if (!r) r = wimlib_create_new_wim(WIMLIB_COMPRESSION_TYPE_XPRESS, &w);
    for (int i = 2; !r && i < n; i++) { swprintf(k, 100, L"g%d", i - 1); r = wimlib_add_image(w, d, k, NULL, 0); char *p = a[i]; for (int j = 0; !r && j < 7 && p; j++) { char *z = strchr(p, '|'); if (z) *z++ = 0; mbstowcs(v, p, 200); mbstowcs(k, kunci[j], 100); if (*p) r = wimlib_set_image_property(w, i - 1, k, v); p = z; } }
    if (!r) r = wimlib_write(w, f, WIMLIB_ALL_IMAGES, 0, 1); if (r) fprintf(stderr, "%s\n", galat_pc(r)); return r;
}
int main(int n, char **a) { return n == 2 ? isi_esd(a[1]) : n > 4 && !strcmp(a[1], "buat") ? buat(n - 2, a + 2) : 2; }
