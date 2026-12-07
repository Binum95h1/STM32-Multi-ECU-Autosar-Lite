"""
E2 - Software path latency/jitter and per-layer cycle attribution (nominal load).
Runs the 3-ECU system for 30 s with a randomly varying throttle and records:
  TX path : application send function entry -> TXRQ bit written in the mailbox
  RX ISR  : CAN1_RX1_IRQHandler entry -> exception return
  RX app  : application-side processing of a received frame (frame consumed)
"""
import json
import sys
import time
from paths import RESULTS as OUT

from armsim import SpanProbe, F_CPU, ElfImage
from scenario import Scenario, build_system, elf_path


DEF = {
    "autosar": {
        "MAIN": [("TX 0x121", "txrq", "MainNodeS_SendCommandToAbs", None, 0x121, None),
                 ("RX ISR", "isr", "CAN1_RX1_IRQHandler", None, None, None),
                 ("RX app", "func", "MainNodeS_PollComRx", None, None, "Peer_Receive")],
        "ABS": [("TX 0x122", "txrq", "Send_Data_To_MAIN", None, 0x122, None),
                ("RX ISR", "isr", "CAN1_RX1_IRQHandler", None, None, None),
                ("RX app", "range", "ComIf_TakeRxErrors", "Encoder_Update", None, "AbsNodeS_ProcessMainCommand")],
        "AIRBAG": [("TX 0x111", "txrq", "Rte_Call_AirbagS_Com_SendHealth", None, 0x111, None)],
    },
    "baremetal": {
        "MAIN": [("TX 0x121", "txrq", "send_command", None, 0x121, None),
                 ("RX ISR", "isr", "CAN1_RX1_IRQHandler", None, None, None),
                 ("RX app", "func", "poll_rx", None, None, "peer_receive")],
        "ABS": [("TX 0x122", "txrq", "send_feedback", None, 0x122, None),
                ("RX ISR", "isr", "CAN1_RX1_IRQHandler", None, None, None),
                ("RX app", "range", "poll_rx", "encoder_update", None, "process_command")],
        "AIRBAG": [("TX 0x111", "txrq", "send_status", None, 0x111, None)],
    },
}


def run(arch, opt="O0", seconds=30.0, seed=5):
    probes = {}
    for role, lst in DEF[arch].items():
        img = ElfImage(elf_path(arch, role, opt))
        probes[role] = []
        for name, kind, start, end, cid, need in lst:
            if kind != "isr" and (start not in img.funcs or (end and end not in img.funcs)
                                  or (need and need not in img.funcs)):
                print("skip (inlined)", arch, opt, role, name)
                continue
            probes[role].append(SpanProbe(name, img, kind, start, end, cid, need))
    s = Scenario(seed=seed)
    rng = s.rng
    t = 2.5
    while t < seconds:
        s.at(t, lambda sim, tt, v=rng.randrange(300, 3000): setattr(s, "throttle", v))
        t += rng.uniform(0.3, 0.7)
    sim, E = build_system(arch, opt, s, probes=probes)
    w0 = time.time()
    sim.run(seconds)
    out = {"arch": arch, "opt": opt, "seconds": seconds, "wall_s": time.time() - w0,
           "stack_hw": {n: e.stack_high_water() for n, e in E.items()},
           "spans": {f"{role} {p.name}": p.records for role, lst in probes.items() for p in lst}}
    (OUT / f"e2_{arch}_{opt}.json").write_text(json.dumps(out))
    return out


if __name__ == "__main__":
    arch, opt = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else "O0")
    r = run(arch, opt)
    print(arch, opt, "wall", round(r["wall_s"], 1), "stack", r["stack_hw"])
    for k, v in r["spans"].items():
        if v:
            cpu = sorted(x["cpu"] for x in v)
            wall = sorted(x["wall"] for x in v)
            print(f"  {k:16s} n={len(v):5d} cpu mean={sum(cpu)/len(cpu)/72:7.2f}us max={cpu[-1]/72:7.2f}us "
                  f"wall p99={wall[int(len(wall)*0.99)]/72:7.2f}us max={wall[-1]/72:7.2f}us")
