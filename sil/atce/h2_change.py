"""
H2 - Maintainability proxy. Real change scenarios applied to copies of both
code bases, compiled, and measured with diff (files / lines touched per layer).

S1  change the identifier of the MAIN->ABS command 0x121 -> 0x131
S2  add a new periodic message 0x123 ABS->MAIN (commanded duty, direction pins,
    sequence, session, version, CRC8) and display it in the MAIN health log
S3  driver change: move reception from FIFO1 to FIFO0 (dependency scan only)
"""
import json
import re
import shutil
import subprocess
from paths import AUTOSAR_SOURCE as SRC_AR, BAREMETAL_SOURCE as SRC_BM, H2 as W, RESULTS

RUNFLAGS = ("-DABS_PWM_MAX_PERCENT=80 -DABS_PWM_MOTOR1_PIN=10 -DABS_PIN_PROBE=0 -DPHYSICAL_MOTOR_COUNT=1 "
            "-DPROJECT_IWDG_ENABLE=0 -DABS_MOTOR_OUTPUT_ENABLE=1 -DABS_RX_DIAGNOSTICS=1 -DABS_VERBOSE_LOG=0 "
            "-DABS_ENCODER_DIAGNOSTICS=1 -DABS_ENCODER_CALIBRATED=1 -DABS_COUNTS_PER_WHEEL_REV=1976.15f "
            "-DABS_WHEEL_DIAMETER_MM=67.0f -DAIRBAG_SENSOR_ONLY=0 -DAIRBAG_BUZZER_OUTPUT_ENABLE=1 "
            "-DAIRBAG_BUZZER_ON_MS=100U -DAIRBAG_BUZZER_OFF_MS=100U")
AR_DIRS = ["main_autosar_f103c8_port", "abs_autosar_f103c8_can_r1", "airbag_mpu6050_beep_r2"]


def fresh(arch, tag):
    d = W / arch / tag
    if d.exists():
        if d.resolve() != d:
            raise RuntimeError(f"Invalid H2 build directory: {d}")
        shutil.rmtree(d)
    if arch == "autosar":
        for p in AR_DIRS:
            shutil.copytree(SRC_AR / p, d / p, ignore=shutil.ignore_patterns("*.o", "*.d", "*.su", "*.elf",
                                                                              "*.bin", "*.map", "tests"))
            if (SRC_AR / p / "tests").exists():  # MAIN Makefile builds tests/loopback_probe.c
                shutil.copytree(SRC_AR / p / "tests", d / p / "tests")
    else:
        shutil.copytree(SRC_BM, d, ignore=shutil.ignore_patterns("*.o", "*.d", "*.su", "*.elf", "*.bin",
                                                                 "*.map", "build.log"))
    return d


def edit(path, old, new, count=1):
    s = path.read_text()
    if old not in s:
        raise RuntimeError(f"pattern not found in {path}: {old[:60]!r}")
    path.write_text(s.replace(old, new, count))


def build(arch, d):
    if arch == "autosar":
        for p in AR_DIRS:
            r = subprocess.run(["make", "-s", "-C", str(d / p), "all", f"EXTRA_CFLAGS={RUNFLAGS}"],
                               capture_output=True, text=True)
            if r.returncode:
                raise RuntimeError(r.stdout + r.stderr)
    else:
        for p in ("main_bm", "abs_bm", "airbag_bm"):
            r = subprocess.run(["make", "-s", "-C", str(d / p), "all"], capture_output=True, text=True)
            if r.returncode:
                raise RuntimeError(r.stdout + r.stderr)


def layer_of_file(arch, rel):
    f = rel.split("/")[-1]
    if arch == "baremetal":
        if f == "main.c":
            return "Application"
        if f.startswith("bm_can"):
            return "CAN driver"
        if f.startswith("bm_proto"):
            return "Shared protocol header"
        return "Other"
    if "/Swc/" in rel or "/App/" in rel:
        return "Application (SWC)"
    if "/Rte/" in rel:
        return "RTE"
    if f.startswith("ComIf"):
        return "COM-lite"
    if f.startswith("PduR"):
        return "PduR-lite"
    if f.startswith("CanIf"):
        return "CanIf-lite"
    if f.startswith("Can"):
        return "CAN driver"
    if f.startswith("Project_Cfg"):
        return "Configuration"
    return "Other"


def diffstat(arch, a, b):
    r = subprocess.run(["diff", "-ruN", "-x", "*.o", "-x", "*.d", "-x", "*.su", "-x", "*.elf", "-x", "*.bin",
                        "-x", "*.map", "-x", "build.log", str(a), str(b)], capture_output=True, text=True)
    files = {}
    cur = None
    for line in r.stdout.splitlines():
        if line.startswith("+++ "):
            cur = line[4:].split("\t")[0].replace(str(b) + "/", "")
            files[cur] = [0, 0]
        elif cur and line.startswith("+") and not line.startswith("+++"):
            files[cur][0] += 1
        elif cur and line.startswith("-") and not line.startswith("---"):
            files[cur][1] += 1
    per_layer = {}
    for f, (add, rem) in files.items():
        L = layer_of_file(arch, "/" + f)
        x = per_layer.setdefault(L, {"files": 0, "added": 0, "removed": 0})
        x["files"] += 1
        x["added"] += add
        x["removed"] += rem
    return {"files": {f: v for f, v in files.items()}, "per_layer": per_layer,
            "total_files": len(files), "total_lines": sum(a + r for a, r in files.values())}


# --------------------------------------------------------------------------- S1
def s1(arch, d):
    """Every occurrence of the identifier must change; split code vs. log text."""
    hits = []
    for p in sorted(d.rglob("*.[ch]")):
        if "tests" in p.parts:
            continue
        for i, line in enumerate(p.read_text().splitlines(), 1):
            if re.search(r"0x121", line, re.I):
                in_string = bool(re.search(r'"[^"]*0x121[^"]*"', line, re.I))
                hits.append({"file": str(p.relative_to(d)), "line": i, "log_text_only": in_string})
                p_text = p.read_text()
        if any(h["file"] == str(p.relative_to(d)) for h in hits):
            p.write_text(re.sub(r"0x121", "0x131", p.read_text(), flags=re.I))
    return hits


# --------------------------------------------------------------------------- S2
def s2_autosar(d):
    A, M = d / "abs_autosar_f103c8_can_r1", d / "main_autosar_f103c8_port"
    # --- ABS (sender)
    edit(A / "Config/Project_Cfg.h", "#define CAN_ID_CAN_DIAG_STATUS    0x212U",
         "#define CAN_ID_CAN_DIAG_STATUS    0x212U\n#define CAN_ID_ABS_EXT            0x123U")
    edit(A / "Bsw/PduR_Cfg.h", "#define PDUR_TX_ROUTE_COUNT        (2U)",
         "#define PDUR_PDU_ABS_EXT           (2U)\n#define PDUR_TX_ROUTE_COUNT        (3U)")
    edit(A / "Bsw/PduR_PBcfg.c", "    { CAN_ID_CAN_DIAG_STATUS,  CANIF_HTH_ABS_TX, PDUR_PDU_CAN_DIAG_STATUS }\n",
         "    { CAN_ID_CAN_DIAG_STATUS,  CANIF_HTH_ABS_TX, PDUR_PDU_CAN_DIAG_STATUS },\n"
         "    { CAN_ID_ABS_EXT,          CANIF_HTH_ABS_TX, PDUR_PDU_ABS_EXT }\n")
    edit(A / "EcuAbstraction/ComIf.h", "Std_ReturnType ComIf_SendCanDiagStatus(",
         "Std_ReturnType ComIf_SendAbsExt(uint8 dutyPct, uint8 dirPins, uint8 sequence);\n"
         "Std_ReturnType ComIf_SendCanDiagStatus(")
    edit(A / "EcuAbstraction/ComIf.c", "Std_ReturnType ComIf_SendCanDiagStatus(",
         "Std_ReturnType ComIf_SendAbsExt(uint8 dutyPct, uint8 dirPins, uint8 sequence)\n{\n"
         "    uint8 data[8] = {dutyPct, dirPins, sequence, 0U, 0U, 0U, 0U, 0U};\n"
         "    PduInfoType pdu = {data, 8U};\n"
         "    Protocol_Seal(0x123U, data, SystemHealth_GetSession());\n"
         "    return PduR_ComTransmit(PDUR_PDU_ABS_EXT, &pdu);\n}\n\n"
         "Std_ReturnType ComIf_SendCanDiagStatus(")
    edit(A / "Rte/Rte_Abs.h", "Std_ReturnType Rte_Call_AbsS_Com_SendCanDiagStatus(",
         "Std_ReturnType Rte_Call_AbsS_Com_SendAbsExt(uint8 dutyPct, uint8 dirPins, uint8 sequence);\n"
         "Std_ReturnType Rte_Call_AbsS_Com_SendCanDiagStatus(")
    edit(A / "Rte/Rte_Abs.c", "Std_ReturnType Rte_Call_AbsS_Com_SendCanDiagStatus(",
         "Std_ReturnType Rte_Call_AbsS_Com_SendAbsExt(uint8 dutyPct, uint8 dirPins, uint8 sequence)\n{\n"
         "    return ComIf_SendAbsExt(dutyPct, dirPins, sequence);\n}\n\n"
         "Std_ReturnType Rte_Call_AbsS_Com_SendCanDiagStatus(")
    edit(A / "Swc/AbsNodeS.c", "    if ((now - can_diag_last_tick) >= CAN_DIAG_PERIOD_MS)",
         "    {\n        static uint8_t ext_seq;\n"
         "        if ((now - ext_last_tick) >= CAN_TX_PERIOD_MS)\n        {\n"
         "            ext_last_tick = now;\n"
         "            if (Rte_Call_AbsS_Com_SendAbsExt((uint8)(((uint32_t)pwm_motor1 * 100U) /\n"
         "                                                     ((uint32_t)Rte_Call_AbsS_Motor_GetPwmPeriod() + 1U)),\n"
         "                                             Rte_Call_AbsS_Motor_GetDirectionState(), ext_seq) == E_OK)\n"
         "                ext_seq++;\n        }\n    }\n\n"
         "    if ((now - can_diag_last_tick) >= CAN_DIAG_PERIOD_MS)")
    edit(A / "Swc/AbsNodeS.c", "static uint32_t can_tx_last_tick;",
         "static uint32_t can_tx_last_tick;\nstatic uint32_t ext_last_tick;")
    # --- MAIN (receiver)
    edit(M / "Config/Project_Cfg.h", "#define CAN_ID_CAN_DIAG_STATUS    0x211U",
         "#define CAN_ID_CAN_DIAG_STATUS    0x211U\n#define CAN_ID_ABS_EXT            0x123U")
    edit(M / "Mcal/Can.c", "    CAN1->FA1R |= (1UL << 0U);\n    CAN1->FMR &= ~CAN_FMR_FINIT;",
         "    CAN1->FS1R |= (1UL << 1U);       /* bank 1: 32-bit list, FIFO1 */\n"
         "    CAN1->FM1R |= (1UL << 1U);\n    CAN1->FFA1R |= (1UL << 1U);\n"
         "    CAN1->FR[2] = ((uint32)CAN_ID_ABS_EXT << 21U);\n"
         "    CAN1->FR[3] = ((uint32)CAN_ID_ABS_EXT << 21U);\n"
         "    CAN1->FA1R |= (1UL << 0U) | (1UL << 1U);\n    CAN1->FMR &= ~CAN_FMR_FINIT;")
    edit(M / "Bsw/PduR_Cfg.h", "#define PDUR_RX_ROUTE_COUNT        (2U)",
         "#define PDUR_PDU_ABS_EXT           (2U)\n#define PDUR_RX_ROUTE_COUNT        (3U)")
    edit(M / "Bsw/PduR_PBcfg.c", "    { CAN_ID_AIRBAG_TO_MAIN,  PDUR_PDU_AIRBAG_TO_MAIN }\n",
         "    { CAN_ID_AIRBAG_TO_MAIN,  PDUR_PDU_AIRBAG_TO_MAIN },\n    { CAN_ID_ABS_EXT,         PDUR_PDU_ABS_EXT }\n")
    edit(M / "EcuAbstraction/ComIf_Types.h", "#endif /* COMIF_TYPES_H */",
         "typedef struct\n{\n    uint8 dutyPct;\n    uint8 dirPins;\n    uint8 sequence;\n    uint32 receivedTick;\n"
         "} ComIf_AbsExtType;\n\n#endif /* COMIF_TYPES_H */")
    edit(M / "EcuAbstraction/ComIf.h", "uint8 ComIf_TakeRxErrors(void);",
         "uint8 ComIf_TakeRxErrors(void);\nStd_ReturnType ComIf_ReadAbsExt(ComIf_AbsExtType *ext);")
    edit(M / "EcuAbstraction/ComIf.c", "static volatile boolean new_abs, new_air;",
         "static volatile boolean new_abs, new_air, new_ext;\nstatic volatile ComIf_AbsExtType last_ext;")
    edit(M / "EcuAbstraction/ComIf.c", "void ComIf_RxIndication(PduIdType id, const uint8 *d, uint8 n)\n{",
         "Std_ReturnType ComIf_ReadAbsExt(ComIf_AbsExtType *out)\n{\n"
         "    if (out == NULL_PTR)\n        return E_NOT_OK;\n"
         "    SchM_Enter_ComIf_EXCLUSIVE_AREA_0();\n"
         "    if (!new_ext)\n    {\n        SchM_Exit_ComIf_EXCLUSIVE_AREA_0();\n        return E_NOT_OK;\n    }\n"
         "    *out = last_ext;\n    new_ext = FALSE;\n    SchM_Exit_ComIf_EXCLUSIVE_AREA_0();\n    return E_OK;\n}\n"
         "void ComIf_RxIndication(PduIdType id, const uint8 *d, uint8 n)\n{\n"
         "    if (id == PDUR_PDU_ABS_EXT)\n    {\n"
         "        if (!Protocol_Valid(0x123U, d, n) || d[0] > 100U || d[1] > 2U)\n"
         "        {\n            rejected++;\n            return;\n        }\n"
         "        last_ext.dutyPct = d[0];\n        last_ext.dirPins = d[1];\n        last_ext.sequence = d[2];\n"
         "        last_ext.receivedTick = OsIf_GetTimeMs();\n        new_ext = TRUE;\n        return;\n    }")
    edit(M / "Rte/Rte_Main.h", "Std_ReturnType Rte_Read_MainS_AirbagStatus(",
         "Std_ReturnType Rte_Read_MainS_AbsExt(ComIf_AbsExtType *ext);\nStd_ReturnType Rte_Read_MainS_AirbagStatus(")
    edit(M / "Rte/Rte_Main.c", "Std_ReturnType Rte_Read_MainS_AirbagStatus(",
         "Std_ReturnType Rte_Read_MainS_AbsExt(ComIf_AbsExtType *ext)\n{\n    return ComIf_ReadAbsExt(ext);\n}\n\n"
         "Std_ReturnType Rte_Read_MainS_AirbagStatus(")
    edit(M / "Swc/MainNodeS.c", "    if (Rte_Read_MainS_AirbagStatus(&b) == E_OK)",
         "    {\n        ComIf_AbsExtType x;\n        if (Rte_Read_MainS_AbsExt(&x) == E_OK)\n        {\n"
         "            abs_ext_duty = x.dutyPct;\n            abs_ext_pins = x.dirPins;\n        }\n    }\n"
         "    if (Rte_Read_MainS_AirbagStatus(&b) == E_OK)")
    edit(M / "Swc/MainNodeS.c", "static uint32 command_log_tick, status_log_tick;",
         "static uint32 command_log_tick, status_log_tick;\nstatic uint8 abs_ext_duty, abs_ext_pins;")
    edit(M / "Swc/MainNodeS.c", '"DUP=%lu,%lu DROP=%lu LOOP=%lu",', '"DUP=%lu,%lu DROP=%lu LOOP=%lu DUTY=%u PINS=%u",')
    edit(M / "Swc/MainNodeS.c", "(unsigned long)u.droppedRecords, (unsigned long)SystemHealth_GetCycleMaxMs());",
         "(unsigned long)u.droppedRecords, (unsigned long)SystemHealth_GetCycleMaxMs(),\n"
         "            abs_ext_duty, abs_ext_pins);")


def s2_baremetal(d):
    edit(d / "common/bm_proto.h", "#define ID_DIAG_MAIN 0x211U", "#define ID_ABS_EXT 0x123U\n#define ID_DIAG_MAIN 0x211U")
    edit(d / "common/bm_can.h", "int can_init(uint16_t rx_id0, uint16_t rx_id1);",
         "int can_init(uint16_t rx_id0, uint16_t rx_id1);\nvoid can_add_rx_id(uint16_t id); /* filter bank 1 */")
    edit(d / "common/bm_can.c", "int can_is_started(void)",
         "void can_add_rx_id(uint16_t id)\n{\n    CAN1->FMR |= 1UL;\n    CAN1->FA1R &= ~2UL;\n"
         "    CAN1->FS1R |= 2UL;\n    CAN1->FM1R |= 2UL;\n    CAN1->FFA1R |= 2UL;\n"
         "    CAN1->FB[1].FR1 = (uint32_t)id << 21;\n    CAN1->FB[1].FR2 = (uint32_t)id << 21;\n"
         "    CAN1->FA1R |= 2UL;\n    CAN1->FMR &= ~1UL;\n}\n\nint can_is_started(void)")
    # ABS sender
    a = d / "abs_bm/main.c"
    edit(a, "static void send_diag(void)",
         "static void send_ext(void)\n{\n    static uint8_t ext_seq;\n"
         "    uint8_t d[8] = {(uint8_t)(((uint32_t)pwm * 100U) / ((uint32_t)PWM_ARR + 1U)), motor_dir_state(),\n"
         "                    ext_seq, 0U, 0U, 0U, 0U, 0U};\n"
         "    frame_seal(ID_ABS_EXT, d, sys_session());\n    if (can_send(ID_ABS_EXT, d) == 0)\n        ext_seq++;\n}\n\n"
         "static void send_diag(void)")
    edit(a, "        send_feedback();\n    }", "        send_feedback();\n        send_ext();\n    }")
    # MAIN receiver
    m = d / "main_bm/main.c"
    edit(m, "static volatile uint8_t rx_errors; /* bit0 airbag, bit1 abs */",
         "static volatile uint8_t rx_errors; /* bit0 airbag, bit1 abs */\nstatic volatile uint8_t ext_duty, ext_pins;")
    edit(m, "    else\n    {\n        return;\n    }\n    for (uint32_t i = 0U; i < 8U; i++)",
         "    else if (id == ID_ABS_EXT)\n    {\n"
         "        if (frame_valid(id, data, dlc) && (data[0] <= 100U) && (data[1] <= 2U))\n        {\n"
         "            ext_duty = data[0];\n            ext_pins = data[1];\n        }\n        return;\n    }\n"
         "    else\n    {\n        return;\n    }\n    for (uint32_t i = 0U; i < 8U; i++)")
    edit(m, '"DUP=%lu,%lu DROP=%lu LOOP=%lu",', '"DUP=%lu,%lu DROP=%lu LOOP=%lu DUTY=%u PINS=%u",')
    edit(m, "(unsigned long)uart_dropped_records(), (unsigned long)sys_loop_max_ms());",
         "(unsigned long)uart_dropped_records(), (unsigned long)sys_loop_max_ms(), ext_duty, ext_pins);")
    edit(m, "    int can_ok = can_init(ID_ABS_TO_MAIN, ID_AIRBAG_TO_MAIN);",
         "    int can_ok = can_init(ID_ABS_TO_MAIN, ID_AIRBAG_TO_MAIN);\n    can_add_rx_id(ID_ABS_EXT);")


# --------------------------------------------------------------------------- S3
def s3_scan(arch, d):
    toks = re.compile(r"RF1R|FMP1|RFOM1|FOVR1|FMPIE1|CAN1_RX1|FFA1R|RI1R|RDT1R|RDL1R|RDH1R|RX\[1\]|FIFO1", re.I)
    files = {}
    for p in sorted(d.rglob("*.[ch]")):
        if "tests" in p.parts:
            continue
        n = sum(1 for l in p.read_text().splitlines() if toks.search(l) and not l.strip().startswith(("/*", "*", "//")))
        if n:
            files[p.relative_to(d).as_posix()] = n
    return files


def main():
    res = {}
    for arch in ("autosar", "baremetal"):
        base = fresh(arch, "base")
        r = {}
        d1 = fresh(arch, "s1")
        hits = s1(arch, d1)
        build(arch, d1)
        r["S1"] = {"occurrences": hits, "diff": diffstat(arch, base, d1)}
        d2 = fresh(arch, "s2")
        (s2_autosar if arch == "autosar" else s2_baremetal)(d2)
        build(arch, d2)
        r["S2"] = {"diff": diffstat(arch, base, d2)}
        r["S3"] = {"files_with_fifo1_tokens": s3_scan(arch, base)}
        res[arch] = r
        print(arch, "S1 files", r["S1"]["diff"]["total_files"], "lines", r["S1"]["diff"]["total_lines"],
              "log-only hits", sum(h["log_text_only"] for h in hits), "/", len(hits))
        print(arch, "S2", r["S2"]["diff"]["total_files"], "files", r["S2"]["diff"]["total_lines"], "lines",
              r["S2"]["diff"]["per_layer"])
        print(arch, "S3", r["S3"])
    RESULTS.mkdir(parents=True, exist_ok=True)
    (RESULTS / "h2_change.json").write_text(json.dumps(res, indent=1))


if __name__ == "__main__":
    main()
