# Hướng dẫn phần mềm PC: bản tin giám sát 81 81 mới (PROTO_REV 2)

> **Nhánh `claude/ina4-variant`:** hướng dẫn cho loại INA4 nằm ở `docs/PSU_INA4_PROTOCOL.md` (mục 6). File này chỉ áp dụng cho loại chính.


Nguồn chuẩn: `docs/PSU_Message_Spec_newTripCodeMonitor_v4.xlsx`, `docs/PSU_PROTOCOL.md`. Byte đếm từ 0 (AB = byte 0), số nhiều byte là big-endian.
Khung `81 81` vẫn 310 byte, CRC16 vẫn tính từ byte 4 đến byte 305. Chỉ thay đổi nội dung từ byte 228.

## 1. Hành vi của PSU (để PC hiển thị đúng)
- Mọi trip đều **latch**: cụm vào TRIPPED, PWR_EN cắt, giữ nguyên đến khi PC gửi ClearTrip. Chưa có tự phục hồi, chưa phân loại cắt/cảnh báo.
- Lệnh bật cụm đang TRIPPED bị bỏ qua (không ACK; kiểm tra byte 278 = 2).
- Trình tự bật lại: gửi `01 01` với ClearTrip = 1 → cụm về OFF → **khung sau** gửi lệnh bật (Mask).
- ClearTrip xoá 31 trip byte và cờ INA, **không** xoá `trip_count` và mã nguyên nhân (đó là lịch sử từ lúc reset).
- Reset PSU: mọi thứ về 0, `trip_count` = 0, nguyên nhân = FF.

## 2. Bản đồ byte mới
| Byte | Nội dung |
|---|---|
| 5..22 | DCM1..3 của cụm 1: I_OUT_ADC (3B), TEMP_ADC (3B) — không đổi |
| 228..258 | **31 trip byte** (TRIPn = byte 227+n). Trước đây 10 byte (228..237) |
| 259 | bit 0..3 = PWR_EN cụm 1..4; bit 4..7 = FT cụm 1..4 (tức thời) |
| 260 / 264 / 268 / 272 | safe_state cụm 1..4: 0 BOOT, 1 OFF, 2 ARMING, 3 ON, 4 TRIPPED |
| 261-262 / 265-266 / 269-270 / 273-274 | trip_count cụm 1..4 (u16, **tổng** từ reset, tràn quay vòng) |
| 263 / 267 / 271 / 275 | mã nguyên nhân lần trip gần nhất cụm 1..4 (FF = chưa có) |
| 276 | slot ('A' app) |
| 277 / 278 | lệnh cuối (01 điều khiển, 04 ghi cấu hình) / kết quả (0 OK, 2 bật bị từ chối, 3 Flash lỗi, 4 hoãn) |
| 279-280 | bộ đếm lệnh (u16) |
| 281-282 | rx_badcrc (u16) |
| 283-284 | tx_skipped (u16, đã gộp tx_error + tx_stuck) |
| 285-288 | uptime giây (u32) |
| 289 | phiên bản giao thức = 2 |
| 290..305 | dự phòng (00) |

**Đã bỏ** so với bản cũ: PWR_EN riêng từng byte, các bộ đếm rx_frames, rx_badaddr, rx_uart_err, rx_overrun, tx_sent, tx_error, tx_stuck, 4 byte version u32. Offset cũ (238..) không còn đúng. Nên kiểm tra byte 289 == 2 và từ chối giải mã nếu khác.

## 3. Bảng trip code
Bit của phần cứng chưa có (cụm 2..4, AMC, XDP, INA4, Supply) luôn 0.

| Byte | Ý nghĩa |
|---|---|
| TRIP1/3/5/7 (228/230/232/234) | DCM MAX cụm 1/2/3/4. Bit 0..2 = I_OUT_ADC1..3 vượt MAX, bit 3..5 = TEMP_ADC1..3 vượt MAX, **bit 6 = FT**, bit 7 dự phòng |
| TRIP10/12/14/16 (237/239/241/243) | DCM MIN cụm 1..4. Bit 0..5 như trên (dưới MIN), bit 6..7 = 0 |
| TRIP2/4/6/8, TRIP9, TRIP11/13/15/17, TRIP18 | AMC/XDP, Supply: chưa dùng (00) |
| TRIP19..22 (246..249) | INA1..4: bit0 TMPOL, bit1 SHNTOL, bit2 SHNTUL, bit3 BUSOL, bit4 BUSUL. Không còn POL |
| TRIP23..30 (250..257) | XDP1..4: chưa dùng (00) |
| TRIP31 (258) | bit0 cấu hình INA sai; bit1..4 không đọc được INA1..4 (đã gán, **firmware chưa phát sinh**); bit5 mất I2C; bit6 ALERT cắt nhưng không rõ nguyên nhân |

**Mã nguyên nhân** `id = (byte − 228) × 8 + bit` (0..247). Ví dụ: I_OUT_ADC1 vượt MAX cụm 1 = 0; FT cụm 1 = 6; I_OUT_ADC1 dưới MIN cụm 1 = 72; INA1 SHNTOL = 145; INA3 BUSOL = 163; ALERT không rõ = 246. PC nên tự dựng bảng id → chuỗi mô tả từ bảng trên. Là bit có id nhỏ nhất đang set của cụm khi trip được phân loại (~100 ms sau lúc cắt), không phải bit xảy ra sớm nhất theo thời gian. Một lần trip có thể set nhiều bit: hiển thị tất cả bit đang set trong 31 byte.

## 4. Gợi ý xử lý phía PC
1. **Phát hiện trip mới:** so `trip_count` giữa hai lần đọc (xử lý tràn u16: so sánh khác nhau, không phải lớn hơn). Cũng đổi sang state 4 là trip. Khi đổi, ghi log: thời điểm PC nhận (PSU không gửi thời gian trip), cụm, nguyên nhân (263 ...), toàn bộ 31 byte trip.
2. **Trip lỡ:** nếu `trip_count` tăng ≥ 2 giữa hai lần đọc, ghi log "mất ≥ n−1 lần trip", chỉ có nguyên nhân của lần cuối.
3. **Latch phía giao diện:** hiển thị cảnh báo trip cho đến khi người vận hành xác nhận trên giao diện (độc lập với việc gửi ClearTrip tới PSU). PSU chỉ giữ trip đến ClearTrip.
4. **Sau ClearTrip:** 31 trip byte về 0, nhưng nguyên nhân (263..) và `trip_count` giữ lại: dùng làm "trip gần nhất" cho giao diện. Nhớ đọc/ghi log **trước** khi gửi ClearTrip.
5. **FT:** bit 4..7 byte 259 là mức tức thời (không latch); bit 6 trong TRIP1/3/5/7 là bản latch.
6. **Bật nguồn:** gửi Mask, rồi kiểm tra byte 260 chuyển 1 → 2 → 3 và byte 259 bit 0. Nếu byte 278 = 2 thì cụm đang TRIPPED.
7. **Sức khoẻ liên lạc:** `rx_badcrc`, `tx_skipped` chỉ nên xem theo độ tăng; `uptime` giảm = PSU vừa reset.
