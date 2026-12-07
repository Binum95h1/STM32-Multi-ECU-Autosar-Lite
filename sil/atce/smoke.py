import sys, time
from scenario import Scenario, build_system
arch = sys.argv[1]; secs = float(sys.argv[2])
scn = Scenario()
scn.at(0.0, lambda s, t: None)
scn.at(2.5, lambda s, t: setattr(scn, "throttle", 2000))
sim, E = build_system(arch, 'O0', scn)
t0 = time.time()
sim.run(secs)
print(f"wall {time.time()-t0:.1f}s for {secs}s simulated")
for n, e in E.items():
    print(f"=== {n} halted={e.halted} t={e.t/72e6:.3f}s TEC={e.can.tec} log lines={len(e.log)}")
    for t, l in e.log[:6] + e.log[-6:]:
        print(f"  {t/72e6:8.3f} {l[:150]}")
print("frames", len(sim.bus.log), "ok", sum(1 for f in sim.bus.log if f[5]))
from collections import Counter
print(Counter(hex(f[2]) for f in sim.bus.log))
pw = scn.pwm_log.get('ABS', [])
print("pwm writes", len(pw), pw[-5:])
