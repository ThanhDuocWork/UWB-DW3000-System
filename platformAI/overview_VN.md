# Hướng dẫn đọc platformAI

Đây là bản tiếng Việt để đối chiếu, không phải nguồn quy tắc thứ hai. Có thể xóa riêng file này; các hướng dẫn chính không phụ thuộc vào nó.

| Tầng | File | Ý nghĩa |
|---|---|---|
| 0 | AGENTS.md ở gốc repo | Xác định đang hỏi, review hay yêu cầu sửa. Không cần đọc mọi module cho một câu hỏi đơn giản. |
| 1 | constitution.md | Giữ phạm vi đã duyệt. Khi cần đổi giao diện, chân GPIO hoặc layout ngoài phạm vi thì hỏi owner. Quyền sửa source không bao gồm flash, xóa dữ liệu, commit hay push. |
| Điều phối | agent-workflow.md | Main chọn researching, developing hoặc testing theo việc; vai trò agent không phải một tier. |
| 2 | rules/clean-code.md | Tên thể hiện đơn vị; hàm rõ trách nhiệm; kiểm tra lỗi, độ dài, quyền sở hữu buffer và stack. Chỉ tách helper khi có ích. Không dọn code ngoài phạm vi. |
| 2 | rules/diagnostic-logging.md | Log đúng mức và đúng nơi. Tránh log mỗi vòng lặp; debug tạm mặc định tắt. Phân biệt driver nhận dữ liệu với thiết bị bên kia nhận được. |
| 2 | rules/verification.md | Host test, build và test board là ba mức bằng chứng khác nhau. Chưa chạy thì ghi rõ, không suy ra PASS. |
| 3 | modules/ | Chỉ đọc hướng dẫn của module liên quan. Rule riêng bổ sung chứ không nới lỏng rule chung. |

**Ví dụ chọn module:** sai pin hoặc SPI đọc không được → board-hal; chưa detect preamble → dw3000; khoảng cách âm → ranging; tải image hoặc rollback → ota. Nếu nguyên nhân đi qua ranh giới module thì đọc thêm dependency liên quan, không mặc định sửa cả hai.

**Ví dụ clean code:** dùng timestamp_dtu để phân biệt với timeout_ms. Trong logic dùng tên cho trạng thái; trong test giao thức giữ byte đối chứng độc lập. Comment lý do xử lý timestamp quay vòng, không comment lại câu lệnh gán.

**Đặt tên:** biến dùng danh từ có nghĩa (`retry_count`, không dùng `cnt`); boolean đọc được như điều kiện (`is_connected`, `has_valid_frame`). Hàm bắt đầu bằng hành động: `read_device_id()` đọc phần cứng, `get_cached_id()` lấy giá trị đã lưu. Hàm C public thêm tên module để tránh trùng (`dw3000_read_device_id()`); trong C++ dùng `dw3000::read_device_id()`, không lặp tiền tố. Xem các nhóm động từ và ví dụ trong [rule chính](rules/clean-code.md).
