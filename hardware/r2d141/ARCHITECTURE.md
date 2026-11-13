> R2D141 REPORT1 thay đổi nội dung log/BOOT. Pin, clock, peripheral, protocol và thuật toán kế thừa R2D140. Hồ sơ nghiệm thu R2D140 là lịch sử; R2D141 vẫn cần nghiệm thu trên board. Kết quả build/test mới của bản Git nằm ở [README cấp repository](../../README.md).

# Kiến trúc ba ECU — R2D141 kế thừa R2D140

Ba STM32F103C8 trên Classical CAN 500 kbit/s danh định, standard 11-bit. Luồng chức năng SWC → RTE → ComIf → PduR → CanIf → MCAL → peripheral. Các lớp được tự viết cho mô hình đồ án AUTOSAR Classic-like/Lite.

| ECU | Luồng chính |
|---|---|
| Main | PA4 ADC, PB0 brake, PB1 direction → MainNodeS → ID0x121. ID0x122/0x111 → interlock, tốc độ, LCD PB6/PB7 |
| ABS | ID0x121 → CRC/counter/session/freshness → AbsNodeS → MotorIf → TIM1_CH3 PA10, PB0/PB1 → TB6612 |
| ABS feedback | TIM2 PA0/PA1 → encoder → tốc độ → ID0x122 |
| Airbag | MPU6050/I2C PB6/PB7 → health và collision latch → ID0x111, buzzer PA10 |
| DIAG | ID0x211/0x212/0x213 → trạng thái controller CAN |

Brake, neutral hoặc fault đặt PWM0 và direction00 theo policy. Reversal dùng ramp-down, đợi dừng và encoder quiet, setup hướng trước PWM. Thời gian trong source là cấu hình, chưa có trace phần cứng để chứng minh latency.

Profile run cap80, motor1, watchdog OFF, test hooks OFF. Các hằng CPR1976.15 và wheel diameter67mm là cấu hình bench đã dùng. UART dùng IRQ TX ring, raw capture integrity còn deferred.

Chi tiết giao thức ở [CAN_CONTRACT.md](CAN_CONTRACT.md), giao diện PCB ở [PCB_INTERFACE_CONTRACT.md](PCB_INTERFACE_CONTRACT.md), điều kiện nghiệm thu ở [BENCH_PLAN.md](BENCH_PLAN.md). [Hồ sơ R2D140 được chọn](../../evidence/r2d140_baseline/) giữ ngữ cảnh baseline; bản Git không chứa ảnh firmware đã nạp hoặc toàn bộ gói bàn giao lịch sử.
