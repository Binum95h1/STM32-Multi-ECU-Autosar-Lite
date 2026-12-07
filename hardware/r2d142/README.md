# Firmware ba ECU — R2D142 TB6612 PCB1

Ba ECU STM32F103C8 giao tiếp qua CAN 500 kbit/s. MAIN đọc ga, phanh và chiều chạy, đồng thời cập nhật LCD. ABS điều khiển motor qua TB6612 và đọc encoder. AIRBAG đọc MPU6050 và báo va chạm bằng buzzer.

## Thay đổi từ R2D141

- Ngưỡng PWM để ABS bắt đầu giám sát kẹt motor tăng từ 15% lên 35%. Thay đổi xử lý trường hợp vặn ga chậm trên PCB dùng pin 2S, khi motor cần thêm duty để thắng ma sát trước khi encoder bắt đầu đếm.
- Profile `run20` giới hạn PWM ở 20%, dưới ngưỡng kích hoạt giám sát kẹt từ encoder.
- Log khởi động của cả ba ECU và log chẩn đoán ABS hiển thị R2D142. Test host 34 và 35 lần lượt mô phỏng ga tăng chậm và lỗi kẹt motor ở ga trung bình.
- Sơ đồ chân và CAN v2 kế thừa R2D141. Xem [giao diện PCB](../r2d141/PCB_INTERFACE_CONTRACT.md), [cách đấu dây](../r2d141/WIRING_DIRECT.md) và [CAN contract](../r2d141/CAN_CONTRACT.md).

`source_manifest.json` giữ nguyên 204 hash của gói nguồn R2D142. Bản Git giữ công cụ build đa nền tảng từ R2D141 và yêu cầu chỉ định serial ST-LINK khi flash.

## Kiểm tra và build

Chạy từ thư mục `hardware/r2d142` với Python 3.10+, GCC native cho test host và Arm GNU Toolchain cho build firmware. GNU Make là tùy chọn.

```sh
python tools/release.py check
python tools/release.py test --out reports/host_local
python tools/release.py build --profile logic --out reports/logic_local
python tools/release.py build --profile run --out reports/run_local
```

Build tạo image cho MAIN, ABS và AIRBAG. Profile `logic` tắt đầu ra motor. Xem hướng dẫn chọn toolchain và serial ST-LINK trong [tài liệu công cụ](../r2d141/README.md).

[Manifest phát hành](RELEASE_MANIFEST.json) ghi 51 suite host, 438 lượt chạy với UBSan và build ARM đạt cho cả ba ECU ở profile `logic` và `run`. Chủ dự án xác nhận đã nạp firmware và chạy được trên PCB-R2. Phiên bản đã nạp và các ca thử trên board chưa được ghi trong [cập nhật phần cứng](../../README.md#pcb-r2-runtime-status).
