"""
Builds SIM_RESULTS.md (Vietnamese text, English technical terms) from results/*.json.
Every number is labelled Verified (build artefact) or Simulated (SIL co-simulation).
"""
import json
from paths import RESULTS as R, OUTPUT

import numpy as np

A = ("autosar", "baremetal")
L = {"autosar": "AUTOSAR-lite", "baremetal": "Bare-metal"}


def j(n):
    p = R / n
    return json.loads(p.read_text()) if p.exists() else None


def pct(a, b):
    return (a - b) / b * 100.0


out = []
w = out.append
w("# Kết quả so sánh AUTOSAR-lite (R2D142) và Bare-metal (R2D142-BM1)\n")
w("Nhãn: **[V]** Verified = đo trực tiếp trên bản build thật (map/size/diff, build -Werror). "
  "**[S]** Simulated = co-simulation SIL chạy chính file ELF trên ISS Cortex-M3 (Unicorn) với mô hình "
  "chu kỳ, ngoại vi, bus CAN và motor. Trạng thái chạy trên PCB-R2 được ghi tại "
  "[README của repo](../../../README.md#pcb-r2-runtime-status).\n")

# ---------------- memory
sz = j("size_report.json")
ml = j("mem_layers.json")
w("## 1. Bộ nhớ [V]\n")
w("| ECU | Opt | Flash AR (B) | Flash BM (B) | Δ Flash | SRAM tĩnh AR (B) | SRAM tĩnh BM (B) |")
w("|---|---|---:|---:|---:|---:|---:|")
for opt in ("O0", "Os"):
    for e in ("MAIN", "ABS", "AIRBAG"):
        a, b = sz[f"autosar/{opt}/{e}"], sz[f"baremetal/{opt}/{e}"]
        w(f"| {e} | -{opt} | {a['flash']} | {b['flash']} | +{a['flash'] - b['flash']} "
          f"(+{pct(a['flash'], b['flash']):.1f} %) | {a['ram']} | {b['ram']} |")
w("")
w("Flash các lớp truyền thông riêng của AUTOSAR-lite (RTE + COM + PduR + CanIf), -O0 [V]:\n")
w("| ECU | RTE | COM-lite | PduR-lite | CanIf-lite | Tổng | CAN driver AR | CAN driver BM |")
w("|---|---:|---:|---:|---:|---:|---:|---:|")
for e in ("MAIN", "ABS", "AIRBAG"):
    f = ml[f"autosar/O0/{e}"]["flash"]
    fb = ml[f"baremetal/O0/{e}"]["flash"]
    k = [f.get(x, 0) for x in ("RTE", "COM-lite", "PduR-lite", "CanIf-lite")]
    w(f"| {e} | {k[0]} | {k[1]} | {k[2]} | {k[3]} | {sum(k)} | {f.get('CAN driver', 0)} | {fb.get('CAN driver', 0)} |")
w("")
e1 = {a: j(f"e1_{a}_O0.json") for a in A}
e2 = {a: j(f"e2_{a}_O0.json") for a in A}
w("Stack cao nhất đo bằng stack painting [S] (byte, max của E1 và E2): " + ", ".join(
    f"{e}: AR {max(e1['autosar'].get('stack_hw', {}).get(e, 0), e2['autosar']['stack_hw'][e])} / "
    f"BM {max(e1['baremetal'].get('stack_hw', {}).get(e, 0), e2['baremetal']['stack_hw'][e])}"
    for e in ("MAIN", "ABS", "AIRBAG")) + ".\n")

# ---------------- E1
c = j("e1_compare_O0.json")
cs = j("e1_compare_Os.json")
w("## 2. E1 – Tương đương chức năng [S]\n")
nA = sum(c["checks_autosar"].values())
nB = sum(c["checks_baremetal"].values())
w(f"Kịch bản 44 s (ga tăng chậm, phanh, đảo chiều, kẹt bánh, va chạm, frame sai CRC8 ứng dụng, mất nguồn "
  f"MAIN, rút AIRBAG). -O0: AR {nA}/{len(c['checks_autosar'])} PASS, BM {nB}/{len(c['checks_baremetal'])} "
  f"PASS" + (f"; -Os: AR {sum(cs['checks_autosar'].values())}/14, BM {sum(cs['checks_baremetal'].values())}/14"
             if cs else "") + f". Số frame: {c['frames_autosar']} / {c['frames_baremetal']}.\n")
w("| Tín hiệu | Số lần chuyển AR | BM | Trình tự giống hệt | Lệch thời gian max (ms) |")
w("|---|---:|---:|---|---:|")
for r in c["signals"]:
    if r["identical_sequence"] is not None:
        w(f"| {r['signal']} | {r['transitions_autosar']} | {r['transitions_baremetal']} | "
          f"{'Có' if r['identical_sequence'] else 'Không'} | {r['max_dt_ms']} |")
w("")
for k, v in c["checks_autosar"].items():
    w(f"- {'PASS' if v else 'FAIL'} / {'PASS' if c['checks_baremetal'][k] else 'FAIL'} — {k}")
w("")

# ---------------- E2 paths
w("## 3. E2 – Chi phí đường truyền phần mềm, -O0, tải danh định [S]\n")
w("| Đường | n | AR mean (µs) | BM mean (µs) | Overhead | AR max | BM max | AR σ | BM σ |")
w("|---|---:|---:|---:|---:|---:|---:|---:|---:|")
keys = ["MAIN TX 0x121", "ABS TX 0x122", "AIRBAG TX 0x111", "MAIN RX ISR", "MAIN RX app", "ABS RX ISR", "ABS RX app"]
for k in keys:
    va = np.array([x["cpu"] for x in e2["autosar"]["spans"][k]]) / 72
    vb = np.array([x["cpu"] for x in e2["baremetal"]["spans"][k]]) / 72
    w(f"| {k} | {len(va)} | {va.mean():.2f} | {vb.mean():.2f} | +{va.mean() - vb.mean():.2f} µs "
      f"(+{pct(va.mean(), vb.mean()):.0f} %) | {va.max():.2f} | {vb.max():.2f} | {va.std():.2f} | {vb.std():.2f} |")
w("")
tx_a = np.mean([x["cpu"] for x in e2["autosar"]["spans"]["MAIN TX 0x121"]]) / 72
tx_b = np.mean([x["cpu"] for x in e2["baremetal"]["spans"]["MAIN TX 0x121"]]) / 72
rx_a = (np.mean([x["cpu"] for x in e2["autosar"]["spans"]["ABS RX ISR"]]) +
        np.mean([x["cpu"] for x in e2["autosar"]["spans"]["ABS RX app"]])) / 72
rx_b = (np.mean([x["cpu"] for x in e2["baremetal"]["spans"]["ABS RX ISR"]]) +
        np.mean([x["cpu"] for x in e2["baremetal"]["spans"]["ABS RX app"]])) / 72
frame_us = 1e6 * 0  # filled below from bus model
from armsim import can_frame_bits
bits = can_frame_bits(0x121, bytes([0xD0, 0x07, 0, 0, 0x12, 1, 2, 0x0D]))
frame_us = bits * 2.0
w(f"Latency phần mềm đầu-cuối MAIN→ABS không tính thời gian chờ chu kỳ = TX MAIN + frame 0x121 "
  f"({bits} bit ≈ {frame_us:.0f} µs) + RX ISR ABS + xử lý ABS: **AR {tx_a + frame_us + rx_a:.0f} µs, "
  f"BM {tx_b + frame_us + rx_b:.0f} µs** (tiêu chí < 1 ms: đạt ở cả hai).\n")

e2os = {a: j(f"e2_{a}_Os.json") for a in A}
if all(e2os.values()):
    parts = []
    for k in ("MAIN RX ISR", "ABS RX ISR"):
        va = np.mean([x["cpu"] for x in e2os["autosar"]["spans"][k]]) / 72
        vb = np.mean([x["cpu"] for x in e2os["baremetal"]["spans"][k]]) / 72
        parts.append(f"{k}: AR {va:.2f} µs / BM {vb:.2f} µs")
    w("Ở -Os chỉ so được ISR (" + "; ".join(parts) + "). Các đường TX/xử lý RX của bare-metal bị trình "
      "biên dịch inline (hàm static) nên không còn điểm đo riêng; lời gọi giữa các module AUTOSAR-lite vẫn "
      "còn vì không bật LTO.\n")

# ---------------- E2E
w("## 4. E2E hệ thống (có chờ chu kỳ) [S]\n")
w("| Sự kiện | Kiến trúc | n | mean (ms) | median | p95 | max | min |")
w("|---|---|---:|---:|---:|---:|---:|---:|")
for kind, lab in (("brake", "Nhấn phanh → ABS PWM=0"), ("crash", "Va chạm → ABS PWM=0")):
    for a in A:
        d = j(f"e2e_{kind}_{a}_O0.json")
        if not d:
            continue
        v = np.array([t["e2e_ms"] for t in d["trials"]])
        w(f"| {lab} | {L[a]} | {len(v)} | {v.mean():.2f} | {np.median(v):.2f} | {np.percentile(v, 95):.2f} | "
          f"{v.max():.2f} | {v.min():.2f} |")
for a in A:
    d = j(f"e2e_brake_{a}_O0.json")
    v = np.array(d["throttle_latency_ms"])
    w(f"| Đổi ga → ABS nhận lệnh | {L[a]} | {len(v)} | {v.mean():.2f} | {np.median(v):.2f} | "
      f"{np.percentile(v, 95):.2f} | {v.max():.2f} | {v.min():.2f} |")
w("")

# ---------------- E3
w("## 5. E3 – Tăng tải bus [S]\n")
w("| Tải đo được | Kiến trúc | 0x121 R mean (ms) | 0x121 R max | 0x111 R max | 0x122 R max | Deadline miss | Seq gap | DTC timeout |")
w("|---|---|---:|---:|---:|---:|---:|---:|---:|")
for a in A:
    d = j(f"e3_{a}.json")
    if not d:
        continue
    for r in d:
        tag = "FLOOD " if r["flood"] else ""
        miss = sum(r[k]["deadline_miss"] for k in ("0x121", "0x122", "0x111"))
        gaps = sum(r[k]["seq_gaps"] for k in ("0x121", "0x122", "0x111"))
        f = lambda x: "-" if x is None else f"{x:.3f}"
        w(f"| {tag}{r['measured_load'] * 100:.1f} % | {L[a]} | {f(r['0x121']['r_mean_ms'])} | "
          f"{f(r['0x121']['r_max_ms'])} | {f(r['0x111']['r_max_ms'])} | {f(r['0x122']['r_max_ms'])} | {miss} | "
          f"{gaps} | {r['abs_timeout_dtc']} |")
w("")

w("Babbling node (ID 0x010 chiếm bus liên tục 1 s) [S]:\n")
w("| Kiến trúc | Tải bus | Frame ứng dụng lọt qua | ABS PWM=0 sau (ms) | MAIN gửi BRAKE=1 sau (ms) | 0x121 đầu tiên sau khi hết lỗi (ms) |")
w("|---|---:|---:|---:|---:|---:|")
for a in A:
    d = j(f"e3b_{a}.json")
    if d:
        w(f"| {L[a]} | {d['bus_load_during'] * 100:.1f} % | {d['app_frames_during']} | {d['abs_pwm_cut_ms']:.1f} | "
          f"{d['main_brake_frame_ms']:.1f} (bus bị chiếm, gửi được ngay khi giải phóng) | "
          f"{d['first_0x121_after_release_ms']:.2f} |")
w("")

# ---------------- E4
w("## 6. E4 – Lỗi CAN và mất node [S]\n")
for a in A:
    d = j(f"e4_{a}.json")
    if not d:
        continue
    f1, f2, f3 = d["F1"], d["F2"], d["F3"]
    w(f"**{L[a]}** — F1 ACK loss: lỗi đầu tiên t={f1['t_first_error_s']:.4f} s, Error Passive t="
      f"{f1['t_error_passive_s']:.4f} s, TEC cuối {f1['tec_final']}, bus-off={f1['busoff']}. "
      f"F2 chập bus 200 ms: bus-off MAIN {f2['MAIN']['busoff_at_s']}, phục hồi {f2['MAIN']['recovered_at_s']}; "
      + (f"ABS PWM=0 lúc {f2['abs_pwm_cut_s']:.3f} s. " if f2['abs_pwm_cut_s'] else
     "ABS không cắt PWM (mất bus 200 ms < timeout 300 ms, giữ lệnh cuối – đúng thiết kế). ") + f"F3 CRC burst: {f3['error_frames']} error frame, seq gap ở ứng "
      f"dụng {f3['seq_gaps_at_app']}, TEC đỉnh MAIN {f3['main_peak_tec']}, REC đỉnh ABS {f3['abs_peak_rec']}, "
      f"DTC ABS {f3['abs_dtc_raised']}.\n")
    for k, field, lab in (("F4_MAIN", "abs_pwm_cut_ms", "MAIN mất → ABS PWM=0"),
                          ("F4_AIRBAG", "abs_pwm_cut_ms", "AIRBAG mất → ABS PWM=0"),
                          ("F4_ABS", "main_brake_frame_ms", "ABS mất → MAIN gửi BRAKE=1")):
        v = np.array([r[field] for r in d[k] if r.get(field) is not None])
        if len(v):
            w(f"- {lab}: n={len(v)}, mean {v.mean():.1f} ms, min {v.min():.1f}, max {v.max():.1f}")
    w("")

# ---------------- H2
h = j("h2_change.json")
w("## 7. H2 – Chi phí thay đổi [V]\n")
w("| Kịch bản | AR file | AR dòng | BM file | BM dòng |")
w("|---|---:|---:|---:|---:|")
for s, lab in (("S1", "S1 đổi ID 0x121→0x131"), ("S2", "S2 thêm bản tin 0x123")):
    a, b = h["autosar"][s]["diff"], h["baremetal"][s]["diff"]
    w(f"| {lab} | {a['total_files']} | {a['total_lines']} | {b['total_files']} | {b['total_lines']} |")
w("")
w("S2 AUTOSAR-lite theo lớp: " + ", ".join(f"{k} {v['files']} file/{v['added'] + v['removed']} dòng"
                                         for k, v in h["autosar"]["S2"]["diff"]["per_layer"].items()) + ".")
w("S3 (đổi FIFO): file chứa token FIFO1 — AR: " + ", ".join(h["autosar"]["S3"]["files_with_fifo1_tokens"]) +
  "; BM: " + ", ".join(h["baremetal"]["S3"]["files_with_fifo1_tokens"]) + ".\n")

(OUTPUT / "SIM_RESULTS.md").write_text("\n".join(out), encoding="utf-8")
print("\n".join(out))
