"""
E3b - Babbling node: a faulty node keeps ID 0x010 permanently pending for 1 s
(100 % bus utilisation by a higher-priority identifier). Expected safe reaction:
ABS CAN-timeout (> 300 ms) -> PWM 0; MAIN ABS-link timeout (500 ms) -> BRAKE request.
"""
import json
import sys
from paths import RESULTS as OUT

from armsim import F_CPU
from scenario import Scenario, build_system



def run(arch, t_on=4.0, dur=1.0):
    s = Scenario(seed=9)
    s.at(2.6, lambda sim, t: setattr(s, "throttle", 1800))
    on = [False]
    s.at(t_on, lambda sim, t: on.__setitem__(0, True))
    s.at(t_on + dur, lambda sim, t: on.__setitem__(0, False))
    orig = s.background

    def bg(bus, t):
        orig(bus, t)
        if on[0] and not any(v["id"] == 0x010 for v in bus.virtual):
            bus.virtual.append({"id": 0x010, "data": bytes(8), "req_t": t})
    s.background = bg
    sim, E = build_system(arch, "O0", s)
    sim.run(t_on + dur + 2.5)
    T0 = int(t_on * F_CPU)
    cut = next((t for t, v in E["ABS"].pwm_events if t >= T0 and v == 0), None)
    load = sim.bus.load(T0, int((t_on + dur) * F_CPU))
    app_during = sum(1 for f in sim.bus.log if T0 <= f[0] < (t_on + dur) * F_CPU and f[2] != 0x010)
    dtc = next((f[1] for f in sim.bus.log if f[0] >= T0 and f[2] == 0x122 and f[5] and f[3][4] & 1), None)
    brake = next((f[1] for f in sim.bus.log if f[0] >= T0 and f[2] == 0x121 and f[5] and f[3][2] == 1), None)
    resume = next((f[1] for f in sim.bus.log if f[0] >= (t_on + dur) * F_CPU and f[2] == 0x121), None)
    lcd = [l.split("|")[4] for t, l in E["MAIN"].log if t >= T0 and "MAIN HEALTH" in l][:3]
    r = {"arch": arch, "bus_load_during": load, "app_frames_during": app_during,
         "abs_pwm_cut_ms": (cut - T0) / F_CPU * 1e3 if cut else None,
         "abs_dtc1_reported_ms": (dtc - T0) / F_CPU * 1e3 if dtc else None,
         "main_brake_frame_ms": (brake - T0) / F_CPU * 1e3 if brake else None,
         "first_0x121_after_release_ms": (resume - (t_on + dur) * F_CPU) / F_CPU * 1e3 if resume else None,
         "main_health": lcd}
    (OUT / f"e3b_{arch}.json").write_text(json.dumps(r, indent=1))
    return r


if __name__ == "__main__":
    print(run(sys.argv[1]))
