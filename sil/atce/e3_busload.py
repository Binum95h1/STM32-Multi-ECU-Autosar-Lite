"""
E3 - Bus-load stress. Background traffic (half higher, half lower priority than
the application frames) is added to reach a target bus load. Measured:
  response time R = TXRQ in the mailbox -> end of successful frame
  deadline miss   = R > period of the message (0x121: 20 ms, 0x111: 50 ms, 0x122: 100 ms)
  sequence gaps   = missing counter values in delivered frames
  ABS CAN-timeout DTC occurrences
A last case floods the bus with high-priority frames only (babbling node).
"""
import json
import sys
import time
from paths import RESULTS as OUT

from armsim import F_CPU
from scenario import Scenario, build_system

PERIOD = {0x121: 20.0, 0x122: 100.0, 0x111: 50.0}
SEQ_BYTE = {0x121: 4, 0x122: 3, 0x111: 1}


def run(arch, load, flood=False, seconds=8.0, seed=3):
    s = Scenario(seed=seed)
    s.at(2.6, lambda sim, t: setattr(s, "throttle", 1800))
    base_load = 0.02
    avg_bits = 125.0
    if load > base_load:
        fps = (load - base_load) * 500_000 / avg_bits
        ids = ([0x050 + 0x08 * i for i in range(20)] if flood else
               [0x050 + 0x10 * i for i in range(10)] + [0x300 + 0x10 * i for i in range(10)])
        per_ms = len(ids) / fps * 1000.0
        for cid in ids:
            s.add_background(cid, per_ms)
    sim, E = build_system(arch, "O0", s)
    w0 = time.time()
    sim.run(seconds)
    t_meas0 = int(3.0 * F_CPU)
    log = [f for f in sim.bus.log if f[0] >= t_meas0]
    out = {"arch": arch, "target_load": load, "flood": flood,
           "measured_load": sim.bus.load(t_meas0, int(seconds * F_CPU)), "wall_s": time.time() - w0}
    for cid, role in ((0x121, "MAIN"), (0x122, "ABS"), (0x111, "AIRBAG")):
        req = [(t, d) for t, c, d in E[role].tx_events if c == cid and t >= t_meas0]
        done = {}
        for st, en, c, d, snd, ok in log:
            if c == cid and ok and snd == role:
                done.setdefault(bytes(d), en)
        rts = []
        for t, d in req:
            en = done.get(bytes(d))
            if en is not None and en >= t:
                rts.append((en - t) / F_CPU * 1e3)
        seqs = [d[SEQ_BYTE[cid]] for st, en, c, d, snd, ok in log if c == cid and ok and snd == role]
        gaps = sum(((b - a) & 0xFF) - 1 for a, b in zip(seqs, seqs[1:]) if ((b - a) & 0xFF) != 1)
        rts.sort()
        out[hex(cid)] = {
            "n_req": len(req), "n_done": len(rts), "seq_gaps": gaps,
            "r_mean_ms": sum(rts) / len(rts) if rts else None,
            "r_p95_ms": rts[int(len(rts) * 0.95)] if rts else None,
            "r_max_ms": rts[-1] if rts else None,
            "deadline_miss": sum(1 for r in rts if r > PERIOD[cid]) + (len(req) - len(rts)),
        }
    out["abs_timeout_dtc"] = sum(1 for st, en, c, d, snd, ok in log if c == 0x122 and ok and d[4] & 1)
    out["abs_rx_isr_frames"] = sum(1 for st, en, c, d, snd, ok in log if c == 0x121 and ok)
    return out


if __name__ == "__main__":
    arch = sys.argv[1]
    res = []
    for load in (0.0, 0.2, 0.4, 0.6, 0.8, 0.9):
        r = run(arch, load)
        res.append(r)
        print(arch, f"target {load:.0%} measured {r['measured_load']:.1%}",
              {k: (round(v['r_mean_ms'], 3), round(v['r_max_ms'], 3), v['deadline_miss'], v['seq_gaps'])
               for k, v in r.items() if k.startswith("0x")}, "dtc", r["abs_timeout_dtc"], flush=True)
    r = run(arch, 1.05, flood=True)
    res.append(r)
    print(arch, "FLOOD measured", f"{r['measured_load']:.1%}",
          {k: (v['n_done'], v['deadline_miss'], v['seq_gaps']) for k, v in r.items() if k.startswith("0x")},
          "dtc", r["abs_timeout_dtc"], flush=True)
    (OUT / f"e3_{arch}.json").write_text(json.dumps(res, indent=1))
