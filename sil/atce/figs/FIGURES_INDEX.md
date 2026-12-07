# Danh mục hình – so sánh AUTOSAR-lite và Bare-metal

Chữ trong hình bằng tiếng Anh; chú thích gợi ý bằng tiếng Việt để chèn vào báo cáo. Dòng chữ nhỏ ở
chân mỗi hình ghi nguồn số liệu (Verified / Simulated) – nên giữ nguyên khi chèn.

| File | Chú thích gợi ý |
|---|---|
| F00_architecture_paths.png | Hình x. Chuỗi xử lý truyền/nhận của hai kiến trúc: AUTOSAR-lite đi qua RTE-lite, COM-lite, PduR-lite, CanIf-lite và CAN driver; bare-metal gọi trực tiếp driver CAN mức thanh ghi. Các yếu tố còn lại được giữ giống nhau. |
| F01_flash_layers.png | Hình x. Phân bố Flash theo lớp phần mềm của từng ECU (-O0, profile run), số liệu từ file map của bản build. |
| F02_memory_totals.png | Hình x. Tổng Flash ở -O0/-Os và SRAM (tĩnh + stack cao nhất) so với mục tiêu 51 KiB / 14 KiB của STM32F103C8. |
| F03_path_latency_O0.png | Hình x. Thời gian CPU của các đường truyền/nhận phần mềm ở tải danh định (cột = trung bình, vạch = lớn nhất), kết quả mô phỏng. |
| F04_layer_attribution_O0.png | Hình x. Phân bổ chu kỳ CPU theo lớp trên đường TX/RX: phần chênh của AUTOSAR-lite đến từ RTE, COM, PduR, CanIf và SchM; CRC8 chiếm phần lớn ở cả hai. |
| F05_e2e_cdf.png | Hình x. Hàm phân phối tích luỹ của latency đầu-cuối: phanh → cắt PWM, va chạm → cắt PWM, đổi ga → ABS nhận lệnh. |
| F06_e2e_breakdown.png | Hình x. Thành phần của latency đầu-cuối trung bình: thời gian chờ tại ECU gửi chiếm ưu thế, frame CAN chỉ khoảng 0,23 ms. |
| F07_busload.png | Hình x. Thời gian đáp ứng (TXRQ → hết frame) của các bản tin ứng dụng khi tăng tải bus. |
| F08_can_faults.png | Hình x. Bộ đếm lỗi TEC khi mất ACK (dừng ở Error Passive) và khi chập bus (Bus-Off rồi tự phục hồi bằng ABOM). |
| F09_node_loss.png | Hình x. Thời gian phát hiện và phản ứng an toàn khi mất từng ECU (15 lượt mỗi trường hợp). |
| F10_change_impact.png | Hình x. Số file và số dòng phải sửa cho hai kịch bản thay đổi, đo bằng diff trên bản build thật. |
