# Firmware ba ECU — R2D141 TB6612 REPORT1

Bộ source cho ba STM32F103C8 giao tiếp CAN 500 kbit/s: Main đọc ga/phanh/chiều và hiển thị LCD; ABS điều khiển một motor GA25-370 qua TB6612 và đọc encoder; Airbag đọc MPU6050, giữ trạng thái collision và báo bằng buzzer. Các lớp SWC, RTE, BSW và MCAL được viết thủ công theo hướng AUTOSAR-lite.

R2D141 kế thừa R2D140 và thay đổi log UART/BOOT. Hồ sơ đầu vào ghi R2D140 đã có build/readback và thử chức năng trên bench. **Các kết quả đó thuộc R2D140; R2D141 cần nghiệm thu lại trên board.** Hồ sơ REPORT1 đầu vào ghi 51 suite host/422 lượt chạy. Kết quả kiểm tra mới cho bản Git được ghi ở [README của repository](../../README.md).

## Source và tài liệu

| Đường dẫn | Nội dung |
| --- | --- |
| `cdp_code/main_autosar_f103c8_port/` | Main ECU |
| `cdp_code/abs_autosar_f103c8_can_r1/` | ABS, TB6612 PWM PA10, encoder |
| `cdp_code/airbag_mpu6050_beep_r2/` | MPU6050 và buzzer |
| `tests/`, `tools/` | Test host, build, kiểm tra image và công cụ UART |
| [WIRING_DIRECT.md](WIRING_DIRECT.md) | Cách đấu phần cứng đã ghi trong hồ sơ |
| [PCB_INTERFACE_CONTRACT.md](PCB_INTERFACE_CONTRACT.md) | Chân, clock và giao diện PCB |
| [CAN_CONTRACT.md](CAN_CONTRACT.md) | Payload v2, CRC8, counter, session và timeout |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Luồng giữa các lớp và các ECU |
| [BENCH_PLAN.md](BENCH_PLAN.md) | Điều kiện nghiệm thu trên board |
| [UART_REPORT_GUIDE.md](UART_REPORT_GUIDE.md) | Ý nghĩa log và cách xử lý raw capture |
| [SYSTEM_TEST_CASES.json](SYSTEM_TEST_CASES.json) | Ma trận 70 ca; trạng thái lịch sử không phải 70 ca hardware PASS |
| [CHUONG_4_KIEM_THU_TOAN_HE_THONG.md](CHUONG_4_KIEM_THU_TOAN_HE_THONG.md) | Giải thích ký hiệu và tham chiếu lịch sử trong ma trận |

`source_manifest.json` giữ hash 204 đầu vào MCU của REPORT1. `RELEASE_MANIFEST.json` lưu trạng thái gói đầu vào tại ngày 05/11/2026. Bản Git giữ nguyên source MCU; các thay đổi công cụ và đóng gói được mô tả tại README cấp repository. Báo cáo cục bộ được tạo trong `reports/` và không đưa vào Git tự động.

## Kiểm tra, test và build

Chạy từ thư mục `hardware/r2d141` của repo vừa clone:

```sh
python tools/release.py check
python tools/release.py test --gcc gcc
python tools/release.py build --profile logic
python tools/release.py build --profile run
```

Yêu cầu Python 3.10 trở lên; test cần GCC chạy native trên PC; build cần Arm GNU Toolchain. Đặt compiler trên `PATH`, hoặc truyền `--gcc` và `--arm-bin` bằng đường dẫn thực tế. Với CubeIDE có thể chọn `--ide` hoặc biến `ECU_IDE`. Công cụ dùng GNU Make khi tìm thấy bản tương thích, hoặc tự build bằng Python theo source/flags/recipe trong Makefile; GNU Make là tùy chọn. Dùng `--make` để chọn GNU Make cụ thể.

Mỗi lượt tự tạo thư mục report mới, in đường dẫn `result.json`. Nếu dùng `--out`, chọn tên thư mục chưa tồn tại. Build tạo image cho cả ba ECU, kiểm BIN/ELF, vector và giới hạn bộ nhớ STM32F103C8. Lệnh check/test/build không truy cập MCU.

Profile `logic` tắt đầu ra motor. Profile `run` dùng một motor, PWM PA10, cap80, CPR 1976,15 và bánh 67 mm; watchdog và test hook tắt. Cần cập nhật cả ba ECU cùng protocol v2. Việc nạp là thao tác riêng, yêu cầu role, serial ST-LINK và các xác nhận điều kiện trong [BENCH_PLAN.md](BENCH_PLAN.md); không tự nạp khi build.

Test host dùng mock/register model. Build thành công hoặc image readback đúng không xác nhận giao tiếp CAN vật lý, UART transport sạch, timing/WCET hay tính đúng của toàn hệ thống trên board. Đây là mô hình đồ án; collision điều khiển buzzer và ABS điều khiển motor mô hình.
