/* Test may trang thai safety nhanh INA4 (safety.c that, phan cung gia).
 * 4 cum, moi cum = 1 DCM = 1 chan EN rieng + 1 INA (INA i giam sat cum i). Khong LOCKOUT, khong FT, khong nguong STM. */
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "ina228_driver.h"
#include "safety.h"
#include "comm.h"
#include "led.h"
#include "psu_trip.h"

GPIO_TypeDef fake_en[4];
static uint32_t now_ms; static int en[4];
uint32_t HAL_GetTick(void){ return now_ms; }
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState st){ (void)pin; en[p - fake_en] = (st == GPIO_PIN_SET); }

static ina228_dev_t devs[INA228_CH_COUNT];
ina228_dev_t *ina228_get_dev(uint8_t i){ return i < INA228_CH_COUNT ? &devs[i] : 0; }
bool Comm_PcLinkAlive(uint32_t n){ (void)n; return true; }
static safe_state_t led_st; static fault_code_t led_code;
void Led_SetStatus(safe_state_t st, fault_code_t c, uint8_t f){ led_st = st; led_code = c; (void)f; }

static int fails;
#define CHECK(c,...) do{ if(!(c)){ printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } }while(0)

static void run(uint32_t ms){ for(uint32_t i=0;i<ms;i++){ now_ms++; for(int c=0;c<INA228_CH_COUNT;c++) devs[c].meas.timestamp_ms = now_ms; Safety_Task(now_ms);} }
static void clear_diag(void){ for(int c=0;c<INA228_CH_COUNT;c++) devs[c].diag_sticky = 0; }
static void fresh_start(void){ memset(devs,0,sizeof devs); memset(en,0,sizeof en); Safety_Init(); run(SAFE_BOOT_MS + 5); }
static void power_up(uint8_t mask)
{
    Safety_Control(mask, false);
    run(SAFE_OFF_MIN_MS + 5);   /* OFF -> ARMING */
    run(SAFE_ARM_MS + 5);       /* ARMING -> ON  */
}

int main(void)
{
    fresh_start();
    CHECK(INA228_CH_COUNT == 4 && PSU_CLUSTERS == 4, "4 INA, 4 cum");
    for (int c=0;c<4;c++) CHECK(Safety_State(c)==SAFE_OFF && !en[c], "cum %d -> OFF sau boot", c);
    CHECK(Safety_AllOff() && !Safety_AnyPowerOn(), "tat ca OFF luc dau");
    for (int i=0;i<4;i++) CHECK(Safety_ClusterOfIna(i)==i, "INA%d thuoc cum %d", i+1, i+1);
    CHECK(Safety_ClusterOfIna(4)==0xFF, "INA5 khong ton tai");

    /* --- Mask bit c chi dieu khien EN cum c --- */
    power_up(0x0A);                                   /* cum 2 va 4 */
    CHECK(Safety_State(1)==SAFE_ON && en[1] && Safety_State(3)==SAFE_ON && en[3], "cum 2, 4 ON");
    CHECK(Safety_State(0)==SAFE_OFF && !en[0] && Safety_State(2)==SAFE_OFF && !en[2], "cum 1, 3 van OFF");
    CHECK(Safety_IsArmed(1) && !Safety_IsArmed(0) && Safety_AnyPowerOn() && !Safety_AllOff(), "armed/any");
    Safety_Control(0x00, false); run(5);
    CHECK(Safety_AllOff() && !en[1] && !en[3], "mask = 0 -> tat het");

    /* --- Trip cua INA chi cat cum cua no; trip latch den ClearTrip --- */
    fresh_start(); power_up(0x0F);
    for (int c=0;c<4;c++) CHECK(Safety_State(c)==SAFE_ON && en[c], "cum %d ON", c);
    devs[1].diag_sticky |= INA228_FLAG_SHNTOL; run(2);
    CHECK(Safety_State(1)==SAFE_TRIPPED && !en[1] && Safety_Code(1)==FCODE_OVERCUR, "INA2 qua dong -> cum 2 TRIPPED");
    for (int c=0;c<4;c++) if (c!=1) CHECK(Safety_State(c)==SAFE_ON && en[c], "cum %d khong bi anh huong", c);
    CHECK(led_st==SAFE_TRIPPED && led_code==FCODE_OVERCUR, "LED bao cum TRIPPED");
    CHECK(PsuTrip_Bytes()[PSU_TRIP_B_INA(1)]==PSU_TRIP_INA_SHNTOL && !PsuTrip_Bytes()[PSU_TRIP_B_INA(0)], "bit SHNTOL o byte INA2 (byte 1 bit 1)");
    run(SAFE_SETTLE_MS + 10);
    CHECK(Safety_LastCause(1)==1*8+1 && Safety_TripCount(1)==1 && Safety_TripCount(0)==0 && Safety_LastCause(0)==PSU_TRIP_CAUSE_NONE, "nguyen nhan id 9, trip_count 1");
    run(5000); clear_diag(); run(5);
    CHECK(Safety_State(1)==SAFE_TRIPPED, "TRIPPED giu cho den ClearTrip (khong tu phuc hoi)");
    CHECK(!Safety_Control(0x0F, false) && Safety_State(1)==SAFE_TRIPPED && !en[1], "lenh bat cum TRIPPED bi tu choi");
    CHECK(!Safety_Control(0x0F, true) && Safety_State(1)==SAFE_OFF, "ClearTrip + bat cung khung: cum 2 ve OFF, lenh bat bi bo qua");
    CHECK(!PsuTrip_Any() && Safety_State(0)==SAFE_ON && en[0], "ClearTrip xoa bit, khong tat cum khac");
    CHECK(Safety_TripCount(1)==1 && Safety_LastCause(1)==9, "ClearTrip giu trip_count va nguyen nhan");
    run(SAFE_OFF_MIN_MS + 50);
    CHECK(Safety_State(1)==SAFE_OFF && !en[1], "cum 2 OFF, doi lenh bat o khung sau");
    CHECK(Safety_Control(0x0F, false), "bat lai"); run(SAFE_OFF_MIN_MS + 5); run(SAFE_ARM_MS + 5);
    CHECK(Safety_State(1)==SAFE_ON && en[1], "cum 2 ON lai");

    /* --- trip_count la TONG, khong reset khi chay on dinh --- */
    for (int n=2; n<=6; n++) {
        devs[1].diag_sticky |= INA228_FLAG_SHNTOL; run(2);
        CHECK(Safety_State(1)==SAFE_TRIPPED && Safety_TripCount(1)==n, "trip lan %d (count=%u)", n, Safety_TripCount(1));
        Safety_Control(0x0D, true); clear_diag(); run(SAFE_OFF_MIN_MS + 5);
        Safety_Control(0x0F, false); run(SAFE_OFF_MIN_MS + 5); run(SAFE_ARM_MS + 5);
    }
    run(20000);
    CHECK(Safety_TripCount(1)==6 && Safety_State(1)==SAFE_ON, "chay on dinh khong reset trip_count");

    /* --- Duong nhanh (ISR) + phan loai tung bit INA --- */
    fresh_start(); power_up(0x0F);
    Safety_FastTrip(2);
    CHECK(!en[2] && en[0] && en[1] && en[3], "FastTrip INA3 cat EN cum 3 ngay, cum khac giu nguyen");
    run(2);
    CHECK(Safety_State(2)==SAFE_TRIPPED && Safety_Code(2)==FCODE_NONE, "TRIPPED chua co ma");
    devs[2].diag_sticky |= INA228_FLAG_BUSOL | INA228_FLAG_TMPOL;
    run(SAFE_SETTLE_MS + 5);
    CHECK(Safety_Code(2)==FCODE_OVERVOLT && PsuTrip_Bytes()[PSU_TRIP_B_INA(2)]==(PSU_TRIP_INA_BUSOL|PSU_TRIP_INA_TMPOL), "BUSOL + TMPOL cua INA3");
    CHECK(Safety_LastCause(2)==2*8+0, "nguyen nhan = bit nho nhat (TMPOL, id 16)");
    fresh_start(); power_up(0x08); Safety_FastTrip(3); run(SAFE_SETTLE_MS + 10);
    CHECK(Safety_Code(3)==FCODE_BUS && (PsuTrip_Bytes()[PSU_TRIP_B_SYS] & PSU_TRIP_SYS_UNKNOWN) && Safety_LastCause(3)==PSU_TRIP_B_SYS*8u+6u, "khong co diag -> BUS + UNKNOWN (id 38)");

    /* --- SHNTUL / BUSUL chi tinh khi ON; khi TRIPPED chi tin co 'qua' --- */
    fresh_start(); power_up(0x01);
    devs[0].diag_sticky |= INA228_FLAG_SHNTUL; run(2);
    CHECK(Safety_State(0)==SAFE_TRIPPED && PsuTrip_Bytes()[PSU_TRIP_B_INA(0)]==PSU_TRIP_INA_SHNTUL, "SHNTUL INA1 -> bit 2");
    devs[0].diag_sticky |= INA228_FLAG_BUSUL; run(10);
    CHECK(PsuTrip_Bytes()[PSU_TRIP_B_INA(0)]==PSU_TRIP_INA_SHNTUL, "dang TRIPPED: co 'duoi' sinh ra do cat nguon bi bo qua");
    fresh_start(); power_up(0x01);
    devs[0].diag_sticky |= INA228_FLAG_BUSUL; run(2);
    CHECK(Safety_State(0)==SAFE_TRIPPED && PsuTrip_Bytes()[PSU_TRIP_B_INA(0)]==PSU_TRIP_INA_BUSUL, "dang ON: BUSUL (sut ap dau ra) -> trip, bit 4");
    fresh_start(); Safety_Control(0x01, false); run(SAFE_OFF_MIN_MS + 5);
    devs[0].diag_sticky |= INA228_FLAG_BUSUL; run(20);
    CHECK(Safety_State(0)==SAFE_ARMING, "ARMING: BUSUL bi mask (V_bus chua len), khong trip");

    /* --- ARMING: ALERT that van cat ngay --- */
    Safety_FastTrip(0); run(2);
    CHECK(Safety_State(0)==SAFE_TRIPPED && !en[0], "ALERT trong ARMING cat ngay");

    /* --- Cau hinh INA sai khong co trip, chi canh bao --- */
    fresh_start(); power_up(0x01);
    devs[0].cfg_ok = false; run(10);
    CHECK(Safety_State(0)==SAFE_ON, "cfg_ok = false chi canh bao LED");

    /* --- Safety_ForceOff: ghi BSRR reset bit moi chan EN, khong phu thuoc state --- */
    for (int c=0;c<4;c++) fake_en[c].BSRR = 0;
    Safety_ForceOff();
    for (int c=0;c<4;c++) CHECK(fake_en[c].BSRR == ((uint32_t)PWR_EN1_Pin << 16), "ForceOff cum %d BSRR=%08x", c, (unsigned)fake_en[c].BSRR);

    printf("safety tests done, fails=%d\n", fails);
    return fails ? 1 : 0;
}
