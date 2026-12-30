#include "ntfs.h"
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ntfs-3g/types.h>
#include <ntfs-3g/attrib.h>
#include <ntfs-3g/bitmap.h>
#include <ntfs-3g/dir.h>
#include <ntfs-3g/inode.h>
#include <ntfs-3g/security.h>
#include <ntfs-3g/unistr.h>
#include <ntfs-3g/volume.h>
#include <ntfs-3g/logging.h>
#include <ntfs-3g/mst.h>
#include <ntfs-3g/runlist.h>
#include <ntfs-3g/reparse.h>
#include <wimlib.h>
struct volume { ntfs_volume *v; };

struct volume *nt_buka(bool tulis)
{
    struct volume *w = calloc(1, sizeof *w); if (!w) return NULL; ntfs_log_set_handler(ntfs_log_handler_stderr); w->v = ntfs_mount("kartu", tulis ? 0 : NTFS_MNT_RDONLY); if (!w->v) { int e = errno; free(w); errno = e; return NULL; }
    if (ntfs_set_ignore_case(w->v) || (tulis && ntfs_open_secure(w->v))) { int e = errno; ntfs_umount(w->v, FALSE); free(w); errno = e ? e : EIO; return NULL; } return w;
}
int nt_tutup(struct volume *w) { int r = ntfs_close_secure(w->v); if (ntfs_umount(w->v, FALSE)) r = -1; free(w); return r; }
bool nt_ada(struct volume *w, const char *j) { ntfs_inode *n = ntfs_pathname_to_inode(w->v, NULL, j); if (n) ntfs_inode_close(n); return n != NULL; }

/* ---- berkas padat (WOF), misalnya di kartu buatan aplikasi PC: isinya di aliran "WofCompressedData", bukan di aliran utama ---- */
#define L(c) const_cpu_to_le16(c)
static ntfschar wof[17] = {L('W'), L('o'), L('f'), L('C'), L('o'), L('m'), L('p'), L('r'), L('e'), L('s'), L('s'), L('e'), L('d'), L('D'), L('a'), L('t'), L('a')};
static int padat(ntfs_inode *ni) { u8 r[24]; return ntfs_get_ntfs_reparse_data(ni, (char *)r, sizeof r) == 24 && b32(r) == 0x80000017 && b32(r + 12) == 2 ? (int)b32(r + 20) : -1; }      /* algoritmanya, -1 = berkas biasa */
static u8 *urai(ntfs_inode *ni, int alg, s64 ukuran)
{
    static const struct { enum wimlib_compression_type j; u32 n; } A[4] = {{WIMLIB_COMPRESSION_TYPE_XPRESS, 4096}, {WIMLIB_COMPRESSION_TYPE_LZX, 32768}, {WIMLIB_COMPRESSION_TYPE_XPRESS, 8192}, {WIMLIB_COMPRESSION_TYPE_XPRESS, 16384}};
    if (alg < 0 || alg > 3 || ukuran <= 0 || ukuran >= 1 << 30) return NULL; ntfs_attr *na = ntfs_attr_open(ni, AT_DATA, wof, 17); if (!na) return NULL; u64 m = (u64)na->data_size, k = ((u64)ukuran + A[alg].n - 1) / A[alg].n, t = 4 * (k - 1); u8 *c = m >= t && m < 1u << 30 ? malloc((size_t)m + 1) : NULL, *b = c ? malloc((size_t)ukuran + 1) : NULL; bool ok = false; struct wimlib_decompressor *d = NULL;
    if (b && ntfs_attr_pread(na, 0, (s64)m, c) == (s64)m && !wimlib_create_decompressor(A[alg].j, A[alg].n, &d))
    {
        ok = true; for (u64 i = 0; i < k && ok; i++) { u64 a = i ? b32(c + 4 * (i - 1)) : 0, z = i + 1 < k ? b32(c + 4 * i) : m - t; u32 n = i + 1 < k ? A[alg].n : (u32)((u64)ukuran - i * A[alg].n); if (z < a || z > m - t || z - a > n) ok = false; else if (z - a == n) memcpy(b + i * A[alg].n, c + t + a, n); else ok = !wimlib_decompress(c + t + a, (size_t)(z - a), b + i * A[alg].n, n, d); }
    }
    wimlib_free_decompressor(d); ntfs_attr_close(na); free(c); if (!ok) { free(b); b = NULL; errno = EIO; } else b[ukuran] = 0; return b;
}
static int jadi_biasa(ntfs_inode *ni) { if (ntfs_remove_ntfs_reparse_data(ni) || ntfs_attr_remove(ni, AT_DATA, wof, 17) || ntfs_attr_remove(ni, AT_DATA, AT_UNNAMED, 0) || ntfs_attr_add(ni, AT_DATA, AT_UNNAMED, 0, NULL, 0)) return -1; ni->flags &= ~FILE_ATTR_SPARSE_FILE; NInoFileNameSetDirty(ni); NInoSetDirty(ni); return 0; }      /* sebelum isinya diganti */

u8 *nt_baca(struct volume *w, const char *j, u32 *n)
{
    ntfs_inode *ni = ntfs_pathname_to_inode(w->v, NULL, j); if (!ni) return NULL; int alg = padat(ni); if (alg >= 0) { s64 u = ni->data_size; u8 *p = urai(ni, alg, u); if (p) *n = (u32)u; ntfs_inode_close(ni); return p; } ntfs_attr *na = ntfs_attr_open(ni, AT_DATA, AT_UNNAMED, 0); u8 *b = NULL;
    if (na && na->data_size < 1 << 30 && (b = malloc((size_t)na->data_size + 1))) { s64 o = 0; while (o < na->data_size) { s64 r = ntfs_attr_pread(na, o, na->data_size - o, b + o); if (r <= 0) { free(b); b = NULL; break; } o += r; } if (b) { b[o] = 0; *n = (u32)o; } }
    if (na) ntfs_attr_close(na); ntfs_inode_close(ni); return b;
}

/* Pemilik Administrators; SYSTEM dan Administrators penuh, Users hanya baca. Di folder diwariskan ke isinya. */
static int izin(ntfs_volume *v, ntfs_inode *ni, bool folder)
{
    static const u8 dasar[124] = {1, 0, 4, 0x80, 96, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0, 20, 0, 0, 0, 2, 0, 76, 0, 3, 0, 0, 0, 0, 0, 20, 0, 0xff, 1, 0x1f, 0, 1, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0, 0, 0, 24, 0, 0xff, 1, 0x1f, 0, 1, 2, 0, 0, 0, 0, 0, 5, 32, 0, 0, 0, 0x20, 2, 0, 0,
        0, 0, 24, 0, 0xa9, 0, 0x12, 0, 1, 2, 0, 0, 0, 0, 0, 5, 32, 0, 0, 0, 0x21, 2, 0, 0, 1, 2, 0, 0, 0, 0, 0, 5, 32, 0, 0, 0, 0x20, 2, 0, 0, 1, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0};
    u8 b[124]; memcpy(b, dasar, sizeof b); if (folder) b[29] = b[49] = b[73] = 3; struct SECURITY_CONTEXT s = {0}; s.vol = v; return ntfs_set_ntfs_acl(&s, ni, (const char *)b, sizeof b, 0);
}
static ntfs_inode *buat(ntfs_volume *v, const char *j, bool folder)      /* membuka, atau membuat bersama folder di atasnya */
{
    ntfs_inode *ni = ntfs_pathname_to_inode(v, NULL, j); if (ni) return ni; const char *t = strrchr(j, '/'); char atas[512] = "/"; if (t && t != j) { if ((size_t)(t - j) >= sizeof atas) { errno = ENAMETOOLONG; return NULL; } memcpy(atas, j, (size_t)(t - j)); atas[t - j] = 0; }
    ntfs_inode *d = t && t != j ? buat(v, atas, true) : ntfs_inode_open(v, FILE_root); if (!d) return NULL; ntfschar *u = NULL; int m = ntfs_mbstoucs(t ? t + 1 : j, &u);
    if (m > 0 && m < 256) ni = ntfs_create(d, const_cpu_to_le32(0), u, (u8)m, folder ? S_IFDIR : S_IFREG); free(u); if (ni && izin(v, ni, folder)) { ntfs_inode_close(ni); ni = NULL; } int e = errno; if (ntfs_inode_close(d) && ni) { ntfs_inode_close(ni); ni = NULL; } errno = e; return ni;
}
int nt_tulis(struct volume *w, const char *j, const void *isi, u32 n)
{
    ntfs_inode *ni = buat(w->v, j, false); if (!ni) return -1; if (padat(ni) >= 0 && jadi_biasa(ni)) { ntfs_inode_close(ni); return -1; } ntfs_attr *na = ntfs_attr_open(ni, AT_DATA, AT_UNNAMED, 0); int r = -1; if (na && !ntfs_attr_truncate(na, n)) { u32 o = 0; while (o < n) { s64 s = ntfs_attr_pwrite(na, o, n - o, (const u8 *)isi + o); if (s <= 0) break; o += (u32)s; } if (o == n) r = 0; }
    if (na) ntfs_attr_close(na); ntfs_inode_update_times(ni, NTFS_UPDATE_MCTIME); if (ntfs_inode_close(ni)) r = -1; return r;
}
int nt_hapus(struct volume *w, const char *j)
{
    ntfs_inode *ni = ntfs_pathname_to_inode(w->v, NULL, j); if (!ni) return 0; const char *t = strrchr(j, '/'); char atas[512] = "/"; if (t && t != j) snprintf(atas, sizeof atas, "%.*s", (int)(t - j), j); ntfs_inode *d = ntfs_pathname_to_inode(w->v, NULL, atas); if (!d) { ntfs_inode_close(ni); return -1; }
    ntfschar *u = NULL; int m = ntfs_mbstoucs(t ? t + 1 : j, &u); if (m <= 0) { ntfs_inode_close(ni); ntfs_inode_close(d); return -1; } int r = ntfs_delete(w->v, j, ni, d, u, (u8)m); free(u); return r;      /* ntfs_delete menutup keduanya */
}
int nt_sembunyi(struct volume *w, const char *j) { ntfs_inode *ni = ntfs_pathname_to_inode(w->v, NULL, j); if (!ni) return -1; u32 s = le32_to_cpu(ni->flags) | 2; le32 t = cpu_to_le32(s); int r = ntfs_set_ntfs_attrib(ni, (const char *)&t, 4, 0); return ntfs_inode_close(ni) ? -1 : r; }
/* Semua rekaman MFT dibaca dan klasternya dihitung ulang. ntfs-3g kadang meninggalkan klaster yatim (gagal memindahkan atribut lalu memilih jalan lain); tidak berbahaya, tetapi chkdsk mengeluh. */
s64 nt_rapikan(struct volume *w)
{
    ntfs_volume *v = w->v; s64 n = v->nr_clusters, byte = (n + 7) / 8, yatim = 0, hilang = 0, ganda = 0, rek = v->mft_na->data_size >> v->mft_record_size_bits; u8 *peta = calloc(1, (size_t)byte + 8), *ada = malloc((size_t)byte + 8); MFT_RECORD *m = malloc(v->mft_record_size); s64 hasil = -1;
    if (!peta || !ada || !m || v->lcnbmp_na->data_size < byte || ntfs_attr_pread(v->lcnbmp_na, 0, byte, ada) != byte) goto usai;
    for (s64 i = 0; i < rek; i++)
    {
        if (ntfs_attr_pread(v->mft_na, i << v->mft_record_size_bits, v->mft_record_size, m) != v->mft_record_size) goto usai; if (!ntfs_is_file_record(m->magic) || !(m->flags & MFT_RECORD_IN_USE)) continue; if (ntfs_mst_post_read_fixup((NTFS_RECORD *)m, v->mft_record_size)) goto usai;
        for (u32 o = le16_to_cpu(m->attrs_offset); o + 8 <= le32_to_cpu(m->bytes_in_use);)
        {
            ATTR_RECORD *a = (ATTR_RECORD *)((u8 *)m + o); u32 l = le32_to_cpu(a->length); if (a->type == AT_END) break; if (l < 16 || (l & 7) || o + l > v->mft_record_size) goto usai; o += l; if (!a->non_resident) continue;
            runlist_element *r = ntfs_mapping_pairs_decompress(v, a, NULL); if (!r) goto usai; for (runlist_element *q = r; q->length; q++) if (q->lcn >= 0) for (s64 c = q->lcn; c < q->lcn + q->length; c++) { if (c >= n) { free(r); goto usai; } ganda += peta[c >> 3] >> (c & 7) & 1; peta[c >> 3] |= (u8)(1 << (c & 7)); } free(r);
        }
    }
    for (s64 c = 0; c < n; c++) { int x = ada[c >> 3] >> (c & 7) & 1, y = peta[c >> 3] >> (c & 7) & 1; yatim += x && !y; hilang += !x && y; } fprintf(stderr, "klaster: %lld yatim, %lld belum tercatat, %lld bertumpuk\n", (long long)yatim, (long long)hilang, (long long)ganda);
    if (hilang || ganda || yatim > 4096) { errno = EIO; goto usai; } for (s64 c = 0; c < n; c++) if (ada[c >> 3] >> (c & 7) & 1 && !(peta[c >> 3] >> (c & 7) & 1) && ntfs_bitmap_clear_run(v->lcnbmp_na, c, 1)) goto usai; hasil = yatim;
usai:
    free(peta); free(ada); free(m); return hasil;
}
int nt_akar(struct volume *w) { ntfs_inode *ni = ntfs_inode_open(w->v, FILE_root); if (!ni) return -1; le32 t = const_cpu_to_le32(0x16); int r = ntfs_set_ntfs_attrib(ni, (const char *)&t, 4, 0); return ntfs_inode_close(ni) ? -1 : r; }
int nt_salin(struct volume *w, const char *asal, const char *tujuan)
{
    DIR *d = opendir(asal); if (!d) return -1; struct dirent *e; int jml = 0;
    while (jml >= 0 && (e = readdir(d)))
    {
        char a[1024], t[512]; struct stat s; if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; if (snprintf(a, sizeof a, "%s/%s", asal, e->d_name) >= (int)sizeof a || snprintf(t, sizeof t, "%s/%s", tujuan, e->d_name) >= (int)sizeof t || stat(a, &s)) { jml = -1; break; }
        if (S_ISDIR(s.st_mode)) { int k = nt_salin(w, a, t); jml = k < 0 ? -1 : jml + k; continue; } if (s.st_size > 64 << 20) { jml = -1; break; }
        int f = open(a, O_RDONLY | O_CLOEXEC); u8 *b = malloc((size_t)s.st_size + 1); ssize_t r = -1; if (f >= 0 && b) { r = 0; while (r < s.st_size) { ssize_t q = read(f, b + r, (size_t)(s.st_size - r)); if (q <= 0) break; r += q; } } if (f >= 0) close(f);
        if (r != s.st_size || nt_tulis(w, t, b, (u32)r)) { fprintf(stderr, "salin %s gagal: %s\n", t, strerror(errno)); jml = -1; } else jml++; free(b);
    }
    closedir(d); return jml;
}
struct pengumpul { int (*tiap)(void *, const char *, bool); void *d; int hasil; };
static int terima(void *p, const ntfschar *nama, const int n, const int jenis, const s64 letak, const MFT_REF m, const unsigned dt)
{
    struct pengumpul *q = p; if (jenis == FILE_NAME_DOS) return 0; char *s = NULL; if (ntfs_ucstombs(nama, n, &s, 0) < 0) return -1; int r = !strcmp(s, ".") || !strcmp(s, "..") ? 0 : q->tiap(q->d, s, dt == NTFS_DT_DIR); free(s); return r;
}
int nt_daftar(struct volume *w, const char *j, int (*tiap)(void *, const char *, bool), void *d)
{
    ntfs_inode *ni = ntfs_pathname_to_inode(w->v, NULL, j); if (!ni) return -1; struct pengumpul q = {tiap, d, 0}; s64 o = 0; int r = ntfs_readdir(ni, &o, &q, terima); ntfs_inode_close(ni); return r;
}
