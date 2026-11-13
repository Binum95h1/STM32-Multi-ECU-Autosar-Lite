# Trạng thái nghiệm thu REPORT1

Hồ sơ đầu vào ghi R2D140 đã có build/readback và thử chức năng trên bench. R2D141 REPORT1 mới có test host trong hồ sơ; cần build lại và nghiệm thu trên board. Kết quả build/test mới của bản Git nằm ở [README cấp repository](../../README.md), không thay cho nghiệm thu board. Bắt đầu bằng check và build hai profile theo [UART_REPORT_GUIDE.md](UART_REPORT_GUIDE.md). Sau khi build đạt, regression trên board tập trung tính năng đã chốt và ảnh hưởng của log. Khi nạp bản mới, guard logic acceptance áp dụng cho revision đó.

---

# Điều kiện nghiệm thu và ngữ cảnh lịch sử

Kết quả lịch sử ở bảng dưới thuộc các lượt bench được mô tả trong gói đầu vào. Đây là ghi nhận kế thừa, không phải phép thử mới của bản Git. [Hồ sơ R2D140 được chọn](../../evidence/r2d140_baseline/) giữ kết quả build/readback cần thiết; nhật ký bàn giao cá nhân và raw UART lỗi được loại khỏi bản source.

## Điều kiện nghiệm thu R2D141 trước khi nạp profile run

1. Build profile logic và đối chiếu readback của từng role khi ngắt VM. Dùng ba ECU cùng revision cho lượt nghiệm thu.
2. Giữ VM ngắt. Kiểm Airbag khởi tạo và báo healthy, tín hiệu collision lên LCD/còi, latch và reset. Thử thêm lỗi đọc và phục hồi I²C bằng fixture hoặc test hook theo AIR-04/AIR-07 và INT-05. Kết quả hook chỉ bao phủ policy; ghi riêng phép thử bus I²C vật lý nếu thực hiện.
3. Xác nhận Main/ABS vẫn xử lý phanh, peer stale và re-arm trong lượt logic. Lưu log/trace và kết quả. Sau khi logic đạt mới dùng profile run theo guard.
4. Khi dùng run, thực hiện INT-01–03 và ABS-05 trong [SYSTEM_TEST_CASES.json](SYSTEM_TEST_CASES.json). Ghi rõ phép đo và quan sát.

## Bằng chứng từ các revision trước

| Nhóm | Hành vi đã kiểm tra | Trạng thái |
|---|---|---|
| Ga/encoder | Ga tăng làm motor quay và feedback tốc độ có thay đổi | Đạt trong các lượt bench đã ghi |
| Brake | Giữ ga, nhấn brake làm PWM0 và motor dừng | Đạt theo lượt functional |
| Re-arm | Nhả brake khi còn giữ ga không tự chạy; ga0 rồi tăng mới chạy | Đạt theo lượt functional |
| Direction | Ga0, bánh dừng rồi đổi chiều; encoder vẫn có xung | Đạt theo lượt functional |
| Collision | Tác động MPU theo bài đã thử; LCD/còi và khóa motor đúng | Đạt theo quan sát và log hợp lệ trước đó |
| Peer reset/timeout | Reset có chủ ý, timeout và phục hồi yêu cầu neutral | Đạt trong các kịch bản đã ghi |
| Cap80 | Tốc độ feedback khoảng25–26cm/s; người dùng quan sát nhiệt/bánh ổn | Đạt giới hạn lượt bench; không là qualification tải/stall |
| Endurance raw UART | Capture620.25s có dữ liệu hỏng | Không đạt toàn vẹn log; tiếp tục debug đã hoãn theo yêu cầu |

Nếu sau này thay đổi logic/driver/pin/source ảnh hưởng hành vi, chọn regression phù hợp với thay đổi; không tự tăng duty hoặc bắt người dùng lặp toàn bộ bài vì thay tài liệu.

Đối với một lần flash mới, công cụ vẫn yêu cầu chọn đúng role/probe, nguồn motor đã ngắt và các xác nhận profile run. Những cờ này là khai báo điều kiện người thao tác, không phải công cụ tự đo dây/nguồn. Việc đã pass bench không tự xác định ST-LINK hiện đang nối board nào.

Setup kế thừa dùng cap80, VM12V và một motor. Không có kết luận về động cơ kẹt trục, current peak, tải cơ mới, WCET hay chứng nhận production trong các kết quả này.
