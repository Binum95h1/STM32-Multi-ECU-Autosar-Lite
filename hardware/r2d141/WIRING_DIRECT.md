# Đấu dây hiện tại — TB6612 / ba STM32F103C8

Sơ đồ này thay cho hướng dẫn XY160D/relay cũ. Giữ setup đã chạy đúng; tắt nguồn trước khi đổi dây. PA10 của ABS và PA10 của Airbag thuộc hai MCU khác nhau.

## ABS và TB6612

| TB6612 | Nối với |
|---|---|
| VCC | 3V3 |
| VM | Nguồn motor 12V đang dùng |
| GND | GND ABS và âm nguồn motor |
| PWMA | ABS PA10, TIM1_CH3, PWM khoảng2kHz |
| AIN1 | ABS PB0 |
| AIN2 | ABS PB1 |
| STBY | 3V3 theo setup bench đã test |
| A1/A2 | Hai dây cuộn motor GA25-370 |
| PWMB/BIN1/BIN2 | GND |
| B1/B2 | Để trống |

Encoder: nguồn3V3/GND như setup đã test; A→ABS PA0, B→ABS PA1. Giữ một motor GA25-37012V130rpm, ratio1:45, CPR1976.15 và wheel diameter67mm trong profile hiện tại. Cap80 là giới hạn duty, không phải giới hạn dòng.

Các tên A1/A2 bên công suất không phải AIN1/AIN2 bên điều khiển. Đối chiếu chữ in module; không giữ các dây buộc IN/PWM dùng cho bài đo tĩnh cũ khi nối MCU.

| PINS trong log | PB0 | PB1 | Lệnh phần mềm |
|---:|---:|---:|---|
|0|0|0|Dừng, PWM0|
|1|1|0|Chiều0|
|2|0|1|Chiều1|

Chiều quay vật lý phụ thuộc dây motor. PINS không chứng minh trạng thái thật của đầu ra driver hoặc short-brake.

## Main

| Tín hiệu | Nối với |
|---|---|
| Ga | Hai đầu biến trở3V3/GND; cần gạt→PA4 |
| Brake | Công tắc PB0→GND, active LOW |
| Direction | Công tắc PB1→GND, active LOW |
| LCD SCL/SDA | PB6/PB7 |
| LCD | Địa chỉ0x27; giữ nguồn/cách đấu đã test |

Không đưa5V vào ADC PA4.

## Airbag

| Tín hiệu | Nối với |
|---|---|
| MPU6050 nguồn | 3V3/GND theo setup đang dùng |
| MPU6050 SCL/SDA | PB6/PB7 |
| AD0 | GND, địa chỉ mặc định0x68; driver hỗ trợ probe0x68/0x69 |
| MPU INT | Không dùng trong setup hiện tại |
| Buzzer | PA10 qua220Ω nối tiếp tới buzzer+, buzzer−→GND |
| Pull-down buzzer | 910Ω từ PA10→GND, theo phần cứng người dùng đã dùng |

Đây là buzzer mô phỏng collision, không có cơ cấu kích nổ airbag.

## CAN chung ba ECU

Mỗi MCU: PA12→TXD/D của transceiver; PA11←RXD/R. Giữ transceiver3V3 và cách đấu đã test. Nối CANH↔CANH, CANL↔CANL và GND chung. Hai điện trở120Ω ở hai đầu bus; khoảng60Ω giữa H/L khi mất nguồn là kiểm tra tương đương của hai termination, không phải kết quả đo mới.

## UART tùy chọn

PA2 TX của một ECU→RXD USB-UART và GND chung; adapterTXD/VCC để trống. Cấu hình115200/8N1/flowNone. Chỉ một ECU TX nối vào RXD adapter tại một thời điểm.

UART đang được hoãn debug theo yêu cầu. Pull-up UART thử thêm trước đó không thuộc setup chốt; không yêu cầu thêm điện trở, capture hoặc test lại trong cleanup. GND hệ thống phải giữ nguyên dù tháo USB-UART.

Bản Git giữ cấu hình đấu dây từ hồ sơ đầu vào; PDF datasheet và nhật ký bàn giao cá nhân không được đóng gói. Đối chiếu đúng module TB6612 đang dùng khi triển khai. Các giới hạn nghiệm thu được ghi trong [BENCH_PLAN.md](BENCH_PLAN.md); hồ sơ baseline được chọn nằm ở [evidence/r2d140_baseline](../../evidence/r2d140_baseline/).
