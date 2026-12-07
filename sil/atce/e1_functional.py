"""
E1 - Functional equivalence: run the same 44 s scenario on the AUTOSAR-lite
and bare-metal firmware and compare every observable signal.
Output: results/e1_<arch>.json (traces) and results/e1_compare.json
"""
import json
import sys
import time
from paths import RESULTS as OUT

from armsim import F_CPU
from scenario import Scenario, build_system

OUT.mkdir(parents=True, exist_ok=True)


def make_scenario():
    s = Scenario(seed=11)

    def ramp(t0, t1, v0, v1):
        n = int((t1 - t0) / 0.05)
        for k in range(n + 1):
            tk = t0 + k * 0.05
            val = v0 + (v1 - v0) * k / n
            s.at(tk, lambda sim, t, val=val: setattr(s, "throttle", int(val)))

    def power(role, on):
        def f(sim, t):
            e = next(e for e in sim.ecus if e.name == role)
            if on:
                e.power_on(t)
            else:
                e.power_off()
        return f

    def connect(role, on):
        def f(sim, t):
            next(e for e in sim.ecus if e.name == role).can.connected = on
        return f

    ramp(2.0, 8.0, 0, 2400)                          # slow throttle (R2D142 stall fix)
    s.at(9.0, lambda sim, t: setattr(s, "brake", True))
    s.at(10.0, lambda sim, t: setattr(s, "brake", False))   # high throttle: must NOT re-arm
    s.at(11.0, lambda sim, t: setattr(s, "throttle", 0))    # neutral -> re-arm
    s.at(12.5, lambda sim, t: setattr(s, "throttle", 2000))
    s.at(15.5, lambda sim, t: setattr(s, "reverse", True))  # direction change while running
    s.at(19.5, lambda sim, t: setattr(s, "throttle", 3000))
    s.at(21.0, lambda sim, t: setattr(s, "blocked", True))  # stall -> DTC 0x2 latched
    s.at(23.5, lambda sim, t: setattr(s, "blocked", False))
    s.at(23.5, lambda sim, t: setattr(s, "throttle", 0))
    s.at(24.0, power("ABS", False))
    s.at(24.2, power("ABS", True))                           # reset clears the latch
    s.at(26.0, lambda sim, t: setattr(s, "reverse", False))
    s.at(26.0, lambda sim, t: setattr(s, "throttle", 2000))
    s.at(28.0, lambda sim, t: setattr(s, "accel", (0.0, 3200.0, 1000.0)))  # collision pulse
    s.at(28.12, lambda sim, t: setattr(s, "accel", (0.0, 0.0, 1000.0)))
    s.at(30.0, power("AIRBAG", False))
    s.at(30.2, power("AIRBAG", True))
    s.at(31.0, lambda sim, t: setattr(s, "throttle", 0))
    s.at(32.5, lambda sim, t: setattr(s, "throttle", 1500))

    def rogue(sim, t):
        # CAN-valid frame with ID 0x121 but a wrong application CRC8 (e.g. faulty sender)
        sim.bus.virtual.append({"id": 0x121, "data": bytes([0xDC, 0x05, 0, 0, 0x77, 1, 2, 0x00]),
                                "req_t": t})
    for k in range(3):
        s.at(34.0 + 0.005 * k, rogue)                         # application-CRC fault
    s.at(36.0, lambda sim, t: setattr(s, "throttle", 0))
    s.at(37.5, lambda sim, t: setattr(s, "throttle", 1800))
    s.at(39.0, power("MAIN", False))
    s.at(40.0, power("MAIN", True))
    s.at(41.0, lambda sim, t: setattr(s, "throttle", 0))
    s.at(42.0, connect("AIRBAG", False))
    s.at(43.0, connect("AIRBAG", True))
    return s


def lcd_rows(e, arch):
    if arch == "autosar":
        r0 = bytes(e.uc.mem_read(e.sym("lcd_row0"), 16))
        r1 = bytes(e.uc.mem_read(e.sym("lcd_row1"), 16))
    else:
        a = e.sym("lcd_row")
        r0 = bytes(e.uc.mem_read(a, 16))
        r1 = bytes(e.uc.mem_read(a + 17, 16))
    return r0.decode("latin-1"), r1.decode("latin-1")


def run(arch, opt="O0", seconds=44.0):
    s = make_scenario()
    lcd = []
    sim, E = build_system(arch, opt, s)
    main = E["MAIN"]
    nxt = [0]
    orig_step = s.step

    def step(cosim, t):
        orig_step(cosim, t)
        if t >= nxt[0]:
            nxt[0] += int(0.05 * F_CPU)
            if main.powered and not main.halted and main.t > 0.1 * F_CPU:
                r0, r1 = lcd_rows(main, arch)
                if not lcd or lcd[-1][1:] != (r0, r1):
                    lcd.append((t, r0, r1))
    s.step = step
    dirs, buzz = [], []
    s.on_dir = lambda ecu, t, pins: dirs.append((t, pins))
    s.on_buzzer = lambda ecu, t, lv: buzz.append((t, lv))
    w0 = time.time()
    sim.run(seconds)
    wall = time.time() - w0
    frames = [(st, en, cid, list(d), snd, ok) for st, en, cid, d, snd, ok in sim.bus.log]
    res = {
        "arch": arch, "opt": opt, "seconds": seconds, "wall_s": wall,
        "frames": frames,
        "pwm": E["ABS"].pwm_events,
        "dir": dirs, "buzzer": buzz, "lcd": lcd,
        "logs": {n: e.log for n, e in E.items()},
        "halted": {n: e.halted for n, e in E.items()},
        "bus_load": sim.bus.load(0, int(seconds * F_CPU)),
        "stack_hw": {n: e.stack_high_water() for n, e in E.items()},
    }
    (OUT / f"e1_{arch}_{opt}.json").write_text(json.dumps(res))
    return res


if __name__ == "__main__":
    arch = sys.argv[1]
    opt = sys.argv[2] if len(sys.argv) > 2 else "O0"
    r = run(arch, opt)
    print(arch, opt, "wall", round(r["wall_s"], 1), "s, frames", len(r["frames"]), "halted", r["halted"],
          "bus load", round(r["bus_load"] * 100, 2), "%")
