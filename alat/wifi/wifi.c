/* Lihat wifi.h. */
#include "wifi.h"
#define __packed __attribute__((packed))
#define ETH_ALEN 6
#define BIT(n) (1u << (n))
typedef _Bool bool; typedef signed char s8;
#include "hal_wcn36xx.h"
enum { B_DOT11AC = 2, B_CARI = 10, B_HEMAT = 13 };      /* bit kemampuan yang dipakai */

/* ---------------- tegangan, lewat prosesor daya (RPM) ---------------- */
static struct smd rpm; static u32 rpm_no;
static int rpm_minta(u32 jenis, u32 id, u32 k1, u32 v1, u32 k2, u32 v2, u32 k3, u32 v3) {        /* sampai tiga pasang kunci-nilai; kunci 0 = tidak dipakai */
    u32 p[16] = {0x00716572, 0, ++rpm_no, 0, jenis, id, 0, k1, 4, v1, k2, 4, v2, k3, 4, v3}, n = k3 ? 9 : k2 ? 6 : 3, r[64]; u8 sampah[256];
    if (!rpm.n) { u8 *m = h_peta(0x00060000, 0x1000); if (!m) return -1; rpm.tinfo = m; rpm.rinfo = m + 44; rpm.tx = m + 0x800; rpm.rx = m + 0xC00; rpm.n = 1024; rpm.kata = 1;
        h_log("rpm: saluran %d/%d\n", rd(rpm.tinfo), rd(rpm.rinfo)); if (smd_sambung(&rpm)) { rpm.n = 0; return -2; } }                    /* bootloader menutupnya, jadi selalu dibuka lagi (kebiasaan chip ini) */
    while (smd_terima(&rpm, sampah, sizeof sampah)) ;
    p[1] = 20 + 4 * n; p[6] = 4 * n; if (smd_kirim(&rpm, p, 28 + 4 * n, NULL, 0)) return -3;
    for (u64 b = h_waktu() + 500000; h_waktu() < b; h_tunda(100)) { int m = smd_terima(&rpm, r, sizeof r); if (m < 8) continue;
        for (int i = 2; 4 * i + 8 <= m; i += 2 + (int)(r[i + 1] + 3) / 4) if (r[i] == 0x00727265) { h_log("rpm: %x %d ditolak\n", jenis, id); return -4; }
        return 0; }
    h_log("rpm: %x %d tidak dijawab\n", jenis, id); return -5;
}
#define SWEN 0x6E657773u
#define UV   0x7675u
#define MA   0x616Du
#define VLVL 0x6C766C76u
#define SMPA 0x61706D73u
#define LDOA 0x616F646Cu
#define CLKA 0x616B6C63u
static int daya(int nyala) {      /* angka dari device tree HP: MX turbo, CX nominal ke atas, L5/L7 1,8 V, L19 1,3 V, L9 3,3 V */
    int r = 0;
    if (nyala) { r |= rpm_minta(SMPA, 7, VLVL, 384, 0, 0, 0, 0); r |= rpm_minta(SMPA, 2, VLVL, 384, 0, 0, 0, 0); r |= rpm_minta(LDOA, 5, SWEN, 1, UV, 1800000, MA, 10); }
    r |= rpm_minta(LDOA, 7, SWEN, nyala, UV, 1800000, MA, nyala ? 10 : 0);
    r |= rpm_minta(LDOA, 19, SWEN, nyala, UV, 1300000, MA, nyala ? 100 : 0);
    r |= rpm_minta(LDOA, 9, SWEN, nyala, UV, 3300000, MA, nyala ? 515 : 0);
    return r;
}
static void lihat_daya(const char *n) {
    static const struct { char nama[4]; u16 blok; } b[] = {{"S2", 0x17}, {"S7", 0x26}, {"L5", 0x44}, {"L7", 0x46}, {"L9", 0x48}, {"L19", 0x52}};
    h_log("daya %s:", n);
    for (u32 i = 0; i < 6; i++) { int s = spmi_siap(1, b[i].blok); h_log("  %s %02x %02x%02x %02x", b[i].nama, spmi_baca(s, 8), spmi_baca(s, 0x40), spmi_baca(s, 0x41), spmi_baca(s, 0x46)); }
    h_log("\n");
}

/* ---------------- chip radio dan kristalnya ---------------- */
#define PMU     0x0A21B000u
#define P_CFG   0x1004
#define P_CADANG 0x1088
#define P_IRIS  0x1134
static int tunggu_nol(u8 *a, u32 bit) { for (int i = 0; i < 20000; i++) { if (!(rd(a) & bit)) return 0; h_tunda(5); } return -1; }
static int radio_ulang(u8 *c, u32 v) { wr(c, v | 1 << 7); int r = tunggu_nol(c, 1 << 8); wr(c, v & ~(1u << 7)); return r; }
static int kenal(u32 id) { static const u16 d[] = {0x0200, 0x0300, 0x0400, 0x5111, 0x5112, 0x9101, 0x9110, 0x8110}; for (u32 i = 0; i < 8; i++) if (d[i] == id) return 1; return 0; }
static u32 radio_siap(void) {      /* nomor chip radio; 0 = tidak menjawab */
    u8 *p = h_peta(PMU, 0x3000), *c = p + P_CFG; if (!p) return 0;
    wr(p + P_CADANG, rd(p + P_CADANG) | 1 << 25);               /* data kalibrasi dikirim lewat saluran pesan */
    wr(c, 0); u32 v = 1 << 5 | 1 << 4, id = 0; wr(c, v); radio_ulang(c, v);
    for (int i = 0; i < 6 && !id; i++) {
        wr(p + P_IRIS, (rd(p + P_IRIS) & 0xFFFF) | 4); wr(c, v | 1 << 9); if (tunggu_nol(c, 1 << 10)) h_log("radio: baca nomor macet\n");
        u32 r = rd(p + P_IRIS); if (kenal(r >> 16)) id = r >> 16; else { h_log("radio: jawaban %08x\n", r); wr(c, v); radio_ulang(c, v); }
    }
    wr(c, v); if (id && id >> 14 == 0) v |= 3 << 1;             /* WCN3660/3680: kristal 48 MHz sendiri; yang lain memakai 19,2 MHz dari chip daya */
    wr(c, v); radio_ulang(c, v);
    wr(c, v | 1 << 3); if (tunggu_nol(c, 1 << 6)) h_log("radio: pengaturan kristal macet\n");
    v &= ~(1u << 5); wr(c, v);
    if (!(v & 6) && rpm_minta(CLKA, 5, SWEN, 1, 0, 0, 0, 0)) h_log("radio: clock 19,2 MHz ditolak\n");
    h_tunda(20000); h_log("radio: WCN nomor %04x, kristal %d MHz, pmu %x\n", id, v & 6 ? 48 : 19, rd(c)); return id;
}

/* ---------------- pesan ke firmware ---------------- */
static void kabari(struct wifi *w, int n) {
    u32 j = w->pesan[0] & 0xFFFF; w->n_kabar++;
    if (j == WCN36XX_HAL_SCAN_OFFLOAD_IND) { u32 t = w->pesan[2]; if (t != WCN36XX_HAL_SCAN_IND_FOREIGN_CHANNEL && t != WCN36XX_HAL_SCAN_IND_STARTED && t != WCN36XX_HAL_SCAN_IND_RESTARTED) w->cari = 0; }
    if (w->kabar) w->kabar(w->k, j, (u8 *)(w->pesan + 2), (u32)n - 8);
}
int wifi_tanya(struct wifi *w, u32 n, u32 ms) {
    u32 j = w->pesan[0] & 0xFFFF; w->pesan[1] = n;
    if (smd_kirim(&w->hal, w->pesan, n, NULL, 0)) { w->bisu++; h_log("wifi: pesan %d tidak terkirim\n", j); return -1; }
    for (u64 a = h_waktu(), b = a + (u64)ms * 1000; h_waktu() < b;) {
        int r = smd_terima(&w->hal, w->pesan, sizeof w->pesan); if (r < 8) { h_tunda(h_waktu() < a + 2000 ? 100 : 1000); continue; }
        if ((w->pesan[0] & 0xFFFF) != j + 1) { kabari(w, r); continue; }
        w->bisu = 0; return r;                        /* panjang jawaban */
    }
    w->bisu++; h_log("wifi: pesan %d tidak dijawab\n", j); return -2;
}
static int tanya(struct wifi *w, void *m, u32 n, const char *nama) {      /* jawaban yang diawali status */
    struct wcn36xx_hal_msg_header *h = m; (void)h; memcpy(w->pesan, m, n); int r = wifi_tanya(w, n, 3000); if (r < 0) return r;
    u32 s = r >= 12 ? w->pesan[2] : 0; if (s) h_log("wifi: %s ditolak firmware (%d)\n", nama, s); return (int)s;
}
#define PESAN(v, jenis) memset(&v, 0, sizeof v); v.header.msg_type = jenis; v.header.len = sizeof v

static int atur_mulai(struct wifi *w, const u8 *nv, u32 nnv) {          /* saluran WCNSS_CTRL: versi, lalu data kalibrasi radio */
    u32 m[4 + 768], h[70]; int r, cbc = 0, ok = -1;
    if (smd_buka(&w->atur, 4, 6, "WCNSS_CTRL", 17, 5000)) return -10;
    m[0] = 0x01000000; m[1] = 8; smd_kirim(&w->atur, m, 8, NULL, 0); m[0] = 0x01000009; smd_kirim(&w->atur, m, 8, NULL, 0);
    for (u64 b = h_waktu() + 3000000; h_waktu() < b && ok;) { r = smd_terima(&w->atur, h, sizeof h - 4); if (r < 8) { h_tunda(500); continue; }
        if (h[0] == 0x01000001) { h_log("wcnss: versi %08x\n", h[2]); w->versi = h[2]; ok = 0; } }
    if (ok) { h_log("wcnss: tidak menjawab\n"); return -11; }
    nv += 4; nnv -= 4;                                /* 4 byte pertama bukan bagian datanya */
    for (u32 i = 0, k = 0; i < nnv; i += 3072, k++) { u32 l = nnv - i < 3072 ? nnv - i : 3072;
        m[0] = 0x01000002; m[1] = 16 + l; m[2] = k | (i + l >= nnv) << 16; m[3] = l; memcpy(m + 4, nv + i, l);
        if ((r = smd_kirim(&w->atur, m, 16 + l, NULL, 0)) != 0) { h_log("wcnss: data kalibrasi bagian %d gagal (%d)\n", k, r); return -12; } }
    u64 a = h_waktu(); ok = -1;
    for (u64 b = a + 12000000; h_waktu() < b && (ok || cbc);) { r = smd_terima(&w->atur, h, sizeof h - 4); if (r < 8) { h_tunda(500); continue; }
        if (h[0] == 0x01000003) { ok = 0; cbc = (h[2] & 0xFF) == 2; h_log("wcnss: data kalibrasi diterima, status %d\n", h[2] & 0xFF); }
        else if (h[0] == 0x0100000C) { cbc = 0; h_log("wcnss: kalibrasi awal selesai dalam %d ms\n", (u32)((h_waktu() - a) / 1000)); }
        else if (h[0] == 0x0100000A) { ((u8 *)h)[r] = 0; h_log("wcnss: %s\n", (char *)(h + 2)); }
        else h_log("wcnss: pesan %x\n", h[0]); }
    if (ok || cbc) { h_log("wcnss: kalibrasi tidak selesai\n"); return -13; }
    return 0;
}

static const u16 setelan[][2] = {      /* wcn36xx_cfg_vals; yang lebih besar dari 65535 ditulis terpisah */
    {WCN36XX_HAL_CFG_CURRENT_TX_ANTENNA, 1}, {WCN36XX_HAL_CFG_CURRENT_RX_ANTENNA, 1}, {WCN36XX_HAL_CFG_LOW_GAIN_OVERRIDE, 0}, {WCN36XX_HAL_CFG_POWER_STATE_PER_CHAIN, 785}, {WCN36XX_HAL_CFG_CAL_PERIOD, 5}, {WCN36XX_HAL_CFG_CAL_CONTROL, 1},
    {WCN36XX_HAL_CFG_PROXIMITY, 0}, {WCN36XX_HAL_CFG_NETWORK_DENSITY, 3}, {WCN36XX_HAL_CFG_MAX_MEDIUM_TIME, 6000}, {WCN36XX_HAL_CFG_MAX_MPDUS_IN_AMPDU, 64}, {WCN36XX_HAL_CFG_RTS_THRESHOLD, 2347}, {WCN36XX_HAL_CFG_SHORT_RETRY_LIMIT, 15},
    {WCN36XX_HAL_CFG_LONG_RETRY_LIMIT, 15}, {WCN36XX_HAL_CFG_FRAGMENTATION_THRESHOLD, 8000}, {WCN36XX_HAL_CFG_DYNAMIC_THRESHOLD_ZERO, 5}, {WCN36XX_HAL_CFG_DYNAMIC_THRESHOLD_ONE, 10}, {WCN36XX_HAL_CFG_DYNAMIC_THRESHOLD_TWO, 15}, {WCN36XX_HAL_CFG_FIXED_RATE, 0},
    {WCN36XX_HAL_CFG_RETRYRATE_POLICY, 4}, {WCN36XX_HAL_CFG_RETRYRATE_SECONDARY, 0}, {WCN36XX_HAL_CFG_RETRYRATE_TERTIARY, 0}, {WCN36XX_HAL_CFG_FORCE_POLICY_PROTECTION, 5}, {WCN36XX_HAL_CFG_FIXED_RATE_MULTICAST_24GHZ, 1}, {WCN36XX_HAL_CFG_FIXED_RATE_MULTICAST_5GHZ, 5},
    {WCN36XX_HAL_CFG_DEFAULT_RATE_INDEX_5GHZ, 5}, {WCN36XX_HAL_CFG_MAX_BA_SESSIONS, 40}, {WCN36XX_HAL_CFG_PS_DATA_INACTIVITY_TIMEOUT, 200}, {WCN36XX_HAL_CFG_PS_ENABLE_BCN_FILTER, 1}, {WCN36XX_HAL_CFG_PS_ENABLE_RSSI_MONITOR, 1}, {WCN36XX_HAL_CFG_NUM_BEACON_PER_RSSI_AVERAGE, 20},
    {WCN36XX_HAL_CFG_STATS_PERIOD, 10}, {WCN36XX_HAL_CFG_CFP_MAX_DURATION, 30000}, {WCN36XX_HAL_CFG_FRAME_TRANS_ENABLED, 0}, {WCN36XX_HAL_CFG_BA_THRESHOLD_HIGH, 128}, {WCN36XX_HAL_CFG_MAX_BA_BUFFERS, 2560}, {WCN36XX_HAL_CFG_DYNAMIC_PS_POLL_VALUE, 0},
    {WCN36XX_HAL_CFG_TX_PWR_CTRL_ENABLE, 1}, {WCN36XX_HAL_CFG_ENABLE_CLOSE_LOOP, 1}, {WCN36XX_HAL_CFG_ENABLE_LPWR_IMG_TRANSITION, 0}, {WCN36XX_HAL_CFG_BTC_STATIC_LEN_LE_WLAN, 30000}, {WCN36XX_HAL_CFG_MAX_ASSOC_LIMIT, 10}, {WCN36XX_HAL_CFG_ENABLE_MCC_ADAPTIVE_SCHEDULER, 0},
    {WCN36XX_HAL_CFG_ENABLE_DYNAMIC_RA_START_RATE, 133}, {WCN36XX_HAL_CFG_LINK_FAIL_TX_CNT, 1000}};

static int hal_mulai(struct wifi *w, const u8 *nv, u32 nnv) {
    if (smd_buka(&w->hal, 4, 6, "WLAN_CTRL", 17, 10000)) return -20;
    nv += 4; nnv -= 4;
    for (u32 i = 0, k = 0; i < nnv; i += 3072, k++) { u32 l = nnv - i < 3072 ? nnv - i : 3072; struct wcn36xx_hal_nv_img_download_req_msg m;
        PESAN(m, WCN36XX_HAL_DOWNLOAD_NV_REQ); m.frag_number = (u16)k; m.last_fragment = i + l >= nnv; m.nv_img_buffer_size = l; memcpy(w->pesan, &m, sizeof m); memcpy((u8 *)w->pesan + sizeof m, nv + i, l);
        int r = wifi_tanya(w, sizeof m + l, 3000); if (r < 12 || w->pesan[2]) { h_log("wifi: data kalibrasi bagian %d ditolak (%d, %d)\n", k, r, w->pesan[2]); return -21; } }
    struct wcn36xx_hal_mac_start_req_msg s; PESAN(s, WCN36XX_HAL_START_REQ); s.params.type = DRIVER_TYPE_PRODUCTION; u32 n = sizeof s, *p = w->pesan + n / 4;
    for (u32 i = 0; i <= sizeof setelan / sizeof *setelan; i++) { int akhir = i == sizeof setelan / sizeof *setelan; *p++ = (akhir ? WCN36XX_HAL_CFG_BTC_STATIC_LEN_LE_BT : setelan[i][0]) | 4 << 16; *p++ = 0; *p++ = akhir ? 120000 : setelan[i][1]; n += 12; }
    s.params.len = n - sizeof s; memcpy(w->pesan, &s, sizeof s); int r = wifi_tanya(w, n, 5000); if (r < 0) return -22;
    struct wcn36xx_hal_mac_start_rsp_msg *j = (void *)w->pesan; if (j->start_rsp_params.status) { h_log("wifi: mulai ditolak (%d)\n", j->start_rsp_params.status); return -23; }
    j->start_rsp_params.crm_version[63] = j->start_rsp_params.wlan_version[63] = 0;
    h_log("wifi: firmware %d.%d.%d.%d, %d stasiun, %d jaringan, \"%s\" \"%s\"\n", j->start_rsp_params.version.major, j->start_rsp_params.version.minor, j->start_rsp_params.version.version, j->start_rsp_params.version.revision, j->start_rsp_params.stations, j->start_rsp_params.bssids, (char *)j->start_rsp_params.wlan_version, (char *)j->start_rsp_params.crm_version);
    struct wcn36xx_hal_feat_caps_msg f; PESAN(f, WCN36XX_HAL_FEATURE_CAPS_EXCHANGE_REQ); f.feat_caps[0] = 1u << B_HEMAT; memcpy(w->pesan, &f, sizeof f);
    if (wifi_tanya(w, sizeof f, 3000) >= (int)sizeof f) { for (int i = 0; i < 4; i++) w->kemampuan[i] = w->pesan[2 + i]; h_log("wifi: kemampuan %08x %08x %08x %08x\n", w->kemampuan[0], w->kemampuan[1], w->kemampuan[2], w->kemampuan[3]); }
    return 0;
}

/* ---------------- cincin DMA (DXE) ---------------- */
#define DXE_BASIS 0x0A202000u
#define CCU_BASIS 0x0A204000u
#define SAH   1u
#define AKHIR (1u << 3)
#define SELA  (1u << 17)                                 /* beri tahu kalau selesai */
#define C_TERIMA_DATA (SAH | 3 << 1 | AKHIR | 1 << 5 | 1 << 8 | 6 << 9 | 5 << 13 | 1 << 17 | 1 << 20)
#define C_TERIMA_ATUR (SAH | 3 << 1 | AKHIR | 1 << 5 | 1 << 8 | 8 << 9 | 6 << 13 | 1 << 17 | 1 << 20)
#define C_KIRIM(b, p) (SAH | 2 << 1 | 1 << 6 | (b) << 9 | (p) << 13 | 1 << 20 | 1 << 21)      /* bagian pertama (kepala); bagian terakhir ditambah AKHIR | SELA */
#define S_TERIMA(b, p, s) (1u | 3 << 1 | 1 << 3 | 1 << 5 | 1 << 8 | (b) << 9 | (p) << 13 | 7 << 17 | 3 << 20 | (s) << 22 | 1 << 26 | 1u << 31)
#define S_KIRIM(b, p, s)  (1u | 2 << 1 | 1 << 3 | 1 << 6 | 1 << 8 | (b) << 9 | (p) << 13 | 7 << 17 | 3 << 20 | (s) << 22 | 1 << 26 | 1u << 31)
#define HAL 4096u                                       /* satu penampung terima */
#define ISI_HAL 0xF20u
static int cincin_buat(struct cincin *c, u32 n, u32 kendali, u32 antrian, int terima) {
    u64 f; if (!c->d) { u8 *v = h_ram_dma(32 * n, &f); if (!v) return -1; c->d = (volatile u32 *)v; c->fisik = (u32)f; } c->n = n; c->i = c->belakang = 0;      /* dinyalakan lagi: RAM yang lama dipakai ulang */
    for (u32 i = 0; i < n; i++) { volatile u32 *d = c->d + 8 * i; for (int j = 0; j < 8; j++) d[j] = 0;
        d[4] = c->fisik + 32 * ((i + 1) % n);
        if (terima) { static u8 *sisa; static u32 fs, ns; if (!c->buf[i]) { if (!ns) { sisa = h_ram_dma(16 * HAL, &f); if (!sisa) return -2; fs = (u32)f; ns = 16; }
            c->buf[i] = sisa; c->fbuf[i] = fs; sisa += HAL; fs += HAL; ns--; } d[2] = antrian; d[3] = c->fbuf[i]; }
        else { d[3] = antrian; if (i & 1 && !c->buf[i / 2]) { c->buf[i / 2] = h_ram_dma(HAL / 2, &f); if (!c->buf[i / 2]) return -3; c->fbuf[i / 2] = (u32)f; } }      /* dua keterangan per bingkai, satu penampung 2 KB: kepala 40 byte, lalu bingkainya di 64 */
        d[0] = kendali; }
    return 0;
}
static int cincin_siap(struct wifi *w) {
    w->dxe = h_peta(DXE_BASIS, 0x1000); w->ccu = h_peta(CCU_BASIS, 0x2000); if (!w->dxe || !w->ccu) return -30;
    wr(w->dxe, 0x5C89); wr(w->ccu + 0x10DC, (1 << 3 | 1 << 1) << 16 | 1 | 1 << 4);
    if (cincin_buat(&w->kd, 2 * N_KIRIM_DATA, 0, 6, 0) || cincin_buat(&w->ka, 2 * N_KIRIM_ATUR, 0, 6, 0) || cincin_buat(&w->td, N_TERIMA_DATA, C_TERIMA_DATA, 0xB, 1) || cincin_buat(&w->ta, N_TERIMA_ATUR, C_TERIMA_ATUR, 4, 1)) { h_log("wifi: RAM untuk DMA tidak cukup\n"); return -31; }
    sinkron();
    wr(w->dxe + 0x41C, w->kd.fisik); wr(w->dxe + 0x414, 6);
    wr(w->dxe + 0x51C, w->ka.fisik); wr(w->dxe + 0x514, 6);
    wr(w->dxe + 0x45C, w->td.fisik); wr(w->dxe + 0x44C, 0xB); wr(w->dxe + 0x454, w->td.d[4]); wr(w->dxe + 0x440, S_TERIMA(6, 5, 1));
    wr(w->dxe + 0x4DC, w->ta.fisik); wr(w->dxe + 0x4CC, 4);   wr(w->dxe + 0x4D4, w->ta.d[4]); wr(w->dxe + 0x4C0, S_TERIMA(8, 6, 3));
    wifi_interupsi(w, 1); return 0;
}

static u32 balik(u32 x) { return x >> 24 | (x >> 8 & 0xFF00) | (x << 8 & 0xFF0000) | x << 24; }
static void uraikan(struct wifi *w, const u8 *asal) {        /* kepala 76 byte dari perangkat keras (urutan byte terbalik), lalu bingkainya */
    static u64 salinan[HAL / 8]; const volatile u64 *q = (const volatile u64 *)asal; u8 *p = (u8 *)salinan; u32 b[19], i;      /* RAM DMA tidak disimpan di cache: diambil sekali, 8 byte sekaligus */
    for (i = 0; i < 10; i++) salinan[i] = q[i]; for (i = 0; i < 19; i++) b[i] = balik(((u32 *)salinan)[i]);
    u32 off_data = b[3] >> 7 & 0x1FF, off_kep = b[3] >> 16 & 0xFF, n_kep = b[3] >> 24, n = b[4] >> 16, asf = b[18] >> 31, esf = b[18] >> 30 & 1, lsf = b[18] >> 29 & 1; struct bingkai k; memset(&k, 0, sizeof k);
    w->n_terima++;
    u32 awal = asf && !esf ? off_data : off_kep;                /* lanjutan A-MSDU tidak berkepala */
    if (off_data <= off_kep || n < n_kep || off_kep < 76 || awal + n > ISI_HAL) { w->n_rusak++; return; }
    for (i = 10; 8 * i < awal + n; i++) salinan[i] = q[i];
    k.isi = p + awal; k.panjang = n; k.a_msdu = (u8)asf; k.akhir = (u8)(lsf | esf << 1);
    k.dbm = -(s32)(100 - (b[7] >> 24)); k.hasil_cari = b[0] >> 12 & 1; k.kanal = (b[0] >> 11 & 1) << 4 | (b[0] >> 13 & 0xF); if (!k.hasil_cari || (b[17] >> 24 & 3) == 1) k.kanal &= 0x1F; else k.kanal |= 0x100;
    k.laju = b[6] >> 23; k.sta = (u8)(b[5] >> 8);
    if (w->terima) w->terima(w->k, &k);
}
static int terima_cincin(struct wifi *w, struct cincin *c, u32 kendali, u32 bit, u32 saluran) {
    int n = 0; u32 s = rd(w->dxe + saluran + 4);
    wr(w->dxe + 0x30, bit); if (s & 1 << 14) { wr(w->dxe + 0x3C, bit); h_log("wifi: galat DMA terima %x\n", s); } if (s & 1 << 15) wr(w->dxe + 0x38, bit); if (s & 1 << 13) wr(w->dxe + 0x34, bit);
    for (; n < (int)c->n; n++) { volatile u32 *d = c->d + 8 * c->i; if (rd(d) & SAH) break;
        uraikan(w, c->buf[c->i]); sinkron(); wr(d, kendali); c->i = (c->i + 1) % c->n; }
    if (n) wr(w->dxe + 4, bit);
    return n;
}
int wifi_kerja(struct wifi *w) {
    int n = 0, r;
    if (w->dxe) { n += terima_cincin(w, &w->ta, C_TERIMA_ATUR, 1 << 3, 0x4C0); n += terima_cincin(w, &w->td, C_TERIMA_DATA, 1 << 1, 0x440); }
    while (w->hal.n && (r = smd_terima(&w->hal, w->pesan, sizeof w->pesan)) >= 8) { kabari(w, r); n++; }
    return n;
}

/* ---------------- menyalakan semuanya ---------------- */
void wifi_alasan(void) { u32 n; const char *s = smem_cari(4, 422, &n); if (!s) s = smem_cari(0, 422, &n); if (s) h_log("wcnss: alasan jatuh \"%s\"\n", s); }
int wifi_nyalakan(struct wifi *w, const struct fw_kepala *fw, u64 fisik_meta, const u8 *nv, u32 nnv) {
    int r; if (smem_siap()) return -1;
    lihat_daya("awal"); if ((r = daya(1)) != 0) { h_log("wifi: permintaan daya %d\n", r); return -2; } h_tunda(5000); lihat_daya("nyala");
    for (u32 p = 76; p <= 80; p++) pin_atur(p, 2 << 6 | 1 << 2 | 3);
    if (!(w->chip = radio_siap())) return -3;
    smd_bersih(4); if ((r = pas_nyalakan(fw, fisik_meta)) != 0) return -4;
    if ((r = atur_mulai(w, nv, nnv)) != 0) { wifi_alasan(); smd_daftar(4); return r; }
    if ((r = hal_mulai(w, nv, nnv)) != 0 || (r = cincin_siap(w)) != 0) return r;
    struct wcn36xx_hal_add_sta_self_req m; PESAN(m, WCN36XX_HAL_ADD_STA_SELF_REQ); memcpy(m.self_addr, w->mac, 6); if ((r = tanya(w, &m, sizeof m, "alamat sendiri")) != 0) return -40;
    struct wcn36xx_hal_add_sta_self_rsp_msg *j = (void *)w->pesan; w->sta_diri = j->self_sta_index; w->dpu_diri = j->dpu_index; w->ttd_diri = j->dpu_signature; w->siap = 1;
    h_log("wifi: siap, stasiun %d, dpu %d, tanda %d\n", w->sta_diri, w->dpu_diri, w->ttd_diri); return 0;
}
void wifi_matikan(struct wifi *w) {
    u64 g = h_gembok(); int hidup = w->siap; w->siap = 0; h_buka_gembok(g);      /* sesudah ini tidak ada lagi yang menyentuh register pengirim, walau antrean Windows masih berjalan */
    if (hidup) { struct wcn36xx_hal_mac_stop_req_msg m; PESAN(m, WCN36XX_HAL_STOP_REQ); m.stop_req_params.reason = HAL_STOP_TYPE_RF_KILL; tanya(w, &m, sizeof m, "berhenti"); }
    if (w->dxe) wr(w->dxe, 0x5C89);
    smd_tutup(&w->hal); smd_tutup(&w->atur); h_tunda(20000); pas_matikan(6); daya(0);
}

int wifi_cari(struct wifi *w, const u8 *kanal, u32 n, const u8 *nama, u32 nnama) {
    struct wcn36xx_hal_start_scan_offload_req_msg *m = (void *)w->pesan; static const u8 dua[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
    if (!n) { kanal = dua; n = sizeof dua; }
    memset(m, 0, sizeof *m); m->header.msg_type = WCN36XX_HAL_START_SCAN_OFFLOAD_REQ; m->scan_type = WCN36XX_HAL_SCAN_TYPE_ACTIVE; m->min_ch_time = 30; m->max_ch_time = 100; m->scan_hidden = 1; memcpy(m->mac, w->mac, 6);
    m->bss_type = WCN36XX_HAL_INFRASTRUCTURE_MODE; m->num_channel = (u8)n; memcpy(m->channels, kanal, n);
    if (nnama) { m->num_ssid = 1; m->ssids[0].length = (u8)nnama; memcpy(m->ssids[0].ssid, nama, nnama); }
    w->cari = 1; int r = wifi_tanya(w, sizeof *m - WCN36XX_MAX_SCAN_IE_LEN, 3000); if (r < 0 || (r >= 12 && w->pesan[2])) { h_log("wifi: mencari ditolak (%d, %d)\n", r, w->pesan[2]); w->cari = 0; return -1; }
    return 0;
}

/* ---------------- mengirim ---------------- */
u32 wifi_ruang(struct wifi *w) { u32 n = 0; for (; n < N_KIRIM_DATA; n++) { volatile u32 *d = w->kd.d + 16 * ((w->kd.i + n) % N_KIRIM_DATA); if ((rd(d) | rd(d + 8)) & SAH) break; } return n; }
int wifi_kirim(struct wifi *w, const void *kepala, u32 nk, const void *isi, u32 n, int bersandi, u32 tid) {
    const u8 *k = kepala; int data = (k[0] & 0x0C) == 8, qos = data && (k[0] & 0x80), kosong = data && (k[0] & 0x40), banyak = k[4] & 1; struct cincin *c = data ? &w->kd : &w->ka;
    if (nk + n > HAL / 2 - 64) return -2;
    u64 tadi = h_gembok(); if (!wifi_boleh(w, k, bersandi)) { h_buka_gembok(tadi); return -2; } u32 slot = c->i, s = c->n / 2; volatile u32 *d = c->d + 16 * slot; u8 *b = c->buf[slot]; if ((rd(d) | rd(d + 8)) & SAH) { w->n_penuh++; h_buka_gembok(tadi); return -1; }
    u32 antri, laju, sta, dpu, ttd = 0, urut = qos ? 2 : 1;                     /* nomor urut diisi perangkat keras */
    if (data) { sta = w->ap.sta; dpu = w->ap.dpu; ttd = w->ap.ttd; } else { sta = w->sta_diri; dpu = w->dpu_diri; }
    if (!data) { antri = banyak ? 0xA : 9; laju = 2; tid = 7; bersandi &= 2; } else if (kosong) { antri = 9; laju = 3; if (qos) urut = 0; } else { antri = qos ? tid : 0; laju = 0; if (!qos) tid = 0; }
    u32 h[10] = {25u << 24 | ttd << 21 | (u32)(banyak ? 1 : 0) << 7 | (u32)(bersandi >> 1 & 1) << 5 | (u32)!(bersandi & 1) << 3, 0, 0, nk << 24 | 40 << 16 | (40 + nk) << 7, (nk + n) << 16 | urut << 12 | tid << 8, dpu << 24 | sta << 16 | (u32)(banyak ? 1 : 0) << 14 | laju << 12 | antri << 7, 0xBDBDBDBD};
    for (int i = 0; i < 10; i++) wr(b + 4 * i, balik(h[i]));
    memcpy(b + 64, kepala, nk); if (n) memcpy(b + 64 + nk, isi, n);
    u32 bagian = data ? C_KIRIM(5, 4) : C_KIRIM(7, 6);
    wr(d + 1, 40); wr(d + 2, c->fbuf[slot]); wr(d + 3, 6); wr(d + 9, nk + n); wr(d + 10, c->fbuf[slot] + 64); wr(d + 11, 6); sinkron();
    wr(d + 8, bagian | AKHIR | SELA); sinkron(); wr(d, bagian); sinkron();      /* kepala disahkan terakhir, supaya bingkai setengah jadi tidak terkirim */
    c->i = (slot + 1) % s; w->n_kirim++;
    wr(w->dxe + (data ? 0x400 : 0x500), data ? S_KIRIM(5, 4, 0) : S_KIRIM(7, 6, 4)); h_buka_gembok(tadi); return 0;
}
void wifi_interupsi(struct wifi *w, int nyala) { if (w->dxe) { wr(w->dxe + 0x18, nyala ? 1 << 1 | 1 << 3 : 0); sinkron(); } }

/* ---------------- bergabung ke satu jaringan ---------------- */
static const u16 l_dsss[4] = {0x82, 0x84, 0x8B, 0x96}, l_ofdm[8] = {0x0C, 0x12, 0x18, 0x24, 0x30, 0x48, 0x60, 0x6C};      /* 1 2 5,5 11 | 6 9 12 18 24 36 48 54 Mb/s */
static int punya(const struct wifi_ap *a, u32 laju) { for (u32 i = 0; i < a->nlaju; i++) if ((a->laju[i] & 0x7F) == (laju & 0x7F)) return 1; return 0; }
static void isi_sta(struct wifi *w, struct wcn36xx_hal_config_sta_params_v1 *s, int resmi) {
    struct wifi_ap *a = &w->ap; struct wcn36xx_hal_supported_rates_v1 *r = &s->supported_rates;
    memcpy(s->bssid, a->id, 6); memcpy(s->mac, w->mac, 6); s->sta_index = w->sta_diri; s->listen_interval = 10; s->encrypt_type = a->sandi; s->short_preamble_supported = 1; s->mimo_ps = WCN36XX_HAL_HT_MIMO_PS_STATIC; s->bssid_index = a->bss;
    r->op_rate_mode = STA_11n;
    if (resmi) {
        s->aid = a->aid; s->wmm_enabled = a->wmm;
        if (a->ht) { s->ht_capable = 1; s->lsig_txop_protection = a->ht_sifat >> 15 & 1; s->max_ampdu_size = a->ht_ampdu & 3; s->max_ampdu_density = a->ht_ampdu >> 2 & 7; s->sgi_20Mhz = a->ht_sifat >> 5 & 1; s->green_field_capable = a->ht_sifat >> 4 & 1; memcpy(r->supported_mcs_set, a->ht_mcs, 10); r->supported_mcs_set[1] = 0; }
        for (u32 i = 0, k = 0; i < 4; i++) if (punya(a, l_dsss[i])) r->dsss_rates[k++] = l_dsss[i];
        for (u32 i = 0, k = 0; i < 8; i++) if (punya(a, l_ofdm[i])) r->ofdm_rates[k++] = l_ofdm[i];
    } else {
        s->ht_capable = s->tx_channel_width_set = s->lsig_txop_protection = s->sgi_20Mhz = s->sgi_40mhz = s->green_field_capable = s->dsss_cck_mode_40mhz = 1; s->max_ampdu_size = 3; s->max_ampdu_density = 5;
        memcpy(r->dsss_rates, l_dsss, 8); memcpy(r->ofdm_rates, l_ofdm, 16); r->supported_mcs_set[0] = 0xFF;
    }
}
static int isi_bss(struct wifi *w, int resmi) {
    static struct wcn36xx_hal_config_bss_req_msg_v1 m; struct wcn36xx_hal_config_bss_params_v1 *b = &m.bss_params; struct wifi_ap *a = &w->ap; PESAN(m, WCN36XX_HAL_CONFIG_BSS_REQ);
    memcpy(b->bssid, a->id, 6); memcpy(b->self_mac_addr, w->mac, 6); b->bss_type = WCN36XX_HAL_INFRASTRUCTURE_MODE; b->oper_mode = 1; b->wcn36xx_hal_persona = WCN36XX_HAL_STA_MODE;
    b->nw_type = !resmi ? WCN36XX_HAL_11B_NW_TYPE : a->ht ? WCN36XX_HAL_11N_NW_TYPE : WCN36XX_HAL_11G_NW_TYPE; b->short_slot_time_supported = a->sifat >> 10 & 1; b->beacon_interval = a->jeda_suar; b->dtim_period = a->dtim ? a->dtim : 1; b->oper_channel = a->kanal;
    if (resmi && a->ht) { b->ht = 1; b->lsig_tx_op_protection_full_support = a->ht_sifat >> 15 & 1; b->ht_oper_mode = a->ht_op & 3; b->lln_non_gf_coexist = a->ht_op >> 2 & 1; }
    b->ssid.length = a->nnama; memcpy(b->ssid.ssid, a->nama, a->nnama); b->max_tx_power = 20; b->action = (u8)resmi; isi_sta(w, &b->sta, resmi);
    int r = tanya(w, &m, sizeof m - WCN36XX_DIFF_BSS_PARAMS_V1_NOVHT, "keterangan jaringan"); if (r) return r;
    struct wcn36xx_hal_config_bss_rsp_msg *j = (void *)w->pesan; a->bss = j->bss_rsp_params.bss_index; w->ttd_diri = j->bss_rsp_params.ucast_dpu_signature; if (resmi) { a->sta = j->bss_rsp_params.bss_sta_index; a->dpu = j->bss_rsp_params.dpu_desc_index; }
    h_log("wifi: jaringan %d, stasiun %d, dpu %d, tanda %d\n", a->bss, j->bss_rsp_params.bss_sta_index, j->bss_rsp_params.dpu_desc_index, w->ttd_diri); return 0;
}
static int isi_stasiun(struct wifi *w) {
    struct wcn36xx_hal_config_sta_req_msg_v1 m; PESAN(m, WCN36XX_HAL_CONFIG_STA_REQ); isi_sta(w, &m.sta_params, 1); int r = tanya(w, &m, sizeof m - WCN36XX_DIFF_STA_PARAMS_V1_NOVHT, "keterangan stasiun"); if (r) return r;
    struct wcn36xx_hal_config_sta_rsp_msg *j = (void *)w->pesan; w->ap.ttd = j->params.uc_ucast_sig; h_log("wifi: stasiun %d, dpu %d, tanda %d\n", j->params.sta_index, j->params.dpu_index, w->ap.ttd); return 0;
}
static int tautan(struct wifi *w, u32 keadaan) { struct wcn36xx_hal_set_link_state_req_msg m; PESAN(m, WCN36XX_HAL_SET_LINK_ST_REQ); memcpy(m.bssid, w->ap.id, 6); memcpy(m.self_mac_addr, w->mac, 6); m.state = keadaan; return tanya(w, &m, sizeof m, "keadaan tautan"); }
int wifi_gabung(struct wifi *w) {
    struct wifi_ap *a = &w->ap; int r; a->aid = 0; a->bss = 0xFF; a->terkunci = 0; a->sandi_grup = a->sandi; u8 sandi = a->sandi; a->sandi = 0;
    struct wcn36xx_hal_switch_channel_req_msg k; PESAN(k, WCN36XX_HAL_CH_SWITCH_REQ); k.channel_number = a->kanal; k.tx_mgmt_power = 0xBF; k.max_tx_power = 0xBF; memcpy(k.self_sta_mac_addr, w->mac, 6);
    memcpy(w->pesan, &k, sizeof k); if ((r = wifi_tanya(w, sizeof k, 3000)) < 0) return r; struct wcn36xx_hal_switch_channel_rsp_msg *kj = (void *)w->pesan; if (kj->status) { h_log("wifi: pindah kanal ditolak (%d)\n", kj->status); return -50; }
    if ((r = tautan(w, WCN36XX_HAL_LINK_PREASSOC_STATE)) != 0) return r;
    struct wcn36xx_hal_join_req_msg j; PESAN(j, WCN36XX_HAL_JOIN_REQ); memcpy(j.bssid, a->id, 6); memcpy(j.self_sta_mac_addr, w->mac, 6); j.channel = a->kanal; j.link_state = WCN36XX_HAL_LINK_PREASSOC_STATE; j.max_tx_power = (s8)0xBF;
    if ((r = tanya(w, &j, sizeof j, "bergabung")) != 0) return r;
    r = isi_bss(w, 0); a->sandi = sandi; return r;
}
int wifi_resmi(struct wifi *w) { int r; u8 s = w->ap.sandi; if (!w->ap.terkunci) w->ap.sandi = 0; if (!(r = w->ap.terkunci ? 0 : tautan(w, WCN36XX_HAL_LINK_POSTASSOC_STATE)) && !(r = isi_bss(w, 1))) r = isi_stasiun(w); w->ap.sandi = s; return r; }
void wifi_lepas(struct wifi *w) {
    wifi_tutup(w); for (int i = 0; i < 50 && wifi_ruang(w) < N_KIRIM_DATA; i++) h_tunda(1000);      /* yang sudah diantrekan berangkat dulu, baru stasiunnya dihapus */
    if (w->ap.bss != 0xFF) { struct wcn36xx_hal_delete_bss_req_msg m; PESAN(m, WCN36XX_HAL_DELETE_BSS_REQ); m.bss_index = w->ap.bss; tanya(w, &m, sizeof m, "lepas"); w->ap.bss = 0xFF; }
    tautan(w, WCN36XX_HAL_LINK_IDLE_STATE);
}
int wifi_kunci(struct wifi *w, int pasangan, u8 sandi, u8 nomor, const u8 *kunci, u32 n) {
    u8 k[32]; int r; if (n > 32) return -60; memcpy(k, kunci, n);      /* TKIP: kunci 16, periksa terima 8, periksa kirim 8. Windows sudah memberi urutan ini, sama dengan yang diminta firmware; jangan ditukar */
    if (!n) {
        if (pasangan) { w->ap.terkunci = 0; struct wcn36xx_hal_remove_sta_key_req_msg m; PESAN(m, WCN36XX_HAL_RMV_STAKEY_REQ); m.sta_idx = w->ap.sta; m.enc_type = sandi; m.key_id = nomor; return tanya(w, &m, sizeof m, "hapus kunci"); }
        struct wcn36xx_hal_remove_bss_key_req_msg m; PESAN(m, WCN36XX_HAL_RMV_BSSKEY_REQ); m.bss_idx = w->ap.bss; m.enc_type = sandi; m.key_id = nomor; return tanya(w, &m, sizeof m, "hapus kunci siaran"); }
    if (pasangan) { w->ap.sandi = sandi; w->ap.terkunci = 1; if ((r = wifi_resmi(w)) != 0) { w->ap.terkunci = 0; return r; }
        static struct wcn36xx_hal_set_sta_key_req_msg m; PESAN(m, WCN36XX_HAL_SET_STAKEY_REQ); m.set_sta_key_params.sta_index = w->ap.sta; m.set_sta_key_params.enc_type = sandi; m.set_sta_key_params.single_tid_rc = 1;
        m.set_sta_key_params.key[0].id = nomor; m.set_sta_key_params.key[0].unicast = 1; m.set_sta_key_params.key[0].direction = WCN36XX_HAL_TX_RX; m.set_sta_key_params.key[0].length = (u16)n; memcpy(m.set_sta_key_params.key[0].key, k, n);
        r = tanya(w, &m, sizeof m, "kunci"); memset(&m, 0, sizeof m); }
    else { static struct wcn36xx_hal_set_bss_key_req_msg m; PESAN(m, WCN36XX_HAL_SET_BSSKEY_REQ); m.bss_idx = w->ap.bss; m.enc_type = w->ap.sandi_grup = sandi; m.num_keys = 1; m.keys[0].id = nomor; m.keys[0].direction = WCN36XX_HAL_RX_ONLY; m.keys[0].length = (u16)n; memcpy(m.keys[0].key, k, n);
        r = tanya(w, &m, sizeof m, "kunci siaran"); memset(&m, 0, sizeof m); }
    memset(k, 0, sizeof k); return r;
}
