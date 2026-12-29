#include "../inti/inti.h"
#define __packed __attribute__((packed))
#define ETH_ALEN 6
typedef _Bool bool; typedef signed char s8; typedef u16 __le16; typedef u32 __le32;
#include "hal_wcn36xx.h"
#define U(x) int ukuran_##x[sizeof(struct x)];
U(wcn36xx_hal_msg_header) U(wcn36xx_hal_config_bss_req_msg_v1) U(wcn36xx_hal_config_sta_req_msg_v1) U(wcn36xx_hal_config_bss_req_msg) U(wcn36xx_hal_config_sta_req_msg) U(wcn36xx_hal_start_scan_offload_req_msg) U(wcn36xx_hal_mac_start_req_msg) U(wcn36xx_hal_supported_rates) U(wcn36xx_hal_supported_rates_v1) U(wcn36xx_hal_config_bss_params_v1) U(wcn36xx_hal_config_sta_params_v1)
