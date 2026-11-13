> Bản tham chiếu lịch sử từ gói REPORT1 ngày 05/11/2026, đi kèm SYSTEM_TEST_CASES.json. Các đường dẫn evidence và handoff trong nội dung thuộc gói gốc, chỉ một phần bằng chứng được chọn vào Git. Kết quả kiểm tra mới xem ../../docs/HARDWARE_VALIDATION.md.

> **Checkpoint mới 05/11/2026:** baseline hardware R2D140 giữ nguyên; candidate R2D141 REPORT1 đã qua host 51 suite/422 lượt. §4.7 thêm 8 ca UART, tổng 70 ca. R2D141 ARM/board/UART raw còn PENDING.

# Chương 4 — Kế hoạch và kết quả kiểm thử hệ thống đa ECU

**Ngày đối chiếu** 05/11/2026. **Baseline chạy trên mô hình** R2D140 OPT2, profile `run`. **Mốc đối chiếu** R2D139 OPT1. Báo cáo dùng chín nhóm thực nghiệm của §4.4 trong PDF CDP, bổ sung điều kiện thử, tiêu chí đạt và mức bằng chứng cho từng ca. Các kết quả thực nghiệm của PDF thuộc mô hình tham khảo.

## 4.1 Đối tượng và phương pháp

Mô hình hiện tại có ba STM32F103C8 dùng Classical CAN 11-bit, 500 kbit/s theo cấu hình. Main nhận ga, phanh và chiều quay, điều khiển LCD và phát lệnh. ABS điều khiển một motor GA25-370 12 V qua TB6612, dùng PWM PA10 và nhận encoder. Airbag dùng MPU6050 và còi để mô phỏng cảnh báo va chạm. Các ID chức năng là `0x121`, `0x122`, `0x111`. Protocol v2 dùng DLC 8, CRC8, sequence và session. Các ID chẩn đoán là `0x211`, `0x212`, `0x213`.

| Mã thiết lập | Điều kiện và cách thu bằng chứng |
|---|---|
| HOST | Native GCC/UBSan. Test gọi source C và mô phỏng clock, thiết bị hoặc thanh ghi theo từng harness. Lưu `result.json` và log của suite. |
| IMG | CubeIDE ARM GCC/Make, ghi revision, profile, hash của ELF/BIN và kết quả image check. Khi nạp, ngắt VM, xác nhận đúng role và lưu verify/readback của từng board. |
| LOGIC | Nguồn logic ba ECU, VM ngắt. Dùng profile logic cho lượt nạp thử. Các ca quan sát chạy trên profile run đã nghiệm thu với VM ngắt được ghi rõ trong handoff. Thu USB-CAN/GPIO khi có thiết bị cho phép. |
| RUN | Bánh nhấc khỏi mặt bàn và mô hình được cố định. Sau khi logic đạt, dùng profile `run`, VM 12 V, bắt đầu với ga neutral. Thu đồng thời CAN, PWM và encoder cho bài định lượng. Ngắt VM nếu motor chạy ngoài dự kiến. |
| INJ | Mạng thử cô lập, VM ngắt. Chỉ cho USB-CAN phát khi ca cần inject frame. Tắt hoặc cô lập node phát cùng ID để biết frame nào tác động. Với lỗi vật lý, dùng fixture kiểm soát hoặc tắt nguồn trước khi đổi dây. Giữ termination theo topology đã ghi. |

**Ký hiệu bằng chứng.** `H141` = PASS trên host R2D141 REPORT1, chưa phải board PASS. `H` = PASS trên host OPT2 trong phạm vi harness. `O1` = người dùng báo PASS theo quan sát trên mô hình OPT1. `I1` = bằng chứng từ CMD Windows của OPT1. `O2` = người dùng báo PASS theo quan sát trên mô hình OPT2. `I2` = bằng chứng từ CMD Windows của OPT2. `P` = chưa chạy hoặc chưa đủ dữ liệu cho phần được nêu. `F` = đã quan sát FAIL. Một dòng có thể chứa H và P nếu cần thêm phép đo trên board. Các phép đo định lượng dùng số liệu thô và thời điểm sự kiện, ghi min/median/max khi lặp. Ngưỡng danh định trong cấu hình được ghi tách khỏi latency đo được.

## 4.2 Ánh xạ thực nghiệm từ PDF

| Nhóm PDF | Mục tiêu kế thừa | Ca hiện tại |
|---|---|---|
| §4.4.1 · Khởi động và CAN bình thường | Khởi tạo node, thấy bản tin và xác định trạng thái sẵn sàng | SYS-01–06, NET-01 |
| §4.4.2 · Lệnh Main → ABS | ADC, Brake, Direction, Sequence đến đúng ECU | NET-01–07, MAI-01–03 |
| §4.4.3 · Điều khiển motor ABS | PWM, ga, phanh, chiều quay | ABS-01–08 |
| §4.4.4 · Phản hồi ABS → Main | ID, tốc độ, trạng thái, hiển thị | ABS-09–10, MAI-04 |
| §4.4.5 · Airbag | Đọc gia tốc, ngưỡng va chạm, latch và cảnh báo | AIR-01–08 |
| §4.4.6 · Ba ECU hoạt động đồng thời | Điều khiển, phản hồi, cảnh báo trên cùng bus | INT-01–06 |
| §4.4.7 · Lỗi ACK | Phân biệt enqueue với kết quả truyền và ACK | NET-08–09 |
| §4.4.8 · Lỗi đường truyền | Ghi nhận lỗi và khả năng phục hồi | NET-10–12 |
| §4.4.9 · Timeout ABS | Mất lệnh → dừng → phục hồi theo chính sách | ABS-11, INT-03, PERF-02 |

## 4.3 Test case và kết quả

Các tên file test nằm trong `tests/r2/` trừ khi ghi rõ. Với mỗi lượt bench, ghi thêm ngày, revision/profile, setup thực tế, người thử, kết quả thực tế, đường dẫn bằng chứng và PASS/FAIL. Các điều kiện trong cột tiêu chí đạt dùng để chấm từng ca. Lưu riêng ca FAIL và kết quả retest sau khi sửa.

### 4.3.1 Khởi động, build và nhận dạng firmware

| ID | Yêu cầu và thao tác | Tiêu chí đạt | Kết quả thực tế và bằng chứng |
|---|---|---|---|
| SYS-01 | IMG. Chạy CHECK trên gói phát hành, chạy TEST bằng native GCC. | Manifest khớp. Tất cả suite và helper hoàn thành. | H. Source check PASS, host runner freeze 48 suite/419 lượt PASS, xem §4.4. |
| SYS-02 | IMG. Build profile `logic` và `run` từ thư mục mới. | MAIN/ABS/AIRBAG đều có image PASS, đúng profile và qua kiểm tra vector, ELF/BIN, giới hạn bộ nhớ. | I1 cho `run` OPT1. I2 cho `run` OPT2, build 3/3 image PASS. Lượt `logic` OPT2 đã chạy bench theo O2, chưa lưu console build riêng. |
| SYS-03 | IMG. Nạp từng role và kiểm file readback với đúng image. | Verify PASS, SHA-256 và bytes readback khớp đúng role/profile. | I1 và I2. OPT1 và OPT2 đều có readback `run` khớp 3/3 theo CMD. |
| SYS-04 | LOGIC. Bật ba ECU cùng lúc, sau đó thử khởi động lệch thứ tự. | Main giữ inhibit trước khi peer hợp lệ, sensor healthy và ga neutral. Airbag lên HEALTHY sau chuỗi mẫu hợp lệ. | O1 và O2 cho khởi động trên mô hình. O2 bổ sung cold boot 3/3 PASS ngày 05/11/2026, VM ngắt, LCD SAFE và còi im theo quan sát. H cho startup/missing peer. P cho ma trận thứ tự bật. |
| SYS-05 | LOGIC. Mở nguồn khi giữ ga cao; chuyển ga về neutral rồi mới tăng. | Lệnh đầu là ADC0/BRAKE1 khi chưa đủ điều kiện. Chỉ nhận yêu cầu chạy sau re-arm hợp lệ. | H. Main ca 5 và ABS ca 11. O2 cho khởi động giữ ga: LCD NEUTRAL TO ARM rồi SAFE sau neutral, VM ngắt. P cho trace ADC0/BRAKE1 ở lần boot. |
| SYS-06 | HOST + LOGIC. Thử output gate ở profile logic và calibration gate trong harness. | Profile logic không cấp PWM chạy; cấu hình encoder chưa hiệu chuẩn không arm. | H. `test_abs.c` ca 22, các cấu hình motor/calibration. O1 cho bài logic VM ngắt. P cho trace PWM OPT2. |

### 4.3.2 Mạng CAN, dữ liệu và chẩn đoán

| ID | Yêu cầu và thao tác | Tiêu chí đạt | Kết quả thực tế và bằng chứng |
|---|---|---|---|
| NET-01 | LOGIC. Thu trace CAN khi ba node ổn định. | ID 11-bit đúng, ba ID chức năng DLC 8. Chu kỳ danh định Main/ABS/Airbag là 20/100/50 ms. Đếm và lưu cả ba ID DIAG. | H từng đường dữ liệu qua harness. O1 quan sát hệ thống hoạt động. P cho timestamp, DLC trên bus và chu kỳ thực. |
| NET-02 | HOST/INJ. Gửi `0x121` v2 với ADC 4095 và từng giá trị brake/direction. | ABS giải mã đúng ADC, brake, direction và seq. Brake có ưu tiên khi đồng thời có ga. | H. `test_abs.c` ca 1, 4, 28. P cho raw trace. |
| NET-03 | HOST/INJ. Đổi một bit trên từng vị trí frame, thử DLC sai, version cũ và payload vượt miền. | Decoder từ chối frame lỗi; fault/inhibit theo đường nhận và policy từng ECU. | H. `test_common.c`, ABS ca 8, 10, 16 và Main ca 9, 10, 18, 22. P cho injection qua transceiver. |
| NET-04 | HOST/INJ. Gửi liên tiếp, bỏ qua seq, duplicate và 255→0. | Gap đếm đúng với chuỗi đã biết, duplicate không làm mới tuổi dữ liệu, wrap hợp lệ. | H. `test_common.c`, ABS ca 2, 3, 18, Main ca 15. P cho trace raw. |
| NET-05 | HOST/INJ. Gửi out-of-order, hoặc frame bị giữ trong mailbox đến khi quá tuổi. | Frame cũ không cấp quyền chạy; freshness dựa trên thời điểm ingress. | H. ABS ca 19–20, Main ca 20–21. P qua bus thật. |
| NET-06 | HOST/INJ. Đổi session khi Main đang giữ ga; thử mất link rồi resync cùng session. | Session mới ghi restart và xóa mức sẵn sàng cũ. Sau timeout, chuỗi counter lùi phải có tiến trước khi resync. | H. Main ca 14, ABS ca 17, `test_common.c`. P cho trace reset. |
| NET-07 | HOST. Mô phỏng mailbox rảnh/bận, ID sai, BOFF và các tổ hợp TSR. | Enqueue, busy và TX completion được phân loại đúng. TXOK đếm riêng với số frame vào mailbox. | H. `test_can_tx.c` cả ba ECU. P cho đối chiếu với logic analyzer. |
| NET-08 | INJ. Chỉ giữ một ECU phát, thiết bị thu ở listen-only và topology vẫn có termination phù hợp. Đọc ESR bằng debugger hoặc bằng chứng chẩn đoán của chính node phát. | Ghi nhận ACK error bằng ESR/analyzer và không có TXOK cho frame không được ACK. Lưu TEC/REC và EWGF/EPVF/BOFF theo thời gian. | P. PDF §4.4.7 là dữ liệu tham khảo. Giá trị TEC/REC cụ thể phụ thuộc thời điểm đọc. |
| NET-09 | INJ. Sau NET-08 khôi phục node ACK, ghi ESR, TXOK và frame được SWC nhận. | Truyền/nhận phục hồi theo controller và application policy. Xác nhận riêng ACK và việc ứng dụng chấp nhận frame. | P. |
| NET-10 | INJ. Cô lập một đoạn CAN bằng fixture, thử từng điều kiện mất CAN_H/CAN_L có kiểm soát, sau đó khôi phục. | Ghi trạng thái đường truyền và lỗi/tuổi peer; motor gate giữ inhibit khi dữ liệu hết hạn. Sau khôi phục, yêu cầu neutral trước khi drive. | P. Không lấy TEC/REC cụ thể từ PDF làm tiêu chí. |
| NET-11 | INJ. Dùng thiết bị tạo lỗi CAN phù hợp để đưa node đến bus-off, rồi trả bus về điều kiện tốt. | Quan sát BOFF, không tiếp tục nhận TX mới trong BOFF ở driver. Sau recovery, chỉ chạy khi ứng dụng đủ điều kiện re-arm. | H cho điều kiện reject TX trong register model. P cho fault confinement và recovery thật. |
| NET-12 | INJ. Tạo lưu lượng hợp lệ có kiểm soát và thử nhiều frame trùng ID trong burst. | Lưu FIFO overrun/gap/tuổi dữ liệu và xác nhận không có lệnh quá tuổi làm mới điều khiển. Đo thời gian service trước khi đặt ngưỡng tải. | H cho latest-value và ingress age theo ABS ca 9, 20. P cho stress vật lý. |

### 4.3.3 Main, ABS và phản hồi tốc độ

| ID | Yêu cầu và thao tác | Tiêu chí đạt | Kết quả thực tế và bằng chứng |
|---|---|---|---|
| MAI-01 | HOST/LOGIC. Cho ADC hợp lệ tại neutral, trung gian và full scale; dùng test hook hoặc harness để mô phỏng ADC invalid. | Giá trị hợp lệ vào lệnh khi đã arm. ADC invalid đặt lý do STOP và phát ADC0/BRAKE1. | H. `test_adc.c`, Main ca 5, 25. P cho phép đo trên board. |
| MAI-02 | HOST/RUN. Giữ ga, nhấn phanh, nhả phanh và giữ nguyên ga, cuối cùng đưa ga về neutral. | Phanh được ưu tiên. Sau nhả phanh, ga còn cao không tự chạy. Phục hồi sau khi đủ điều kiện neutral. | H. Main ca 24, ABS ca 4, 28. O1 và O2. |
| MAI-03 | HOST/LOGIC. Tạo lỗi sensor và ABS link cùng lúc rồi phục hồi riêng sensor. | Hai lý do STOP được giữ riêng, phục hồi sensor không xóa mất lỗi ABS link. | H. Main ca 17. P cho fault phối hợp trên board. |
| MAI-04 | HOST/LOGIC. Gửi phản hồi tốc độ rồi ngừng ABS→Main. | Một motor lấy V1. Khi feedback quá tuổi, Main báo tốc độ không khả dụng và inhibit theo link policy. | H. Main ca 3, 7, 23. O1 cho thay đổi tốc độ LCD khi tăng ga. P cho stale display trên board. |
| MAI-05 | HOST/INJ. Mô phỏng LCD NACK, mất arbitration, BUSY hoặc timeout; sau đó phục hồi thiết bị. | Main tiếp tục xử lý lệnh. LCD thử lại, chỉ cập nhật cache khi ghi thành công và vẽ lại đủ hai dòng. | H. `test_main_i2c.c`, `test_lcd_recovery.c`, Main ca 26. P cho NACK/repaint và timing trên board. |
| ABS-01 | HOST/RUN. Ga neutral, rung nhẹ dưới ngưỡng, rồi tăng ga ổn định. | Không rung motor vùng thấp. Chỉ có PWM sau xác nhận ga và setup hướng. | H. `test_throttle.c`, ABS ca 24–26, 30. O1 cho ga chức năng. P cho ADC/PWM trace ở ngưỡng. |
| ABS-02 | HOST/RUN. Quét ga nhẹ → trung gian → cao trong giới hạn mô hình. | PWM thay đổi theo map AT, có ramp và không vượt cap của profile. Ghi ADC/PWM/feedback. | H. ABS ca 27, suite cap20/cap80. O1 bánh quay và có phản hồi. P cho sweep định lượng OPT2. |
| ABS-03 | HOST/RUN. Từ đang quay, đưa ga về neutral. | PWM dừng, chân IN về trạng thái dừng của cấu hình TB6612. | H. ABS ca 25. P cho trace PWM/IN ở OPT2. |
| ABS-04 | HOST/RUN. Giữ ga và nhấn phanh. | PWM bị inhibit, motor dừng. Ghi thời điểm brake, PWM0 và tốc độ về 0 riêng biệt. | H. ABS ca 4, 28. O1 và O2 cho motor dừng. P cho độ trễ. |
| ABS-05 | HOST/RUN. Ga neutral, bánh dừng, chọn chiều ngược rồi tăng ga. | Hướng đầu ra đổi đúng và đã ổn định trước PWM. Encoder vẫn có phản hồi. | H. ABS ca 29. O1 và O2 cho bánh chạy chiều ngược. P cho độ rộng guard trên board. |
| ABS-06 | HOST trước. Gửi lệnh đảo chiều trong lúc còn yêu cầu ga, hoặc đổi lại chiều khi đang setup. | Ramp-down và PWM0 trước khi đổi polarity. Chờ dừng/encoder quiet theo policy. | H. ABS ca 14, 15. P trên board. Nếu đo tiếp, dùng fixture không tải có giới hạn theo profile thử. |
| ABS-07 | HOST. Duty đủ cao trong mô hình, giữ encoder không tiến trong cửa sổ giám sát. | DTC motor no response latch; PWM bị inhibit và giữ ga không được khởi động lại. | H. ABS ca 13, 31. P trên board. Mô phỏng encoder hoặc fixture tín hiệu cho bài này. |
| ABS-08 | HOST/INJ. Gửi lệnh sai CRC rồi gửi đúng chuỗi, ADC neutral và brake1. | DTC protocol được clear khi đủ điều kiện, brake vẫn inhibit. Nhả brake và hoàn thành neutral re-arm mới có quyền drive. | H. ABS ca 16, 23. P qua bus. |
| ABS-09 | HOST/RUN. Đổi tốc độ, thử delta encoder thuận/ngược và giá trị lớn trong harness. | Tốc độ là độ lớn, đúng giới hạn bão hòa. Trong cấu hình một motor, phản hồi V2 bằng 0. | H. ABS ca 7, 12. O1 cho thay đổi phản hồi LCD. P so chuẩn tốc độ độc lập. |
| ABS-10 | RUN. Đánh dấu một vòng bánh, dùng bộ đếm độc lập và so với kết quả ECU trong nhiều lượt. | Ghi sai số CPR/tốc độ và đơn vị. Dùng 1976,15 count/vòng và đường kính 67 mm làm cấu hình tham chiếu, chốt sai số chấp nhận theo dụng cụ/fixture. | P cho phép đo đối chiếu trên OPT2. |
| ABS-11 | HOST/RUN. Ngừng lệnh hợp lệ; kiểm 299/300/301 ms trong test logic và dùng timestamp trên bus cho thử nghiệm thật. | Điều kiện timeout của SWC là tuổi lệnh >300 ms. Sau timeout motor bị inhibit; frame trở lại chưa tự cấp quyền chạy khi ga còn cao. | H. ABS ca 5–6, 18–20. O1 và O2 theo thử giữ RESET Main. P cho latency thực và cửa sổ đúng ngưỡng trên board. |

### 4.3.4 Airbag, cảnh báo và phục hồi I²C

| ID | Yêu cầu và thao tác | Tiêu chí đạt | Kết quả thực tế và bằng chứng |
|---|---|---|---|
| AIR-01 | HOST/LOGIC. Probe địa chỉ MPU6050, đọc WHO_AM_I và kiểm cấu hình ±8g, DRDY. | Probe và xác minh cấu hình thành công. HEALTHY sau ít nhất ba mẫu hợp lệ mới. | H. `test_airbag.c` ca 1, 2, 18–20, 25. P cho I²C trace OPT2. |
| AIR-02 | HOST. Bơm mẫu dưới, bằng và trên 2500 mg theo độ lớn vector. Kiểm dấu âm. | Chỉ latch khi x²+y²+z² > 2500² mg². Ở đúng ngưỡng, collision vẫn bằng 0 nếu chưa latch. | H cho bằng/trên và hai dấu ở Airbag ca 6, 21. O1 cho một tác động thật. P cho kích thích đã hiệu chuẩn. |
| AIR-03 | HOST/RUN. Tạo collision rồi trả sensor về trạng thái tĩnh; mô phỏng lỗi đọc và phục hồi. | Collision latch giữ đến reset Airbag. Sensor health có thể đổi độc lập. | H. Airbag ca 10, 27. O1/O2 cho cảnh báo và reset Airbag. O2 bổ sung collision giữ qua reset MAIN, chỉ hết sau reset Airbag. P cho lỗi đọc vật lý khi đang latch. |
| AIR-04 | HOST/LOGIC. Đọc sensor sai ID hoặc lỗi đọc liên tiếp; khôi phục thiết bị. | INIT_FAULT/READ_FAULT theo loại lỗi. ECU vẫn công bố status khi CAN hoạt động. Recovery phải nhận đủ mẫu mới. | H. Airbag ca 3–5, 8–9, 17–18, 26. P cho fault/recovery trên board. |
| AIR-05 | HOST/LOGIC. Giữ DRDY tắt hoặc giữ tuổi mẫu đủ lớn rồi khôi phục. | STALE khi mẫu quá tuổi theo ngưỡng 150 ms; không tạo collision từ mẫu cũ. Main inhibit khi age báo từ 150 ms hoặc health khác HEALTHY. | H. Airbag ca 11–13 và Main ca 11–12. P cho trace end-to-end. |
| AIR-06 | HOST/LOGIC. Kiểm còi lúc boot, lúc có sensor fault, lúc collision và qua wrap tick. | Còi im ngoài collision, bật/tắt danh định 100/100 ms khi collision và output được phép. | H. Airbag ca 16 và helper buzzer. O1 và O2 cho còi cảnh báo collision. P đo chu kỳ/độ rộng thật. |
| AIR-07 | HOST. Tiêm cờ RXNE cùng lỗi, lỗi khi STOP đã clear, ARLO khi không còn MSL, NACK còn MSL và BUSY không clear. | Error ưu tiên trước event; chỉ abort bằng STOP khi còn MSL; NACK được cleanup; polling có giới hạn. | F trên OPT1 cho ca 2–4. H trên OPT2, 6/6 trong `test_airbag_i2c_errors.c`. P cho I²C bus thật. |
| AIR-08 | HOST. Mô phỏng đọc 1/2/3/4/6/14/255 byte, xen lỗi ở các bước. | Đọc đúng thứ tự, không đọc vượt buffer; các critical section và ACK/POS/STOP đúng ở phần receive model. | H. `tests/airbag/run_i2c_tail.py`, 718 phép kiểm. P cho dạng sóng STOP và NACK cuối trên board. |

### 4.3.5 Tích hợp, timing và độ bền

| ID | Yêu cầu và thao tác | Tiêu chí đạt | Kết quả thực tế và bằng chứng |
|---|---|---|---|
| INT-01 | RUN. Khởi động ba ECU, tăng ga nhẹ, phanh, nhả khi còn giữ ga rồi neutral. | Main gửi lệnh, ABS trả speed, LCD cập nhật. Phanh dừng motor và re-arm qua neutral. | O1 và O2, lượt bench `run` của từng revision. |
| INT-02 | RUN. Tạo collision khi chạy nhẹ, sensor về tĩnh, reset riêng Airbag khi ga còn cao. | LCD báo DANGER, còi kêu, motor dừng; sau reset vẫn đợi neutral trước khi chạy. | O1 và O2 cho phản ứng chức năng. P cho thời gian phản ứng. |
| INT-03 | RUN. Giữ RESET riêng Main đủ lâu cho ABS mất lệnh, rồi nhả RESET khi giữ ga. | ABS dừng. Khi Main khởi động lại, motor chỉ chạy sau neutral/re-arm. | O1 và O2 cho phản ứng chức năng. P cho timestamp lần dừng. |
| INT-04 | LOGIC. Cô lập lần lượt Airbag và ABS khi Main hoạt động, sau đó nối lại. | Main phân biệt đúng peer timeout, phát ADC0/BRAKE1 và phục hồi theo chính sách. | H. Main ca 6–7, 19. O2 cho reset ABS: ECU COMM FAULT, V:--- rồi SAFE sau phục hồi; lượt logic trước đã báo mất Airbag/phục hồi. P cho trace lệnh khi lỗi. |
| INT-05 | LOGIC. Dùng profile sensor-fault trên fixture, tiêm lỗi sensor trước và sau collision. | Fault công bố đúng, Main inhibit, latch collision giữ sau lỗi. Trở lại HEALTHY theo policy; ga còn cao không tự chạy. | H từng thành phần. Airbag ca 26–27, Main ca 11–13. P cho end-to-end OPT2. |
| INT-06 | LOGIC. Thử riêng profile watchdog-logic trên một ECU theo guard. | Watchdog được refresh khi health đúng; stall hook phải dẫn đến reset quan sát được và khởi động có inhibit. | H cho `test_watchdog.c`. P cho reset vật lý. Watchdog tắt trong profile run. |
| PERF-01 | LOGIC/INJ. Thu timestamp ID 0x121/0x122/0x111 trong idle, khi LCD lỗi và khi bus tải có kiểm soát. | Báo số mẫu, min/median/max, gap và tải. Xác nhận freshness vẫn đúng. Sau baseline mới chốt dung sai jitter theo mục tiêu đo. | P. Chưa có baseline timing vật lý. |
| PERF-02 | RUN. Đo trên cùng timebase từ frame hợp lệ cuối hoặc edge phanh đến PWM0, rồi đến encoder ngừng. | Phân biệt timeout logic 300 ms với độ trễ cơ khí. Báo số mẫu và giá trị lớn nhất quan sát; dùng kết quả để chốt budget của mô hình. | O1 cho dừng định tính. P cho số đo. |
| PERF-03 | LOGIC. Gây lỗi đọc MPU hoặc LCD kéo dài; đo thời lượng giao dịch lỗi và chu kỳ bản tin chức năng. | Thu thời lượng worst observed và số lần bỏ kỳ. Không đánh dấu healthy từ giao dịch lỗi. | H cho nhận diện lỗi ở AIR-07 và MAI-05. P cho timing vật lý. |
| PERF-04 | IMG. So `-O0` với `-Os` trên cùng phiên bản/profile sau khi có timing baseline. | Ghi Flash, RAM tĩnh, stack high-water nếu đo, timing và kết quả hồi quy. Chỉ chọn profile khi các tiêu chí đã chốt đạt. | P. OPT2 chưa đổi compiler flags. |
| END-01 | LOGIC/RUN. Thu CAN timestamp liên tục ≥600 s với kịch bản cố định, ghi reset, fault, thời gian và số frame thực tế. | Không có reset ngoài dự kiến, mất link hoặc bất thường chức năng trong bài; kiểm integrity của nguồn bằng chứng. | P cho clean CAN endurance. Lượt UART cũ không thay được ca này. |
| END-02 | LOGIC. Cô lập UART adapter và đường TX Main, sau đó chạy lại integrity trước khi thử ≥600 s. | Raw giữ đủ bytes; có đúng một BOOT, CRC/seq hợp lệ, không drop ngoài tiêu chí. | F lịch sử. R2D138 raw 620,25 s có lỗi CRC/frame và sequence, đã hoãn xử lý. P cho OPT2; nguyên nhân gốc chưa được xác nhận. |

### 4.3.6 Bổ sung kiểm tra code trước khi chốt source

Các ca SW/CFG/FAULT bổ sung cho bộ 54 ca. Ma trận gốc có 62 ca; REPORT1 bổ sung 8 ca UART thành 70 ca. Phần đo DC được bỏ theo yêu cầu. Số lượt chạy native là tổng tiến trình trong runner và có kiểm nhiều tổ hợp trong từng tiến trình.

| ID | Yêu cầu và thao tác | Tiêu chí đạt | Kết quả thực tế và bằng chứng |
|---|---|---|---|
| SW-01 | HOST. Duyệt mọi sequence trước/sau, session wrap và resync. | Duplicate/out-of-order không làm mới tuổi, wrap/tiến/resync đúng, peer chỉ healthy khi đủ chuỗi hợp lệ. | H. test_freeze_peer.c, 66.048 tổ hợp PASS. |
| SW-02 | HOST. Từng driver TX với 2.048 ID, DLC0–8, ba mailbox. Thử DLC9–255 và null payload. | Byte packing đúng, chọn đúng mailbox, input ngoài miền bị từ chối. | H. test_can_tx.c, 55.296 tổ hợp hợp lệ mỗi ECU và các input lỗi PASS. |
| SW-03 | HOST. Driver RX Main/ABS với IDE/RTR, DLC0–15, các ID và overflow. | Frame đến ComIf đúng theo gate MCAL, release FIFO, overflow counter cập nhật. ComIf tiếp tục kiểm DLC8/CRC/v2. | H. test_freeze_can_rx.c, 192 trường hợp mỗi driver và overflow PASS. P cho FIFO silicon/timing. |
| SW-04 | HOST. DIAG ba ECU, LEC0–7, TEC/REC ở 0/127/128/255, tổ hợp flags và TX failure. | PDU đúng route, 8 byte đúng thứ tự, lỗi TX trả về caller. | H. test_freeze_diag.c, 1.025 lần truyền mock mỗi ECU PASS. P cho lỗi CAN vật lý. |
| CFG-01 | So source manifest, accepted build, ELF/BIN/MAP và readback. | 204 đầu vào build đúng baseline, image 3/3 khớp, flags/profile đúng. | Kiểm trực tiếp source và archive Windows PASS. evidence/baseline_r2d140/FREEZE_MANIFEST.json (R2D140). |
| CFG-02 | Tiền xử lý Project_Cfg với flags run và kiểm pins/clock contract. | Test hooks/standalone/watchdog OFF, cap80, motor1, PA10, CAN v2. | Kiểm macro và source contract PASS. PCB_INTERFACE_CONTRACT.md. P cho schematic/PCB thực tế. |
| FAULT-01 | Review đường HSE/PLL lỗi và debugger fault stage, tiêm lỗi startup khi có fixture. | Không tiếp tục startup với clock sai giả định, motor outputs an toàn theo trình tự boot. | Source có bounded polling rồi trap, chưa inject clock fault trên board. P cho kiểm vật lý. |
| FAULT-02 | Kiểm ForceSafeOutputs trong model rồi inject exception/reset với fixture. | ABS PWM pins/GPIO về trạng thái safe. Watchdog chỉ reset theo profile đã qualification. | H cho SystemHealth_ForceSafeOutputs trong test_watchdog.c. P cho exception/reset thật. Run watchdog OFF. |

## 4.4 Kết quả hiện có và thay đổi OPT2

**OPT1 trên mô hình.** Windows báo ARM image PASS cho cả ba ECU. Readback profile `run` khớp 3/3. Người dùng quan sát đạt bài ga/tốc độ, phanh, neutral re-arm, đảo chiều sau khi dừng, cảnh báo va chạm và phục hồi sau mất lệnh. Đây là bằng chứng của R2D139.

| ECU | Flash OPT1 (B) | RAM tĩnh OPT1 (B) | Readback OPT1 |
|---|---:|---:|---|
| MAIN | 18.572 | 2.584 | MATCH |
| ABS | 20.635 | 2.520 | MATCH |
| AIRBAG | 14.167 | 2.344 | MATCH |

**OPT2 trên host.** 48 suite, 419 lượt chạy native PASS với GCC/UBSan trong lượt freeze, cộng các phép kiểm helper riêng. OPT2 sửa đường lỗi ở `airbag_mpu6050_beep_r2/Mcal/I2c.c`. OPT1 có thể trả thành công khi cờ event/clear và cờ lỗi đồng thời xuất hiện. Nhánh gửi địa chỉ còn phát STOP sau timeout kể cả khi ARLO đã làm mất quyền master. OPT2 kiểm lỗi trong mỗi lần polling trước khi chấp nhận điều kiện thành công, dùng chung xử lý chờ cho địa chỉ, và đưa phát STOP lúc lỗi về nhánh abort có kiểm MSL. Các đoạn đọc 1/2/N byte và chuỗi nhận cuối giữ nguyên source. Sáu ca thanh ghi kiểm cả đường lành và lỗi, ba ca tái hiện lỗi trước khi sửa. Bằng chứng gồm `evidence/baseline_r2d140/host/result.json`, log tái hiện đối chiếu và mã harness.

**OPT2 trên mô hình.** Build profile `run` báo ARM image PASS cho cả ba ECU. Report build ở `reports/opt2_run_recovery/result.json`. Đối chiếu SHA-256 của file đọc lại từ Flash với report flash và image build cho kết quả 3/3 MATCH. Bốn ca INT-01, ABS-05, INT-02 và INT-03 đạt theo quan sát người dùng.

| ECU | Readback OPT2 | SHA-256 |
|---|---|---|
| MAIN | MATCH | `d35c44e0f250226da62adc3cc0bc5014ef6dd18419a22cd62f3d8afad8e536e6` |
| ABS | MATCH | `7f8db5fdc659f9a9c666cdb45eed3016fc7072619ea119a88412c0848bd1a474` |
| AIRBAG | MATCH | `991c5f99754ab456d6119e35a9a7c38bf7ba5ff60ab94dc29eeed7289bb0caa5` |

**Đối chiếu hiện vật ngày 05/11/2026.** Gói OPT2_EVIDENCE_20261105_152425.zip có 52 file, CRC archive đạt. Manifest source khớp gói OPT2 đã phát hành và hash trong build report. Kiểm trực tiếp program header ELF tái dựng image Flash bằng BIN cho cả ba ECU. BIN khớp bytes của readback và SHA-256 trong từng report; có hai readback run của Main và một của mỗi ECU còn lại. Giá trị RAM tĩnh đối chiếu với địa chỉ _end trong MAP.

| ECU | Flash OPT1 (B) | Flash OPT2 (B) | Chênh lệch (B) | RAM tĩnh OPT2 (B) | Readback |
|---|---:|---:|---:|---:|---|
| MAIN | 18.572 | 18.572 | 0 | 2.584 | MATCH |
| ABS | 20.635 | 20.635 | 0 | 2.520 | MATCH |
| AIRBAG | 14.167 | 14.103 | -64 | 2.344 | MATCH |

Build dùng ARM GCC 14.3.1, profile run, cap80, một motor, PWM PA10 và watchdog tắt. RAM tĩnh chưa bao gồm mức dùng stack khi chạy. Số Flash phản ánh kích thước image.

**Giới hạn.** Thời gian polling theo số vòng vẫn phụ thuộc compiler và trạng thái bus. Host model xác nhận quyết định của C với cờ được tiêm. Dạng sóng I²C, thời gian phản ứng, jitter CAN và endurance của OPT2 còn chờ đo. Lượt endurance UART 620,25 s thuộc phiên bản cũ; tính toàn vẹn raw đã FAIL, không đủ để kết luận endurance PASS cho hệ thống hiện tại.

## 4.5 Kiểm tra kế thừa logic và phạm vi ảnh hưởng

| Hành vi | PDF/KLTN | AT hiện tại và tác động của OPT2 |
|---|---|---|
| Vai trò ba ECU và CAN ID | Main phát lệnh, ABS chạy motor/phản hồi tốc độ, Airbag phát cảnh báo. Các ID chức năng 0x121/0x122/0x111. | Kế thừa luồng và ID. OPT2 giữ nguyên source giao thức và routing của OPT1. |
| Ga, phanh, chiều | Ga điều chỉnh PWM, brake có ưu tiên, có điều khiển thuận/ngược. | Kế thừa mục đích. AT đã đổi đường ga, ramp, reversal guard và re-arm. OPT2 giữ nguyên thuật toán OPT1. |
| Tốc độ bánh | ABS tính từ encoder, Main hiển thị tốc độ. | Kế thừa luồng. AT dùng V1, cập nhật hệ số theo một motor và bánh hiện tại. OPT2 giữ nguyên. |
| Phát hiện va chạm | Bình phương độ lớn gia tốc so ngưỡng 2500 mg, latch đến reset. | Kế thừa phép so sánh và latch. AT thay LIS331HH bằng MPU6050, thêm health/retry, dùng còi theo nhịp. OPT2 sửa kết quả giao dịch lỗi để lỗi đi vào health/retry hiện có. |
| Mất lệnh ABS | Điều kiện >300 ms và chuyển safe state. | Kế thừa điều kiện và mục đích. AT thêm freshness, CRC/session và neutral re-arm khi phục hồi. OPT2 giữ nguyên. |
| Giao tiếp và chẩn đoán | CAN IDs và chẩn đoán. Payload KLTN 5/4/2 byte cho lệnh/feedback/Airbag. | AT dùng DLC 8 và kiểm v2. KLTN và AT khác nhau trên dây, cần ba ECU cùng protocol. OPT2 giữ nguyên v2 của OPT1. |
| LCD và còi | DANGER, còi báo va chạm; LCD/còi có hành vi gốc riêng. | Kế thừa đầu ra cảnh báo. AT đã đổi nhịp còi/cách hiển thị và thêm lỗi LCD tự phục hồi. OPT2 giữ các policy này. |

Cả PDF, ZIP KLTN và ZIP OPT1 được giữ riêng. Trong 204 đầu vào compile OPT1→OPT2, năm file đổi. Bốn file chỉ đổi chuỗi revision log và một file là driver I²C Airbag. Kết luận “bám logic gốc” áp dụng cho các chức năng được truy vết ở trên. Mức tương đương từng đặc tính điều khiển, payload và HMI giữa KLTN và AT không đạt vì các thay đổi AT đã được liệt kê. Hồi quy bench OPT2 đã đạt theo quan sát trong bốn ca đã ghi. Phạm vi tương đương trên phần cứng giới hạn ở các chức năng đã thử.

## 4.6 Việc còn lại và hướng phát triển

| Thứ tự | Công việc | Bằng chứng để chốt |
|---|---|---|
| 1 | Chốt R2D140 FREEZE1 và chuyển sang review schematic theo PCB_INTERFACE_CONTRACT.md. | Source 204/204 trùng OPT2, host 48/419 PASS, image/readback 3/3 MATCH và bench O2. |
| 2 | Đo PERF-01 đến PERF-03 và xử lý ca vượt ngưỡng quan sát. Ưu tiên chuyển timeout Airbag I²C từ vòng lặp sang deadline theo tick có fallback nếu số đo cho thấy cần thiết. | Trace đồng bộ CAN/I²C/PWM/encoder, kết quả trước/sau và hồi quy. |
| 3 | Khi có bus load, quyết định có cần giới hạn công việc trong RX ISR hoặc điều chỉnh scheduler; định lượng trước khi đổi. | RX overrun, max ISR time, chu kỳ lệnh và tuổi dữ liệu. |
| 4 | Điều tra UART khi có điều kiện tái hiện. So tín hiệu PA2 tại MCU với bytes trên máy tính trong cùng phiên, tách firmware, adapter và capture. Dùng CAN riêng cho bài endurance chức năng. | Raw kèm metadata, ảnh logic analyzer, audit toàn file và ≥600 s trace hợp lệ nếu đóng mục endurance. |
| 5 | So profile compiler và cân nhắc watchdog sau khi có timing baseline, nguyên nhân reset và kiểm chứng recovery. | ARM image/stack, trace latency, regression và reset/fault-injection thực tế. |

**Bước hiện tại.** Source R2D140 FREEZE1 đã chốt cho báo cáo và review schematic. Phần đo DC được bỏ khỏi checkpoint theo yêu cầu. Dùng PCB_INTERFACE_CONTRACT.md để giữ pin/clock/thiết bị và profile. Các ca P trong ma trận là các giới hạn cần trình bày và kế hoạch validation sau thi công.

## Tài liệu đối chiếu

- PDF CDP người dùng cung cấp, §4.3–4.5, đặc biệt chín thực nghiệm §4.4 và Bảng 4.11–4.17.
- Source KLTN và source OPT1/OPT2. Chi tiết giao thức hiện hành nằm trong `CAN_CONTRACT.md`. Log Windows và kết quả bench theo báo cáo người dùng nằm trong `PROJECT_HANDOFF.md`.
- STMicroelectronics, *RM0008*, §26.3.4 và §26.6.7, quy định lỗi I²C và cờ quyền master. [RM0008](https://www.st.com/resource/en/reference_manual/rm0008-stm32f101xx-stm32f102xx-stm32f103xx-stm32f105xx-and-stm32f107xx-advanced-arm-based-32-bit-mcus-stmicroelectronics.pdf)


## 4.7 Bổ sung REPORT1 — chuẩn hóa log và độ tin cậy của bằng chứng

R2D141 REPORT1 thay sáu input MCU ở phần log/nhãn phiên bản; 198 input còn lại giống baseline. Hồi quy native GCC/UBSan đạt **51 suite / 422 lượt chạy**, cộng helper riêng. Đây là kết quả host của candidate, không gán lại Flash/RAM/readback hoặc bench R2D140 thành R2D141. Xem evidence/host_report1/result.json và evidence/report1/MCU_SOURCE_CHANGES.patch.

| ID | Yêu cầu và thao tác | Tiêu chí đạt | Kết quả thực tế và bằng chứng |
|---|---|---|---|
| UART-01 | HOST. Thu MAIN TX ABS qua formatter stub khi actual SWC gửi command, kể cả inhibit. | ID/DLC đúng, RAW8 bằng PDU đã đi tới CAN stub, TX_ENQUEUE không ghi TX_OK. | H141. test_main.c kiểm mọi log TX trong các case. P cho raw board và bus ACK. |
| UART-02 | HOST. Chạy ABS verbose0/1 và cấu hình run, kiểm feedback log và snapshot nhận lệnh. | RAW8 của feedback bằng PDU actual ComIf, W1/W2/STATE/SEQ không đổi; RXD có ADC/BRAKE/DIR/SEQ theo source. | H141 cho RAW8 và bound 224 byte trong test_abs.c. Review source RXD. P cho raw hai đầu và load timing. |
| UART-03 | HOST. Chạy Airbag healthy, fault và CAN reject. | AIR TX MAIN RAW8 bằng PDU thử gửi, SEQ đúng lần gửi, RESULT phân biệt ENQUEUE/REJECTED, HEALTH counters có SEQ_NEXT. | H141. test_airbag.c và airbag_report case28, kể cả reject. P cho raw board. |
| UART-04 | HOST. Cho debug status hợp lệ và các flags/LEC/TEC/REC trong DIAG model. | Main/ABS/Airbag log đủ LEC/TEC/REC/EWGF/EPVF/BOFF, kể cả healthy; DIAG PDU đúng route. | H141. main_report case27, abs_report case33, airbag_report case28 và diag ba ECU. P cho ESR silicon/fault thật. |
| UART-05 | HOST. Reframe CRC đúng sau khi bỏ field, nhân đôi key, sai node/ID hoặc vượt miền. Thêm raw hỏng/seq-gap/coverage thiếu. | Không trả sampled endurance PASS cho thiếu/sai dữ liệu bắt buộc. Raw lỗi không bị lọc để đạt. | H141. test_tools.py 31 nhóm PASS. Lịch sử final_main_cap80.log vẫn REVIEW_REQUIRED, evidence/report1/historical_uart_audit.json. |
| UART-06 | HOST. Fake serial complete/tail timeout/disconnect/open failure, output tồn tại, duration NaN/âm. | Raw bytes giữ nguyên, lỗi thu có sidecar status/error/hash và exit khác0, không ghi đè, không nhận duration vô hạn. | H141. test_capture_tool.py 7 nhóm PASS, không COM thật. |
| UART-07 | HOST. Export raw clean/prefix lỗi/gap/empty/tail sang bảng báo cáo. | CSV có line gốc, raw không đổi, verdict toàn capture không đổi, output cũ không ghi đè. | H141. test_report_uart.py 5 nhóm PASS, không số liệu thực nghiệm tự tạo. |
| UART-08 | IMG + LOGIC/RUN. Sau ARM build, ghi fresh raw ba role và kiểm ảnh hưởng log trong regression đã chốt. | Build/image/readback theo role đạt; CRC/seq/required field/drop sạch trong lượt thử, quan sát chức năng đúng. Timing thực nếu chưa đo phải ghi limitation. | P. R2D141 chưa có ARM build, flash, raw capture hoặc board acceptance. Không lấy H141 thay ca này. |

Tổng ma trận **70 ca** là test plan cộng bằng chứng theo revision, không có tuyên bố 70/70 hardware PASS. Bảng mapping đầy đủ và việc cần làm theo từng thực nghiệm PDF ở PDF_REPORT_READINESS.md; cách log/xuất bảng ở UART_REPORT_GUIDE.md.

Mẫu phiếu thực thi cho mỗi ca có Test ID, requirement, setup, revision/profile/hash, procedure, expected result, actual result, Pass/Fail/Pending, evidence và limitations. Các ô actual của một lượt chạy mới chỉ điền sau khi có dữ liệu. File SYSTEM_TEST_CASES.json trích requirement/procedure/expected và kết quả hiện có cho toàn bộ 70 ca, để tái sử dụng khi viết báo cáo.
