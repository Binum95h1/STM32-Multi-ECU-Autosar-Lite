# Giao thức CAN application v2

Bus dùng standard ID 11 bit, 500 kbit/s, data frame, DLC **đúng 8 byte**. Giữ nguyên chân CAN và bit timing của R1. CRC/counter dưới đây do đồ án tự thiết kế; không gọi là AUTOSAR E2E profile hoặc cơ chế bảo mật chống phát lại.

| ID / hướng | Chu kỳ danh định | B0 | B1 | B2 | B3 | B4 | B5 | B6 | B7 |
|---|---:|---|---|---|---|---|---|---|---|
| 0x121 Main→ABS | 20 ms | ADC thấp | ADC cao, bit0..3 | brake 0/1 | direction 0/1 | seq | session | 2 | CRC8 |
| 0x122 ABS→Main | 100 ms | speed1 cm/s | speed2 cm/s | state 0..4 | seq | DTC bit0..2 | session | 2 | CRC8 |
| 0x111 Airbag→Main | 50 ms | collision latch 0/1 | seq | health 0..5 | init step | sample age /10 ms | session | 2 | CRC8 |

Khi chỉ có một motor, speed2 bằng 0 và Main chỉ dùng speed1 để hiển thị. Sample age saturate ở 255, tương ứng từ 2550 ms trở lên.

## CRC và session

CRC8: polynomial 0x1D, init 0xFF, xorout 0xFF, xử lý MSB trước. Input là CAN ID high byte, CAN ID low byte, rồi B0..B6; không đưa B7 vào phép tính. Decoder kiểm ID được route, DLC, version, CRC và miền giá trị trước khi giao cho SWC.

Session là bộ đếm boot 8 bit trong backup registers. Mỗi reset tăng một lần nếu backup domain còn dữ liệu. Nếu mất cả VDD/VBAT, session có thể trở lại 1; đây không phải mã duy nhất toàn cục. Sau mất liên lạc, policy resync vẫn kiểm counter có tiến.

Ba ID diagnostic 0x211/0x212/0x213 giữ payload R1 và không thuộc CRC application v2 này. Main/Airbag gửi diagnostic 1 Hz; ABS tối đa 2 Hz, R2D141 ghi UART snapshot định kỳ cả khi healthy; snapshot không chứng minh trạng thái liên tục giữa hai lần đọc.

## Sensor health và collision

| Giá trị | Ý nghĩa |
|---:|---|
| 0 | INITIALIZING: đang khởi tạo |
| 1 | HEALTHY: đã có ít nhất 3 sample mới hợp lệ |
| 2 | READ_FAULT: lỗi giao dịch đọc |
| 3 | INIT_FAULT: probe/cấu hình/verify không đạt |
| 4 | RECOVERING: chưa đủ 3 sample sau phục hồi |
| 5 | STALE: sample không cập nhật trong 150 ms |

Airbag khởi tạo theo state machine, không chờ sensor vô hạn trước khi chạy ứng dụng. Sau lỗi, retry có backoff 1 giây. Cấu hình MPU6050 ở ±8g, 4096 LSB/g, kiểm DRDY và xác minh lại scale/power/interrupt enable định kỳ. Health vẫn được công bố khi sensor lỗi nếu CAN còn hoạt động.

Collision giữ logic mẫu: x²+y²+z² >2500² mg², gồm cả gravity. Một khi latch, sensor lỗi hoặc phục hồi không xóa collision; reset Airbag mới xóa. Đây là điều kiện mô phỏng, không phải thuật toán phân loại tai nạn thực tế. Ngoài collision, còi giữ im theo yêu cầu của người dùng.

## Freshness, counter và recovery

- Timestamp nhận được chụp tại ingress, không lấy lúc SWC đọc mailbox. Dữ liệu chờ xử lý lâu không được coi là mới.
- Duplicate không cập nhật tuổi nhận. Wrap 255→0 hợp lệ; delta 1..127 là tiến, delta >=128 bị coi là cũ khi link còn fresh.
- Main cần 3 frame hợp lệ có counter tiến từ mỗi peer và tuổi nhận <500 ms. ABS giữ policy command timeout >300 ms.
- Session đổi làm tăng `restart` riêng, không cộng nhầm vào `gap`. Sau timeout, stream counter lùi phải có hai counter ứng viên tiến liên tiếp trong timeout mới được resync. Counter cũ đứng yên không làm mới freshness.
- Counter 8 bit không cho biết chính xác số frame đã mất nếu dừng quá lâu hoặc qua nhiều vòng wrap. Các thống kê là application accounting, không thay CAN analyzer.
- Main startup hoặc có fault: gửi ADC0/BRAKE1. ABS stale làm speed hiển thị không khả dụng. Một frame Airbag SAFE không xóa lỗi peer/sensor/protocol khác.
- Main cần ga<=80 ổn định 500 ms, đủ health và không nhấn brake để re-arm. ABS vẫn có neutral-arm 500 ms riêng. Vì hai cấp interlock, thời gian chờ thực tế có thể dài hơn 500 ms.

ABS DTC bit0=CAN timeout; bit1=motor no response; bit2=invalid command/protocol. Lỗi protocol được clear sau chuỗi lệnh đúng CRC/counter và ga0 ổn định 500 ms, **kể cả Main đang giữ brake1**. Clear lỗi không cấp quyền chạy; brake và neutral-arm vẫn độc lập. Điều này tránh hai ECU chờ nhau mãi khi Main đang báo DRIVE FAULT.

Motor no response giữ latch: kiểm encoder/nguồn/driver, về ga0 và reset ABS sau khi xử lý nguyên nhân. Không che lỗi bằng tăng duty hoặc bỏ monitor. State ABS: 0 STOP, 1 FORWARD, 2 REVERSE, 3 BRAKE, 4 FAULT.

## Stop reason Main

Bitmask: 1 Airbag link; 2 ABS link; 4 sensor; 8 collision; 16 ABS drive fault; 32 protocol; 64 chưa hoàn tất neutral re-arm; 128 throttle ADC invalid. Nhiều bit có thể cùng tồn tại. LCD hiển thị lý do ưu tiên; UART `STOP=` giữ đủ mask.

R1 và R2 không tương thích application payload. Không nhận legacy rồi mặc định healthy; phải cập nhật cả ba ECU trước khi demo có công suất motor.
