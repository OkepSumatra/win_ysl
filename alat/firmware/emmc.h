#ifndef YSL_EMMC_H
#define YSL_EMMC_H
int emmc_siap(u64 *jumlah);                                    /* menyalakan pengendali dan kartu; 0 = siap, *jumlah = banyaknya blok 512 byte */
int emmc_baca(void *k, u64 blok, u32 n, void *isi);            /* untuk struct fw_disk */
void emmc_tidur(void);                                         /* kembali tidur, seperti yang ditinggalkan bootloader */
#endif
