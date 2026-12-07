"""
armsim.py - Cycle-approximate software-in-the-loop co-simulation of the three
STM32F103 ECUs, running the *real* firmware ELF images (AUTOSAR-lite and
bare-metal builds) on an instruction-set simulator (Unicorn, Cortex-M3).

What is modelled
  * CPU: Unicorn ARMv7-M; time = cycle estimate per basic block from an
    instruction timing table (ARM Cortex-M3 TRM r2p1, Table 3-1) with
    2 flash wait states (72 MHz), taken-branch refill, APB wait states.
  * Exceptions: SysTick (1 ms), CAN1 RX1, USART2 TX are injected as real
    handler executions when PRIMASK = 0, with 12 + 10 cycle entry/exit cost.
  * Peripherals: RCC/FLASH ready bits, GPIO, ADC1 (5.67 us conversion),
    I2C1 master with PCF8574 / MPU6050 slaves, TIM1 PWM, TIM2 encoder,
    USART2 (115200 baud byte timing), bxCAN (3 TX mailboxes, FIFO1 depth 3,
    identifier-list filter, TEC/REC/ESR).
  * Bus: Classical CAN 500 kbit/s, exact bit-stuffing length from CRC-15,
    non-destructive arbitration by identifier, ACK, error confinement
    (TEC/REC, error passive, bus-off, ABOM recovery).
  * Plant: DC motor + encoder first-order model, MPU6050 acceleration input.

What is NOT modelled (limits stated in the report)
  * exact pipeline / flash prefetch behaviour, bus matrix contention,
    interrupt preemption *inside* a handler, analog noise, EMC.
"""
import bisect
import math
import struct
from collections import deque, defaultdict

from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB, CS_MODE_MCLASS
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_BLOCK, UC_HOOK_CODE
from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UcError
from unicorn import arm_const as A

F_CPU = 72_000_000
CYC_PER_US = 72
CYC_PER_MS = 72_000
CAN_BIT = F_CPU // 500_000  # 144 cycles per bit
MAGIC = 0x1FFFF000           # fake return address for injected handlers

FLASH_BASE, FLASH_SIZE = 0x08000000, 0x10000
RAM_BASE, RAM_SIZE = 0x20000000, 0x5000
PERIPH_BASE, PERIPH_SIZE = 0x40000000, 0x30000
CORE_BASE, CORE_SIZE = 0xE000E000, 0x1000


# ----------------------------------------------------------------------------
# ELF loading
# ----------------------------------------------------------------------------
class ElfImage:
    def __init__(self, path):
        self.path = path
        self.segments = []
        self.funcs = {}   # name -> (addr, size)
        self.objs = {}    # name -> (addr, size)
        all_funcs = []    # every function symbol, including duplicate local statics
        with open(path, "rb") as f:
            elf = ELFFile(f)
            for seg in elf.iter_segments():
                if seg["p_type"] == "PT_LOAD" and seg["p_filesz"] > 0:
                    self.segments.append((seg["p_paddr"], seg.data()))
            symtab = elf.get_section_by_name(".symtab")
            for s in symtab.iter_symbols():
                t = s["st_info"]["type"]
                if t == "STT_FUNC" and s["st_value"]:
                    self.funcs.setdefault(s.name, (s["st_value"] & ~1, s["st_size"]))
                    all_funcs.append((s["st_value"] & ~1, s.name, s["st_size"]))
                elif t == "STT_OBJECT" and s["st_value"]:
                    # keep first definition; local statics may share names across TUs
                    self.objs.setdefault(s.name, (s["st_value"], s["st_size"]))
                elif t == "STT_NOTYPE" and s.name in ("_estack", "_ebss", "end", "_end"):
                    self.objs[s.name] = (s["st_value"], 0)
        starts = sorted(set(all_funcs))
        self._fstart = [a for a, _, _ in starts]
        self._fname = [n for _, n, _ in starts]
        self._fend = [a + max(sz, 2) for a, _, sz in starts]

    def func_at(self, addr):
        i = bisect.bisect_right(self._fstart, addr) - 1
        if i >= 0 and addr < self._fend[i]:
            return self._fname[i]
        return "?"

    def addr(self, name):
        if name in self.funcs:
            return self.funcs[name][0]
        if name in self.objs:
            return self.objs[name][0]
        raise KeyError(name)


# ----------------------------------------------------------------------------
# Instruction timing model (Cortex-M3 TRM Table 3-1, flash 2 WS + prefetch)
# ----------------------------------------------------------------------------
P_REFILL = 3  # pipeline refill after a taken branch from 2-wait-state flash


def instr_cycles(ins):
    m = ins.mnemonic.split(".")[0]
    base = m.rstrip("s") if m not in ("bls", "bhs", "bcs", "blo", "bvs", "bmi") else m
    ops = ins.op_str
    if m in ("push", "pop", "ldm", "ldmia", "ldmdb", "stm", "stmia", "stmdb", "ldmfd", "stmfd"):
        n = ops.count(",") + 1 if "{" in ops else 1
        n = ops[ops.find("{"):].count(",") + 1 if "{" in ops else 1
        c = 1 + n
        if m == "pop" and "pc" in ops:
            c += P_REFILL
        return c
    if m.startswith(("ldrd", "strd")):
        return 3
    if m.startswith(("ldr", "ldrex")):
        if "pc" in ops.split(",")[0]:
            return 2 + P_REFILL
        return 2
    if m.startswith(("str", "strex")):
        return 2
    if m in ("udiv", "sdiv"):
        return 7
    if m in ("mla", "mls", "umull", "smull", "umlal", "smlal"):
        return 3 if m in ("mla", "mls") else 4
    if m in ("tbb", "tbh"):
        return 2 + P_REFILL
    if m in ("mrs", "msr"):
        return 2
    if m in ("cpsid", "cpsie", "it", "ite", "itt", "itte", "ittt", "itee", "itet", "ittee",
             "itete", "itett", "iteet", "iteee", "ittte", "itttt"):
        return 1
    if m in ("bx", "blx") or (m == "bl"):
        return 1 + P_REFILL
    if m.startswith("b") and m not in ("bic", "bics", "bfi", "bfc"):
        return 1  # conditional/unconditional branch: refill added if taken
    if m.startswith(("cbz", "cbnz")):
        return 1
    if "pc" in ops.split(",")[0] and m in ("mov", "add"):
        return 1 + P_REFILL
    return 1


class BlockTiming:
    """Caches (cycles, fallthrough_end, list_of_flash_literal_loads) per block."""

    def __init__(self, uc):
        self.uc = uc
        self.cs = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS)
        self.cache = {}

    def get(self, addr, size):
        key = (addr, size)
        v = self.cache.get(key)
        if v is None:
            code = bytes(self.uc.mem_read(addr, size))
            cyc = 0
            last = None
            for ins in self.cs.disasm(code, addr):
                cyc += instr_cycles(ins)
                last = ins
            uncond = False
            if last is not None:
                lm = last.mnemonic.split(".")[0]
                uncond = lm in ("b", "bl", "bx", "blx", "tbb", "tbh") or (lm == "pop" and "pc" in last.op_str)
            v = (cyc, addr + size, uncond)
            self.cache[key] = v
        return v


# ----------------------------------------------------------------------------
# CAN frame helpers
# ----------------------------------------------------------------------------
def can_crc15(bits):
    crc = 0
    for b in bits:
        nxt = b ^ ((crc >> 14) & 1)
        crc = (crc << 1) & 0x7FFF
        if nxt:
            crc ^= 0x4599
    return crc


def can_frame_bits(can_id, data):
    """Exact on-wire length (incl. stuff bits, ACK, EOF and 3-bit IFS)."""
    dlc = len(data)
    bits = [0]  # SOF
    bits += [(can_id >> (10 - i)) & 1 for i in range(11)]
    bits += [0, 0, 0]  # RTR, IDE, r0
    bits += [(dlc >> (3 - i)) & 1 for i in range(4)]
    for byte in data:
        bits += [(byte >> (7 - i)) & 1 for i in range(8)]
    crc = can_crc15(bits)
    bits += [(crc >> (14 - i)) & 1 for i in range(15)]
    stuff = 0
    run_val, run_len = bits[0], 1
    for b in bits[1:]:
        if b == run_val:
            run_len += 1
            if run_len == 5:
                stuff += 1
                run_val, run_len = 1 - b, 1  # stuff bit of opposite value starts a new run
                continue
        else:
            run_val, run_len = b, 1
    return len(bits) + stuff + 1 + 2 + 7 + 3  # CRC delim, ACK slot+delim, EOF, IFS


class TxMailbox:
    __slots__ = ("busy", "id", "data", "req_t", "done", "ok", "attempts")

    def __init__(self):
        self.busy = False
        self.id = 0
        self.data = b""
        self.req_t = 0
        self.done = False
        self.ok = False
        self.attempts = 0


class CanController:
    """bxCAN state as seen by firmware and by the bus model."""

    def __init__(self, ecu):
        self.ecu = ecu
        self.mb = [TxMailbox() for _ in range(3)]
        self.fifo1 = deque()
        self.fovr1 = False
        self.tec = 0
        self.rec = 0
        self.lec = 0
        self.busoff = False
        self.busoff_t = 0
        self.connected = True  # transceiver attached to the bus

    @property
    def started(self):
        mcr = self.ecu.peek32(0x40006400)
        return self.ecu.powered and (mcr & 1) == 0 and (mcr & 2) == 0 and self.ecu.can_init_seen

    def esr(self):
        v = (self.lec & 7) << 4 | (self.tec & 0xFF) << 16 | (min(self.rec, 255) & 0xFF) << 24
        if self.tec >= 96 or self.rec >= 96:
            v |= 1
        if self.tec > 127 or self.rec > 127:
            v |= 2
        if self.busoff:
            v |= 4
        return v

    def accepts(self, can_id):
        """Identifier-list filter banks (32-bit scale) assigned to FIFO1."""
        e = self.ecu
        fa1r = e.peek32(0x4000661C)
        fm1r = e.peek32(0x40006604)
        ffa1r = e.peek32(0x40006614)
        for bank in range(14):
            bit = 1 << bank
            if not (fa1r & bit) or not (ffa1r & bit):
                continue
            fr1 = e.peek32(0x40006640 + 8 * bank)
            fr2 = e.peek32(0x40006644 + 8 * bank)
            if fm1r & bit:  # list mode
                if can_id in ((fr1 >> 21) & 0x7FF, (fr2 >> 21) & 0x7FF):
                    return True
            elif ((can_id << 21) ^ fr1) & fr2 & 0xFFE00000 == 0:  # mask mode
                return True
        return False

    def deliver(self, can_id, data):
        if len(self.fifo1) >= 3:
            self.fovr1 = True
            self.fifo1[-1] = (can_id, data)  # RFLM = 0: last message overwritten
        else:
            self.fifo1.append((can_id, data))


# ----------------------------------------------------------------------------
# I2C slave models
# ----------------------------------------------------------------------------
class Pcf8574:
    addr = 0x27

    def __init__(self):
        self.writes = 0

    def write(self, b):
        self.writes += 1

    def read(self):
        return 0xFF


class Mpu6050:
    addr = 0x68

    def __init__(self, ecu):
        self.ecu = ecu
        self.regs = bytearray(128)
        self.reset()
        self.ptr = 0
        self.first = True

    def reset(self):
        self.regs = bytearray(128)
        self.regs[0x75] = 0x68
        self.regs[0x6B] = 0x40  # sleep after reset

    def start(self, rw):
        if not rw:
            self.first = True

    def write(self, b):
        if self.first:
            self.ptr = b & 0x7F
            self.first = False
            return
        if self.ptr == 0x6B and (b & 0x80):
            self.reset()
        else:
            self.regs[self.ptr] = b
        self.ptr = (self.ptr + 1) & 0x7F

    def read(self):
        r = self.ptr
        if r == 0x3A:
            v = 1  # DRDY: sample rate 100 Hz > 20 Hz polling
        elif 0x3B <= r <= 0x40:
            ax, ay, az = self.ecu.scn.accel_mg(self.ecu.t)
            raw = [int(round(x * 4096 / 1000)) for x in (ax, ay, az)]
            raw = [max(-32768, min(32767, x)) for x in raw]
            blob = struct.pack(">hhh", *raw)
            v = blob[r - 0x3B]
        else:
            v = self.regs[r]
        self.ptr = (self.ptr + 1) & 0x7F
        return v


# ----------------------------------------------------------------------------
# One ECU
# ----------------------------------------------------------------------------
class Ecu:
    def __init__(self, name, elf_path, scenario, role, delay_funcs, probes=None):
        self.name = name
        self.role = role
        self.scn = scenario
        self.img = ElfImage(elf_path)
        self.uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        self.uc.ctl_set_cpu_model(A.UC_CPU_ARM_CORTEX_M3)
        for base, size in ((FLASH_BASE, FLASH_SIZE), (RAM_BASE, RAM_SIZE),
                           (PERIPH_BASE, PERIPH_SIZE), (CORE_BASE, CORE_SIZE), (MAGIC, 0x1000)):
            self.uc.mem_map(base, size)
        for addr, data in self.img.segments:
            self.uc.mem_write(addr, data)
        self.timing = BlockTiming(self.uc)
        self.t = 0
        self._reset_models()
        self.prev_block_end = None
        self.prev_uncond = False
        self.func_cycles = None  # dict when attribution active
        self.probes = probes or []
        self.watch_writes = {}   # addr -> callback(t, value)
        self.tx_events = []      # (t_req, id, data, mailbox)
        # hooks
        self.uc.hook_add(UC_HOOK_BLOCK, self._on_block)
        self.uc.hook_add(UC_HOOK_MEM_READ, self._on_read, begin=PERIPH_BASE, end=PERIPH_BASE + PERIPH_SIZE - 1)
        self.uc.hook_add(UC_HOOK_MEM_WRITE, self._on_write, begin=PERIPH_BASE, end=PERIPH_BASE + PERIPH_SIZE - 1)
        self.uc.hook_add(UC_HOOK_MEM_WRITE, self._on_core_write, begin=CORE_BASE, end=CORE_BASE + CORE_SIZE - 1)
        self.uc.hook_add(UC_HOOK_MEM_READ, self._on_flash_read, begin=FLASH_BASE, end=FLASH_BASE + FLASH_SIZE - 1)
        self.delay_addrs = set()
        for fn in delay_funcs:
            if fn in self.img.funcs:
                a = self.img.funcs[fn][0]
                self.delay_addrs.add(a)
                self.uc.hook_add(UC_HOOK_CODE, self._on_delay, begin=a, end=a)
        self.handlers = {k: self.img.funcs[k][0] for k in
                         ("SysTick_Handler", "CAN1_RX1_IRQHandler", "USART2_IRQHandler") if k in self.img.funcs}
        self.reset()

    def _reset_models(self):
        self.powered = True
        self.halted = False
        self.idle_until = None
        self.in_isr = False
        self.isr_cycles = 0
        self.can = CanController(self)
        self.can_init_seen = False
        self.log = []          # (t, text)
        self._uart_line = bytearray()
        self.uart_next = 0
        self.tick_enabled = False
        self.next_tick = None
        self.nvic = set()
        self.adc_start = None
        self.gpio_odr = {0x40010800: 0, 0x40010C00: 0}
        self.pwm_events = []   # (t, ccr3)
        self.dir_pins = 0
        self.encoder = 0.0
        self.wheel_v = 0.0     # cm/s, signed
        self.plant_t = 0
        self.i2c_state = "idle"
        self.i2c_rw = 0
        self.i2c_slave = None
        self.i2c_nack = False
        self.i2c_stop_pending = False
        self.slaves = {}
        if self.role == "MAIN":
            self.slaves[0x27] = Pcf8574()
        if self.role == "AIRBAG":
            self.slaves[0x68] = Mpu6050(self)
        self.prev_block_end = None
        self.prev_uncond = False
        if hasattr(self, "_csr_read"):
            del self._csr_read

    def power_off(self):
        self.powered = False
        for m in self.can.mb:
            m.busy = False
        self.can.fifo1.clear()

    def power_on(self, t):
        bkp = bytes(self.uc.mem_read(0x40006C00, 0x400))  # backup domain kept (VBAT)
        self.uc.mem_write(RAM_BASE, bytes(RAM_SIZE))
        self.uc.mem_write(PERIPH_BASE, bytes(PERIPH_SIZE))
        self.uc.mem_write(CORE_BASE, bytes(CORE_SIZE))
        self.uc.mem_write(0x40006C00, bkp)
        for addr, data in self.img.segments:
            self.uc.mem_write(addr, data)
        log, tx = self.log, self.tx_events
        pwm = self.pwm_events
        enc, v = self.encoder, self.wheel_v
        self._reset_models()
        self.log, self.tx_events, self.pwm_events = log, tx, pwm
        self.encoder, self.wheel_v = enc, v
        self.t = t
        self.plant_t = t
        self.reset()

    # ---------------- helpers ----------------
    def peek32(self, addr):
        return struct.unpack("<I", self.uc.mem_read(addr, 4))[0]

    def poke32(self, addr, v):
        self.uc.mem_write(addr, struct.pack("<I", v & 0xFFFFFFFF))

    def sym(self, name):
        return self.img.addr(name)

    def read_var(self, name, size=4, signed=False):
        a = self.sym(name)
        raw = bytes(self.uc.mem_read(a, size))
        fmt = {1: "b", 2: "h", 4: "i"}[size]
        return struct.unpack("<" + (fmt if signed else fmt.upper()), raw)[0]

    def paint_stack(self):
        lo = (self.img.objs.get("_ebss", (RAM_BASE + 0x1000, 0))[0] + 7) & ~7
        self.stack_lo = lo
        self.uc.mem_write(lo, b"\xA5" * (RAM_BASE + RAM_SIZE - lo))

    def stack_high_water(self):
        """Peak stack depth in bytes (first word below _estack region that is no longer painted)."""
        top = RAM_BASE + RAM_SIZE
        mem = bytes(self.uc.mem_read(self.stack_lo, top - self.stack_lo))
        k = 0
        while k < len(mem) and mem[k] == 0xA5:
            k += 1
        return top - (self.stack_lo + k)

    def reset(self):
        """Power-on / system reset: core registers to their architectural reset values."""
        self.paint_stack()
        for r in (A.UC_ARM_REG_PRIMASK, A.UC_ARM_REG_IPSR, A.UC_ARM_REG_CONTROL):
            self.uc.reg_write(r, 0)
        for r in range(A.UC_ARM_REG_R0, A.UC_ARM_REG_R12 + 1):
            self.uc.reg_write(r, 0)
        estack = RAM_BASE + RAM_SIZE
        self.uc.reg_write(A.UC_ARM_REG_SP, estack)
        self.uc.reg_write(A.UC_ARM_REG_PC, self.img.funcs["Reset_Handler"][0] | 1)
        self.pc = self.img.funcs["Reset_Handler"][0]

    # ---------------- hooks ----------------
    def _on_block(self, uc, addr, size, _):
        cyc, end, uncond = self.timing.get(addr, size)
        # taken conditional branch: previous block did not fall through
        if self.prev_block_end is not None and addr != self.prev_block_end and not self.prev_uncond:
            cyc += P_REFILL
        self.prev_block_end = end
        self.prev_uncond = uncond
        self.t += cyc
        if self.in_isr:
            self.isr_cycles += cyc
        if self.func_cycles is not None:
            fn = self.img.func_at(addr)
            self.func_cycles[fn] += cyc
        for p in self.probes:
            p.on_block(self, addr, cyc)

    def _on_flash_read(self, uc, access, addr, size, value, _):
        self.t += 2  # data read from flash: 2 wait states not hidden by prefetch

    def watch(self, name, cb, size=None):
        """Call cb(ecu, t, value) on every store to variable `name`."""
        a = self.sym(name)
        sz = size or max(self.img.objs.get(name, (0, 4))[1], 1)
        self.uc.hook_add(UC_HOOK_MEM_WRITE, lambda uc, acc, addr, size, value, _: cb(self, self.t, value),
                         begin=a, end=a + sz - 1)

    def _on_delay(self, uc, addr, size, _):
        ms = uc.reg_read(A.UC_ARM_REG_R0)
        lr = uc.reg_read(A.UC_ARM_REG_LR)
        # return when SysTick has advanced by `ms` ticks
        nt = self.next_tick if self.next_tick is not None else self.t + CYC_PER_MS
        self.idle_until = nt + max(ms - 1, 0) * CYC_PER_MS if ms > 0 else self.t
        uc.reg_write(A.UC_ARM_REG_PC, lr)
        self.prev_block_end = None
        uc.emu_stop()

    def _on_core_write(self, uc, access, addr, size, value, _):
        if addr == 0xE000E010:  # SysTick CTRL
            if value & 1 and not self.tick_enabled:
                self.tick_enabled = True
                self.next_tick = self.t + CYC_PER_MS
        elif 0xE000E100 <= addr < 0xE000E120:  # ISER
            base = (addr - 0xE000E100) * 8
            for b in range(32):
                if value >> b & 1:
                    self.nvic.add(base + b)

    def _on_read(self, uc, access, addr, size, value, _):
        a4 = addr & ~3
        self.t += 2  # APB access wait states
        v = None
        if a4 == 0x40021000:  # RCC_CR
            cr = self.peek32(a4)
            v = cr | ((cr >> 16 & 1) << 17) | ((cr >> 24 & 1) << 25)
        elif a4 == 0x40021004:  # RCC_CFGR: SWS follows SW
            c = self.peek32(a4)
            v = (c & ~0xC) | ((c & 3) << 2)
        elif a4 == 0x40021024:
            v = 0x0C000000 if not hasattr(self, "_csr_read") else 0
            self._csr_read = True
        elif a4 in (0x40010808, 0x40010C08):  # GPIO IDR
            v = self.scn.gpio_idr(self, a4)
        elif a4 == 0x40004400:  # USART2 SR: TXE | TC
            v = 0xC0
        elif a4 == 0x40012400:  # ADC SR
            v = 2 if (self.adc_start is not None and self.t - self.adc_start >= 408) else 0
        elif a4 == 0x40012408:  # ADC CR2: CAL/RSTCAL/SWSTART self-clear
            v = self.peek32(a4) & ~((1 << 2) | (1 << 3) | (1 << 22))
        elif a4 == 0x4001244C:  # ADC DR
            v = self.scn.throttle_adc(self, self.t)
            self.adc_start = None
        elif 0x40005400 <= a4 <= 0x40005420:
            v = self._i2c_read(a4)
        elif a4 == 0x40000024:  # TIM2 CNT (encoder)
            self._plant_step()
            v = int(self.encoder) & 0xFFFF
        elif 0x40006400 <= a4 < 0x40006800:
            v = self._can_read(a4)
        if v is not None:
            self.poke32(a4, v)

    def _on_write(self, uc, access, addr, size, value, _):
        a4 = addr & ~3
        self.t += 2
        if a4 == 0x40004404:  # USART2 DR
            self._uart_char(value & 0xFF)
        elif a4 in (0x40010810, 0x40010C10):  # BSRR
            port = a4 - 0x10
            o = self.gpio_odr[port]
            o = (o | (value & 0xFFFF)) & ~((value >> 16) & 0xFFFF)
            self._gpio_set(port, o)
        elif a4 in (0x40010814, 0x40010C14):  # BRR
            port = a4 - 0x14
            self._gpio_set(port, self.gpio_odr[port] & ~(value & 0xFFFF))
        elif a4 in (0x4001080C, 0x40010C0C):  # ODR
            self._gpio_set(a4 - 0xC, value & 0xFFFF)
        elif a4 == 0x40012408:  # ADC CR2
            if value & (1 << 22):
                self.adc_start = self.t
        elif a4 == 0x40012C3C:  # TIM1 CCR3
            self._plant_step()
            self.pwm_events.append((self.t, value & 0xFFFF))
            self.scn.on_pwm(self, self.t, value & 0xFFFF)
        elif 0x40005400 <= a4 <= 0x40005420:
            self._i2c_write(a4, value)
        elif 0x40006400 <= a4 < 0x40006800:
            self._can_write(a4, value)

    # ---------------- GPIO / plant ----------------
    def _gpio_set(self, port, value):
        self.gpio_odr[port] = value
        if self.role == "ABS" and port == 0x40010C00:
            self._plant_step()
            self.dir_pins = value & 3
            self.scn.on_dir(self, self.t, value & 3)
        if self.role == "AIRBAG" and port == 0x40010800:
            self.scn.on_buzzer(self, self.t, (value >> 10) & 1)

    def _plant_step(self):
        """Motor + gearbox + wheel, first-order, integrated to the current time."""
        dt = (self.t - self.plant_t) / F_CPU
        if dt <= 0:
            return
        self.plant_t = self.t
        ccr = self.peek32(0x40012C3C) & 0xFFFF
        duty = ccr / 36000.0
        if self.scn.wheel_blocked(self.t):
            target = 0.0
            tau = 0.01
        elif self.dir_pins in (1, 2) and duty >= self.scn.motor_breakaway:
            mag = (duty - self.scn.motor_breakaway) / (1 - self.scn.motor_breakaway) * self.scn.motor_vmax
            target = mag if self.dir_pins == 1 else -mag
            tau = 0.08
        else:
            target = 0.0
            tau = 0.15
        k = 1 - math.exp(-dt / tau)
        v0 = self.wheel_v
        self.wheel_v += (target - self.wheel_v) * k
        vavg = 0.5 * (v0 + self.wheel_v)
        counts_per_cm = 1976.15 / (math.pi * 6.7)
        self.encoder += vavg * dt * counts_per_cm

    # ---------------- UART ----------------
    def _uart_char(self, c):
        self.uart_next = self.t + 6250  # one byte at 115200 8N1
        if c == 10:
            line = self._uart_line.decode("latin-1").rstrip("\r")
            self.log.append((self.t, line))
            self._uart_line = bytearray()
        else:
            self._uart_line.append(c)

    # ---------------- I2C ----------------
    def _i2c_read(self, a4):
        off = a4 - 0x40005400
        st = self.i2c_state
        if off == 0x14:  # SR1
            v = 0
            if self.i2c_nack:
                v |= 1 << 10
            elif st == "start":
                v |= 1
            elif st == "addr":
                v |= 2
            elif st == "tx":
                v |= (1 << 7) | (1 << 2)
            elif st == "rx":
                v |= (1 << 6) | (1 << 2)
            return v
        if off == 0x18:  # SR2
            if st == "addr":
                self.i2c_state = "rx" if self.i2c_rw else "tx"
            elif self.i2c_stop_pending:
                # STOP was requested during reception; bus released once data was drained
                self.i2c_state = "idle"
                self.i2c_stop_pending = False
                self.i2c_slave = None
                st = "idle"
            busy = st not in ("idle",)
            return (3 if busy else 0) | ((self.i2c_rw ^ 1) << 2 if busy else 0)
        if off == 0x10:  # DR
            if st == "rx" and self.i2c_slave is not None:
                return self.i2c_slave.read()
            return 0
        if off == 0x00:  # CR1: START/STOP self-clear
            return self.peek32(a4) & ~((1 << 8) | (1 << 9))
        return None

    def _i2c_write(self, a4, value):
        off = a4 - 0x40005400
        if off == 0x00:
            if value & (1 << 15):
                self.i2c_state = "idle"
            if value & (1 << 8):
                self.i2c_state = "start"
                self.i2c_nack = False
                self.i2c_stop_pending = False
            if value & (1 << 9):
                if self.i2c_state == "rx":
                    self.i2c_stop_pending = True  # STOP after the bytes in flight
                else:
                    self.i2c_state = "idle"
                    self.i2c_slave = None
        elif off == 0x14:  # SR1 write clears error flags
            if not (value & (1 << 10)):
                self.i2c_nack = False
        elif off == 0x10:  # DR
            if self.i2c_state == "start":
                addr7, rw = (value >> 1) & 0x7F, value & 1
                slave = self.slaves.get(addr7)
                if slave is None:
                    self.i2c_nack = True
                    return
                self.i2c_slave = slave
                self.i2c_rw = rw
                if hasattr(slave, "start"):
                    slave.start(rw)
                self.i2c_state = "addr"
            elif self.i2c_state == "tx" and self.i2c_slave is not None:
                self.i2c_slave.write(value & 0xFF)

    # ---------------- bxCAN ----------------
    def _can_read(self, a4):
        off = a4 - 0x40006400
        c = self.can
        if off == 0x04:  # MSR
            mcr = self.peek32(0x40006400)
            return (mcr & 1) | (mcr & 2)
        if off == 0x08:  # TSR
            v = 0
            for i, m in enumerate(c.mb):
                if not m.busy:
                    v |= 1 << (26 + i)
                if m.done:
                    v |= 1 << (8 * i)
                    if m.ok:
                        v |= 2 << (8 * i)
                    else:
                        v |= 8 << (8 * i)
            return v
        if off == 0x10:  # RF1R
            return min(len(c.fifo1), 3) | (0x10 if c.fovr1 else 0)
        if off == 0x18:  # ESR
            return c.esr()
        if 0x1C0 <= off < 0x1D0:  # FIFO1 mailbox
            if not c.fifo1:
                return 0
            cid, data = c.fifo1[0]
            d = bytes(data) + bytes(8 - len(data))
            if off == 0x1C0:
                return (cid << 21)
            if off == 0x1C4:
                return len(data)
            if off == 0x1C8:
                return struct.unpack("<I", d[:4])[0]
            if off == 0x1CC:
                return struct.unpack("<I", d[4:])[0]
        return None

    def _can_write(self, a4, value):
        off = a4 - 0x40006400
        c = self.can
        if off == 0x1C:  # BTR written during init -> controller configured
            self.can_init_seen = True
        elif off == 0x08:  # TSR W1C
            for i, m in enumerate(c.mb):
                if value & (1 << (8 * i)):
                    m.done = False
        elif off == 0x10:  # RF1R
            if value & (1 << 5) and c.fifo1:
                c.fifo1.popleft()
            if value & (1 << 4):
                c.fovr1 = False
        elif off in (0x180, 0x190, 0x1A0):  # TIxR
            i = (off - 0x180) // 0x10
            if value & 1:
                base = 0x40006400 + off
                dlc = self.peek32(base + 4) & 0xF
                lo = self.peek32(base + 8)
                hi = self.peek32(base + 12)
                data = (struct.pack("<I", lo) + struct.pack("<I", hi))[:dlc]
                m = c.mb[i]
                m.busy = True
                m.done = False
                m.id = (value >> 21) & 0x7FF
                m.data = data
                m.req_t = self.t
                m.attempts = 0
                self.tx_events.append((self.t, m.id, data))
                for p in self.probes:
                    p.on_txrq(self, m.id)
                self.scn.on_tx_request(self, self.t, m.id, data)

    # ---------------- interrupts ----------------
    def _primask(self):
        return self.uc.reg_read(A.UC_ARM_REG_PRIMASK) & 1

    def _pending(self):
        """Return list of (handler_name) whose request is active now."""
        out = []
        if self.tick_enabled and self.next_tick is not None and self.t >= self.next_tick:
            out.append("SysTick_Handler")
        ier = self.peek32(0x40006414)
        if 21 in self.nvic and (ier & (1 << 4)) and self.can.fifo1:
            out.append("CAN1_RX1_IRQHandler")
        cr1 = self.peek32(0x4000440C)
        if 38 in self.nvic and (cr1 & (1 << 7)) and self.t >= self.uart_next:
            out.append("USART2_IRQHandler")
        return out

    def next_irq_time(self):
        cand = []
        if self.tick_enabled and self.next_tick is not None:
            cand.append(self.next_tick)
        cr1 = self.peek32(0x4000440C)
        if 38 in self.nvic and (cr1 & (1 << 7)):
            cand.append(max(self.uart_next, self.t))
        return min(cand) if cand else None

    def _run_handler(self, name):
        addr = self.handlers.get(name)
        if name == "SysTick_Handler":
            self.next_tick += CYC_PER_MS
        if addr is None:
            return
        ctx = self.uc.context_save()
        self.uc.reg_write(A.UC_ARM_REG_LR, MAGIC | 1)
        self.in_isr = True
        self.t += 12
        self.isr_cycles += 12
        saved_prev = self.prev_block_end
        self.prev_block_end = None
        for p in self.probes:
            p.on_isr(self, name, True)
        try:
            self.uc.emu_start(addr | 1, MAGIC, count=2_000_000)
        except UcError as e:
            raise RuntimeError(f"{self.name}: fault in {name}: {e}")
        for p in self.probes:
            p.on_isr(self, name, False)
        self.t += 10
        self.isr_cycles += 10
        self.in_isr = False
        self.uc.context_restore(ctx)
        self.prev_block_end = saved_prev

    def service_irqs(self):
        guard = 0
        while not self.halted and self.powered and self._primask() == 0:
            pend = self._pending()
            if not pend:
                return
            self._run_handler(pend[0])
            guard += 1
            if guard > 10000:
                raise RuntimeError("interrupt storm")

    # ---------------- execution ----------------
    def run_until(self, t_end):
        if not self.powered or self.halted:
            self.t = max(self.t, t_end)
            return
        while self.t < t_end:
            if self.idle_until is not None:
                self.service_irqs()
                if self.t >= self.idle_until:
                    self.idle_until = None
                    continue
                nxt = min(t_end, self.idle_until)
                nit = self.next_irq_time()
                if nit is not None and nit > self.t:
                    nxt = min(nxt, nit)
                self.t = max(nxt, self.t + 1)
                continue
            budget = t_end - self.t
            nit = self.next_irq_time()
            if nit is not None:
                budget = min(budget, max(nit - self.t, 1))
            count = int(max(1, min(budget // 2 + 1, 3000)))
            pc = self.uc.reg_read(A.UC_ARM_REG_PC)
            try:
                self.uc.emu_start(pc | 1, 0xFFFFFFFF, count=count)
            except UcError as e:
                pc = self.uc.reg_read(A.UC_ARM_REG_PC)
                raise RuntimeError(f"{self.name}: CPU fault {e} at {pc:#x} ({self.img.func_at(pc)})")
            pc = self.uc.reg_read(A.UC_ARM_REG_PC)
            fn = self.img.func_at(pc)
            if fn in ("Default_Handler", "SystemHealth_Trap", "sys_trap"):
                self.halted = True
                self.log.append((self.t, f"<<HALT in {fn}>>"))
                return
            self.service_irqs()


# ----------------------------------------------------------------------------
# CAN bus
# ----------------------------------------------------------------------------
class CanBus:
    def __init__(self, ecus, scenario):
        self.ecus = ecus
        self.scn = scenario
        self.busy_until = 0
        self.current = None  # (end_t, sender_ecu_or_None, mb_index, id, data, start_t)
        self.log = []        # (start, end, id, data, sender, ok)
        self.bits_total = 0
        self.virtual = []    # background stress frames: dict(id, data, req_t)
        self.fault = None    # None | 'stuck_dominant'

    def _candidates(self):
        out = []
        for e in self.ecus:
            c = e.can
            if not c.started or c.busoff or not c.connected:
                continue
            for i, m in enumerate(c.mb):
                if m.busy:
                    out.append((m.id, m.req_t, e, i, m.data))
        for v in self.virtual:
            out.append((v["id"], v["req_t"], None, v, v["data"]))
        return out

    def next_event(self):
        if self.current is not None:
            return self.current[0]
        return None

    def process(self, t_now):
        """Advance bus up to t_now: finish and start transmissions."""
        while True:
            if self.current is not None:
                end_t, sender, idx, cid, data, start_t, ok = self.current
                if end_t > t_now:
                    return
                self._finish(sender, idx, cid, data, start_t, end_t, ok)
                self.current = None
                continue
            self.scn.background(self, t_now)
            cands = self._candidates()
            if not cands:
                return
            start = max(self.busy_until, min(c[1] for c in cands))
            if start > t_now:
                return
            ready = [c for c in cands if c[1] <= start]
            cid, req_t, sender, idx, data = min(ready, key=lambda c: (c[0], c[1]))
            nbits = can_frame_bits(cid, data)
            ok = True
            # acknowledgement: some other started, connected node must exist
            ackers = [e for e in self.ecus if e is not sender and e.can.started and not e.can.busoff
                      and e.can.connected]
            if sender is not None and not sender.can.connected:
                ok = False
            if self.fault == "stuck_dominant":
                ok = False
                nbits = 1 + 6 + 8 + 3   # bit error at first recessive bit + error frame
            elif not ackers:
                ok = False
                nbits = 1 + 11 + 3 + 4 + 8 * len(data) + 15 + 1 + 1 + 6 + 8 + 3  # ACK error + error frame
            elif self.scn.corrupt(cid, start):
                ok = False
                nbits = nbits - 10 + 6 + 8  # CRC error detected by receivers, error frame
            end = start + nbits * CAN_BIT
            self.current = (end, sender, idx, cid, data, start, ok)
            self.busy_until = end
            self.bits_total += nbits

    def _finish(self, sender, idx, cid, data, start, end, ok):
        self.log.append((start, end, cid, bytes(data), sender.name if sender else "BG", ok))
        if sender is None:
            if ok:
                self.virtual.remove(idx)
            receivers = [e for e in self.ecus if e.can.started and not e.can.busoff and e.can.connected]
            for r in receivers:
                if ok:
                    r.can.rec = max(0, r.can.rec - 1)
                    if r.can.accepts(cid):
                        r.can.deliver(cid, data)
            return
        c = sender.can
        m = c.mb[idx]
        m.attempts += 1
        if ok:
            c.tec = max(0, c.tec - 1)
            c.lec = 0
            m.busy = False
            m.done = True
            m.ok = True
            for r in self.ecus:
                if r is sender or not r.can.started or r.can.busoff or not r.can.connected:
                    continue
                r.can.rec = max(0, r.can.rec - 1) if r.can.rec <= 127 else 127
                if r.can.accepts(cid):
                    r.can.deliver(cid, data)
            self.scn.on_frame(self, sender, cid, data, start, end)
        else:
            passive = c.tec > 127
            no_ack = self.fault != "stuck_dominant" and not any(
                e is not sender and e.can.started and not e.can.busoff and e.can.connected for e in self.ecus)
            if no_ack:
                c.lec = 3
                if not passive:
                    c.tec += 8   # ACK error while error passive: TEC unchanged (ISO 11898-1 7.4)
            else:
                c.lec = 5 if self.fault == "stuck_dominant" else 6
                c.tec += 8
                for r in self.ecus:
                    if r is not sender and r.can.started and not r.can.busoff:
                        r.can.rec += 1
            if c.tec > 255:
                c.busoff = True
                c.busoff_t = end
                for mb in c.mb:
                    mb.busy = False
                    mb.done = True
                    mb.ok = False
            # automatic retransmission: mailbox stays pending (NART = 0)

    def recover_busoff(self, t_now):
        """ABOM: leave bus-off after 128 x 11 recessive bits on an idle, healthy bus."""
        for e in self.ecus:
            c = e.can
            if c.busoff and self.fault is None and t_now - c.busoff_t >= 128 * 11 * CAN_BIT:
                c.busoff = False
                c.tec = 0
                c.rec = 0

    def load(self, t0, t1):
        busy = 0
        for s, e, *_ in self.log:
            if e <= t0 or s >= t1:
                continue
            busy += min(e, t1) - max(s, t0)
        return busy / (t1 - t0)


# ----------------------------------------------------------------------------
# Co-simulation
# ----------------------------------------------------------------------------
class CoSim:
    def __init__(self, ecus, scenario, quantum_us=50):
        self.ecus = ecus
        self.scn = scenario
        self.bus = CanBus(ecus, scenario)
        self.q = quantum_us * CYC_PER_US
        self.t = 0
        scenario.attach(self)

    def run(self, seconds, progress=False):
        t_end = int(seconds * F_CPU)
        last_report = 0
        while self.t < t_end:
            target = min(self.t + self.q, t_end)
            ne = self.bus.next_event()
            if ne is not None and ne > self.t:
                target = min(target, ne)
            self.scn.step(self, self.t)
            for e in self.ecus:
                e.run_until(target)
            self.t = target
            self.bus.process(self.t)
            self.bus.recover_busoff(self.t)
            for e in self.ecus:
                if e.can.fifo1 and e.powered and not e.halted:
                    e.service_irqs()
            if progress and self.t - last_report >= F_CPU:
                last_report = self.t
                print(f"  t={self.t / F_CPU:.1f}s", flush=True)


# ----------------------------------------------------------------------------
# Measurement probes
# ----------------------------------------------------------------------------
def classify(fn):
    """Software layer of a function (both architectures)."""
    if fn == "can_on_rx":
        return "Application"
    if fn.startswith("Rte_"):
        return "RTE"
    if fn.startswith("ComIf_"):
        return "COM-lite"
    if fn.startswith("PduR_"):
        return "PduR-lite"
    if fn.startswith("CanIf_"):
        return "CanIf-lite"
    if fn.startswith(("Protocol_Crc8", "Protocol_Seal", "Protocol_Valid", "crc8_frame", "frame_seal",
                      "frame_valid")):
        return "CRC8 protection"
    if fn.startswith(("Can_", "CAN1_RX1", "can_", "collect_tx")):
        return "CAN driver"
    if fn.startswith(("SchM_",)):
        return "SchM (exclusive area)"
    if fn.startswith(("Det_", "OsIf_", "SystemHealth_", "Mcu_GetTick", "millis", "sys_")):
        return "BSW services"
    if fn.startswith(("Adc_", "Dio_", "adc_", "brake_pressed", "direction_reverse")):
        return "Input drivers"
    return "Application"


class SpanProbe:
    """Measures spans on one ECU.

    kind = 'txrq'  : start at entry of `start`, end at TXRQ of `can_id`
    kind = 'func'  : inclusive duration of function `start` (entry -> return)
    kind = 'range' : start at entry of `start`, end at entry of `end`
    kind = 'isr'   : duration of handler `start`
    Records wall cycles (incl. preempting ISRs), CPU cycles of the span itself,
    per-layer cycle attribution, and whether `need` was entered during the span.
    """

    def __init__(self, name, ecu_img, kind, start, end=None, can_id=None, need=None, attribute=True):
        self.name = name
        self.kind = kind
        self.can_id = can_id
        self.start_name = start
        self.start = ecu_img.funcs[start][0] if kind != "isr" else None
        self.end = ecu_img.funcs[end][0] if end else None
        self.need = ecu_img.funcs[need][0] if need else None
        self.img = ecu_img
        self.attribute = attribute
        self.active = False
        self.records = []
        self.ret = None

    def _begin(self, ecu):
        self.active = True
        self.t0 = ecu.t
        self.isr0 = ecu.isr_cycles
        self.layers = defaultdict(int)
        self.hit = self.need is None
        if self.kind == "func":
            self.ret = ecu.uc.reg_read(A.UC_ARM_REG_LR) & ~1
            self.sp = ecu.uc.reg_read(A.UC_ARM_REG_SP)

    def _finish(self, ecu):
        self.active = False
        wall = ecu.t - self.t0 + (10 if self.kind == "isr" else 0)  # + exception return
        isr = ecu.isr_cycles - self.isr0 if self.kind != "isr" else 0
        if self.hit:
            self.records.append({"t": self.t0, "wall": wall, "cpu": wall - isr, "layers": dict(self.layers)})

    def on_block(self, ecu, addr, cyc):
        if self.kind == "isr":
            if self.active and self.attribute:
                self.layers[classify(self.img.func_at(addr))] += cyc
            return
        if not self.active:
            if addr == self.start and not ecu.in_isr:
                self._begin(ecu)
                if self.attribute:
                    self.layers[classify(self.img.func_at(addr))] += cyc
            return
        if ecu.in_isr:
            return
        if self.need is not None and addr == self.need:
            self.hit = True
        if self.kind == "func" and addr == self.ret and ecu.uc.reg_read(A.UC_ARM_REG_SP) >= self.sp:
            self._finish(ecu)
            return
        if self.kind == "range" and addr == self.end:
            self._finish(ecu)
            return
        if self.attribute:
            self.layers[classify(self.img.func_at(addr))] += cyc

    def on_txrq(self, ecu, can_id):
        if self.kind == "txrq" and self.active and can_id == self.can_id and not ecu.in_isr:
            self._finish(ecu)

    def on_isr(self, ecu, name, enter):
        if self.kind != "isr" or name != self.start_name:
            return
        if enter:
            self._begin(ecu)
        elif self.active:
            self._finish(ecu)
