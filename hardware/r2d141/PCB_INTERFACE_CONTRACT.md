> R2D141 REPORT1 thay đổi nội dung log/BOOT. Pin, clock, peripheral, protocol và thuật toán kế thừa R2D140. Hồ sơ nghiệm thu R2D140 là lịch sử; R2D141 vẫn cần nghiệm thu trên board. Kết quả build/test mới của bản Git nằm ở [README cấp repository](../../README.md).

# Giao diện PCB — R2D141 kế thừa R2D140

Giao diện được chốt trong hồ sơ ngày 05/11/2026, kế thừa cấu hình R2D140 đã thử trên bench theo hồ sơ đầu vào. Bản Git giữ 204 đầu vào MCU của R2D141 và [một số kết quả baseline R2D140](../../evidence/r2d140_baseline/); BIN/ELF/MAP và toàn bộ archive Windows lịch sử được loại khỏi bản source. Tài liệu này ghi giao diện software–PCB để đưa vào schematic. Tên chân là tên chân MCU. Footprint và số pad vật lý cần đối chiếu đúng package khi vẽ KiCad.

## Clock và cấu hình dùng cho cả ba ECU

| Hạng mục | Cấu hình cố định | Căn cứ |
|---|---|---|
| MCU | STM32F103C8, Cortex-M3 | Startup, linker và register mapping trong từng project |
| Clock nguồn | HSE 8 MHz, PLL ×9, HCLK 72 MHz | Mcal/Mcu.c |
| Bus ngoại vi | APB1 36 MHz, APB2 72 MHz | Mcal/Mcu.c |
| CAN | Classical CAN, standard 11-bit, 500 kbit/s danh định | Can_PBcfg.c, BTR 0x00180005 |
| CAN sample point | 10/12 = 83,33%, SJW 1 tq theo BTR | BRP 6, BS1 9 tq, BS2 2 tq |
| CAN pins | PA11 RX, PA12 TX, mapping mặc định | Mcal/Can.c, Mcal/Dio.c |
| UART tùy chọn | PA2 TX, PA3 được cấu hình RX, 115200/8N1 | Mcal/Uart.c, Mcal/Dio.c |
| Nạp/debug | PA13 SWDIO, PA14 SWCLK, NRST, GND và reference nguồn | STM32F103C8 và setup ST-LINK |
| Boot | Boot từ user Flash, BOOT0 đúng mức chọn Flash | Startup, image tại 0x08000000 |
| Bộ nhớ link | Flash 64 KiB, SRAM 20 KiB, stack initial 0x20005000 | linker.ld |
| Profile dùng cho demo | run, một motor, cap80, watchdog OFF, test hooks OFF | tools/release.py::flags_for và Project_Cfg.h |

Clock HSE phải được giữ đúng khi chuyển từ board hiện tại sang PCB. Code có trap khi chờ clock thất bại. Cấu hình này không có phép bù tự động khi thay crystal. USB và CAN cùng dùng PA11/PA12 trên giao diện hiện tại.

## Main

| Net đề xuất | Chân MCU | Hướng và chức năng | Căn cứ |
|---|---|---|---|
| THROTTLE_ADC | PA4 | Analog ADC1_IN4, giá trị 12-bit | Mcal/Adc.c, Mcal/Dio.c |
| BRAKE_N | PB0 | Input pull-up, đóng xuống GND là brake=1 | Mcal/Dio.c |
| DIRECTION_N | PB1 | Input pull-up, đóng xuống GND là direction=1 | Mcal/Dio.c |
| LCD_SCL | PB6 | I2C1 SCL, open-drain, 100 kHz danh định | Mcal/I2c.c |
| LCD_SDA | PB7 | I2C1 SDA, open-drain | Mcal/I2c.c |
| LCD | I2C address 0x27 | LCD 16×2 qua giao diện đã chạy trên bench | EcuAbstraction/LcdIf.c |
| CAN_RX / CAN_TX | PA11 / PA12 | MCU ↔ transceiver | Mcal/Can.c |
| UART_TX | PA2 | Điểm đo log, kết nối từng ECU riêng | Mcal/Uart.c |

THROTTLE_ADC dùng miền 0–3V3 của mô hình. Mạch ADC, pull-up I2C, nguồn LCD và mức logic transceiver phải tương thích với giao diện đã chạy. Chọn điện áp/linh kiện cụ thể là một phần review schematic.

## ABS

| Net đề xuất | Chân MCU | Hướng và chức năng | Căn cứ |
|---|---|---|---|
| MOTOR1_PWM | PA10 | TIM1_CH3 → TB6612 PWMA | Mcal/Pwm_Encoder.c |
| MOTOR1_IN1 | PB0 | Output → TB6612 AIN1 | Mcal/Dio.c |
| MOTOR1_IN2 | PB1 | Output → TB6612 AIN2 | Mcal/Dio.c |
| ENCODER1_A | PA0 | TIM2_CH1, input pull-up | Mcal/Pwm_Encoder.c |
| ENCODER1_B | PA1 | TIM2_CH2, input pull-up | Mcal/Pwm_Encoder.c |
| CAN_RX / CAN_TX | PA11 / PA12 | MCU ↔ transceiver | Mcal/Can.c |
| UART_TX | PA2 | Điểm đo log | Mcal/Uart.c |
| TB6612 STBY | Mức HIGH của setup hiện tại | Hiện buộc 3V3, phần mềm không có net điều khiển STBY | WIRING_DIRECT.md và source |
| TB6612 VCC / VM | 3V3 / nguồn motor 12 V | Cấu hình phần cứng hiện tại | WIRING_DIRECT.md |

TIM1 PSC=0, ARR=35995. Từ clock timer 72 MHz, tần số PWM tính theo cấu hình khoảng 2000,22 Hz. Đây là tính toán từ register, chưa đo dạng sóng. CPR=1976,15 count/vòng bánh và đường kính bánh 67 mm là tham số build đang dùng.

Các chân ABS dưới đây vẫn được code khởi tạo dù profile run chỉ dùng một motor. Để giữ nguyên firmware, schematic dành riêng các chân này và để các net không sử dụng ở trạng thái phù hợp.

| Chân ABS | Việc code hiện tại thực hiện |
|---|---|
| PA4, PA5 | Output cho motor2, được đưa LOW khi không dùng |
| PA6, PA7 | TIM3 encoder2 với input pull-up |
| PA8 | GPIO LOW trong build PA10 |
| PA9 | TIM1_CH2, compare motor2 bằng 0 trong profile một motor |
| PA3 | USART2 RX được khởi tạo bởi lớp GPIO/UART liên quan |

Mạch một motor lấy feedback V1. Khung feedback vẫn có trường V2 và source vẫn hỗ trợ cấu hình hai motor để giữ tính kế thừa. Chuyển các chân đang được khởi tạo sang một chức năng PCB khác sẽ cần review firmware.

## Airbag

| Net đề xuất | Chân MCU | Hướng và chức năng | Căn cứ |
|---|---|---|---|
| MPU_SCL | PB6 | I2C1 SCL, 100 kHz danh định | Mcal/I2c.c, Mcal/Dio.c |
| MPU_SDA | PB7 | I2C1 SDA | Mcal/I2c.c, Mcal/Dio.c |
| MPU_AD0 | GND trong setup hiện tại | Address 0x68, driver probe thêm 0x69 | EcuAbstraction/AccelIf.c |
| MPU_INT | Chưa dùng net MCU | Driver đọc DRDY từ thanh ghi status qua I2C | EcuAbstraction/AccelIf.c |
| BUZZER | PA10 | Output active HIGH | Mcal/Dio.c, EcuAbstraction/BuzzerIf.c |
| CAN_RX / CAN_TX | PA11 / PA12 | MCU ↔ transceiver | Mcal/Can.c |
| UART_TX | PA2 | Điểm đo log | Mcal/Uart.c |

Buzzer bench dùng điện trở nối tiếp 220 Ω và pull-down 910 Ω theo phần cứng đã ghi. Nếu dùng linh kiện buzzer hoặc tầng công suất khác, cần giữ mức active HIGH và kiểm dòng/tầng đệm trong schematic. MPU6050 được cấu hình ±8g, 4096 LSB/g, threshold collision theo đơn vị mg.

## Các giao diện chung cần thể hiện trên schematic

- CANH, CANL, GND chung và termination theo vị trí node. Header riêng cho mỗi ECU giúp thử độc lập.
- HSE, reset/boot và SWD cho mỗi STM32. Với bare MCU, thêm đầy đủ nguồn/decoupling và đối chiếu package theo datasheet.
- Điểm đo PA2, PWM, encoder, nguồn và GND để thu bằng chứng về sau.
- Chân debug và boot dành riêng theo chức năng startup. Main còn full SWJ theo AFIO->MAPR=0. ABS tắt JTAG và giữ SWD. Tránh gán PA15/PB3/PB4 cho một net mới khi chưa review trạng thái debug của từng MCU.

## Điều kiện để dùng cùng firmware trên PCB

Schematic phải giữ đúng các net, clock, mức active, linh kiện có driver tương thích, địa chỉ I2C, số motor và hệ số encoder/bánh. Review schematic/bring-up PCB sẽ kiểm việc triển khai giao diện này. Thành công trên bench hiện tại cung cấp mốc đối chiếu cho quá trình đó.

Tham khảo chính thức về alternate functions, clock và register trong [STM32F103C8](https://www.st.com/en/microcontrollers-microprocessors/stm32f103c8.html) và [RM0008](https://www.st.com/resource/en/reference_manual/rm0008-stm32f101xx-stm32f102xx-stm32f103xx-stm32f105xx-and-stm32f107xx-advanced-armbased-32bit-mcus-stmicroelectronics.pdf). Mapping thực tế của release được xác định bởi các file source trong các bảng trên.
