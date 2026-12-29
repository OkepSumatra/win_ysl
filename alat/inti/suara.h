/* Memutar dan merekam suara lewat prosesor audio (ADSP) Redmi S2: saluran "apr_audio_svc", layanan AFE/ADM/ASM, chip suara PM8953 dan penguat di pin 139.
   arah 0 = speaker, 1 = mikrofon. Semua fungsi menunggu jawaban ADSP, jadi panggil dari satu utas saja. */
#ifndef YSL_SUARA_H
#define YSL_SUARA_H
#include "inti.h"
int  suara_siap(void);                                          /* setelah pas_nyalakan: buka saluran, tunggu layanan siap */
int  suara_jalur(int arah, int nyala);                          /* clock, chip suara, port */
int  suara_buka(int arah, u64 cincin, u32 byte, u64 posisi, u32 laju, u32 saluran);  /* cincin memori yang dibaca/ditulis sendiri oleh ADSP; posisi = 4096 byte: hitungan, letak byte, waktu */
int  suara_jalan(int arah);
int  suara_jeda(int arah);
int  suara_tutup(int arah);
void suara_penguat(int nyala);
void suara_lepas(void);                                         /* tutup semua, sebelum pas_matikan atau melepas driver */
void suara_dengar(void);                                        /* ambil pesan yang tertinggal */
#endif
