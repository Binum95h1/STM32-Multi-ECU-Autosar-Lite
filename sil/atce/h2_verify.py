from armsim import Ecu, CoSim
from scenario import Scenario, DELAY_FUNCS
from paths import H2
P = {"autosar": {"MAIN": H2 / "autosar/s2/main_autosar_f103c8_port/main_node_autosar_lite_f103.elf",
                 "ABS": H2 / "autosar/s2/abs_autosar_f103c8_can_r1/abs_autosar_reg_f103.elf",
                 "AIRBAG": H2 / "autosar/s2/airbag_mpu6050_beep_r2/airbag_mpu6050_beep_r2.elf"},
     "baremetal": {"MAIN": H2 / "baremetal/s2/main_bm/main_baremetal_f103.elf",
                   "ABS": H2 / "baremetal/s2/abs_bm/abs_baremetal_f103.elf",
                   "AIRBAG": H2 / "baremetal/s2/airbag_bm/airbag_baremetal_f103.elf"}}
for arch in ("autosar", "baremetal"):
    s = Scenario(); s.at(2.6, lambda sim, t: setattr(s, "throttle", 2500))
    ecus = [Ecu(r, P[arch][r], s, r, DELAY_FUNCS) for r in ("MAIN", "ABS", "AIRBAG")]
    sim = CoSim(ecus, s); sim.run(5.0)
    n123 = sum(1 for f in sim.bus.log if f[2] == 0x123 and f[5])
    last = [l for t, l in ecus[0].log if "MAIN HEALTH" in l][-1]
    print(arch, "0x123 frames", n123, "|", last.split("|")[4][-40:])
    print("   0x123 payloads (t, duty, pins):", [(round(f[0]/72e6,2), f[3][0], f[3][1]) for f in sim.bus.log if f[2]==0x123][-4:])
    print("   pwm last:", ecus[1].pwm_events[-1], " MAIN health lines:", [(round(t/72e6,2), l.split('|')[4][-22:]) for t,l in ecus[0].log if 'MAIN HEALTH' in l][-2:])
