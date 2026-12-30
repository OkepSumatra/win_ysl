/* Daftar isi satu image Windows menurut berkas ESD-nya: jalur, sifat, ukuran, SHA-1, waktu, nama pendek, tautan, dan izin (deskriptor mentah, hex). Dipakai cocokkan_windows.ps1. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wimlib.h>
static long long waktu(const struct timespec *t) { return ((long long)t->tv_sec + 11644473600ll) * 10000000ll + t->tv_nsec / 100; }
static int satu(const struct wimlib_dir_entry *d, void *x)
{
    const struct wimlib_stream_entry *s = &d->streams[0]; printf("%s\t%x\t%llu\t", d->full_path, d->attributes, (unsigned long long)s->resource.uncompressed_size); for (int i = 0; i < 20; i++) printf("%02x", s->resource.sha1_hash[i]);
    printf("\t%lld\t%lld\t%s\t%u\t%llu\t%u\t", waktu(&d->creation_time), waktu(&d->last_write_time), d->dos_name ? d->dos_name : "", d->num_links, (unsigned long long)s->resource.offset, d->num_named_streams); const unsigned char *b = (const unsigned char *)d->security_descriptor; for (size_t i = 0; i < d->security_descriptor_size; i++) printf("%02x", b[i]); putchar('\n'); return 0;
}
int main(int c, char **v)
{
    WIMStruct *w; if (c < 3) return 2; wimlib_global_init(0); wimlib_set_print_errors(true); int r = wimlib_open_wim(v[1], 0, &w); if (!r) r = wimlib_iterate_dir_tree(w, atoi(v[2]), "/", WIMLIB_ITERATE_DIR_TREE_FLAG_RECURSIVE, satu, NULL); if (r) fprintf(stderr, "%s\n", wimlib_get_error_string((enum wimlib_error_code)r)); return r;
}
