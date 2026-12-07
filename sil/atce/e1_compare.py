"""
Compare E1 traces of the two architectures (same scenario, same plant).
For each observable: sequence of distinct values (must be identical) and the
time offset between corresponding transitions.
"""
import json
import sys
from paths import RESULTS as R

F = 72e6
opt = sys.argv[1] if len(sys.argv) > 1 else "O0"
A = json.loads((R / f"e1_autosar_{opt}.json").read_text())
B = json.loads((R / f"e1_baremetal_{opt}.json").read_text())


def series(res):
    s = {}
    def add(name, t, v):
        lst = s.setdefault(name, [])
        if not lst or lst[-1][1] != v:
            lst.append((t, v))
    for st, en, cid, d, snd, ok in res["frames"]:
        if not ok:
            continue
        if cid == 0x121:
            add("0x121 ADC", en, d[0] | (d[1] << 8))
            add("0x121 BRAKE", en, d[2])
            add("0x121 DIR", en, d[3])
        elif cid == 0x122:
            add("0x122 SPEED", en, d[0])
            add("0x122 STATE", en, d[2])
            add("0x122 DTC", en, d[4])
        elif cid == 0x111:
            add("0x111 DEPLOY", en, d[0])
            add("0x111 HEALTH", en, d[2])
    for t, v in res["pwm"]:
        add("ABS PWM duty %", t, round(v / 360.0, 1))
    for t, v in res["dir"]:
        add("ABS AIN1/AIN2", t, v)
    for t, v in res["buzzer"]:
        add("AIRBAG buzzer", t, v)
    for t, r0, r1 in res["lcd"]:
        add("LCD row 0", t, r0.strip())
        add("LCD row 1", t, r1.strip() if not r1.startswith("D:") else r1[:6].strip())
    return s


SA, SB = series(A), series(B)
discrete = ["0x121 BRAKE", "0x121 DIR", "0x122 STATE", "0x122 DTC", "0x111 DEPLOY", "0x111 HEALTH",
            "ABS AIN1/AIN2", "LCD row 0", "LCD row 1"]
continuous = ["0x121 ADC", "0x122 SPEED", "ABS PWM duty %"]
rows = []
for name in discrete:
    a, b = SA.get(name, []), SB.get(name, [])
    va, vb = [v for _, v in a], [v for _, v in b]
    same = va == vb
    dts = [abs(x[0] - y[0]) / F * 1000 for x, y in zip(a, b)] if same else []
    rows.append({"signal": name, "transitions_autosar": len(a), "transitions_baremetal": len(b),
                 "identical_sequence": same, "max_dt_ms": round(max(dts), 2) if dts else None,
                 "median_dt_ms": round(sorted(dts)[len(dts) // 2], 2) if dts else None})


def sample(lst, t):
    lo, hi = 0, len(lst) - 1
    if not lst or t < lst[0][0]:
        return 0
    while lo < hi:
        mid = (lo + hi + 1) // 2
        if lst[mid][0] <= t:
            lo = mid
        else:
            hi = mid - 1
    return lst[lo][1]


for name in continuous:
    a, b = SA.get(name, []), SB.get(name, [])
    diffs = []
    t = 0.5 * F
    while t < 44 * F:
        diffs.append(abs(sample(a, t) - sample(b, t)))
        t += 0.01 * F
    diffs.sort()
    rows.append({"signal": name, "transitions_autosar": len(a), "transitions_baremetal": len(b),
                 "identical_sequence": None,
                 "p50_abs_diff": diffs[len(diffs) // 2], "p99_abs_diff": diffs[int(len(diffs) * 0.99)],
                 "max_abs_diff": diffs[-1]})


# ---- behavioural acceptance checks (same for both builds) ----
def checks(S, res):
    def seen(name, v, t0, t1):
        return any(t0 * F <= t <= t1 * F and val == v for t, val in S.get(name, []))
    def first(name, pred, t0, t1=1e9):
        for t, val in S.get(name, []):
            if t0 * F <= t <= t1 * F and pred(val):
                return t / F
        return None
    c = {}
    c["C1 slow throttle: motor starts, no DTC before brake (2-9 s)"] = (
        first("ABS PWM duty %", lambda v: v > 0, 2, 9) is not None and
        not any(2 * F <= t <= 9 * F and v != 0 for t, v in S.get("0x122 DTC", [])))
    c["C2 brake -> PWM 0 and STATE=BRAKE (9-10 s)"] = seen("0x122 STATE", 3, 9, 9.2)
    c["C3 no re-arm with throttle high after brake (10-11 s)"] = not any(
        10.05 * F <= t <= 11 * F and v > 0 for t, v in S.get("ABS PWM duty %", []))
    c["C4 re-arm after neutral, runs again (11-15 s)"] = first("ABS PWM duty %", lambda v: v > 0, 11, 15) is not None
    c["C5 reverse: ramp-down, pins 01 later (15.5-19 s)"] = seen("ABS AIN1/AIN2", 2, 15.5, 19.5)
    c["C6 blocked wheel -> DTC 0x2, LCD DRIVE FAULT (21-23.5 s)"] = (
        seen("0x122 DTC", 2, 21, 23.5) and seen("LCD row 0", "DRIVE FAULT", 21, 24))
    c["C7 DTC 0x2 latched until ABS reset (23.5-24 s)"] = not seen("0x122 DTC", 0, 23.0, 24.0)
    c["C8 collision -> DEPLOY=1, LCD AIRBAG: DANGER, PWM 0 (28-29 s)"] = (
        seen("0x111 DEPLOY", 1, 28, 28.3) and seen("LCD row 0", "AIRBAG: DANGER", 28, 29))
    c["C9 buzzer pattern while latched"] = sum(1 for t, v in S.get("AIRBAG buzzer", [])
                                              if 28 * F <= t <= 30 * F and v == 1) >= 5
    c["C10 app-CRC-invalid command -> DTC 0x4 (34-35 s)"] = seen("0x122 DTC", 4, 34, 35)
    c["C11 DTC 0x4 auto-cleared while MAIN forces neutral (<=1.2 s), re-arm only after driver neutral"] = (
        seen("0x122 DTC", 0, 34.0, 35.2) and seen("LCD row 0", "NEUTRAL TO ARM", 34.0, 36.0) and
        not any(34.2 * F <= t <= 36.0 * F and v > 0 for t, v in S.get("ABS PWM duty %", [])) and
        first("ABS PWM duty %", lambda v: v > 0, 36.0, 38.5) is not None)
    c["C12 MAIN off -> ABS DTC 0x1 CAN timeout (39-40 s)"] = seen("0x122 DTC", 1, 39, 40)
    c["C13 AIRBAG link lost -> LCD ECU COMM FAULT (42-43 s)"] = seen("LCD row 0", "ECU COMM FAULT", 42, 43.5)
    c["C14 no CPU fault / halt"] = not any(res["halted"].values())
    return c


CA, CB = checks(SA, A), checks(SB, B)
out = {"opt": opt, "signals": rows, "checks_autosar": CA, "checks_baremetal": CB,
       "frames_autosar": len(A["frames"]), "frames_baremetal": len(B["frames"]),
       "bus_load_autosar": A["bus_load"], "bus_load_baremetal": B["bus_load"]}
(R / f"e1_compare_{opt}.json").write_text(json.dumps(out, indent=1))
for r in rows:
    print(r)
for k in CA:
    print(f"{'PASS' if CA[k] else 'FAIL'} / {'PASS' if CB[k] else 'FAIL'}  {k}")
if not all(CA.values()) or not all(CB.values()):
    sys.exit(1)
