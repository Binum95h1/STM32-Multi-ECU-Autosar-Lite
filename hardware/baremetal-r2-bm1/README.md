# AT_BAREMETAL_R2 — Bare-metal baseline cho hệ 3 ECU CAN (so sánh với AUTOSAR-lite R2D142)

Firmware bare-metal cho MAIN, ABS và AIRBAG trên STM32F103C8T6, PCB-R2. Thiết kế dùng cùng giao thức và đặc tả hành vi với [AUTOSAR Lite R2D142](../r2d142/) ở profile `run`. Ứng dụng đóng gói payload rồi gọi trực tiếp driver thanh ghi `can_send()`. ISR RX chuyển frame tới `can_on_rx()` của ứng dụng.

## Cấu trúc

```
common/  bm_reg.h      bản đồ thanh ghi tối thiểu (RM0008)
         bm_sys.c/.h   clock 72 MHz, SysTick 1 ms, boot session (backup register), trap
         bm_uart.c/.h  USART2 TX ring 2 KiB + IRQ, bản ghi log @R2|<role>|ms|seq|text|CRC16
         bm_can.c/.h   bxCAN: 500 kbit/s, BTR 0x00180005, ABOM, 3 mailbox, FIFO1 + IRQ, ESR
         bm_proto.h    CRC8 (0x1D), seal/valid, ID, health code
         bm_peer.c     giám sát counter/session/freshness (cùng thuật toán PeerMonitor)
         ecu.mk, linker.ld, startup_stm32f103c8tx.s   (cùng linker/startup với R2D142)
main_bm/   main.c (ứng dụng + superloop 1 ms), main_io.c (ADC PA4, nút PB0/PB1, I2C1, LCD PCF8574)
abs_bm/    main.c (ứng dụng + superloop), abs_motor.c (TIM1_CH3 PA10 2 kHz, PB0/PB1, TIM2 encoder)
airbag_bm/ main.c (ứng dụng + superloop 50 ms), airbag_mpu.c (I2C1 + MPU6050, còi PA10)
```

Chân, ID CAN, chu kỳ, payload, CRC8, ngưỡng (neutral 80, arm 500 ms, cap 80 %, ramp 20/40 %/s,
stall 35 % sau 1,5 s, timeout 300/500 ms, va chạm 2500 mg) **giữ nguyên R2D142**.

## Build

Từ thư mục này, dùng GNU Make và Arm GNU Toolchain. Gói gốc dùng `arm-none-eabi-gcc` 13.2.1.

```sh
make -C main_bm
make -C abs_bm
make -C airbag_bm
```

Để build cả hai kiến trúc ở `-O0` và `-Os` trong các thư mục riêng, chạy [script build của SIL](../../sil/atce/build_all.sh).

## Nhận diện firmware

Log boot hiện `FW=R2D142-BM1 ... ARCH=BAREMETAL`. Phép so sánh chạy cả ba ECU cùng kiến trúc trong mỗi lượt.

## Trạng thái kiểm chứng

| Hạng mục | Trạng thái |
|---|---|
| Build 3 ECU ở -O0 và -Os, `-Werror` | **Verified** (sandbox) |
| Chức năng 3 ECU trong mô phỏng SIL, kịch bản 44 s, 14 tiêu chí | **Simulated**: 14/14 PASS, trình tự tín hiệu trùng AUTOSAR-lite |
| Chạy trên board PCB-R2 | Chủ dự án xác nhận đã nạp firmware và chạy được trên PCB-R2. Bản đã nạp chưa được ghi trong [cập nhật phần cứng](../../README.md#pcb-r2-runtime-status). |

Xem [phương pháp mô phỏng](../../sil/atce/) và [kết quả so sánh](../../sil/atce/SIM_RESULTS.md).
