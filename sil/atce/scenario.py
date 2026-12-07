"""
scenario.py - Stimulus and observation for the 3-ECU co-simulation.
"""
import random

from armsim import Ecu, CoSim, F_CPU, CYC_PER_MS

from paths import FIRMWARE
ELF = {
    ("autosar", "MAIN"): "autosar/{opt}/MAIN/main_node_autosar_lite_f103.elf",
    ("autosar", "ABS"): "autosar/{opt}/ABS/abs_autosar_reg_f103.elf",
    ("autosar", "AIRBAG"): "autosar/{opt}/AIRBAG/airbag_mpu6050_beep_r2.elf",
    ("baremetal", "MAIN"): "baremetal/{opt}/main_bm/main_baremetal_f103.elf",
    ("baremetal", "ABS"): "baremetal/{opt}/abs_bm/abs_baremetal_f103.elf",
    ("baremetal", "AIRBAG"): "baremetal/{opt}/airbag_bm/airbag_baremetal_f103.elf",
}
DELAY_FUNCS = ["OsIf_DelayMs", "Mcu_Delay", "delay_ms"]


def elf_path(arch, role, opt="O0"):
    return str(FIRMWARE / ELF[(arch, role)].format(opt=opt))


class Scenario:
    motor_breakaway = 0.25   # duty needed to overcome gearbox stiction at 7.4 V (assumption)
    motor_vmax = 120.0       # cm/s wheel speed at 100 % duty (assumption)

    def __init__(self, seed=1):
        self.rng = random.Random(seed)
        self.throttle = 0
        self.brake = False
        self.reverse = False
        self.accel = (0.0, 0.0, 1000.0)
        self.blocked = False
        self.timeline = []   # (t_cycles, fn)
        self.sim = None
        self.pwm_log = {}    # ecu name -> [(t, ccr)]
        self.frames = []
        self.bg = []         # background traffic sources
        self.bg_next = []
        self.corrupt_ids = set()
        self.corrupt_window = None

    # ---- set-up ----
    def at(self, seconds, fn):
        self.timeline.append((int(seconds * F_CPU), fn))
        self.timeline.sort(key=lambda x: x[0])

    def attach(self, cosim):
        self.sim = cosim

    def step(self, cosim, t):
        while self.timeline and self.timeline[0][0] <= t:
            _, fn = self.timeline.pop(0)
            fn(cosim, t)

    # ---- inputs seen by firmware ----
    def gpio_idr(self, ecu, addr):
        v = 0xFFFF
        if ecu.role == "MAIN" and addr == 0x40010C08:
            if self.brake:
                v &= ~1
            if self.reverse:
                v &= ~2
        return v

    def throttle_adc(self, ecu, t):
        return int(self.throttle) & 0xFFF

    def accel_mg(self, t):
        return self.accel

    def wheel_blocked(self, t):
        return self.blocked

    # ---- observation callbacks ----
    def on_pwm(self, ecu, t, ccr):
        self.pwm_log.setdefault(ecu.name, []).append((t, ccr))

    def on_dir(self, ecu, t, pins):
        pass

    def on_buzzer(self, ecu, t, level):
        pass

    def on_tx_request(self, ecu, t, cid, data):
        pass

    def on_frame(self, bus, sender, cid, data, start, end):
        self.frames.append((start, end, cid, bytes(data), sender.name))

    def corrupt(self, cid, start):
        if self.corrupt_window and cid in self.corrupt_ids:
            a, b = self.corrupt_window
            return a <= start < b
        return False

    # ---- background traffic for bus-load tests ----
    def add_background(self, can_id, period_ms, dlc=8):
        self.bg.append((can_id, int(period_ms * CYC_PER_MS), dlc))
        self.bg_next.append(self.rng.randrange(0, int(period_ms * CYC_PER_MS)))

    def background(self, bus, t):
        for i, (cid, per, dlc) in enumerate(self.bg):
            while self.bg_next[i] <= t:
                if not any(v["id"] == cid for v in bus.virtual):
                    data = bytes(self.rng.randrange(256) for _ in range(dlc))
                    bus.virtual.append({"id": cid, "data": data, "req_t": self.bg_next[i]})
                self.bg_next[i] += per


def build_system(arch, opt="O0", scenario=None, probes=None, quantum_us=50, roles=("MAIN", "ABS", "AIRBAG")):
    scn = scenario or Scenario()
    ecus = [Ecu(r, elf_path(arch, r, opt), scn, r, DELAY_FUNCS, probes=(probes or {}).get(r)) for r in roles]
    sim = CoSim(ecus, scn, quantum_us=quantum_us)
    return sim, {e.name: e for e in ecus}
