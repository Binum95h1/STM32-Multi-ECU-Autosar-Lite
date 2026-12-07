# SIL co-simulation: AUTOSAR-lite vs Bare-metal (3 ECU, CAN 500 kbit/s)

Gói này chạy **chính file ELF** của firmware 3 ECU (bản AUTOSAR-lite R2D142 và bản bare-metal
R2D142-BM1) trên trình mô phỏng tập lệnh ARM Cortex-M3 để đo và so sánh hai kiến trúc mà không
cần nạp board. Mọi số liệu tạo ra từ đây là **Simulated Result**, trừ số Flash/SRAM tĩnh và số
liệu diff (đọc trực tiếp từ bản build: **Verified Result**).

Mã nguồn nằm tại [AUTOSAR Lite R2D142](../../hardware/r2d142/) và [bare-metal R2D142-BM1](../../hardware/baremetal-r2-bm1/). Gói nhập kèm [báo cáo](SIM_RESULTS.md), [dữ liệu JSON](results/) và [các hình](figs/FIGURES_INDEX.md).

## Mô hình

| Thành phần | Mô hình |
|---|---|
| CPU | Unicorn 2 (ARMv7-M, Cortex-M3). Thời gian = chu kỳ ước lượng theo basic block, bảng ARM Cortex-M3 TRM r2p1 (LDR 2, STR 2, LDM/STM 1+N, nhánh lấy +3 vì flash 2 wait state, UDIV 7), +2 chu kỳ mỗi lần đọc dữ liệu từ flash, +2 mỗi lần truy cập APB |
| Ngắt | SysTick 1 ms, CAN1 RX1, USART2 TXE chạy handler thật khi PRIMASK = 0, +12/+10 chu kỳ vào/ra |
| Ngoại vi | RCC/FLASH, GPIO, ADC1 (5,67 µs/lần đổi), I2C1 + PCF8574 + MPU6050, TIM1 PWM, TIM2 encoder, USART2 (thời gian 1 byte ở 115200), bxCAN (3 mailbox, FIFO1 sâu 3, bộ lọc list/mask, TEC/REC/ESR, ABOM) |
| Bus | Classical CAN 500 kbit/s, độ dài frame tính đúng bit stuffing từ CRC-15, phân xử theo ID, ACK, error frame, Error Passive, Bus-Off |
| Plant | Motor + hộp số bậc 1 (ngưỡng khởi động 25 % duty, 120 cm/s ở 100 %), encoder 1976,15 xung/vòng, bánh 67 mm; MPU6050 trả gia tốc theo kịch bản |

Giới hạn: không mô phỏng chính xác pipeline/prefetch, tranh chấp bus ma trận, ngắt lồng nhau trong
handler, nhiễu analog, EMC; tham số plant là **Assumption**. Sai số thời gian CPU ước lượng ±20 %,
nhưng hai kiến trúc dùng **cùng** mô hình nên chênh lệch tương đối đáng tin cậy hơn giá trị tuyệt đối.

## Thí nghiệm

| Script | Nội dung |
|---|---|
| `build_all.sh` | build cả hai kiến trúc ở -O0 và -Os, profile `run` |
| `mem_report.py` | Flash/SRAM theo lớp phần mềm từ file map (Verified) |
| `e1_functional.py`, `e1_compare.py` | E1 – kịch bản 44 s, so trình tự tín hiệu, 14 tiêu chí Pass/Fail |
| `e2_latency.py` | E2 – chi phí đường TX/RX phần mềm, phân bổ chu kỳ theo lớp, stack |
| `e2e_system.py` | E2 – latency đầu-cuối: phanh, va chạm, đổi ga (nhiều lượt, pha ngẫu nhiên) |
| `e3_busload.py`, `e3_babble.py` | E3 – tải bus 0–83 %, flood 97 %, babbling node 100 % |
| `e4_faults.py` | E4 – mất ACK, chập bus (bus-off), nhiễu CRC, mất từng ECU |
| `h2_change.py`, `h2_verify.py` | H2 – đổi ID, thêm bản tin mới: sửa thật, build, đếm diff, chạy thử |
| `summarize.py`, `plot_all.py`, `plot_arch.py` | bảng `SIM_RESULTS.md` và hình `figs/` |

## Chạy lại (Linux/WSL)

Từ thư mục `sil/atce`, cài toolchain và các gói Python trong môi trường ảo. Script tự lấy mã nguồn từ hai thư mục firmware trong repo.

```bash
sudo apt install make gcc-arm-none-eabi libnewlib-arm-none-eabi python3-venv
python3 -m venv build/venv
source build/venv/bin/activate
python -m pip install -r requirements.txt
bash build_all.sh
python e1_functional.py autosar O0
python e1_functional.py baremetal O0
python e1_compare.py O0
```

Để tái tạo các thí nghiệm còn lại và báo cáo, chạy tiếp:

```bash
for arch in autosar baremetal; do
  python e1_functional.py "$arch" Os
  for opt in O0 Os; do
    python e2_latency.py "$arch" "$opt"
  done
  python e2e_system.py "$arch" brake 100
  python e2e_system.py "$arch" crash 100
  python e3_busload.py "$arch"
  python e3_babble.py "$arch"
  python e4_faults.py "$arch"
done
python e1_compare.py Os
python e4_f1_fine.py
python h2_change.py
python h2_verify.py
python mem_report.py
python plot_all.py
python plot_arch.py
python summarize.py
```

File ELF mới nằm trong `build/firmware/`, dữ liệu mới trong `build/results/` và báo cáo mới trong `build/SIM_RESULTS.md`. Các thí nghiệm H2 sửa mã trên bản sao trong `build/h2/`. Kết quả phụ thuộc bản firmware, toolchain và mô hình mô phỏng.
