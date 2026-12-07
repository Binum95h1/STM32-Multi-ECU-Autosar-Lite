"""
E4 - Fault injection and safety reaction.
  F1 ACK loss       : MAIN alone on the bus -> TEC growth, Error Passive
  F2 bus short      : CAN_H/CAN_L dominant for 200 ms -> Bus-Off, ABOM recovery
  F3 CAN CRC burst  : 0x121 corrupted on the wire for 100 ms -> retransmission
  F4 node loss      : MAIN / ABS / AIRBAG removed at random phase, repeated,
                      reaction time of the remaining ECUs
"""
import json
import sys
import time
from paths import RESULTS as OUT

from armsim import F_CPU, CYC_PER_MS
from scenario import Scenario, build_system



def power(role, on):
    def f(sim, t):
        e = next(e for e in sim.ecus if e.name == role)
        e.power_on(t) if on else e.power_off()
    return f


def tec_trace(sim, E, s, roles, every_ms=1):
    trace = {r: [] for r in roles}
    nxt = [0]
    orig = s.step

    def step(cosim, t):
        orig(cosim, t)
        if t >= nxt[0]:
            nxt[0] = t + every_ms * CYC_PER_MS
            for r in roles:
                c = E[r].can
                trace[r].append((t / F_CPU, c.tec, min(c.rec, 255), int(c.busoff), int(c.tec > 127)))
    s.step = step
    return trace


def f1_ack_loss(arch):
    s = Scenario(seed=1)
    sim, E = build_system(arch, "O0", s, roles=("MAIN",))
    tr = tec_trace(sim, E, s, ["MAIN"])
    sim.run(2.5)
    t_passive = next((t for t, tec, rec, bo, ep in tr["MAIN"] if ep), None)
    t_first = next((t for t, tec, rec, bo, ep in tr["MAIN"] if tec > 0), None)
    diag = [l for t, l in E["MAIN"].log if "CAN DIAG" in l]
    return {"t_first_error_s": t_first, "t_error_passive_s": t_passive,
            "tec_final": E["MAIN"].can.tec, "busoff": E["MAIN"].can.busoff,
            "diag_lines": diag[:3], "trace": tr["MAIN"][::5]}


def f2_bus_short(arch):
    s = Scenario(seed=2)
    s.at(2.6, lambda sim, t: setattr(s, "throttle", 1800))
    s.at(4.0, lambda sim, t: setattr(sim.bus, "fault", "stuck_dominant"))
    s.at(4.2, lambda sim, t: setattr(sim.bus, "fault", None))
    sim, E = build_system(arch, "O0", s)
    tr = tec_trace(sim, E, s, ["MAIN", "ABS", "AIRBAG"])
    sim.run(7.0)
    res = {}
    for r in ("MAIN", "ABS", "AIRBAG"):
        bo = next((t for t, tec, rec, b, ep in tr[r] if b and t >= 4.0), None)
        rec = next((t for t, tec, rec_, b, ep in tr[r] if bo and t > bo and not b), None)
        logs = [(round(t / F_CPU, 4), l.split("|")[4]) for t, l in E[r].log
                if t >= 4.0 * F_CPU and ("BUS-OFF" in l or "bus-off" in l)]
        res[r] = {"busoff_at_s": bo, "recovered_at_s": rec, "firmware_log": logs[:2]}
    cut = next((t / F_CPU for t, v in E["ABS"].pwm_events if t >= 4.0 * F_CPU and v == 0), None)
    dtc = [(round(st / F_CPU, 3), d[4]) for st, en, c, d, snd, ok in sim.bus.log
           if c == 0x122 and ok and st > 4.0 * F_CPU][:6]
    res["abs_pwm_cut_s"] = cut
    res["abs_feedback_after"] = dtc
    res["trace"] = {r: [x for x in tr[r] if 3.99 <= x[0] <= 4.4][::2] for r in tr}
    return res


def f3_crc_burst(arch):
    s = Scenario(seed=3)
    s.at(2.6, lambda sim, t: setattr(s, "throttle", 1800))

    def corrupt(sim, t):
        s.corrupt_ids = {0x121}
        s.corrupt_window = (t, t + int(0.1 * F_CPU))
    s.at(4.0, corrupt)
    sim, E = build_system(arch, "O0", s)
    tr = tec_trace(sim, E, s, ["MAIN", "ABS"])
    sim.run(5.0)
    errs = sum(1 for st, en, c, d, snd, ok in sim.bus.log if c == 0x121 and not ok)
    seqs = [d[4] for st, en, c, d, snd, ok in sim.bus.log if c == 0x121 and ok and st > 3.5 * F_CPU]
    gaps = sum(((b - a) & 0xFF) - 1 for a, b in zip(seqs, seqs[1:]) if ((b - a) & 0xFF) != 1)
    peak_tec = max(x[1] for x in tr["MAIN"])
    peak_rec = max(x[2] for x in tr["ABS"])
    dtc = any(d[4] for st, en, c, d, snd, ok in sim.bus.log if c == 0x122 and ok and st > 4.0 * F_CPU)
    return {"error_frames": errs, "seq_gaps_at_app": gaps, "main_peak_tec": peak_tec,
            "abs_peak_rec": peak_rec, "abs_dtc_raised": dtc}


def f4_node_loss(arch, victim, n=15, seed=4):
    s = Scenario(seed=seed)
    s.trials = []
    period = 4.0
    for k in range(n):
        base = 3.0 + period * k
        s.at(base, lambda sim, t: setattr(s, "throttle", 0))
        s.at(base + 1.4, lambda sim, t: setattr(s, "throttle", 2000))
        tk = base + 2.0 + s.rng.uniform(0, 0.1)

        def kill(sim, t):
            s.trials.append({"t": t})
            power(victim, False)(sim, t)
        s.at(tk, kill)
        s.at(base + 3.0, power(victim, True))
    sim, E = build_system(arch, "O0", s)
    sim.run(3.0 + period * n + 0.2)
    out = []
    for tr in s.trials:
        t0 = tr["t"]
        if victim in ("MAIN", "AIRBAG"):
            running = [v for t, v in E["ABS"].pwm_events if t < t0]
            if not running or running[-1] == 0:
                continue
            cut = next((t for t, v in E["ABS"].pwm_events if t >= t0 and v == 0), None)
            rec = {"abs_pwm_cut_ms": (cut - t0) / F_CPU * 1e3 if cut else None}
            if victim == "AIRBAG":
                fr = next((f for f in sim.bus.log if f[0] >= t0 and f[2] == 0x121 and f[5] and f[3][2] == 1), None)
                rec["main_brake_frame_ms"] = (fr[1] - t0) / F_CPU * 1e3 if fr else None
            else:
                fb = next((f for f in sim.bus.log if f[0] >= t0 and f[2] == 0x122 and f[5] and f[3][4] & 1), None)
                rec["abs_dtc1_frame_ms"] = (fb[1] - t0) / F_CPU * 1e3 if fb else None
            out.append(rec)
        else:  # ABS lost: MAIN must stop requesting drive (frame with BRAKE=1)
            fr = next((f for f in sim.bus.log if f[0] >= t0 and f[2] == 0x121 and f[5] and f[3][2] == 1), None)
            out.append({"main_brake_frame_ms": (fr[1] - t0) / F_CPU * 1e3 if fr else None})
    return out


if __name__ == "__main__":
    arch = sys.argv[1]
    w0 = time.time()
    res = {"F1": f1_ack_loss(arch), "F2": f2_bus_short(arch), "F3": f3_crc_burst(arch),
           "F4_MAIN": f4_node_loss(arch, "MAIN"), "F4_ABS": f4_node_loss(arch, "ABS"),
           "F4_AIRBAG": f4_node_loss(arch, "AIRBAG")}
    res["wall_s"] = time.time() - w0
    (OUT / f"e4_{arch}.json").write_text(json.dumps(res, indent=1))
    print(arch, "F1", {k: v for k, v in res["F1"].items() if k != "trace"})
    print(arch, "F2", {k: v for k, v in res["F2"].items() if k != "trace"})
    print(arch, "F3", res["F3"])
    for k in ("F4_MAIN", "F4_ABS", "F4_AIRBAG"):
        print(arch, k, res[k][:4], "n", len(res[k]))
