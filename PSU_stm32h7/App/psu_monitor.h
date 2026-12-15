#ifndef PSU_MONITOR_H_
#define PSU_MONITOR_H_

#include <stdint.h>
#include <stdbool.h>
#include "psu_frame.h"
#include "psu_topology.h"

/* Ban tin giam sat I4 (CMD 81 81, 310 byte) cua mach 4 DCM + 4 INA (xem docs/PSU_INA4_PROTOCOL.md).
 * Byte dem tu 0 (AB = byte 0). Moi so nhieu byte la big-endian.
 *
 *   0..4     AB CD | 81 81 | ADDR
 *   5..40    4 kenh INA x 9 byte (INA i = DCM i = cum i), kenh i bat dau o 5 + 9*i:
 *              +0..+2 VBUS    thanh ghi VBUS tho 24 bit (du lieu bit 23..4, duong)   = DIEN AP DAU RA (24 V)
 *              +3..+5 CURRENT thanh ghi CURRENT tho 24 bit (du lieu bit 23..4, co dau) = DONG RA
 *              +6..+8 DIETEMP 00 hi lo: thanh ghi DIETEMP tho 16 bit, co dau           = NHIET DO INA
 *            Kenh khong "tuoi" (mat lien lac) gui 00 het 9 byte.
 *   41       bit 0..3 = INA1..4 du lieu tuoi (1 = hop le); bit 4..7 = INA1..4 cau hinh thanh ghi dung (cfg_ok)
 *   42       bit 0..3 = PWR_EN cum 1..4 (1 = dang bat)
 *   43..46   safe_state cum 1..4 (0 BOOT, 1 OFF, 2 ARMING, 3 ON, 4 TRIPPED; cum chua co chan EN = OFF)
 *   47..54   trip_count cum 1..4 (u16 BE moi cum): TONG so lan trip tu luc reset, tran quay vong
 *   55..58   ma nguyen nhan lan trip gan nhat cua cum 1..4 (byte*8+bit trong 5 trip byte; 0xFF = chua co)
 *   59..63   5 TRIP BYTE (xem psu_trip.h): INA1..4 (TMPOL, SHNTOL, SHNTUL, BUSOL, BUSUL), he thong
 *   64       slot firmware ('A' = app, '?' = khong xac dinh)
 *   65       lenh dieu khien/cau hinh cuoi (0x01 dieu khien, 0x04 ghi cau hinh, 0 = chua co)
 *   66       ket qua lenh do (PSU_RES_*)
 *   67..68   bo dem lenh o 65 (u16, tran quay vong)
 *   69..70   rx_badcrc (u16)        71..72 tx_skipped (u16, gop tx_skipped + tx_error + tx_stuck)
 *   73..76   thoi gian chay (giay, u32)
 *   77       phien ban giao thuc cua loai INA4 (PSU_I4_PROTO_REV)
 *   78       ma loai PSU = PSU_TYPE_INA4 (0x02)
 *   79..305  du phong = 0
 *   306..309 CRC16 (tu byte 4 den 305) + E1 E2 */

#define PSU_MON_OFF_INA       5u        /* kenh i o 5 + 9*i */
#define PSU_MON_INA_STRIDE    9u
#define PSU_MON_OFF_FLAGS     41u
#define PSU_MON_OFF_PWR       42u
#define PSU_MON_OFF_STATE     43u
#define PSU_MON_OFF_TRIPCNT   47u
#define PSU_MON_OFF_CAUSE     55u
#define PSU_MON_OFF_TRIP      59u
#define PSU_MON_OFF_SLOT      64u
#define PSU_MON_OFF_LASTCMD   65u
#define PSU_MON_OFF_LASTRES   66u
#define PSU_MON_OFF_CMDCNT    67u
#define PSU_MON_OFF_BADCRC    69u
#define PSU_MON_OFF_TXSKIP    71u
#define PSU_MON_OFF_UPTIME    73u
#define PSU_MON_OFF_REV       77u
#define PSU_MON_OFF_TYPE      78u
#define PSU_MON_OFF_SPARE     79u

/* Ket qua lenh cuoi (dieu khien / ghi cau hinh khong co ACK) */
#define PSU_RES_OK            0u
#define PSU_RES_NOT_OFF       1u   /* KHONG CON DUNG; giu so de khong doi bang ma */
#define PSU_RES_REFUSED       2u   /* lenh bat bi tu choi: cum dang TRIPPED (hoac vua clear trong cung khung) */
#define PSU_RES_FLASH_FAIL    3u   /* ghi cau hinh vao Flash that bai */
#define PSU_RES_ERASE_DEFER   4u   /* ghi cau hinh can xoa sector Flash (chan CPU) ma con cum dang cap nguon: hoan, gui lai sau */

#define PSU_I4_PROTO_REV      1u
#define PSU_TYPE_INA4         0x02u

typedef struct {
    uint32_t vbus24[PSU_INA_COUNT];            /* thanh ghi VBUS tho 24 bit */
    uint32_t cur24[PSU_INA_COUNT];             /* thanh ghi CURRENT tho 24 bit */
    int16_t  temp[PSU_INA_COUNT];              /* thanh ghi DIETEMP tho 16 bit */
    uint8_t  fresh_mask;                       /* bit i = INA i co du lieu tuoi */
    uint8_t  cfg_ok_mask;                      /* bit i = INA i cau hinh thanh ghi dung */
    uint8_t  pwr_bits;                         /* bit c = PWR_EN cum c */
    uint8_t  safe_state[PSU_CLUSTERS];
    uint16_t trip_count[PSU_CLUSTERS];
    uint8_t  last_cause[PSU_CLUSTERS];
    char     slot;
    const uint8_t *trip;                       /* PSU_TRIP_BYTES byte */
    uint8_t  last_cmd, last_result;
    uint16_t last_count;
    uint16_t rx_badcrc, tx_skipped;
    uint32_t uptime_s;
} psu_mon_t;

/** Dung khung 310 byte vao f (da co CRC). */
void PsuMon_Build(uint8_t *f, const psu_mon_t *m);

#endif /* PSU_MONITOR_H_ */
