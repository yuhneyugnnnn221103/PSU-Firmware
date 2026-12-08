#ifndef PSU_TRIP_H_
#define PSU_TRIP_H_

#include <stdint.h>
#include <stdbool.h>
#include "psu_topology.h"

/* ==========================================================================
 * TRIP CODE (31 byte trong ban tin giam sat, byte 228..258) + SO SANH NGUONG TREN STM32
 *
 * Bang bit theo docs/PSU_Message_Spec_newTripCodeMonitor_v4.xlsx (TRIPn = byte 227 + n):
 *   TRIP1..9   = MAX : cum c (0..3): DCM = TRIP(2c+1), AMC/XDP = TRIP(2c+2); TRIP9 = Supply
 *   TRIP10..18 = MIN : cum c: DCM = TRIP(10+2c),      AMC/XDP = TRIP(11+2c); TRIP18 = Supply
 *     byte DCM : bit 0..2 = I_OUT_ADC1..3, bit 3..5 = TEMP_ADC1..3, bit 6 = FT (chi byte MAX), bit 7 du phong
 *   TRIP19..22 = INA1..4 : bit0 TMPOL, bit1 SHNTOL, bit2 SHNTUL, bit3 BUSOL, bit4 BUSUL (khong con POL)
 *   TRIP23..30 = XDP1..4 (moi XDP 2 byte) - chua co phan cung, luon 0
 *   TRIP31     = he thong: bit0 cau hinh INA khong hop le, bit1..4 khong doc duoc INA1..4 (da gan bit, chua phat sinh),
 *                bit5 mat I2C, bit6 ALERT cat do nguyen nhan khong ro, bit7 du phong
 *   Ma nguyen nhan (cause id) = (byte - 228) * 8 + bit, 0..247; 0xFF = khong co.
 * Bit cua phan cung chua co (cum 2..4, AMC, XDP, INA4, Supply) luon 0.
 *
 * Moi cum co 3 DCM; moi DCM co 2 gia tri giam sat: dong (I_OUT_ADCn) va nhiet do (TEMP_ADCn),
 * moi gia tri co ngung MAX/MIN trong khoi cau hinh cua cum (192 B/cum, 36 byte dau):
 *   +0 I_OUT_ADC1 MAX, +3 MIN, +6 TEMP_ADC1 MAX, +9 MIN, +12 I_OUT_ADC2 ..., +30 TEMP_ADC3 MIN
 * Mach bring-up: INA1..3 = DCM1..3 cua CUM 1 (dong = thanh ghi CURRENT 24 bit co dau,
 * nhiet do = thanh ghi DIETEMP 16 bit co dau).
 *
 * Trip LATCH: giu nguyen cho den khi PsuTrip_Clear() (lenh ClearTrip).
 * ========================================================================== */

#define PSU_TRIP_BYTES      31u
#define PSU_TRIP_CAUSE_NONE 0xFFu

#define PSU_TRIP_B_MAX(c)   ((uint8_t)(2u * (c)))          /* byte MAX DCM cua cum c (0..3) */
#define PSU_TRIP_B_MIN(c)   ((uint8_t)(9u + 2u * (c)))     /* byte MIN DCM cua cum c */
#define PSU_TRIP_BIT_FT     0x40u                          /* chi trong byte MAX */

#define PSU_TRIP_B_INA(i)   ((uint8_t)(18u + (i)))         /* byte cua INA i (0..3) */
#define PSU_TRIP_INA_TMPOL  0x01u
#define PSU_TRIP_INA_SHNTOL 0x02u
#define PSU_TRIP_INA_SHNTUL 0x04u
#define PSU_TRIP_INA_BUSOL  0x08u
#define PSU_TRIP_INA_BUSUL  0x10u

#define PSU_TRIP_B_SYS      30u
#define PSU_TRIP_SYS_CFG        0x01u
#define PSU_TRIP_SYS_READ(i)    ((uint8_t)(0x02u << (i)))  /* khong doc duoc INA i (0..3) */
#define PSU_TRIP_SYS_BUS        0x20u
#define PSU_TRIP_SYS_UNKNOWN    0x40u

/* So mau LIEN TIEP (moi mau ~60 ms) vuot nguong truoc khi latch trip */
#ifndef PSU_TRIP_CONFIRM_N
#define PSU_TRIP_CONFIRM_N  2u
#endif

#define PSU_TRIP_CLUSTER_STRIDE 192u    /* khoang cach giua cac khoi cum trong anh cau hinh */
#define PSU_TRIP_VALUES         (2u * PSU_DCM_PER_CLUSTER)

typedef struct {
    uint32_t cur24[PSU_DCM_PER_CLUSTER];     /* thanh ghi CURRENT tho 24 bit (du lieu bit 23..4), co dau */
    int16_t  temp[PSU_DCM_PER_CLUSTER];      /* thanh ghi DIETEMP tho 16 bit, co dau */
    uint32_t stamp[PSU_DCM_PER_CLUSTER];     /* doi khi co mau moi (vd meas.timestamp_ms) */
    bool     fresh[PSU_DCM_PER_CLUSTER];
} psu_trip_in_t;

void PsuTrip_Init(void);

/** cfg: anh cau hinh PSU (khoi dau = cum 1). Ngung 3 byte, gia tri 0 = tat ngung do. Dong so sanh CO DAU 24 bit;
 *  nhiet do lay 16 bit thap, so sanh CO DAU 16 bit. */
void PsuTrip_SetThresholds(const uint8_t *cfg);

/** So sanh cho cum c khi armed (SAFE_ON); khong armed thi reset bo dem. Moi mau moi duoc xet 1 lan.
 *  @return true neu LAN GOI NAY co bit trip moi duoc latch tu so sanh nguong  */
bool PsuTrip_Evaluate(uint8_t c, bool armed, const psu_trip_in_t *in);

/** Ma nguyen nhan nho nhat dang set trong cac byte [idx[0..n)] (0xFF neu khong co). */
uint8_t PsuTrip_FirstCause(const uint8_t *idx, uint8_t n);

/** OR bit vao trip byte (nguon khac: ALERT cua INA, DCM FT, ...). @return true neu bit moi. */
bool PsuTrip_Set(uint8_t byte_idx, uint8_t mask);

void PsuTrip_Clear(void);
bool PsuTrip_Any(void);
const uint8_t *PsuTrip_Bytes(void);    /* PSU_TRIP_BYTES byte */

#endif /* PSU_TRIP_H_ */
