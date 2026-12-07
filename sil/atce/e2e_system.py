"""
E2 (system level) - end-to-end latency over the CAN network, many trials with
random stimulus phase.
  brake    : MAIN brake switch pressed -> ABS writes PWM = 0 (motor cut)
  crash    : acceleration above 2500 mg -> ABS writes PWM = 0
  throttle : throttle value changed at MAIN -> new value stored in ABS application
Breakdown per trial: waiting at the sender, bus transmission, receiver processing.
"""
import json
import sys
import time
from paths import RESULTS as OUT

from armsim import F_CPU
from scenario import Scenario, build_system

ABS_VAR = {"autosar": "adc_raw_from_main", "baremetal": "cmd_adc"}


def power(role, on):
    def f(sim, t):
        e = next(e for e in sim.ecus if e.name == role)
        e.power_on(t) if on else e.power_off()
    return f


def brake_scenario(n, seed):
    s = Scenario(seed=seed)
    s.trials = []
    s.thr_changes = []
    vals = iter(range(1000, 4000, 7))
    for k in range(n):
        base = 3.0 + 2.5 * k
        s.at(base, lambda sim, t: (setattr(s, "throttle", 0), setattr(s, "brake", False)))
        for dt in (1.2, 1.4, 1.55):
            v = next(vals)
            def chg(sim, t, v=v):
                s.throttle = v
                s.thr_changes.append((t, v))
            s.at(base + dt + s.rng.uniform(0, 0.05), chg)
        tb = base + 1.9 + s.rng.uniform(0, 0.2)
        def press(sim, t):
            s.brake = True
            s.trials.append({"t_event": t})
        s.at(tb, press)
        s.at(base + 2.3, lambda sim, t: setattr(s, "brake", False))
    return s


def crash_scenario(n, seed):
    s = Scenario(seed=seed)
    s.trials = []
    s.thr_changes = []
    for k in range(n):
        base = 3.0 + 3.0 * k
        s.at(base, lambda sim, t: setattr(s, "throttle", 0))
        s.at(base + 1.4, lambda sim, t: setattr(s, "throttle", 2000))
        tc = base + 2.1 + s.rng.uniform(0, 0.1)
        def hit(sim, t):
            s.accel = (0.0, 3200.0, 1000.0)
            s.trials.append({"t_event": t})
        s.at(tc, hit)
        s.at(tc + 0.15, lambda sim, t: setattr(s, "accel", (0.0, 0.0, 1000.0)))
        s.at(base + 2.5, power("AIRBAG", False))
        # random restart phase: avoids phase-locking the AIRBAG 50 ms loop to the MAIN 20 ms TX slot
        s.at(base + 2.6 + s.rng.uniform(0, 0.06), power("AIRBAG", True))
        s.at(base + 2.6, lambda sim, t: setattr(s, "throttle", 0))
    return s


def run(arch, kind, n, opt="O0", seed=21):
    s = brake_scenario(n, seed) if kind == "brake" else crash_scenario(n, seed)
    seconds = 3.0 + (2.5 if kind == "brake" else 3.0) * n + 0.5
    abs_writes = []
    sim, E = build_system(arch, opt, s)
    E["ABS"].watch(ABS_VAR[arch], lambda ecu, t, v: abs_writes.append((t, v & 0xFFFF)), size=2)
    w0 = time.time()
    sim.run(seconds)
    wall = time.time() - w0
    pwm = E["ABS"].pwm_events
    frames = sim.bus.log
    res = []
    for tr in s.trials:
        t0 = tr["t_event"]
        # ABS motor cut: first PWM=0 write after the event, provided the motor was running
        running = [v for t, v in pwm if t < t0]
        if not running or running[-1] == 0:
            continue
        cut = next((t for t, v in pwm if t >= t0 and v == 0), None)
        if kind == "brake":
            fr = next((f for f in frames if f[0] >= t0 and f[2] == 0x121 and f[5] and f[3][2] == 1), None)
            src = None
        else:
            src = next((f for f in frames if f[0] >= t0 and f[2] == 0x111 and f[5] and f[3][0] == 1), None)
            fr = next((f for f in frames if src and f[0] >= src[1] and f[2] == 0x121 and f[5] and f[3][2] == 1), None)
        if cut is None or fr is None:
            continue
        txreq_main = next((t for t, cid, d in E["MAIN"].tx_events if t >= (src[1] if src else t0) and cid == 0x121), None)
        rec = {"t_event": t0, "e2e_ms": (cut - t0) / F_CPU * 1e3,
               "frame_start_ms": (fr[0] - t0) / F_CPU * 1e3, "frame_end_ms": (fr[1] - t0) / F_CPU * 1e3,
               "abs_after_frame_ms": (cut - fr[1]) / F_CPU * 1e3}
        if src:
            rec["airbag_frame_end_ms"] = (src[1] - t0) / F_CPU * 1e3
        if txreq_main:
            rec["main_txrq_ms"] = (txreq_main - t0) / F_CPU * 1e3
        res.append(rec)
    thr = []
    for t0, v in s.thr_changes:
        hit = next((t for t, val in abs_writes if t >= t0 and val == v), None)
        if hit:
            thr.append((hit - t0) / F_CPU * 1e3)
    out = {"arch": arch, "kind": kind, "opt": opt, "trials": res, "throttle_latency_ms": thr,
           "wall_s": wall, "n_requested": n}
    (OUT / f"e2e_{kind}_{arch}_{opt}.json").write_text(json.dumps(out))
    return out


if __name__ == "__main__":
    arch, kind, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
    r = run(arch, kind, n)
    e = sorted(x["e2e_ms"] for x in r["trials"])
    th = sorted(r["throttle_latency_ms"])
    print(arch, kind, "trials", len(e), "wall", round(r["wall_s"]), "s")
    if e:
        print(f"  e2e mean {sum(e)/len(e):.2f} ms  p95 {e[int(len(e)*0.95)]:.2f}  max {e[-1]:.2f}  min {e[0]:.2f}")
    if th:
        print(f"  throttle n={len(th)} mean {sum(th)/len(th):.2f} ms p95 {th[int(len(th)*0.95)]:.2f} max {th[-1]:.2f}")
