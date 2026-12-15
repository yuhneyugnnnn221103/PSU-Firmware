/* Test bootloader recovery: giao thuc FW_* + ghi slot + mat dien tai tung thao tac. */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "flash_sim.h"
#include "boot_recovery.h"
#include "ota_proto.h"
#include "psu_frame.h"
#include "ota_image.h"
#include "cfg_store.h"
#include "crc32_sw.h"

/* ---- phan cung gia ---- */
static uint8_t  tx[8][PSU_LEN_FW_ACK]; static int ntx; static bool reset_called;
static uint8_t  ver_reply[PSU_LEN_VERSION]; static int nver;
void RecHw_Init(void) {}
bool RecHw_RxByte(uint8_t p, uint8_t *b) { (void)p; (void)b; return false; }
void RecHw_Tx(uint8_t p, const uint8_t *buf, uint16_t len) { (void)p;
    if (ntx < 8 && len == PSU_LEN_FW_ACK) memcpy(tx[ntx++], buf, len);
    else if (len == PSU_LEN_VERSION) { memcpy(ver_reply, buf, len); nver++; } }
void RecHw_ResetSystem(void) { reset_called = true; }

static int fails;
#define CHECK(c,...) do{ if(!(c)){ printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } }while(0)

static void feed_frame(const uint8_t *f, uint16_t n) { for (uint16_t i=0;i<n;i++) Boot_RecoveryFeed(0, f[i]); }
static void be32w(uint8_t *d, uint32_t v){ d[0]=v>>24; d[1]=v>>16; d[2]=v>>8; d[3]=v; }
static int ack_status(void){ return ntx ? tx[ntx-1][OTAP_ACK_OFF_STATUS] : 255; }
static int ack_cmd(void){ return ntx ? tx[ntx-1][OTAP_ACK_OFF_CMD] : 255; }

static void send_erase(void){ uint8_t f[PSU_LEN_FW_CTRL]; ntx=0; Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_ERASE); Psu_FrameSeal(f,sizeof f); feed_frame(f,sizeof f); }
static void send_begin(uint32_t size, uint32_t crc, uint32_t unused)
{ (void)unused; uint8_t f[PSU_LEN_FW_BEGIN]; ntx=0; Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_BEGIN); be32w(&f[OTAP_BEGIN_OFF_SIZE],size); be32w(&f[OTAP_BEGIN_OFF_CRC32],crc); Psu_FrameSeal(f,sizeof f); feed_frame(f,sizeof f); }
static void send_data(uint16_t seq, const uint8_t *d, uint16_t len)
{ uint8_t f[PSU_LEN_FW_DATA]; ntx=0; Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_DATA); f[OTAP_DATA_OFF_SEQ]=seq>>8; f[OTAP_DATA_OFF_SEQ+1]=seq; f[OTAP_DATA_OFF_LEN]=len>>8; f[OTAP_DATA_OFF_LEN+1]=len; memset(&f[OTAP_DATA_OFF_PAYLOAD],0xFF,OTAP_CHUNK_MAX); memcpy(&f[OTAP_DATA_OFF_PAYLOAD],d,len); Psu_FrameSeal(f,sizeof f); feed_frame(f,sizeof f); }
static void send_set_version(const char *str)
{ uint8_t f[PSU_LEN_VERSION]; ntx=0; Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_SET_VERSION); memset(&f[OTAP_VER_OFF_STR],0,OTAP_VERSION_LEN); strncpy((char*)&f[OTAP_VER_OFF_STR],str,OTAP_VERSION_LEN); Psu_FrameSeal(f,sizeof f); feed_frame(f,sizeof f); }
static void send_ctrl(uint16_t cmd){ uint8_t f[PSU_LEN_FW_CTRL]; ntx=0; Psu_FrameBegin(f,sizeof f,cmd); Psu_FrameSeal(f,sizeof f); feed_frame(f,sizeof f); }

static uint8_t img[1000];
static uint32_t img_crc;

static void build_image(ota_slot_t s)
{
    for (unsigned i=0;i<sizeof img;i++) img[i]=(uint8_t)(i*7+3);
    uint32_t msp=0x24050000u, rh=(Ota_CodeBase(s)+0x101u);   /* Thumb */
    memcpy(img,&msp,4); memcpy(img+4,&rh,4);
    img_crc = Crc32_Compute(img,sizeof img);
}

/* Chay 1 phien day du (ERASE -> BEGIN -> DATA -> END -> COMMIT). true neu toi COMMIT thanh cong. */
static bool full_session(void)
{
    reset_called=false;
    send_erase();                         if (ack_status()!=OTAP_ST_OK || ack_cmd()!=0x96) return false;
    send_begin(sizeof img,img_crc,0x0102u); if (ack_status()!=OTAP_ST_OK) return false;
    send_set_version("PSU_v1.2.3_abc123");  if (ack_status()!=OTAP_ST_OK || ack_cmd()!=0x9A) return false;
    for (uint16_t seq=0; (uint32_t)seq*OTAP_CHUNK_MAX < sizeof img; seq++) {
        uint32_t off=(uint32_t)seq*OTAP_CHUNK_MAX, n=sizeof img-off; if(n>OTAP_CHUNK_MAX)n=OTAP_CHUNK_MAX;
        send_data(seq,img+off,(uint16_t)n); if (ack_status()!=OTAP_ST_OK) return false;
    }
    send_ctrl(PSU_CMD_FW_END);    if (ack_status()!=OTAP_ST_OK) return false;
    send_ctrl(PSU_CMD_FW_COMMIT); return ack_status()==OTAP_ST_OK && reset_called;
}

static void reboot(void){ CfgStore_Init(); Boot_RecoveryResync(0); }

int main(void)
{
    memset(sim,0xFF,sizeof sim); CfgStore_Init();
    build_image(OTA_SLOT_APP);

    /* 0. Chua nhan khung hop le nao -> chua "engaged" (cua so cho khoi dong: het gio se nhay vao app) */
    CHECK(!Boot_RecoveryEngaged(), "ban dau chua engaged");
    { uint8_t f[PSU_LEN_FW_CTRL]; ntx=0;
      Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_INFO); f[PSU_OFF_ADDR]=PSU_ADDR+1; Psu_FrameSeal(f,sizeof f); feed_frame(f,sizeof f);
      CHECK(!Boot_RecoveryEngaged() && ntx==0, "khung sai dia chi khong lam engaged");
      Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_INFO); Psu_FrameSeal(f,sizeof f); f[sizeof f-3]^=1; feed_frame(f,sizeof f);
      CHECK(!Boot_RecoveryEngaged() && ntx==0, "khung sai CRC khong lam engaged"); }

    /* 0b. Khung hop le cua APP (giam sat 02 02, dieu khien, cau hinh) khong lam engaged va khong tra loi:
     *     ACTL dang hoi giam sat trong cua so 300 ms khong duoc giu bootloader lai recovery. */
    { uint8_t f[PSU_LEN_CFG_WRITE]; const uint16_t cmds[8] = { PSU_CMD_MON_REQ, PSU_CMD_CFG_QUERY, PSU_CMD_CONTROL, PSU_CMD_CFG_WRITE,
                                 PSU_CMD_I4_MON_REQ, PSU_CMD_I4_CFG_QUERY, PSU_CMD_I4_CONTROL, PSU_CMD_I4_CFG_WRITE };
      const uint16_t lens[8] = { PSU_LEN_MON_REQ, PSU_LEN_CFG_QUERY, PSU_LEN_CONTROL, PSU_LEN_CFG_WRITE,
                                 PSU_LEN_MON_REQ, PSU_LEN_CFG_QUERY, PSU_LEN_CONTROL, PSU_LEN_CFG_WRITE };
      for (int i = 0; i < 8; i++) {
          ntx = 0; memset(f, 0, sizeof f);
          Psu_FrameBegin(f, lens[i], cmds[i]); Psu_FrameSeal(f, lens[i]); feed_frame(f, lens[i]);
          CHECK(!Boot_RecoveryEngaged() && ntx == 0 && !reset_called, "lenh app 0x%04X khong duoc giu recovery", cmds[i]);
      } }

    /* 1. INFO bao 'R'; ACK dung dinh dang (17 byte, AckCmd = 0x95, dia chi, CRC hop le) */
    send_ctrl(PSU_CMD_FW_INFO);
    CHECK(ntx==1 && tx[0][OTAP_ACK_OFF_SLOT]=='R' && ack_cmd()==0x95, "INFO phai tra 'R'");
    CHECK(Psu_FrameValid(tx[0], PSU_LEN_FW_ACK) && Psu_Cmd(tx[0])==PSU_CMD_FW_ACK && Psu_Addr(tx[0])==PSU_ADDR, "ACK la khung hop le");
    CHECK(Boot_RecoveryEngaged(), "INFO hop le -> engaged (o lai recovery)");

    /* 2. Sai dia chi bi bo qua; sai CRC bi bo qua */
    { uint8_t f[PSU_LEN_FW_CTRL]; ntx=0; Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_INFO); f[PSU_OFF_ADDR]=PSU_ADDR+1; Psu_FrameSeal(f,sizeof f); feed_frame(f,sizeof f);
      CHECK(ntx==0, "dia chi khac phai bi bo qua");
      Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_INFO); Psu_FrameSeal(f,sizeof f); f[sizeof f-3]^=1; feed_frame(f,sizeof f);
      CHECK(ntx==0, "CRC sai phai bi bo qua"); }

    /* 3. Thu tu: BEGIN/DATA truoc ERASE bi tu choi */
    send_begin(sizeof img,img_crc,1); CHECK(ack_status()==OTAP_ST_NOT_ERASED,"BEGIN khi chua ERASE");
    send_data(0,img,256); CHECK(ack_status()==OTAP_ST_BUSY,"DATA khi chua BEGIN");
    send_ctrl(PSU_CMD_FW_COMMIT); CHECK(ack_status()==OTAP_ST_NO_COMMIT,"COMMIT khi chua verify");

    /* 4. ERASE xong moi BEGIN; kich thuoc sai; seq; sai slot */
    send_erase(); CHECK(ack_status()==OTAP_ST_OK && ntx==1,"ERASE: dung 1 ACK sau khi xoa xong");
    send_begin(0,0,0); CHECK(ack_status()==OTAP_ST_BAD_SIZE,"size 0");
    send_begin(OTA_IMG_MAX_SIZE+1,0,0); CHECK(ack_status()==OTAP_ST_BAD_SIZE,"size qua lon");
    send_begin(sizeof img,img_crc,1); CHECK(ack_status()==OTAP_ST_OK,"begin");
    send_data(1,img+256,256); CHECK(ack_status()==OTAP_ST_BAD_SEQ,"seq nhay coc");
    uint8_t bad[OTAP_CHUNK_MAX]; memcpy(bad,img,sizeof bad); uint32_t rh=0x08000101u; memcpy(bad+4,&rh,4);
    send_data(0,bad,256); CHECK(ack_status()==OTAP_ST_WRONG_SLOT,"reset handler ngoai slot");
    send_begin(sizeof img,img_crc,1); CHECK(ack_status()==OTAP_ST_OK,"sau WRONG_SLOT (chua ghi gi) co the BEGIN lai khong can ERASE");

    /* 5. CRC sai o END -> phai ERASE lai */
    send_erase(); send_begin(sizeof img,img_crc^1u,1); CHECK(ack_status()==OTAP_ST_OK,"begin 2");
    for (uint16_t s=0;s<4;s++){ uint32_t off=s*256u,n=sizeof img-off; if(n>256)n=256; send_data(s,img+off,(uint16_t)n); }
    send_ctrl(PSU_CMD_FW_END); CHECK(ack_status()==OTAP_ST_CRC_FAIL,"crc sai");
    CHECK(!Ota_ImageValid(OTA_SLOT_APP),"khong duoc co anh hop le sau CRC sai");
    send_begin(sizeof img,img_crc,1); CHECK(ack_status()==OTAP_ST_NOT_ERASED,"sau CRC sai phai ERASE lai");

    /* 6. Phien dung -> anh hop le + boot record + COMMIT reset */
    CHECK(full_session(),"phien day du");
    CHECK(Ota_ImageValid(OTA_SLOT_APP) && Ota_VectorOk(OTA_SLOT_APP),"slot A hop le");
    cfg_boot_payload_t bp; CHECK(CfgStore_ReadBoot(OTA_SLOT_APP,&bp)&&bp.boot_count==0&&!bp.confirmed,"boot record");
    CHECK(overwrite_errors==0,"khong duoc ghi de flash (%ld)",overwrite_errors);

    /* 7. Anh link sai vung (Reset_Handler ngoai vung app) bi tu choi ngay chunk 0; ENTER_REC o recovery chi ACK OK */
    memset(sim,0xFF,sizeof sim); CfgStore_Init();
    reset_called = false; send_ctrl(PSU_CMD_FW_ENTER_REC);
    CHECK(ntx==1 && ack_status()==OTAP_ST_OK && ack_cmd()==0x98 && tx[0][OTAP_ACK_OFF_SLOT]=='R', "ENTER_REC o recovery: ACK OK, slot R");
    CHECK(!reset_called, "ENTER_REC o recovery khong reset");
    send_ctrl(0x9797);
    CHECK(ntx==0, "97 97 (rollback cu) khong con duoc hieu");

    /* 7b. Version: GET truoc khi co anh = rong; SET sai trang thai bi tu choi; SET dung -> ghi vao header khi END */
    memset(sim,0xFF,sizeof sim); CfgStore_Init(); nver=0;
    send_ctrl(PSU_CMD_FW_GET_VERSION);
    CHECK(nver==1 && Psu_FrameValid(ver_reply,PSU_LEN_VERSION) && Psu_Cmd(ver_reply)==PSU_CMD_FW_VERSION && Psu_Addr(ver_reply)==PSU_ADDR, "GET_VERSION: khung tra loi hop le (41 byte)");
    { int e=1; for (int i=0;i<OTAP_VERSION_LEN;i++) if (ver_reply[OTAP_VER_OFF_STR+i]) e=0; CHECK(e,"chua co anh -> chuoi rong"); }
    send_set_version("X"); CHECK(ack_status()==OTAP_ST_BUSY,"SET_VERSION khi chua ERASE bi tu choi (BUSY)");
    send_erase(); send_set_version("hello\xFFworld"); CHECK(ack_status()==OTAP_ST_OK,"SET_VERSION sau ERASE");
    send_erase(); send_begin(sizeof img,img_crc,0); CHECK(ack_status()==OTAP_ST_OK,"erase+begin");
    CHECK(full_session(),"phien day du co version");
    nver=0; send_ctrl(PSU_CMD_FW_GET_VERSION);
    CHECK(nver==1 && memcmp(&ver_reply[OTAP_VER_OFF_STR],"PSU_v1.2.3_abc123",17)==0 && ver_reply[OTAP_VER_OFF_STR+17]==0,"GET_VERSION tra dung chuoi da ghi vao header");
    { char hv[OTA_VERSION_STR_LEN]; CHECK(Ota_ReadVersionStr(OTA_SLOT_APP,hv) && strcmp(hv,"PSU_v1.2.3_abc123")==0,"Ota_ReadVersionStr doc header"); }
    /* byte khong in duoc cat chuoi tai do; ERASE xoa version phien truoc */
    send_erase(); send_set_version("hello\xFFworld"); send_begin(sizeof img,img_crc,0);
    for (uint16_t sq=0; (uint32_t)sq*OTAP_CHUNK_MAX < sizeof img; sq++){ uint32_t off=(uint32_t)sq*OTAP_CHUNK_MAX,n=sizeof img-off; if(n>OTAP_CHUNK_MAX)n=OTAP_CHUNK_MAX; send_data(sq,img+off,(uint16_t)n); }
    send_ctrl(PSU_CMD_FW_END); CHECK(ack_status()==OTAP_ST_OK,"END");
    { char hv[OTA_VERSION_STR_LEN]; Ota_ReadVersionStr(OTA_SLOT_APP,hv); CHECK(strcmp(hv,"hello")==0,"ky tu khong in duoc (0xFF) cat chuoi: '%s'",hv); }
    send_erase(); { char hv[OTA_VERSION_STR_LEN]; CHECK(!Ota_ReadVersionStr(OTA_SLOT_APP,hv) && hv[0]==0,"ERASE xoa header -> version rong"); }
    send_begin(sizeof img,img_crc,0); send_set_version("fresh");
    for (uint16_t sq=0; (uint32_t)sq*OTAP_CHUNK_MAX < sizeof img; sq++){ uint32_t off=(uint32_t)sq*OTAP_CHUNK_MAX,n=sizeof img-off; if(n>OTAP_CHUNK_MAX)n=OTAP_CHUNK_MAX; send_data(sq,img+off,(uint16_t)n); }
    send_ctrl(PSU_CMD_FW_END);
    { char hv[OTA_VERSION_STR_LEN]; Ota_ReadVersionStr(OTA_SLOT_APP,hv); CHECK(strcmp(hv,"fresh")==0,"version dat sau BEGIN van duoc ghi"); }

    /* 7a. BEGIN kieu cu (21 byte, co truong version) khong con duoc chap nhan: khong co ACK */
    memset(sim,0xFF,sizeof sim); CfgStore_Init(); send_erase();
    { uint8_t f[21]; ntx=0; Psu_FrameBegin(f,sizeof f,PSU_CMD_FW_BEGIN); be32w(&f[5],sizeof img); be32w(&f[9],img_crc); be32w(&f[13],0x01020304u); Psu_FrameSeal(f,sizeof f);
      feed_frame(f,sizeof f);
      CHECK(ntx==0 || ack_status()!=OTAP_ST_OK, "BEGIN 21 byte (cu) khong duoc chap nhan"); }
    Boot_RecoveryResync(0);

    /* 8. Quet mat dien o MOI thao tac flash cua mot phien */
    build_image(OTA_SLOT_APP);
    long total=0;
    for (long k=0;;k++) {
        memset(sim,0xFF,sizeof sim); CfgStore_Init(); ops=0; fail_at=k; bool crashed=false; bool ok=false;
        if (setjmp(sim_jb)==0) ok=full_session(); else crashed=true;
        fail_at=-1;
        if (!crashed) { total=k; CHECK(ok,"phien khong crash phai OK"); break; }
        reboot();
        if (Ota_ImageValid(OTA_SLOT_APP)) {
            CHECK(memcmp((const void*)(sim+(Ota_CodeBase(OTA_SLOT_APP)-0x08000000u)),img,sizeof img)==0,"k=%ld anh hop le nhung sai noi dung",k);
        }
        CHECK(full_session(),"k=%ld khong the thu lai sau mat dien",k);
        CHECK(Ota_ImageValid(OTA_SLOT_APP)&&Ota_VectorOk(OTA_SLOT_APP),"k=%ld sau retry slot A khong hop le",k);
    }
    CHECK(overwrite_errors==0,"ghi de flash sau sweep (%ld)",overwrite_errors);
    printf("recovery sweep: %ld diem mat dien, fails=%d\n", total, fails);
    return fails?1:0;
}
