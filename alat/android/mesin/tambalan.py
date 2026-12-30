"""Perubahan kecil pada sumber wimlib, diterapkan bangun_mesin.py ke salinannya saat membangun. Berkas asli dari paketnya tidak diubah.
Isinya: {berkas: [(teks lama, teks baru), ...]}; setiap teks lama harus ada tepat satu kali. Kode di sini berlisensi sama dengan wimlib (LGPL 3.0 atau yang lebih baru)."""

# Atribut tambahan (EA) ikut dipasang ke NTFS, terutama $CI.CATALOGHINT: petunjuk katalog tanda tangan untuk ribuan berkas sistem. Tanpa ini Windows tetap jalan, tetapi harus mencari katalognya sendiri.
EA = '''/*
 * Set the extended attributes (EAs) of an inode.  In NTFS each entry carries its
 * own aligned length, including the last one.
 */
static int
ntfs_3g_set_eas(ntfs_inode *ni, const struct wim_inode *inode)
{
	u32 len = 0;
	const void *entries = inode_get_xattrs(inode, &len);
	const void *end = entries + len;
	const struct wim_xattr_entry *entry;
	size_t size = 0;
	int count = 0;
	u8 *buf;
	int ret = 0;

	if (likely(entries == NULL || len == 0))
		return 0;
	for (entry = entries; (const void *)entry < end; entry = xattr_entry_next(entry), count++)
		if (!valid_xattr_entry(entry, end - (const void *)entry))
			return WIMLIB_ERR_INVALID_XATTR;
	buf = CALLOC(1, len + 8 * (size_t)count);
	if (!buf)
		return WIMLIB_ERR_NOMEM;
	for (entry = entries; (const void *)entry < end; entry = xattr_entry_next(entry)) {
		size_t body = entry->name_len + 1 + le16_to_cpu(entry->value_len);
		le32 next = cpu_to_le32(ALIGN(8 + body, 4));

		memcpy(&buf[size], &next, 4);
		buf[size + 4] = entry->flags;
		buf[size + 5] = entry->name_len;
		memcpy(&buf[size + 6], &entry->value_len, 2);
		memcpy(&buf[size + 8], entry->name, body);
		size += le32_to_cpu(next);
	}
	if (ntfs_set_ntfs_ea(ni, (const char *)buf, size, 0)) {
		ERROR_WITH_ERRNO("Failed to set extended attributes on \\"%s\\" in NTFS volume",
				 dentry_full_path(inode_first_extraction_dentry(inode)));
		ret = WIMLIB_ERR_SET_XATTR;
	}
	FREE(buf);
	return ret;
}

/* Set attributes, security descriptor, and timestamps on the NTFS inode @ni.
 */
'''

# Berkas padat (WOF) seperti DISM /Compact. Yang dikecualikan sama: daftar [PrepopulateList] di WimBootCompress.ini milik Windows itu, dan sarang SYSTEM.
PADAT = '''/* ---- compact files (WOF XPRESS8K), see padat.h ---- */
#include "padat.h"
#include "wimlib/pattern.h"
#include "wimlib/textfile.h"
#include "wimlib/scan.h"	/* mangle_pat(), match_pattern_list() */

bool ntfs_3g_padat;	/* set by the caller to store files the way DISM /Compact does */
static const ntfschar wof_name[] = {
	const_cpu_to_le16('W'), const_cpu_to_le16('o'), const_cpu_to_le16('f'), const_cpu_to_le16('C'), const_cpu_to_le16('o'), const_cpu_to_le16('m'),
	const_cpu_to_le16('p'), const_cpu_to_le16('r'), const_cpu_to_le16('e'), const_cpu_to_le16('s'), const_cpu_to_le16('s'), const_cpu_to_le16('e'),
	const_cpu_to_le16('d'), const_cpu_to_le16('D'), const_cpu_to_le16('a'), const_cpu_to_le16('t'), const_cpu_to_le16('a')};
static struct string_list wof_pats;
static bool ntfs_3g_full_pwrite(ntfs_attr *na, u64 offset, size_t size, const u8 *data);
static void *wof_pats_mem;

static int
ntfs_3g_load_patterns(WIMStruct *wim)
{
	const tchar *path = T("/Windows/System32/WimBootCompress.ini");
	struct wim_dentry *dentry = get_dentry(wim, path, WIMLIB_CASE_INSENSITIVE);
	const struct blob_descriptor *blob;
	struct text_file_section sec = {T("PrepopulateList"), &wof_pats};
	void *buf;
	int ret;

	if (!dentry || !(blob = inode_get_blob_for_unnamed_data_stream(dentry->d_inode, wim->blob_table)))
		return WIMLIB_ERR_PATH_DOES_NOT_EXIST;
	ret = read_blob_into_alloc_buf(blob, &buf);
	if (ret)
		return ret;
	ret = load_text_file(path, buf, blob->size, &wof_pats_mem, &sec, 1,
			     LOAD_TEXT_FILE_REMOVE_QUOTES | LOAD_TEXT_FILE_NO_WARNINGS, mangle_pat);
	FREE(buf);
	return ret;
}

static bool
ntfs_3g_can_compact(const struct blob_descriptor *blob, struct wim_inode *inode)
{
	struct wim_dentry *dentry;

	if (blob->size <= 4096 || blob->size > 0x7FFFFFFF ||
	    (inode->i_attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT |
				    FILE_ATTRIBUTE_ENCRYPTED | FILE_ATTRIBUTE_SPARSE_FILE | FILE_ATTRIBUTE_COMPRESSED)))
		return false;
	inode_for_each_extraction_alias(dentry, inode) {
		const tchar *path = dentry_full_path(dentry);

		if (!path || match_pattern_list(path, &wof_pats, MATCH_RECURSIVELY) ||
		    match_path(path, T("/Windows/System32/config/SYSTEM*"), 0))
			return false;
	}
	return true;
}

/* Turn an inode whose WofCompressedData stream is complete into a compact file.  */
static int
ntfs_3g_set_wof(ntfs_inode *ni, u64 size)
{
	const le32 rp[6] = {const_cpu_to_le32(0x80000017), const_cpu_to_le32(16), const_cpu_to_le32(1),
			    const_cpu_to_le32(2), const_cpu_to_le32(1), const_cpu_to_le32(PADAT_ALGORITMA)};
	ntfs_attr *na = ntfs_attr_open(ni, AT_DATA, AT_UNNAMED, 0);
	ntfs_attr_search_ctx *actx;
	int ret;

	if (!na)
		return -1;
	/* One big hole of whole 64 KiB units, all of it "initialized": the layout Windows itself uses.  */
	ret = ntfs_attr_truncate(na, (size + 0xFFFF) & ~(u64)0xFFFF);
	ntfs_attr_close(na);
	if (ret)
		return -1;
	actx = ntfs_attr_get_search_ctx(ni, NULL);
	if (!actx)
		return -1;
	ret = ntfs_attr_lookup(AT_DATA, AT_UNNAMED, 0, CASE_SENSITIVE, 0, NULL, 0, actx);
	if (!ret && actx->attr->non_resident) {
		actx->attr->data_size = actx->attr->initialized_size = cpu_to_sle64(size);
		ntfs_inode_mark_dirty(actx->ntfs_ino);
		ni->data_size = size;
	} else {
		ret = -1;
	}
	ntfs_attr_put_search_ctx(actx);
	if (ret)
		return -1;
	ni->flags |= FILE_ATTR_SPARSE_FILE;
	NInoFileNameSetDirty(ni);
	NInoSetDirty(ni);
	return ntfs_set_ntfs_reparse_data(ni, (const char *)rp, sizeof(rp), 0);
}

/* Store one complete file: its compact stream, or its plain contents if compression would not save a cluster.  */
static int
ntfs_3g_put_file(void *_ctx, const u64 *mft_nos, unsigned n, u64 size, bool compact, const void *data, size_t len)
{
	struct ntfs_3g_apply_ctx *ctx = _ctx;
	int ret = 0;

	for (unsigned i = 0; i < n && !ret; i++) {
		ntfs_inode *ni = ntfs_inode_open(ctx->vol, mft_nos[i]);
		ntfschar *name = compact ? (ntfschar *)wof_name : AT_UNNAMED;
		ntfs_attr *na;

		if (!ni)
			return -1;
		if (compact && ntfs_attr_add(ni, AT_DATA, name, ARRAY_LEN(wof_name), NULL, 0))
			ret = -1;
		na = ret ? NULL : ntfs_attr_open(ni, AT_DATA, name, compact ? ARRAY_LEN(wof_name) : 0);
		if (!na || ntfs_attr_truncate_solid(na, len) || !ntfs_3g_full_pwrite(na, 0, len, data))
			ret = -1;
		if (na)
			ntfs_attr_close(na);
		if (!ret && compact)
			ret = ntfs_3g_set_wof(ni, size);
		if (ntfs_inode_close(ni))
			ret = -1;
	}
	return ret;
}

/* The same for a large file that arrives in pieces; len == 0 ends it.  */
static int
ntfs_3g_put_piece(void *_ctx, const u64 *mft_nos, unsigned n, u64 size, bool compact, u64 offset, const void *data, size_t len)
{
	struct ntfs_3g_apply_ctx *ctx = _ctx;
	int ret = 0;

	for (unsigned i = 0; i < n; i++) {
		if (!ctx->compact_attrs[i]) {
			ntfs_inode *ni = ctx->compact_inodes[i] = ntfs_inode_open(ctx->vol, mft_nos[i]);

			if (!ni || (compact && ntfs_attr_add(ni, AT_DATA, (ntfschar *)wof_name, ARRAY_LEN(wof_name), NULL, 0)) ||
			    !(ctx->compact_attrs[i] = compact ? ntfs_attr_open(ni, AT_DATA, (ntfschar *)wof_name, ARRAY_LEN(wof_name)) : ntfs_attr_open(ni, AT_DATA, AT_UNNAMED, 0)) ||
			    (!compact && ntfs_attr_truncate_solid(ctx->compact_attrs[i], size)))
				return -1;
		}
		if (len) {
			if (!ntfs_3g_full_pwrite(ctx->compact_attrs[i], offset, len, data))
				return -1;
			continue;
		}
		ntfs_attr_close(ctx->compact_attrs[i]);
		ctx->compact_attrs[i] = NULL;
		if (compact && ntfs_3g_set_wof(ctx->compact_inodes[i], size))
			ret = -1;
		if (ntfs_inode_close(ctx->compact_inodes[i]))
			ret = -1;
	}
	return ret;
}

'''

# ntfs-3g: peta bit indeks folder ditulis per 8 byte. Aslinya satu byte, sehingga ukuran "terisi"-nya lebih kecil daripada ukurannya, dan chkdsk menolak indeks folder yang besar (WinSxS/Manifests).
TAMBALAN = {"index.c": [
    ("static int ntfs_ibm_modify(ntfs_index_context *icx, VCN vcn, int set)\n{\n	u8 byte;\n", "static int ntfs_ibm_modify(ntfs_index_context *icx, VCN vcn, int set)\n{\n	u8 word[8];\n"),
    ("	if (ntfs_attr_pread(na, bpos, 1, &byte) != 1) {\n", "	if (ntfs_attr_pread(na, bpos & ~7, 8, word) != 8) {\n"),
    ("		byte |= bit;\n	else\n		byte &= ~bit;\n", "		word[bpos & 7] |= bit;\n	else\n		word[bpos & 7] &= ~bit;\n"),
    ("	if (ntfs_attr_pwrite(na, bpos, 1, &byte) != 1) {\n		ntfs_log_perror(\"Failed to write $Bitmap\");\n", "	if (ntfs_attr_pwrite(na, bpos & ~7, 8, word) != 8) {\n		ntfs_log_perror(\"Failed to write $Bitmap\");\n")],
  "ntfs-3g_apply.c": [
    ('#include <ntfs-3g/security.h>\n', '#include <ntfs-3g/security.h>\n#include <ntfs-3g/ea.h>\n'),
    ('#include "wimlib/security.h"\n', '#include "wimlib/security.h"\n#include "wimlib/xattr.h"\n'),
    ('	supported_features->case_sensitive_filenames  = 1;\n', '	supported_features->case_sensitive_filenames  = 1;\n	supported_features->xattrs                    = 1;\n'),
    ('/* Set attributes, security descriptor, and timestamps on the NTFS inode @ni.\n */\n', EA),
    ('	unsigned num_reparse_inodes;\n	ntfs_inode *ntfs_reparse_inodes[MAX_OPEN_FILES];\n', '	ntfs_inode *compact_inodes[MAX_OPEN_FILES];\n	ntfs_attr *compact_attrs[MAX_OPEN_FILES];\n	u64 compact_mft_nos[MAX_OPEN_FILES];\n	unsigned num_compact;\n\n	unsigned num_reparse_inodes;\n	ntfs_inode *ntfs_reparse_inodes[MAX_OPEN_FILES];\n'),
    ('static int\nntfs_3g_begin_extract_blob_instance(struct blob_descriptor *blob,\n', PADAT + 'static int\nntfs_3g_begin_extract_blob_instance(struct blob_descriptor *blob,\n'),
    ('		ret = WIMLIB_ERR_NTFS_3G;\n		ni = ntfs_3g_open_inode(targets[i].inode, ctx);\n', '		if (ntfs_3g_padat && targets[i].stream->stream_type == STREAM_TYPE_DATA &&\n		    !stream_is_named(targets[i].stream) && ntfs_3g_can_compact(blob, targets[i].inode)) {\n			ctx->compact_mft_nos[ctx->num_compact++] = targets[i].inode->i_mft_no;\n			continue;\n		}\n		ret = WIMLIB_ERR_NTFS_3G;\n		/* An inode must not be opened twice: hand over files still being compressed first.  */\n		if (ntfs_3g_padat && targets[i].inode->i_num_streams > 1 && padat_habis())\n			goto out_cleanup;\n		ni = ntfs_3g_open_inode(targets[i].inode, ctx);\n'),
    ('			goto out_cleanup;\n	}\n	ret = 0;\n	goto out;\n', '			goto out_cleanup;\n	}\n	ret = 0;\n	if (ctx->num_compact && padat_mulai(blob->size, ctx->compact_mft_nos, ctx->num_compact)) {\n		ret = WIMLIB_ERR_NTFS_3G;\n		goto out_cleanup;\n	}\n	goto out;\n'),
    ('	if (ctx->reparse_ptr)\n		ctx->reparse_ptr = mempcpy(ctx->reparse_ptr, chunk, size);\n	return 0;\n', '	if (ctx->num_compact && padat_isi(chunk, size))\n		goto err;\n\n	if (ctx->reparse_ptr)\n		ctx->reparse_ptr = mempcpy(ctx->reparse_ptr, chunk, size);\n	return 0;\n'),
    ('	/* Extend sparse attributes to their final size. */\n', '	if (ctx->num_compact && padat_tutup()) {\n		ERROR_WITH_ERRNO("Error writing compact file to NTFS volume");\n		ret = WIMLIB_ERR_NTFS_3G;\n		goto out;\n	}\n\n	/* Extend sparse attributes to their final size. */\n'),
    ('	/* Extract blobs.  */\n	struct read_blob_callbacks cbs = {\n', '	if (ntfs_3g_padat && (ntfs_3g_load_patterns(ctx->common.wim) ||\n			      padat_siap(&(struct padat_hasil){ctx, ntfs_3g_put_file, ntfs_3g_put_piece}))) {\n		ERROR("Cannot prepare compact files");\n		ret = WIMLIB_ERR_NTFS_3G;\n		goto out_unmount;\n	}\n\n	/* Extract blobs.  */\n	struct read_blob_callbacks cbs = {\n'),
    ('	ret = extract_blob_list(&ctx->common, &cbs);\n', '	ret = extract_blob_list(&ctx->common, &cbs);\n	if (!ret && ntfs_3g_padat && padat_habis()) {\n		ERROR_WITH_ERRNO("Error writing compact file to NTFS volume");\n		ret = WIMLIB_ERR_NTFS_3G;\n	}\n'),
    ('	ctx->num_open_inodes = 0;\n\n	ctx->any_sparse_attrs = false;\n', '	ctx->num_open_inodes = 0;\n	ctx->num_compact = 0;\n\n	ctx->any_sparse_attrs = false;\n'),
    ('	/* Timestamps  */\n	ret = ntfs_3g_set_timestamps(ni, inode);\n', '	/* Extended attributes  */\n	ret = ntfs_3g_set_eas(ni, inode);\n	if (ret)\n		return ret;\n\n	/* Timestamps  */\n	ret = ntfs_3g_set_timestamps(ni, inode);\n')]}
