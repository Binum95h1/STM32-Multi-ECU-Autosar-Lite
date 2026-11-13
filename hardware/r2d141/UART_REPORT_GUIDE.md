# Quy ước UART và bằng chứng báo cáo — REPORT1

UART 115200, 8N1, role M=Main, A=ABS, B=Airbag. Một adapter chỉ nối TX của một ECU tới RX adapter và common GND. Không nối chung ba TX. Firmware log là kênh quan sát tùy chọn, không phải console điều khiển.

## Record và ý nghĩa

`@R2|M|uptime_ms|record_seq|body|CRC16` là mô tả format, không phải log thực nghiệm. CRC16-CCITT-FALSE tính trên mọi byte trước dấu `|CRC16`, init 0xFFFF/poly0x1021. Kết thúc CRLF. Record sequence là uint32 riêng từng ECU và có thể wrap. Boot tạo segment mới. CAN application sequence là uint8 khác với UART record sequence.

| Marker | Nội dung dùng trong báo cáo | Chu kỳ danh định |
|---|---|---|
| BOOT/READY | FW, protocol, role, session, reset reason, watchdog/test flags và startup | Lúc startup |
| MAIN TX ABS | ID0x121/DLC8, ADC, BRAKE, DIR, SEQ, TX_ENQUEUE, RAW8 | Snapshot tối đa mỗi 500 ms khi enqueue thành công |
| MAIN RX ABS | ID0x122, V1/V2 cm/s, STATE, RX, LOST, SEQ | 500 ms |
| MAIN RX AIRBAG | ID0x111, DEPLOY, SEQ, RX, LOST | 500 ms |
| MAIN HEALTH | STOP, ARM, AIR_AGE/ABS_AGE ms, SENSOR, restart/duplicate, DROP, LOOP | 1000 ms |
| ABS RXD | Bộ đếm RX/FIFO và lệnh gần nhất ID0x121/DLC8/ADC/BRAKE/DIR/SEQ | 1000 ms khi RX_DIAGNOSTICS bật |
| ABS TX MAIN | ID0x122/DLC8, W1/W2 cm/s, STATE, SEQ, TX_ENQUEUE/TX_FAIL, RAW8 | Run verbose0 tối đa mỗi 1000 ms khi enqueue thành công |
| ABS SAFE/DRIVE/ENC CAL/HEALTH | ADC điều khiển, phase/PWM/target/direction, DTC/age/arm, DROP/LOOP | Theo cấu hình chẩn đoán hiện hành |
| AIR TX MAIN | ID0x111/DLC8, DEPLOY, SEQ của lần gửi, HEALTH, AGE10, RESULT, RAW8 | 1000 ms |
| AIR HEALTH | Gia tốc MG theo mg, DEPLOY/HEALTH, tuổi mẫu ms, counters, SEQ_NEXT, TX_ENQUEUE/TX_FAIL, DROP/LOOP | 1000 ms |
| CAN DIAG NODE=MAIN/ABS | ID0x211/0x212, LEC/TEC/REC/EWGF/EPVF/BOFF; Main thêm STATE/MODE dạng text | Main1000 ms, ABS500 ms |
| AIR CAN | ID0x213, đủ 6 field và STATE/MODE enum của Mcal/Can_Types.h | 1000 ms |

TX_ENQUEUE chỉ có nghĩa lower layer nhận yêu cầu vào mailbox. TX_FAIL là lần gửi bị từ chối, không tự nói frame bị mất trên dây. TXOK trong bộ đếm driver là kết quả phần cứng riêng. RAW8 được tái dựng từ snapshot cùng field/session/version/CRC8, được test so byte với PDU thật ở host; UART này không phải sniffer CAN. ID/DLC trong RXD mô tả route ứng dụng đang được quan sát, cần kèm RX/age để phân biệt chưa nhận hay dữ liệu cũ.

SEQ_NEXT trong AIR HEALTH là sequence cho lần enqueue kế tiếp; dùng SEQ trong AIR TX MAIN để ghép với frame gửi được log ở dòng đó. Khi RESULT=REJECTED, RAW8 là payload đã thử gửi, không được nhận là đã có trên bus. V2/W2 bằng 0 trong cấu hình một motor. STOP là bitmask lý do inhibit, STATE trong feedback là motor state, STATE trong CAN DIAG là error state của controller. Xem CAN_CONTRACT.md và Base/Project_Protocol.h để giải mã đúng.

CRC16 UART chỉ kiểm record UART. CRC8 payload chỉ kiểm protocol ứng dụng. Hai giá trị không chứng minh CRC phần cứng CAN hoặc ACK. Các snapshot cách nhau không chứng minh ESR bằng 0 liên tục giữa hai mẫu. LOOP là worst observed cycle counter, không phải phép đo GPIO bằng oscilloscope.

## Kiểm tra và build từ bản Git

Chạy từ thư mục `hardware/r2d141` của repo vừa clone. Đặt Arm GNU Toolchain trên `PATH`, hoặc chọn bằng `--arm-bin`. GNU Make là tùy chọn: khi không có bản tương thích, công cụ build bằng Python theo Makefile; dùng `--make` để chọn GNU Make cụ thể. Xem [README.md](README.md).

```sh
python tools/release.py check
python tools/release.py build --profile logic --out reports/report1_logic
python tools/release.py build --profile run --out reports/report1_run
```

Một lượt trên kiểm gói và build hai profile cho cả ba ECU. Không tự nạp/reset MCU. Chỉ tiếp tục khi có R2_BUILD_PASS hai lần và MAIN/ABS/AIRBAG image PASS. Nếu compiler lỗi, giữ log lỗi đầu tiên, không nạp. Nếu output đã tồn tại, đó là evidence của lượt trước; giữ nguyên và xem result.json, không xóa hoặc ghi đè. Hai lệnh TYPE dưới đây đọc kết quả đã có.

```bat
type reports\report1_logic\result.json
type reports\report1_run\result.json
```

Sau build thành công, dùng đúng thư mục kết quả theo profile cần nạp. Binary mới vẫn cần nghiệm thu R2D141 trên board. [Hồ sơ R2D140 được chọn](../../evidence/r2d140_baseline/) là lịch sử; bản Git không đóng gói lại BIN/ELF/MAP cũ làm firmware R2D141.

## Công cụ thu và xử lý log

Chạy `python -m serial.tools.list_ports` để xem port thực tế sau khi cài pyserial. Chỉ chọn port đã nhận diện adapter. PuTTY phải đóng khi capture_serial đang giữ cùng port. `--port` của capture_serial là tham số bắt buộc; chọn port từ kết quả hiện tại.

Sau khi đã có file raw tên `reports\main_report1.log`, hai lệnh dưới chạy được nguyên văn để audit và xuất bảng.

```sh
python tools/audit_log.py reports/main_report1.log --role M
python tools/report_uart.py reports/main_report1.log --role M --out reports/main_report1_tables
```

Tên output phải mới. Kể cả audit FAIL, vẫn có thể chạy lệnh xuất bảng để phân tích lỗi. Bộ xuất không đổi verdict của raw thành PASS. `records.csv` chỉ trích dòng có CRC/header hợp lệ, có source_line để quay về raw. Khi đưa hình/bảng vào báo cáo, ghi cả verdict toàn raw và giới hạn phần trích.

Với bài endurance Main bình thường, thu đủ thời lượng thực rồi dùng `--mode endurance --min-seconds 600 --role M`. Không dùng thông số 600 để thay cho thời gian thực. Mode này yêu cầu đủ schema, một BOOT, continuity, tuổi log/DIAG, số RX tăng và không thấy error/gap/drop/STOP bất thường. Chỉ áp dụng endurance schema cho Main. Integrity mode dùng cho cả ba role và cũng dùng cho các bài chủ động tạo lỗi; ENDURANCE healthy không phù hợp bài collision/reset/fault injection.

Capture sidecar ghi port/baud/hash/bytes/elapsed và CAPTURE_COMPLETE hoặc CAPTURE_INCOMPLETE. Capture complete chỉ nói lượt thu kết thúc bình thường; vẫn kiểm tail_complete và chạy audit. Khi unplug/COM exception/Ctrl+C, raw đã thu được giữ nguyên và sidecar ghi lỗi, exit code khác 0. Không tự bỏ NUL, lọc tiền tố, sửa CRC hoặc nối log để đạt PASS.

## Mẫu ghi kết quả thực nghiệm

Mỗi ca ghi Test ID, requirement, revision/profile và hash image, setup/port/cách nối, thao tác và thời điểm, expected result, actual result, PASS/FAIL/PENDING, đường dẫn raw/sidecar/audit, quan sát LCD/motor/còi và limitations. Có thể ghi bảng dữ liệu từ CSV nhưng phải giữ bản raw. Không điền các mẫu số trong PDF thành kết quả của mô hình này.

Hồ sơ đầu vào ghi raw R2D138 lịch sử vẫn REVIEW_REQUIRED ở auditor mới. Raw lỗi đó không được đưa vào bản Git. Chưa có capture R2D141 thật để kết luận UART transport đã sửa xong. Việc chuẩn hóa text log không thay thế việc xác minh byte đến adapter/PC.
