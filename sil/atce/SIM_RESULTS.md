# Kết quả so sánh AUTOSAR-lite (R2D142) và Bare-metal (R2D142-BM1)

Nhãn: **[V]** Verified = đo trực tiếp trên bản build thật (map/size/diff, build -Werror). **[S]** Simulated = co-simulation SIL chạy chính file ELF trên ISS Cortex-M3 (Unicorn) với mô hình chu kỳ, ngoại vi, bus CAN và motor. Trạng thái chạy trên PCB-R2 được ghi tại [README của repo](../../README.md#pcb-r2-runtime-status).

## 1. Bộ nhớ [V]

| ECU | Opt | Flash AR (B) | Flash BM (B) | Δ Flash | SRAM tĩnh AR (B) | SRAM tĩnh BM (B) |
|---|---|---:|---:|---:|---:|---:|
| MAIN | -O0 | 20401 | 15169 | +5232 (+34.5 %) | 2576 | 2480 |
| ABS | -O0 | 22813 | 17353 | +5460 (+31.5 %) | 2520 | 2432 |
| AIRBAG | -O0 | 16449 | 13137 | +3312 (+25.2 %) | 2336 | 2272 |
| MAIN | -Os | 14841 | 11565 | +3276 (+28.3 %) | 2560 | 2480 |
| ABS | -Os | 16777 | 13505 | +3272 (+24.2 %) | 2504 | 2432 |
| AIRBAG | -Os | 11697 | 9845 | +1852 (+18.8 %) | 2336 | 2272 |

Flash các lớp truyền thông riêng của AUTOSAR-lite (RTE + COM + PduR + CanIf), -O0 [V]:

| ECU | RTE | COM-lite | PduR-lite | CanIf-lite | Tổng | CAN driver AR | CAN driver BM |
|---|---:|---:|---:|---:|---:|---:|---:|
| MAIN | 366 | 1176 | 400 | 419 | 2361 | 2272 | 1569 |
| ABS | 406 | 1092 | 400 | 352 | 2250 | 2340 | 1653 |
| AIRBAG | 280 | 570 | 268 | 310 | 1428 | 1772 | 1569 |

Stack cao nhất đo bằng stack painting [S] (byte, max của E1 và E2): MAIN: AR 1313 / BM 1256, ABS: AR 1368 / BM 1296, AIRBAG: AR 1344 / BM 1268.

## 2. E1 – Tương đương chức năng [S]

Kịch bản 44 s (ga tăng chậm, phanh, đảo chiều, kẹt bánh, va chạm, frame sai CRC8 ứng dụng, mất nguồn MAIN, rút AIRBAG). -O0: AR 14/14 PASS, BM 14/14 PASS; -Os: AR 14/14, BM 14/14. Số frame: 3601 / 3601.

| Tín hiệu | Số lần chuyển AR | BM | Trình tự giống hệt | Lệch thời gian max (ms) |
|---|---:|---:|---|---:|
| 0x121 BRAKE | 14 | 14 | Có | 20.03 |
| 0x121 DIR | 3 | 3 | Có | 0.04 |
| 0x122 STATE | 24 | 24 | Có | 107.0 |
| 0x122 DTC | 7 | 7 | Có | 107.0 |
| 0x111 DEPLOY | 3 | 3 | Có | 8.04 |
| 0x111 HEALTH | 6 | 6 | Có | 1.08 |
| ABS AIN1/AIN2 | 13 | 13 | Có | 11.03 |
| LCD row 0 | 25 | 25 | Có | 250.01 |
| LCD row 1 | 21 | 21 | Có | 250.01 |

- PASS / PASS — C1 slow throttle: motor starts, no DTC before brake (2-9 s)
- PASS / PASS — C2 brake -> PWM 0 and STATE=BRAKE (9-10 s)
- PASS / PASS — C3 no re-arm with throttle high after brake (10-11 s)
- PASS / PASS — C4 re-arm after neutral, runs again (11-15 s)
- PASS / PASS — C5 reverse: ramp-down, pins 01 later (15.5-19 s)
- PASS / PASS — C6 blocked wheel -> DTC 0x2, LCD DRIVE FAULT (21-23.5 s)
- PASS / PASS — C7 DTC 0x2 latched until ABS reset (23.5-24 s)
- PASS / PASS — C8 collision -> DEPLOY=1, LCD AIRBAG: DANGER, PWM 0 (28-29 s)
- PASS / PASS — C9 buzzer pattern while latched
- PASS / PASS — C10 app-CRC-invalid command -> DTC 0x4 (34-35 s)
- PASS / PASS — C11 DTC 0x4 auto-cleared while MAIN forces neutral (<=1.2 s), re-arm only after driver neutral
- PASS / PASS — C12 MAIN off -> ABS DTC 0x1 CAN timeout (39-40 s)
- PASS / PASS — C13 AIRBAG link lost -> LCD ECU COMM FAULT (42-43 s)
- PASS / PASS — C14 no CPU fault / halt

## 3. E2 – Chi phí đường truyền phần mềm, -O0, tải danh định [S]

| Đường | n | AR mean (µs) | BM mean (µs) | Overhead | AR max | BM max | AR σ | BM σ |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| MAIN TX 0x121 | 1499 | 65.30 | 52.59 | +12.71 µs (+24 %) | 81.89 | 81.03 | 0.54 | 1.09 |
| ABS TX 0x122 | 291 | 48.66 | 37.82 | +10.84 µs (+29 %) | 53.33 | 39.28 | 0.41 | 0.34 |
| AIRBAG TX 0x111 | 598 | 47.97 | 38.23 | +9.73 µs (+25 %) | 48.72 | 39.12 | 0.13 | 0.12 |
| MAIN RX ISR | 889 | 41.77 | 41.34 | +0.43 µs (+1 %) | 42.10 | 41.36 | 0.47 | 0.03 |
| MAIN RX app | 880 | 12.58 | 8.51 | +4.07 µs (+48 %) | 16.65 | 18.67 | 0.42 | 0.76 |
| ABS RX ISR | 1499 | 43.01 | 41.92 | +1.10 µs (+3 %) | 43.01 | 41.92 | 0.00 | 0.00 |
| ABS RX app | 1499 | 14.97 | 11.08 | +3.89 µs (+35 %) | 23.62 | 41.53 | 1.47 | 1.38 |

Latency phần mềm đầu-cuối MAIN→ABS không tính thời gian chờ chu kỳ = TX MAIN + frame 0x121 (118 bit ≈ 236 µs) + RX ISR ABS + xử lý ABS: **AR 359 µs, BM 342 µs** (tiêu chí < 1 ms: đạt ở cả hai).

Ở -Os chỉ so được ISR (MAIN RX ISR: AR 17.72 µs / BM 17.09 µs; ABS RX ISR: AR 17.81 µs / BM 17.42 µs). Các đường TX/xử lý RX của bare-metal bị trình biên dịch inline (hàm static) nên không còn điểm đo riêng; lời gọi giữa các module AUTOSAR-lite vẫn còn vì không bật LTO.

## 4. E2E hệ thống (có chờ chu kỳ) [S]

| Sự kiện | Kiến trúc | n | mean (ms) | median | p95 | max | min |
|---|---|---:|---:|---:|---:|---:|---:|
| Nhấn phanh → ABS PWM=0 | AUTOSAR-lite | 100 | 14.40 | 15.23 | 23.80 | 25.81 | 2.35 |
| Nhấn phanh → ABS PWM=0 | Bare-metal | 100 | 14.13 | 13.79 | 23.82 | 25.41 | 2.29 |
| Va chạm → ABS PWM=0 | AUTOSAR-lite | 80 | 38.98 | 39.64 | 59.07 | 67.97 | 7.49 |
| Va chạm → ABS PWM=0 | Bare-metal | 80 | 39.42 | 41.51 | 63.54 | 68.54 | 7.61 |
| Đổi ga → ABS nhận lệnh | AUTOSAR-lite | 300 | 13.89 | 14.19 | 23.38 | 25.93 | 1.17 |
| Đổi ga → ABS nhận lệnh | Bare-metal | 300 | 13.92 | 13.99 | 23.50 | 25.86 | 1.45 |

## 5. E3 – Tăng tải bus [S]

| Tải đo được | Kiến trúc | 0x121 R mean (ms) | 0x121 R max | 0x111 R max | 0x122 R max | Deadline miss | Seq gap | DTC timeout |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 2.0 % | AUTOSAR-lite | 0.239 | 0.463 | 0.462 | 0.474 | 0 | 0 | 0 |
| 18.6 % | AUTOSAR-lite | 0.256 | 0.465 | 0.477 | 0.552 | 0 | 0 | 0 |
| 37.0 % | AUTOSAR-lite | 0.320 | 1.054 | 0.718 | 0.499 | 0 | 0 | 0 |
| 55.4 % | AUTOSAR-lite | 0.323 | 0.710 | 0.894 | 0.761 | 0 | 0 | 0 |
| 73.8 % | AUTOSAR-lite | 0.475 | 1.505 | 1.574 | 1.489 | 0 | 0 | 0 |
| 83.0 % | AUTOSAR-lite | 0.512 | 1.724 | 1.557 | 1.482 | 0 | 0 | 0 |
| FLOOD 96.9 % | AUTOSAR-lite | 2.562 | 9.670 | 4.823 | 13.519 | 0 | 0 | 0 |
| 2.0 % | Bare-metal | 0.245 | 0.464 | 0.470 | 0.244 | 0 | 0 | 0 |
| 18.6 % | Bare-metal | 0.260 | 0.614 | 0.707 | 0.506 | 0 | 0 | 0 |
| 37.0 % | Bare-metal | 0.325 | 1.081 | 0.653 | 0.981 | 0 | 0 | 0 |
| 55.4 % | Bare-metal | 0.339 | 1.103 | 0.929 | 1.010 | 0 | 0 | 0 |
| 73.8 % | Bare-metal | 0.492 | 2.056 | 1.625 | 1.611 | 0 | 0 | 0 |
| 83.0 % | Bare-metal | 0.527 | 1.524 | 1.590 | 1.978 | 0 | 0 | 0 |
| FLOOD 96.9 % | Bare-metal | 2.683 | 8.340 | 7.831 | 7.866 | 0 | 0 | 0 |

Babbling node (ID 0x010 chiếm bus liên tục 1 s) [S]:

| Kiến trúc | Tải bus | Frame ứng dụng lọt qua | ABS PWM=0 sau (ms) | MAIN gửi BRAKE=1 sau (ms) | 0x121 đầu tiên sau khi hết lỗi (ms) |
|---|---:|---:|---:|---:|---:|
| AUTOSAR-lite | 100.0 % | 0 | 283.1 | 1001.3 (bus bị chiếm, gửi được ngay khi giải phóng) | 0.80 |
| Bare-metal | 100.0 % | 0 | 282.1 | 1001.3 (bus bị chiếm, gửi được ngay khi giải phóng) | 0.77 |

## 6. E4 – Lỗi CAN và mất node [S]

**AUTOSAR-lite** — F1 ACK loss: lỗi đầu tiên t=0.0210 s, Error Passive t=0.0241 s, TEC cuối 128, bus-off=False. F2 chập bus 200 ms: bus-off MAIN 4.002978472222222, phục hồi 4.201040513888889; ABS không cắt PWM (mất bus 200 ms < timeout 300 ms, giữ lệnh cuối – đúng thiết kế). F3 CRC burst: 160 error frame, seq gap ở ứng dụng 5, TEC đỉnh MAIN 256, REC đỉnh ABS 157, DTC ABS False.

- MAIN mất → ABS PWM=0: n=15, mean 292.6 ms, min 283.0, max 302.9
- AIRBAG mất → ABS PWM=0: n=15, mean 495.8 ms, min 455.4, max 513.7
- ABS mất → MAIN gửi BRAKE=1: n=15, mean 465.9 ms, min 420.3, max 508.6

**Bare-metal** — F1 ACK loss: lỗi đầu tiên t=0.0210 s, Error Passive t=0.0241 s, TEC cuối 128, bus-off=False. F2 chập bus 200 ms: bus-off MAIN 4.002198402777778, phục hồi 4.200289236111111; ABS không cắt PWM (mất bus 200 ms < timeout 300 ms, giữ lệnh cuối – đúng thiết kế). F3 CRC burst: 160 error frame, seq gap ở ứng dụng 5, TEC đỉnh MAIN 256, REC đỉnh ABS 157, DTC ABS False.

- MAIN mất → ABS PWM=0: n=15, mean 293.6 ms, min 282.4, max 304.9
- AIRBAG mất → ABS PWM=0: n=15, mean 490.9 ms, min 459.4, max 512.4
- ABS mất → MAIN gửi BRAKE=1: n=15, mean 451.2 ms, min 403.8, max 508.5

## 7. H2 – Chi phí thay đổi [V]

| Kịch bản | AR file | AR dòng | BM file | BM dòng |
|---|---:|---:|---:|---:|
| S1 đổi ID 0x121→0x131 | 7 | 18 | 3 | 14 |
| S2 thêm bản tin 0x123 | 18 | 110 | 5 | 41 |

S2 AUTOSAR-lite theo lớp: PduR-lite 4 file/12 dòng, Configuration 2 file/2 dòng, COM-lite 5 file/50 dòng, RTE 4 file/12 dòng, Application (SWC) 2 file/27 dòng, CAN driver 1 file/7 dòng.
S3 (đổi FIFO): file chứa token FIFO1 — AR: abs_autosar_f103c8_can_r1/Bsw/EcuM.c, abs_autosar_f103c8_can_r1/Mcal/Can.c, abs_autosar_f103c8_can_r1/Mcal/Reg.h, airbag_mpu6050_beep_r2/Mcal/Reg.h, main_autosar_f103c8_port/Mcal/Can.c, main_autosar_f103c8_port/Mcal/Reg.h, main_autosar_f103c8_port/Mcal/Reg_F407_Original.h; BM: common/bm_can.c, common/bm_reg.h.
