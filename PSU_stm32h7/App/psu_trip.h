#ifndef PSU_TRIP_H_
#define PSU_TRIP_H_

#include <stdint.h>
#include <stdbool.h>
#include "psu_topology.h"

/* ==========================================================================
 * TRIP CODE nhanh INA4: 5 byte trong ban tin giam sat I4 (byte 59..63). Chi tu co INA228 (nguong nam TRONG IC,
 * cau hinh qua thanh ghi SOVL/SUVL/BOVL/BUVL/TEMP_LIMIT cua khoi INA trong ban tin cau hinh). STM khong tu so sanh nguong.
 *
 *   byte 0..3 = INA1..4 (= cum 1..4):
 *       bit0 TMPOL  qua nhiet INA            bit1 SHNTOL qua dong (dong ra vuot nguong)
 *       bit2 SHNTUL dong duoi nguong          bit3 BUSOL  qua ap dau ra
 *       bit4 BUSUL  sut ap dau ra             bit5..7 du phong (khong con POL)
 *   byte 4 = he thong:
 *       bit0 cau hinh INA khong hop le        bit1..4 khong doc duoc INA1..4 (da gan bit, firmware chua phat sinh)
 *       bit5 mat lien lac I2C (chi trip khi SAFE_TRIP_ON_BUS_LOSS=1)
 *       bit6 ALERT cat nhung khong xac nhan duoc nguyen nhan          bit7 du phong
 *   Ma nguyen nhan (cause id) = byte * 8 + bit  (0..39); 0xFF = khong co.
 *
 * Trip LATCH: giu nguyen cho den khi PsuTrip_Clear() (lenh ClearTrip).
 * ========================================================================== */

#define PSU_TRIP_BYTES      5u
#define PSU_TRIP_CAUSE_NONE 0xFFu

#define PSU_TRIP_B_INA(i)   ((uint8_t)(i))                 /* byte cua INA i (0..3) */
#define PSU_TRIP_INA_TMPOL  0x01u
#define PSU_TRIP_INA_SHNTOL 0x02u
#define PSU_TRIP_INA_SHNTUL 0x04u
#define PSU_TRIP_INA_BUSOL  0x08u
#define PSU_TRIP_INA_BUSUL  0x10u

#define PSU_TRIP_B_SYS      4u
#define PSU_TRIP_SYS_CFG        0x01u
#define PSU_TRIP_SYS_READ(i)    ((uint8_t)(0x02u << (i)))  /* khong doc duoc INA i (0..3) */
#define PSU_TRIP_SYS_BUS        0x20u
#define PSU_TRIP_SYS_UNKNOWN    0x40u

void PsuTrip_Init(void);

/** OR bit vao trip byte. @return true neu bit moi. */
bool PsuTrip_Set(uint8_t byte_idx, uint8_t mask);

/** Ma nguyen nhan nho nhat dang set trong cac byte idx[0..n) (0xFF neu khong co). */
uint8_t PsuTrip_FirstCause(const uint8_t *idx, uint8_t n);

void PsuTrip_Clear(void);
bool PsuTrip_Any(void);
const uint8_t *PsuTrip_Bytes(void);    /* PSU_TRIP_BYTES byte */

#endif /* PSU_TRIP_H_ */
