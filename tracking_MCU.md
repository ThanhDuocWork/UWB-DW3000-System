# Tracking MCU: OTA giữa Raspberry Pi 4 và ESP32 Anchor

Cập nhật: 2026-12-07. Phạm vi: hai milestone UART đầu tiên trong mục 10 của `MCU_plan.md`. Cả hai đều không cần Tag, Wi-Fi hoặc HTTP server và không yêu cầu ghi image hay journal.

| Milestone | Đã triển khai | Bằng chứng hiện có |
|---|---|---|
| 1. Đọc trạng thái | Pi gửi GET_STATUS, Anchor trả trạng thái firmware | Host test PASS. Người vận hành đã xác nhận kết nối Pi ↔ MCU; chưa có log hai đầu trong bản tổng hợp này chứng minh một giao dịch với probe tắt. |
| 2. Từ chối OTA_TRIGGER | So phiên bản và kiểm tra cấu trúc payload trước khi trả lời | Host test PASS trên PC (MSVC). Chưa có kết quả test milestone 2 trên board. |

## Milestone 1: GET_STATUS

- Pi pin 8 TX → ESP32 GPIO25 RX; Pi pin 10 RX ← ESP32 GPIO26 TX; Pi pin 6 → GND. UART2 chạy 115200, 8N1, không flow control. Log debug đi qua UART0/USB.
- Frame dùng header AA 55, LEN little-endian, CRC16-CCITT-FALSE tính trên CMD + LEN + payload. Task nhận UART2 giải mã request 0x32 và trả 0xB2 gồm state, progress, err, version và role.
- Mẫu đối chứng với journal Idle, Anchor A.1:

~~~text
Pi  → MCU: AA 55 32 00 00 59 67
MCU → Pi : AA 55 B2 0E 00 00 00 00 03 41 2E 31 06 61 6E 63 68 6F 72 D0 8D
~~~

- Đã thêm chế độ chẩn đoán tùy chọn `PI_UART_DIAG`: in hex byte RX ra UART0 và tự phát 0xB2 mỗi giây trên UART2. Log board đã ghi nhận Anchor A.1, UART2 ready và driver nhận 21/21 byte mỗi lần phát probe. Đây không phải bằng chứng request/response thật.

## Milestone 2: OTA_TRIGGER chỉ xử lý từ chối

Payload 0x31: độ dài version + version + độ dài URL + URL. Kiểm tra cấu trúc trước khi so với phiên bản đang chạy. URL dài 0 được phép trong testcase.

| Request gửi vào Anchor A.1 | Phản hồi |
|---|---|
| Target A.1, payload đúng | 0xB1, result 0x02 SAME_VERSION. Frame: AA 55 B1 01 00 02 D7 14. |
| Độ dài version hoặc URL vượt số byte thực có, CRC đúng | 0xFF NACK, payload 31 01 (lỗi cấu trúc payload). |
| Target khác phiên bản đang chạy, payload đúng | Tạm trả 0xB1 BAD_PARAM; chưa hỗ trợ ACCEPTED hoặc tải manifest ở milestone này. |

Host test trong `OTA/tests/pi_status_test.cpp` đã kiểm tra cùng phiên bản, version bị cắt, URL bị cắt và phản hồi GET_STATUS với trạng thái Idle sau mỗi ca. Test dùng codec, không truy cập flash thật. Hai nhánh từ chối không khởi động download hoặc yêu cầu swap.

## Việc còn lại trên board

1. Chạy Anchor A.1 với journal Idle và `PI_UART_DIAG=OFF`; chỉ một chương trình Pi giữ cổng serial.
2. Gửi 0x32; đối chiếu phản hồi 0xB2 với mẫu milestone 1 và log MCU nhận cmd=0x32.
3. Gửi 0x31 cùng phiên bản, rồi một frame 0x31 sai độ dài payload nhưng CRC đúng. Đối chiếu lần lượt SAME_VERSION và NACK; sau mỗi ca gửi lại 0x32, xác nhận Anchor vẫn Idle.
4. Ghi TX/RX phía Pi và log UART0 tương ứng trước khi đánh dấu BOARD PASS và chuyển sang milestone 3 (download/verify, chưa swap).
