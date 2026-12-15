/* Test logic PSU nhanh INA4: trip code, ban tin giam sat I4, loai ban tin, anh cau hinh. */
#include <stdio.h>
#include <string.h>
#include "flash_sim.h"
#include "cfg_store.h"
#include "psu_frame.h"
#include "crc16_ccitt.h"
#include "psu_trip.h"
#include "psu_monitor.h"
#include "psu_cfg.h"
#include <ina228_cfg.h>

static int fails;
#define CHECK(c,...) do{ if(!(c)){ printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } }while(0)

static void put24(uint8_t *d, uint32_t v){ d[0]=v>>16; d[1]=v>>8; d[2]=v; }

/* ---- trip code: 5 byte, chi bit tu INA ---- */
static void test_trip(void)
{
    PsuTrip_Init();
    CHECK(PSU_TRIP_BYTES == 5u && !PsuTrip_Any(), "5 trip byte, rong luc dau");
    CHECK(PsuTrip_Set(PSU_TRIP_B_INA(0), PSU_TRIP_INA_SHNTOL), "bit moi");
    CHECK(!PsuTrip_Set(PSU_TRIP_B_INA(0), PSU_TRIP_INA_SHNTOL), "bit da co");
    CHECK(PsuTrip_Bytes()[0]==0x02 && PsuTrip_Any(), "INA1 SHNTOL = byte 0 bit 1");
    CHECK(!PsuTrip_Set(PSU_TRIP_BYTES, 1), "byte ngoai pham vi");
    PsuTrip_Set(PSU_TRIP_B_INA(3), PSU_TRIP_INA_BUSUL); PsuTrip_Set(PSU_TRIP_B_SYS, PSU_TRIP_SYS_UNKNOWN);
    CHECK(PsuTrip_Bytes()[3]==0x10 && PsuTrip_Bytes()[4]==0x40, "INA4 BUSUL, he thong UNKNOWN");
    { uint8_t idx[2] = { PSU_TRIP_B_INA(3), PSU_TRIP_B_SYS };
      CHECK(PsuTrip_FirstCause(idx,2)==3*8+4, "nguyen nhan dau tien = INA4 BUSUL (id 28)");
      idx[0]=PSU_TRIP_B_INA(1); CHECK(PsuTrip_FirstCause(idx,1)==PSU_TRIP_CAUSE_NONE, "khong co bit -> FF"); }
    CHECK(PSU_TRIP_SYS_READ(0)==0x02 && PSU_TRIP_SYS_READ(3)==0x10 && PSU_TRIP_SYS_BUS==0x20, "bit he thong");
    PsuTrip_Clear(); CHECK(!PsuTrip_Any(), "clear");
}

/* ---- ban tin giam sat I4 ---- */
static void test_monitor(void)
{
    psu_mon_t m; memset(&m,0,sizeof m);
    uint8_t trip[PSU_TRIP_BYTES]; for (int i=0;i<(int)PSU_TRIP_BYTES;i++) trip[i]=(uint8_t)(0xA0+i);
    for (int n=0;n<4;n++){ m.vbus24[n]=0x7A1200u+n; m.cur24[n]=0x112233u+n; m.temp[n]=(int16_t)(0x0A00+n); }
    m.temp[3] = (int16_t)0xFF38;                       /* -200 (am) */
    m.fresh_mask=0x09;                                 /* INA1 va INA4 tuoi; INA2, INA3 mat du lieu */
    m.cfg_ok_mask=0x05;
    m.pwr_bits=0x09;
    m.safe_state[0]=3; m.trip_count[0]=2;   m.last_cause[0]=0xFF;
    m.safe_state[1]=1; m.trip_count[1]=0;   m.last_cause[1]=0xFF;
    m.safe_state[3]=4; m.trip_count[3]=0x0107; m.last_cause[3]=28;
    m.slot='B'; m.trip=trip;
    m.last_cmd=0x04; m.last_result=PSU_RES_ERASE_DEFER; m.last_count=0x0102;
    m.rx_badcrc=0x1234; m.tx_skipped=0x5678;
    m.uptime_s=0x01020304u;

    uint8_t f[PSU_LEN_MONITOR]; PsuMon_Build(f,&m);
    CHECK(PSU_LEN_MONITOR == 310u, "khung giam sat 310 byte");
    CHECK(f[0]==0xAB && f[1]==0xCD && f[2]==0x81 && f[3]==0x12 && f[4]==PSU_ADDR, "header 81 12 + dia chi");
    CHECK(Psu_FrameValid(f,PSU_LEN_MONITOR), "CRC/duoi hop le");
    CHECK(f[5]==0x7A && f[6]==0x12 && f[7]==0x00 && f[8]==0x11 && f[9]==0x22 && f[10]==0x33 && f[11]==0x00 && f[12]==0x0A && f[13]==0x00,
          "INA1: VBUS, CURRENT, DIETEMP (byte 5..13)");
    int zero=1; for (int i=14;i<32;i++) if (f[i]) zero=0; CHECK(zero, "INA2, INA3 khong tuoi -> 00 (byte 14..31)");
    CHECK(f[32]==0x7A && f[33]==0x12 && f[34]==0x03 && f[35]==0x11 && f[36]==0x22 && f[37]==0x36 && f[38]==0x00 && f[39]==0xFF && f[40]==0x38,
          "INA4: VBUS, CURRENT, DIETEMP am (byte 32..40)");
    CHECK(f[41]==0x59, "41: fresh 1001 (bit0..3) + cfg_ok 0101 (bit4..7)");
    CHECK(f[42]==0x09, "42: PWR_EN cum 1 va 4");
    CHECK(f[43]==3 && f[44]==1 && f[45]==0 && f[46]==4, "safe_state cum 1..4");
    CHECK(f[47]==0 && f[48]==2 && f[49]==0 && f[50]==0 && f[51]==0 && f[52]==0 && f[53]==0x01 && f[54]==0x07, "trip_count u16 BE");
    CHECK(f[55]==0xFF && f[56]==0xFF && f[57]==0 && f[58]==28, "nguyen nhan cum 1..4");
    CHECK(memcmp(&f[59], trip, PSU_TRIP_BYTES)==0, "5 trip byte o 59..63");
    CHECK(f[64]=='B', "slot");
    CHECK(f[65]==0x04 && f[66]==PSU_RES_ERASE_DEFER && f[67]==0x01 && f[68]==0x02, "lenh cuoi, ket qua, bo dem lenh");
    CHECK(f[69]==0x12 && f[70]==0x34 && f[71]==0x56 && f[72]==0x78, "rx_badcrc, tx_skipped");
    CHECK(f[73]==1 && f[74]==2 && f[75]==3 && f[76]==4, "uptime BE");
    CHECK(f[77]==PSU_I4_PROTO_REV && f[78]==PSU_TYPE_INA4 && PSU_TYPE_INA4==0x02, "phien ban + ma loai INA4");
    zero=1; for (int i=79;i<306;i++) if (f[i]) zero=0; CHECK(zero, "du phong (byte 79..305) = 0");
    CHECK(f[306]*256+f[307] == Psu_Crc16(f,PSU_LEN_MONITOR) && f[308]==0xE1 && f[309]==0xE2, "CRC + duoi o cuoi");
#if !PSU_CRC_INCLUDE_CMD
    CHECK(f[306]*256+f[307] == Crc16_Compute(&f[4], 306-4), "CRC tinh tu ADDR (byte 4) den het payload");
#endif
}

/* ---- loai ban tin moi: CMD, do dai ---- */
static void test_types(void)
{
    CHECK(Psu_RxFrameLen(PSU_CMD_I4_CONTROL)==13 && Psu_RxFrameLen(PSU_CMD_I4_MON_REQ)==13 &&
          Psu_RxFrameLen(PSU_CMD_I4_CFG_QUERY)==13 && Psu_RxFrameLen(PSU_CMD_I4_CFG_WRITE)==915, "do dai lenh I4 = lenh chinh");
    CHECK(PSU_CMD_I4_CONTROL==0x0111 && PSU_CMD_I4_MON_REQ==0x0212 && PSU_CMD_I4_CFG_QUERY==0x0313 && PSU_CMD_I4_CFG_WRITE==0x0414 &&
          PSU_CMD_I4_MONITOR==0x8112 && PSU_CMD_I4_CFG_REPLY==0x8213, "ma CMD I4");
    CHECK(PSU_LEN_MONITOR==310 && PSU_LEN_CFG_REPLY==915 && PSU_LEN_CONTROL==13, "do dai khung giu nguyen");
}

/* ---- chinh sach ghi cau hinh: ghi moi luc, tru khi can xoa sector ma con cum cap nguon ---- */
static void test_cfg_write_policy(void)
{
    memset(sim,0xFF,sizeof sim); CfgStore_Init(); PsuTrip_Init(); PsuCfg_Load();
    uint8_t w[PSU_CFG_LEN];

    /* cum dang bat, bank con cho: van ghi duoc */
    PsuCfg_BuildDefault(w); w[1] = 0x11;
    CHECK(CfgStore_NeedsErase(), "bank chua khoi tao can xoa/COMMIT");
    CHECK(PsuCfg_Write(w, true) == PSU_RES_ERASE_DEFER, "bank chua khoi tao + cum bat: hoan");
    CHECK(PsuCfg_Write(w, false) == PSU_RES_OK, "khoi tao bank luc cum tat");
    CHECK(!CfgStore_NeedsErase(), "bank da khoi tao, con cho");
    w[1] = 0x12;
    CHECK(PsuCfg_Write(w, true) == PSU_RES_OK && memcmp(PsuCfg_Blob(), w, PSU_CFG_LEN)==0, "ghi khi cum dang bat (khong can xoa)");

    /* ghi cho den khi lan ghi ke tiep co the phai nen bank */
    int n = 0;
    while (!CfgStore_NeedsErase() && n < 400) { w[2] = (uint8_t)n; CHECK(PsuCfg_Write(w, false) == PSU_RES_OK, "ghi luc cum tat"); n++; }
    CHECK(CfgStore_NeedsErase(), "bank gan day sau %d lan ghi", n);

    /* can xoa + con cum bat: hoan, khong ghi gi */
    uint8_t keep[PSU_CFG_LEN]; memcpy(keep, PsuCfg_Blob(), PSU_CFG_LEN);
    uint8_t w2[PSU_CFG_LEN]; memcpy(w2, w, sizeof w2); w2[3] ^= 0xFF;
    long ops_before = ops;
    CHECK(PsuCfg_Write(w2, true) == PSU_RES_ERASE_DEFER, "hoan khi can xoa sector ma con cum bat");
    CHECK(ops == ops_before, "hoan: khong cham Flash");
    CHECK(memcmp(PsuCfg_Blob(), keep, PSU_CFG_LEN)==0, "hoan: cau hinh cu giu nguyen");

    /* tat het cum: nen bank roi ghi duoc */
    CHECK(PsuCfg_Write(w2, false) == PSU_RES_OK && memcmp(PsuCfg_Blob(), w2, PSU_CFG_LEN)==0, "ghi luc cum tat (co nen bank)");
    CfgStore_Init(); PsuCfg_Load();
    CHECK(memcmp(PsuCfg_Blob(), w2, PSU_CFG_LEN)==0, "doc lai tu Flash sau compaction khop");
}

/* ---- anh cau hinh ---- */
static void test_cfg(void)
{
    memset(sim,0xFF,sizeof sim); CfgStore_Init(); PsuTrip_Init();
    PsuCfg_Load();
    CHECK(!PsuCfg_IsStored(), "chua luu -> mac dinh");
    uint16_t r[PSU_INA_REGS]; PsuCfg_InaRegs(0,r);
    CHECK(r[INAR_CONFIG]==INA228_CONFIG_VALUE && r[INAR_ADC_CONFIG]==INA228_ADC_CONFIG_VALUE && r[INAR_SHUNT_CAL]==INA228_SHUNT_CAL_VALUE, "INA mac dinh");
    CHECK(r[INAR_SOVL]==INA228_SOVL_DISABLED && r[INAR_BUVL]==INA228_BUVL_DISABLED && r[INAR_SUVL]==INA228_SUVL_DISABLED, "nguong cung INA mac dinh = tat");
    const uint8_t *b = PsuCfg_Blob();
    CHECK(b[PSU_CFG_OFF_INA]==0x00 && b[PSU_CFG_OFF_INA+1]==0x10, "blob mac dinh co CONFIG INA1 = 0x0010");

    uint8_t w[PSU_CFG_LEN]; for (unsigned i=0;i<sizeof w;i++) w[i]=(uint8_t)(i*13+5);
    /* INA2 hop le (SHUNT_CAL != 0), INA3 SHUNT_CAL = 0 (-> mac dinh); CONFIG co bit RST */
    uint8_t *ina2 = &w[PSU_CFG_OFF_INA + 18]; ina2[0]=0x80; ina2[1]=0x10; ina2[4]=0x20; ina2[5]=0x00;
    uint8_t *ina3 = &w[PSU_CFG_OFF_INA + 36]; ina3[4]=0; ina3[5]=0;
    CHECK(PsuCfg_Store(w), "luu cau hinh");
    CHECK(PsuCfg_IsStored() && PsuCfg_ConsumeDirty() && !PsuCfg_ConsumeDirty(), "dirty 1 lan");
    CHECK(memcmp(PsuCfg_Blob(), w, PSU_CFG_LEN)==0, "tra lai dung nhu da ghi (de PC doc lai so sanh)");

    PsuCfg_InaRegs(1,r);
    CHECK(r[INAR_SHUNT_CAL]==0x2000 && (r[INAR_CONFIG]&0xC000)==0, "INA2 dung gia tri PC, bo bit RST/RSTACC");
    PsuCfg_InaRegs(2,r);
    CHECK(r[INAR_SHUNT_CAL]==INA228_SHUNT_CAL_VALUE && r[INAR_ADC_CONFIG]==INA228_ADC_CONFIG_VALUE, "SHUNT_CAL=0 -> mac dinh cho ca INA");

    /* khoi dong lai: doc tu Flash */
    CfgStore_Init(); PsuCfg_Load();
    CHECK(PsuCfg_IsStored() && memcmp(PsuCfg_Blob(), w, PSU_CFG_LEN)==0, "nap lai tu Flash sau reset");
    CHECK(!PsuCfg_ConsumeDirty(), "nap luc khoi dong khong dirty");

    /* INA4 (kenh 3) cung duoc nap theo cau hinh (nhanh INA4: ca 4 INA) */
    uint8_t w2[PSU_CFG_LEN]; PsuCfg_BuildDefault(w2);
    uint8_t *ina4 = &w2[PSU_CFG_OFF_INA + 54]; ina4[4]=0x20; ina4[5]=0x00;      /* SHUNT_CAL = 0x2000 */
    ina4[8]=0x12; ina4[9]=0x34; ina4[16]=0x0A; ina4[17]=0xBC;                    /* SOVL = 0x1234, TEMP_LIMIT = 0x0ABC */
    CHECK(PsuCfg_Store(w2), "luu cau hinh 2");
    PsuCfg_InaRegs(3,r);
    CHECK(r[INAR_SHUNT_CAL]==0x2000 && r[INAR_SOVL]==0x1234 && r[INAR_TEMP_LIMIT]==0x0ABC, "INA4 dung nguong cua PC (SOVL, TEMP_LIMIT)");
    PsuCfg_InaRegs(4,r);
    CHECK(r[INAR_SHUNT_CAL]==INA228_SHUNT_CAL_VALUE, "kenh ngoai pham vi -> mac dinh");
}

int main(void)
{
    test_trip();
    test_types();
    test_monitor();
    test_cfg();
    test_cfg_write_policy();
    printf("psu_logic tests done, fails=%d\n", fails);
    return fails ? 1 : 0;
}
