# Loại bản tin INA4: mạch test 4 DCM + 4 INA (nhánh `claude/ina4-variant`)

Tài liệu này mô tả firmware nhánh phụ và hướng dẫn bổ sung loại bản tin mới vào phần mềm PC. Khung, CRC, địa chỉ, baud (115200 8N1), OTA/bootloader **giữ nguyên** như `docs/PSU_PROTOCOL.md`. Chỉ khác **nội dung** của `81 81`, ý nghĩa Mask và cấu hình.

## 1. Phần cứng và phạm vi
- 4 DCM, mỗi DCM một chân EN riêng. 4 INA228 trên I2C1 (địa chỉ 0x40, 0x41, 0x44, 0x45), ALERT PA4..PA7 (EXTI).
- **Cụm i = DCM i = chân EN i = INA i** (i = 1..4). Mỗi cụm có máy trạng thái riêng: BOOT → OFF → ARMING → ON → TRIPPED.
- INA i giám sát: **điện áp đầu ra 24 V (VBUS), dòng ra (CURRENT), nhiệt độ INA (DIETEMP)**. Không có XDP, ADC, AMC, Supply, RTC, FT.
- Firmware **không tự so ngưỡng**. Mọi ngưỡng nằm trong thanh ghi INA (cấu hình), trip theo cờ ALERT của INA, rồi **latch** đến khi nhận ClearTrip. Chưa có tự phục hồi, chưa phân loại trip.
- Chân FT của DCM không còn được đọc và không tham gia trip (ngoài phạm vi yêu cầu).
- Build: khai báo 3 chân EN còn thiếu trong CubeMX (xem mục 8).

## 2. Các bản tin
**Mã CMD, độ dài và khung giống hệt loại chính** (nhánh `claude/stoic-maxwell-314gkk`); chỉ khác **nội dung (layout)** của `81 81` và ý nghĩa Mask/cấu hình. Vì CMD trùng nên PC phân biệt loại PSU bằng **byte 78 của `81 81` = `02`** (loại chính luôn là 00 ở byte này) và byte 77 (phiên bản giao thức loại INA4). Lệnh OTA (`90`..`9A`, `A9 A9`) giữ nguyên.

| CMD | Hướng | Tên | Độ dài | Ghi chú |
|---|---|---|---|---|
| `01 01` | PC→PSU | Điều khiển | 13 | Không ACK |
| `02 02` | PC→PSU | Hỏi giám sát | 13 | Trả `81 81` |
| `03 03` | PC→PSU | Hỏi cấu hình | 13 | Trả `82 82` |
| `04 04` | PC→PSU | Ghi cấu hình | 915 | Không ACK, đọc lại bằng `03 03` |
| `81 81` | PSU→PC | Giám sát | **310** | Layout mục 3 |
| `82 82` | PSU→PC | Trả lời cấu hình | 915 | Cùng ảnh cấu hình `04 04` |

## 3. Bản tin giám sát `81 81` (310 byte, byte đếm từ 0)
| Byte | Nội dung |
|---|---|
| 0..4 | `AB CD`, `81 81`, ADDR |
| 5..40 | 4 kênh INA × 9 byte, kênh i bắt đầu ở `5 + 9×(i−1)` (xem dưới) |
| 41 | bit 0..3 = INA1..4 dữ liệu **tươi**; bit 4..7 = INA1..4 cấu hình thanh ghi đúng (`cfg_ok`) |
| 42 | bit 0..3 = PWR_EN cụm 1..4 (1 = đang bật) |
| 43..46 | `safe_state` cụm 1..4: 0 BOOT, 1 OFF, 2 ARMING, 3 ON, 4 TRIPPED |
| 47..54 | `trip_count` cụm 1..4, u16 BE mỗi cụm: **tổng** số lần trip từ lúc reset (tràn quay vòng, không bị ClearTrip xoá) |
| 55..58 | mã nguyên nhân lần trip gần nhất của cụm 1..4 (`FF` = chưa có) |
| 59..63 | 5 trip byte (mục 5) |
| 64 | slot firmware (`A` = app) |
| 65 | lệnh cuối (`01` điều khiển, `04` ghi cấu hình, `00` chưa có) |
| 66 | kết quả lệnh cuối: 0 OK, 2 lệnh bật bị từ chối (cụm TRIPPED hoặc vừa ClearTrip cùng khung), 3 ghi Flash lỗi, 4 ghi cấu hình bị hoãn (cần xoá sector mà còn cụm cấp nguồn) |
| 67..68 | bộ đếm lệnh (u16, tràn quay vòng) |
| 69..70 | `rx_badcrc` (u16) |
| 71..72 | `tx_skipped` (u16, gộp tx_skipped + tx_error + tx_stuck) |
| 73..76 | uptime giây (u32) |
| 77 | phiên bản giao thức loại INA4 (= 1) |
| 78 | **mã loại PSU = `02`** (INA4) |
| 79..305 | dự phòng = 00 |
| 306..309 | CRC16 (tính từ byte 4 đến 305) + `E1 E2` |

**Kênh INA (9 byte):**
- `+0..+2` **VBUS** = điện áp đầu ra: thanh ghi VBUS thô 24 bit, dữ liệu 20 bit ở bit 23..4, dương. `V = (raw24 >> 4) × 195.3125 µV`.
- `+3..+5` **CURRENT** = dòng ra: thanh ghi CURRENT thô 24 bit, dữ liệu 20 bit ở bit 23..4, **có dấu** (dịch phải 4 bit giữ dấu). `I = (raw24 >> 4) × 78.125 µA` (shunt 1 mΩ, ADCRANGE = 1).
- `+6..+8` **DIETEMP** = nhiệt độ INA: `00 hi lo`, 16 bit có dấu. `T = int16 × 7.8125 m°C`.
- Kênh không tươi (INA mất liên lạc quá 500 ms): cả 9 byte = 00 (dùng bit tươi ở byte 41 để phân biệt với giá trị thật bằng 0).

## 4. Điều khiển `01 01` và cấu hình `04 04` / `03 03` / `82 82`
**Điều khiển (13 byte):** byte 5 = Mask, bit c−1 = bật cụm c (1) hoặc tắt (0), bit 4..7 bỏ qua; byte 6 = ClearTrip (`01` = xoá trip code và cờ tích luỹ, cụm TRIPPED về OFF); byte 7..8 dự phòng. Mỗi lệnh **ghi đè** trạng thái bật/tắt của cả 4 cụm theo Mask. Lệnh bật cụm đang TRIPPED bị bỏ qua (kết quả 2 ở byte 66). ClearTrip và lệnh bật cùng khung: cụm vừa thoát TRIPPED bỏ qua lệnh bật, gửi lệnh bật ở khung sau. ClearTrip không tắt cụm đang ON.

**Cấu hình (915 byte):** byte 5..6 = Mask (bỏ qua), byte 7..910 = ảnh 904 byte, byte 911..912 CRC… (đúng như loại chính).
- Ảnh `[0..767]` và `[840..903]`: **không dùng**, lưu và trả lại nguyên vẹn (nên gửi 00).
- Ảnh `[768..839]`: **4 INA × 9 thanh ghi × 2 byte BE**, kênh i ở `768 + 18×(i−1)`. Thứ tự thanh ghi: `CONFIG, ADC_CONFIG, SHUNT_CAL, SHUNT_TEMPCO, SOVL, SUVL, BOVL, BUVL, TEMP_LIMIT`. Cùng vị trí với loại chính nên cấu hình đã lưu trong Flash vẫn dùng được. Cả 4 INA đều được nạp vào IC.
- `SHUNT_CAL = 0` ⇒ dùng mặc định của INA đó (SHUNT_CAL 0x1000, ADCRANGE = 1, AVG 16), **mọi ngưỡng tắt**. Bit RST/RSTACC của CONFIG bị firmware xoá.
- **Ngưỡng trip = thanh ghi INA** (đơn vị theo datasheet INA228, shunt 1 mΩ, ADCRANGE = 1):

| Thanh ghi | Ý nghĩa | LSB | Tắt |
|---|---|---|---|
| `SOVL` | quá dòng (S_OVER, có dấu 16 bit) | 1.25 µV trên shunt = **1.25 mA** | `7FFF` |
| `SUVL` | dòng dưới ngưỡng (có dấu) | 1.25 mA | `8000` |
| `BOVL` | quá áp đầu ra (không dấu) | **3.125 mV** | `7FFF` |
| `BUVL` | sụt áp đầu ra (không dấu) | 3.125 mV | `0000` |
| `TEMP_LIMIT` | quá nhiệt INA (có dấu) | **7.8125 m°C** | `7FFF` |

  Ví dụ: ngưỡng 24 V + 10 % = 26.4 V ⇒ `BOVL = 26.4 / 0.003125 = 8448 = 0x2100`; sụt áp dưới 21.6 V ⇒ `BUVL = 6912 = 0x1B00`; quá dòng 30 A ⇒ `SOVL = 30 / 0.00125 = 24000 = 0x5DC0`.
- **Ngưỡng dưới (SUVL, BUVL) chỉ được nạp vào IC khi cụm đang ON**, nên lúc OFF/ARMING (điện áp chưa lên) không trip nhầm.
- Cấu hình mới có hiệu lực với INA của cụm đang cấp nguồn **sau khi cụm đó về OFF**. Ghi cấu hình được mọi lúc, trừ khi cần xoá sector Flash mà còn cụm cấp nguồn (kết quả 4).
- Mặc định sau khi nạp firmware mới trên Flash trống: **tất cả ngưỡng TẮT**, nên PC phải ghi cấu hình ngưỡng trước khi bật nguồn thật.

## 5. Trip code (5 byte, byte 59..63)
Mã nguyên nhân = `byte_index × 8 + bit` (byte_index 0..4 tính từ byte 59), `FF` = không có.

| Byte (index) | Bit |
|---|---|
| 59 / 60 / 61 / 62 (INA1 / INA2 / INA3 / INA4) | bit0 TMPOL (quá nhiệt INA), bit1 SHNTOL (quá dòng), bit2 SHNTUL (dòng dưới ngưỡng), bit3 BUSOL (quá áp đầu ra), bit4 BUSUL (sụt áp đầu ra), bit5..7 dự phòng. **Không có POL** |
| 63 (index 4, hệ thống) | bit0 cấu hình INA không hợp lệ, bit1..4 không đọc được INA1..4 (đã gán bit, **firmware chưa phát sinh**), bit5 mất liên lạc I2C (chỉ trip khi `SAFE_TRIP_ON_BUS_LOSS = 1`, mặc định 0 = chỉ báo LED), bit6 ALERT cắt nhưng không xác nhận được nguyên nhân, bit7 dự phòng |

- Mọi trip **latch** đến khi ClearTrip; cụm TRIPPED giữ PWR_EN thấp. Chỉ lệnh ClearTrip mới cho phép bật lại.
- Một INA chỉ cắt **cụm của nó** (EN i). Các cụm khác không bị ảnh hưởng.
- Mã nguyên nhân của cụm = bit **id nhỏ nhất** đang set trong byte INA của cụm và byte hệ thống tại lúc phân loại (khoảng 100 ms sau khi cắt, hoặc lúc ClearTrip). Giữ nguyên sau ClearTrip. Ví dụ: INA2 SHNTOL = `1×8+1 = 9`; INA4 BUSUL = `3×8+4 = 28`; ALERT không rõ = `4×8+6 = 38`.
- Khi trip, đường nhanh (ngắt ALERT) cắt EN ngay, vài µs; phân loại sau.

## 6. Hướng dẫn bổ sung vào phần mềm PC
1. **Thêm loại PSU mới** (tên gợi ý `INA4`). CMD giống loại chính nên chỉ cần **thêm bộ giải mã `81 81` thứ hai**: đọc byte 78, bằng `02` thì dùng layout INA4, bằng 00 thì dùng layout loại chính. Nên cho người dùng chọn loại PSU khi kết nối và cảnh báo nếu byte 78 không khớp loại đã chọn. Mask của `01 01` và ảnh cấu hình của `04 04` cũng hiểu theo loại (mục 4).
2. **Khung gửi**: giống hệt loại chính (header `AB CD`, CMD 2 byte, ADDR, payload, CRC16-CCITT-FALSE tính từ ADDR đến hết payload, tail `E1 E2`), độ dài lệnh 13, 13, 13, 915.
3. **Giải mã `81 81`**: kiểm tra độ dài 310, header/tail, CRC, `byte[2..3] == 81 81`, `byte[78] == 02` và `byte[77]` đúng phiên bản hỗ trợ (hiện 1); sai thì bỏ khung.
4. **Hiển thị từng cụm (1..4):** trạng thái (byte 43+), PWR_EN, VBUS (V), CURRENT (A), nhiệt độ INA (°C), cờ tươi/cfg_ok (byte 41), `trip_count`, nguyên nhân. Kênh không tươi: hiển thị "mất dữ liệu", **không** hiển thị 0 như giá trị thật.
5. **Công thức đổi đơn vị**: mục 3. Mã mẫu có sẵn trong `tools/pc_reference/psu_ina4_demo.py` (`parse_monitor`, `describe_cause`).
6. **Trip và log:**
   - Phát hiện trip mới bằng `trip_count` của cụm thay đổi (so sánh khác, xử lý tràn u16) hoặc `safe_state` chuyển sang 4. PSU **không gửi thời điểm trip**, PC tự ghi thời điểm nhận.
   - Ghi log: cụm, mã nguyên nhân (mô tả bằng bảng mục 5), 5 trip byte, VBUS/CURRENT/DIETEMP của lần đọc cuối **trước** khi gửi ClearTrip.
   - Nếu `trip_count` tăng từ 2 trở lên giữa hai lần đọc ⇒ báo lỡ trip (chỉ biết nguyên nhân lần cuối).
   - Giao diện giữ cảnh báo trip đến khi người vận hành xác nhận (độc lập với ClearTrip gửi xuống PSU).
7. **Trình tự vận hành:**
   1. Ghi cấu hình ngưỡng (`04 04`), đọc lại `03 03` để so sánh; cấu hình INA hiệu lực khi cụm ở OFF.
   2. Bật cụm: `01 01` với Mask; theo dõi byte 43+ đi `1 → 2 → 3` (OFF → ARMING ≈ 0.4 s → ON).
   3. Khi TRIPPED: đọc và ghi log nguyên nhân, gửi `01 01` với ClearTrip = 1, **khung sau** gửi lệnh bật lại. Kiểm tra byte 66 (kết quả 2 = lệnh bật bị từ chối).
   4. Lệnh điều khiển không có ACK: xác nhận bằng cách đọc `81 81` (byte 65..68: lệnh cuối, kết quả, bộ đếm tăng).
8. **Chu kỳ hỏi:** INA cập nhật ≈ 60 ms; hỏi 100–200 ms là đủ. Firmware không tự phát. Không tăng tốc độ hỏi quá nhanh (bỏ qua nếu cổng đang bận; xem `tx_skipped`).
9. **Kiểm tra tự động:** `python tools/pc_reference/psu_ina4_demo.py --selftest` đối chiếu một khung mẫu do firmware sinh (`docs/PSU_FRAME_EXAMPLES.md`, mục `81 81`) để kiểm tra bộ giải mã của PC.

## 7. Khác biệt so với loại chính (để không nhầm khi hai loại cùng tồn tại)
| Mục | Loại chính | INA4 |
|---|---|---|
| CMD | 01 01, 02 02, 03 03, 04 04, 81 81, 82 82 | giống hệt |
| Cụm | 3 DCM/cụm, chỉ EN cụm 1 | 1 DCM + 1 INA + 1 EN mỗi cụm, 4 cụm |
| Dữ liệu | dòng, nhiệt độ DCM1..3 cụm 1 (không VBUS) | VBUS, dòng, nhiệt độ INA của cả 4 cụm |
| Ngưỡng | STM so ngưỡng ADC + INA | chỉ ngưỡng INA (thanh ghi) |
| Trip byte | 31 byte (228..258) | 5 byte (59..63) |
| FT | có | không dùng |
| Mã loại ở byte 78 của `81 81` | 00 | `02` |

## 8. Việc cần làm trên board / CubeMX trước khi build
- Khai báo 3 chân GPIO Output push-pull, mức đầu = **thấp**, đặt User Label **`PWR_EN2`, `PWR_EN3`, `PWR_EN4`** (sinh `PWR_EN2_Pin`, `PWR_EN2_GPIO_Port`... trong `main.h`). Cụm 1 dùng `PWR_EN_CTRL` hiện có (PB9), hoặc đổi label thành `PWR_EN1`. Nếu chưa khai báo, build vẫn qua nhưng có `#warning` và cụm đó **không bật được** (an toàn). Chân tham chiếu ở `PSU_stm32h7/App/psu_board.h`.
- Cực tính chân EN: `SAFE_PWR_ACTIVE_HIGH` trong `safety.h` (mặc định 1 = cao là bật). Đo bằng đồng hồ trước khi nạp.
- ALERT4 (PA5, EXTI9_5) đã cấu hình sẵn trong `main.c`. Bốn INA đã khai báo ở `app_main.c`.

## 9. Giới hạn hiện tại
- Chưa build ARM và chưa thử trên phần cứng (chỉ test trên PC: `make -C tests/host test`).
- Chưa có tự phục hồi, phân loại trip cắt/cảnh báo, bit "không đọc được INA".
- Các ngưỡng mặc định đều tắt cho đến khi PC ghi cấu hình.
