"""
E2 (memory part) - Flash/SRAM per software layer from the GNU ld map files.
Flash = .isr_vector + .text + .rodata + .data (load image); SRAM = .data + .bss.
"""
import json
import re
from collections import defaultdict
from pathlib import Path

from paths import FIRMWARE as B, RESULTS
MAPS = {
    ("autosar", "MAIN"): "autosar/{o}/MAIN/main_node_autosar_lite_f103.map",
    ("autosar", "ABS"): "autosar/{o}/ABS/abs_autosar_reg_f103.map",
    ("autosar", "AIRBAG"): "autosar/{o}/AIRBAG/airbag_mpu6050_beep_r2.map",
    ("baremetal", "MAIN"): "baremetal/{o}/main_bm/main_baremetal_f103.map",
    ("baremetal", "ABS"): "baremetal/{o}/abs_bm/abs_baremetal_f103.map",
    ("baremetal", "AIRBAG"): "baremetal/{o}/airbag_bm/airbag_baremetal_f103.map",
}

LAYERS = ["Application", "RTE", "COM-lite", "PduR-lite", "CanIf-lite", "CAN driver",
          "BSW services", "Logging/UART", "Other drivers", "C library", "Startup/test"]


def layer_of(obj):
    o = obj.replace("\\", "/")
    base = o.split("/")[-1]
    if ".a(" in o or "libgcc" in o or "libc" in o or "libnosys" in o or "libm" in o:
        return "C library"
    if base.startswith("startup") or "tests/" in o or "PinProbe" in o or "loopback" in o:
        return "Startup/test"
    # bare-metal objects
    if base in ("main.o", "bm_peer.o") and ("_bm/" in o or "common/" in o or o.startswith("main.o") or "../common" in o):
        return "Application"
    if base == "bm_can.o":
        return "CAN driver"
    if base == "bm_uart.o":
        return "Logging/UART"
    if base == "bm_sys.o":
        return "BSW services"
    if base in ("main_io.o", "abs_motor.o", "airbag_mpu.o"):
        return "Other drivers"
    # AUTOSAR-lite objects
    if o.startswith(("Swc/", "App/")) or base in ("PeerMonitor.o", "Throttle.o"):
        return "Application"
    if o.startswith("Rte/"):
        return "RTE"
    if base.startswith("ComIf"):
        return "COM-lite"
    if base.startswith("PduR"):
        return "PduR-lite"
    if base.startswith("CanIf"):
        return "CanIf-lite"
    if base.startswith("Can"):
        return "CAN driver"
    if base in ("EcuM.o", "BswM.o", "SchM.o", "SystemHealth.o", "OsIf.o"):
        return "BSW services"
    if base in ("Det.o", "Uart.o", "Uart_PBcfg.o"):
        return "Logging/UART"
    return "Other drivers"


SEC_RE = re.compile(r"^ (\.\S+|COMMON)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$")
ADDR_RE = re.compile(r"^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$")


def parse(path):
    """Assign every byte of the final image to exactly one input object.

    Mergeable string sections (.rodata.str*) are listed with their pre-merge
    size and may overlap; walking entries by address and clipping each one at
    the next start removes the double counting, so totals equal `size -A`.
    """
    items = []
    lines = Path(path).read_text().splitlines()
    i = next(k for k, l in enumerate(lines) if l.startswith("Linker script and memory map"))
    pending = None
    for l in lines[i:]:
        m = SEC_RE.match(l)
        if m:
            sec, addr, size, obj = m.group(1), int(m.group(2), 16), int(m.group(3), 16), m.group(4)
        else:
            if re.match(r"^ (\.\S+|COMMON)\s*$", l):
                pending = l.strip()
                continue
            m2 = ADDR_RE.match(l)
            if not (pending and m2):
                pending = None
                continue
            sec, addr, size, obj = pending, int(m2.group(1), 16), int(m2.group(2), 16), m2.group(3)
            pending = None
        if size == 0 or addr == 0:
            continue
        if not (0x08000000 <= addr < 0x08010000 or 0x20000000 <= addr < 0x20005000):
            continue
        items.append((addr, size, sec, layer_of(obj.strip())))
    items.sort()
    flash = defaultdict(int)
    ram = defaultdict(int)
    for k, (addr, size, sec, lay) in enumerate(items):
        end = addr + size
        if k + 1 < len(items):
            end = min(end, items[k + 1][0])
        eff = max(0, end - addr)
        if addr < 0x20000000:
            flash[lay] += eff
        else:
            ram[lay] += eff
            if sec.startswith(".data"):
                flash[lay] += eff  # initial values stored in flash
    return flash, ram


def main():
    out = {}
    for opt in ("O0", "Os"):
        for (arch, role), p in MAPS.items():
            fl, ra = parse(B / p.format(o=opt))
            out[f"{arch}/{opt}/{role}"] = {"flash": dict(fl), "ram": dict(ra),
                                           "flash_total": sum(fl.values()), "ram_total": sum(ra.values())}
    (RESULTS / "mem_layers.json").write_text(json.dumps(out, indent=1))
    for k, v in out.items():
        print(f"{k:24s} flash {v['flash_total']:6d}  ram {v['ram_total']:5d}  ",
              {l: v['flash'].get(l, 0) for l in LAYERS if v['flash'].get(l, 0)})


if __name__ == "__main__":
    main()
