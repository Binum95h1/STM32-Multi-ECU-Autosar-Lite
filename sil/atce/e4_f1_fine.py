"""Re-run F1 (ACK loss) with 50 us TEC sampling for the figure; stores F1.trace_fine in e4_<arch>.json."""
import json
from paths import RESULTS as R
from scenario import Scenario, build_system
from e4_faults import tec_trace
for arch in ("autosar", "baremetal"):
    s = Scenario(seed=1)
    sim, E = build_system(arch, "O0", s, roles=("MAIN",))
    tr = tec_trace(sim, E, s, ["MAIN"], every_ms=0.05)
    sim.run(0.06)
    d = json.loads((R / f"e4_{arch}.json").read_text())
    d["F1"]["trace_fine"] = [x for x in tr["MAIN"] if 0.019 <= x[0] <= 0.03]
    (R / f"e4_{arch}.json").write_text(json.dumps(d, indent=1))
    print(arch, d["F1"]["trace_fine"][::10][:12])
