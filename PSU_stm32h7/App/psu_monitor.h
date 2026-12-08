#ifndef PSU_MONITOR_H_
#define PSU_MONITOR_H_

#include <stdint.h>
#include <stdbool.h>
#include "psu_frame.h"
#include "psu_topology.h"

/* Ban tin giam sat 81 81 (310 byte). Phan cung hien tai: INA1..3 giam sat DCM1..3 cua CUM 1:
 *   I_OUT_ADCn  (3 byte) <- thanh ghi CURRENT tho cua INAn (du lieu o bit 23..4, co dau)
 *   TEMP_ADCn   (3 byte) <- thanh ghi DIETEMP tho 16 bit cua INAn, dat o 2 byte thap (byte cao = 00), co dau
 * Phia giao dien tu dich phai / xu ly dau. VBUS khong hien thi. INA4 bo qua hoan toan.
 * Cum DCM 2..4, cum Supply, RTC: 00 (khong co cam bien). Kenh khong "tuoi" gui 00.
 *
 *
 * Vung mo rong cua firmware (byte 259..305, 0-based) sau 31 trip byte (228..258); khop Excel v4:
 *   259        bit 0..3 = PWR_EN cum 1..4 (1 = bat), bit 4..7 = FT cum 1..4 (tuc thoi: 1 = chan FT dang active)
 *   260..275   moi cum 4 byte: safe_state (BOOT 0, OFF 1, ARMING 2, ON 3, TRIPPED 4; cum chua co phan cung = OFF),
 *              trip_count (u16 BE, TONG tu luc reset, tran quay vong), ma nguyen nhan cua lan trip gan nhat (0xFF = chua co)
 *   276        slot firmware dang chay ('A' = app / '?')
 *   277        lenh dieu khien/cau hinh cuoi (0x01 dieu khien, 0x04 ghi cau hinh; 0 = chua co)
 *   278        ket qua (PSU_RES_*)
 *   279..280   bo dem lenh o 277 (u16 BE, tran quay vong)
 *   281..282   rx_badcrc (u16 BE)        283..284 tx_skipped (u16 BE; gop tx_skipped + tx_error + tx_stuck)
 *   285..288   thoi gian chay (giay, u32 BE)
 *   289        phien ban giao thuc (PSU_PROTO_REV)
 *   290..305   du phong = 0 */

#define PSU_MON_OFF_CLUSTER1  5u       /* byte dau cua cum 1 (0-based); moi DCM chiem 6 byte: I_OUT_ADC, TEMP_ADC */
#define PSU_MON_OFF_RTC       221u
#define PSU_MON_OFF_TRIP      228u
#define PSU_MON_OFF_EXT       259u

/* Ket qua lenh cuoi (dieu khien 01 01 / ghi cau hinh 04 04 khong co ACK) */
#define PSU_RES_OK            0u
#define PSU_RES_NOT_OFF       1u   /* KHONG CON DUNG (ghi cau hinh khong con doi cum OFF); giu so de khong doi bang ma */
#define PSU_RES_REFUSED       2u   /* lenh bat bi tu choi: cum dang TRIPPED (hoac vua clear trong cung khung) */
#define PSU_RES_FLASH_FAIL    3u   /* ghi cau hinh vao Flash that bai */
#define PSU_RES_ERASE_DEFER   4u   /* ghi cau hinh can xoa sector Flash (chan CPU) ma con cum dang cap nguon: hoan, gui lai sau */

#define PSU_PROTO_REV         2u

typedef struct {
    uint32_t cur24[PSU_DCM_PER_CLUSTER];
    int16_t  temp[PSU_DCM_PER_CLUSTER];
    uint8_t  fresh_mask;                       /* bit n = DCM n cua cum 1 co du lieu moi */
    uint8_t  pwr_bits;                         /* bit c = PWR_EN cum c */
    uint8_t  ft_bits;                          /* bit c = FT cum c dang active (dat vao bit 4+c) */
    uint8_t  safe_state[PSU_CLUSTERS];
    uint16_t trip_count[PSU_CLUSTERS];
    uint8_t  last_cause[PSU_CLUSTERS];
    char     slot;
    const uint8_t *trip;                       /* PSU_TRIP_BYTES byte */
    uint8_t  last_cmd, last_result;            /* lenh dieu khien/cau hinh cuoi va ket qua */
    uint16_t last_count;
    uint16_t rx_badcrc, tx_skipped;
    uint32_t uptime_s;
} psu_mon_t;

/** Dung khung 310 byte vao f (da co CRC). */
void PsuMon_Build(uint8_t *f, const psu_mon_t *m);

#endif /* PSU_MONITOR_H_ */
