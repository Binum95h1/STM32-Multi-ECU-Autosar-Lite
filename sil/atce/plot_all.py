"""
Figures for the ATCE report. All numbers are read from results/*.json produced
by the simulation scripts; every figure title carries the data origin.
"""
import json
import sys
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from paths import FIRMWARE, FIGURES as FIG, RESULTS as R
FIG.mkdir(parents=True, exist_ok=True)

C_AR = "#257de0"   # categorical slot 1 - AUTOSAR-lite
C_BM = "#f47230"   # categorical slot 2 - bare-metal
CAT = ["#257de0", "#f47230", "#00b894", "#f2a600", "#ee7fac", "#008a17", "#6a4ce2", "#ec4647"]
TXT, TXT2, GRID = "#191919", "#666666", "#e3e3e3"
ARCH_LABEL = {"autosar": "AUTOSAR-lite", "baremetal": "Bare-metal"}
ARCH_COLOR = {"autosar": C_AR, "baremetal": C_BM}
ARCH_HATCH = {"autosar": None, "baremetal": "///"}
SIM_NOTE = "Simulated result - SIL co-simulation of the real firmware images (cycle-approximate ISS)"
BUILD_NOTE = "Verified result - GNU ld map / arm-none-eabi-size of the real builds"

plt.rcParams.update({
    "font.family": "Liberation Sans", "font.size": 9, "axes.titlesize": 10, "axes.labelsize": 9,
    "axes.edgecolor": TXT2, "axes.labelcolor": TXT, "xtick.color": TXT2, "ytick.color": TXT2,
    "axes.spines.top": False, "axes.spines.right": False, "axes.grid": True, "grid.color": GRID,
    "grid.linewidth": 0.6, "axes.axisbelow": True, "legend.frameon": False, "figure.dpi": 100,
    "savefig.dpi": 600, "hatch.linewidth": 0.6, "hatch.color": "white",
})


def note(fig, text):
    h = fig.get_size_inches()[1]
    fig.text(0.01, -0.32 / h, text, fontsize=6.5, color=TXT2, ha="left", va="top")


def save(fig, name):
    fig.savefig(FIG / f"{name}.png", bbox_inches="tight", pad_inches=0.05)
    plt.close(fig)
    print("saved", name)


def load(name):
    p = R / name
    return json.loads(p.read_text()) if p.exists() else None


# ---------------------------------------------------------------- memory
GROUPS = [
    ("Application", ["Application"]),
    ("Comm. layers (RTE/COM/PduR/CanIf)", ["RTE", "COM-lite", "PduR-lite", "CanIf-lite"]),
    ("CAN driver", ["CAN driver"]),
    ("BSW services & logging", ["BSW services", "Logging/UART"]),
    ("Peripheral drivers", ["Other drivers"]),
    ("C library & startup", ["C library", "Startup/test"]),
]


def fig_flash_layers():
    m = load("mem_layers.json")
    fig, ax = plt.subplots(figsize=(6.6, 3.4))
    ecus = ["MAIN", "ABS", "AIRBAG"]
    w = 0.36
    for gi, (gname, keys) in enumerate(GROUPS):
        for ai, arch in enumerate(("autosar", "baremetal")):
            bottoms, vals = [], []
            for e in ecus:
                d = m[f"{arch}/O0/{e}"]["flash"]
                below = sum(sum(d.get(k, 0) for k in ks) for _, ks in GROUPS[:gi])
                bottoms.append(below / 1024)
                vals.append(sum(d.get(k, 0) for k in keys) / 1024)
            x = np.arange(len(ecus)) + (ai - 0.5) * (w + 0.04)
            ax.bar(x, vals, w, bottom=bottoms, color=CAT[gi], edgecolor="white", linewidth=1.0,
                   label=gname if ai == 0 else None)
    for ai, arch in enumerate(("autosar", "baremetal")):
        for i, e in enumerate(ecus):
            tot = m[f"{arch}/O0/{e}"]["flash_total"] / 1024
            x = i + (ai - 0.5) * (w + 0.04)
            ax.text(x, tot + 0.3, f"{tot:.1f}", ha="center", va="bottom", fontsize=7.5, color=TXT)
            ax.text(x, -1.3, "AR" if arch == "autosar" else "BM", ha="center", va="top", fontsize=7, color=TXT2)
    ax.set_xticks(range(len(ecus)))
    ax.set_xticklabels(ecus)
    ax.tick_params(axis="x", pad=14)
    ax.set_ylabel("Flash (KiB)")
    ax.set_ylim(0, 25)
    ax.set_title("Flash composition by software layer (-O0, profile run)", loc="left")
    ax.legend(loc="upper left", bbox_to_anchor=(1.0, 1.0), fontsize=7.5)
    note(fig, BUILD_NOTE + ". AR = AUTOSAR-lite, BM = bare-metal.")
    save(fig, "F01_flash_layers")


def fig_memory_totals():
    m = load("mem_layers.json")
    e1 = {a: load(f"e1_{a}_O0.json") for a in ("autosar", "baremetal")}
    e2 = {a: load(f"e2_{a}_O0.json") for a in ("autosar", "baremetal")}
    sizes = load("size_report.json")
    ecus = ["MAIN", "ABS", "AIRBAG"]
    fig, axes = plt.subplots(1, 3, figsize=(7.2, 2.8), gridspec_kw={"width_ratios": [1, 1, 1]})
    w = 0.38
    for pi, opt in enumerate(("O0", "Os")):
        ax = axes[pi]
        for ai, arch in enumerate(("autosar", "baremetal")):
            vals = [sizes[f"{arch}/{opt}/{e}"]["flash"] / 1024 for e in ecus]
            x = np.arange(3) + (ai - 0.5) * (w + 0.03)
            ax.bar(x, vals, w, color=ARCH_COLOR[arch], hatch=ARCH_HATCH[arch], edgecolor="white",
                   linewidth=0.8, label=ARCH_LABEL[arch])
            for xi, v in zip(x, vals):
                ax.text(xi, v + 0.8, f"{v:.1f}", ha="center", fontsize=6.5, color=TXT)
        ax.axhline(51, color=TXT2, lw=0.8, ls="--")
        ax.text(2.45, 51.8, "target <= 51 KiB", ha="right", fontsize=6.5, color=TXT2)
        ax.set_ylim(0, 64)
        ax.set_xticks(range(3))
        ax.set_xticklabels(ecus)
        ax.set_title(f"Flash, -{opt}", loc="left")
        if pi == 0:
            ax.set_ylabel("KiB (64 KiB device)")
    ax = axes[2]
    for ai, arch in enumerate(("autosar", "baremetal")):
        stat = np.array([sizes[f"{arch}/O0/{e}"]["ram"] / 1024 for e in ecus])
        stk = np.array([max(e1[arch]["stack_hw"][e] if e1[arch] and "stack_hw" in e1[arch] else 0,
                            e2[arch]["stack_hw"][e]) / 1024 for e in ecus])
        x = np.arange(3) + (ai - 0.5) * (w + 0.03)
        ax.bar(x, stat, w, color=ARCH_COLOR[arch], hatch=ARCH_HATCH[arch], edgecolor="white", linewidth=0.8,
               label=ARCH_LABEL[arch])
        ax.bar(x, stk, w, bottom=stat, color=ARCH_COLOR[arch], alpha=0.45, hatch=ARCH_HATCH[arch],
               edgecolor="white", linewidth=0.8)
        for xi, a, b in zip(x, stat, stk):
            ax.text(xi, a + b + 0.25, f"{a + b:.1f}", ha="center", fontsize=6.5, color=TXT)
    ax.axhline(14, color=TXT2, lw=0.8, ls="--")
    ax.text(2.45, 14.3, "target <= 14 KiB", ha="right", fontsize=6.5, color=TXT2)
    ax.set_ylim(0, 20)
    ax.set_xticks(range(3))
    ax.set_xticklabels(ecus)
    ax.set_title("SRAM, -O0 (static + peak stack)", loc="left")
    axes[0].legend(loc="upper left", fontsize=7)
    fig.tight_layout()
    note(fig, "Flash and static SRAM: verified from builds. Peak stack (lighter top segment): simulated, "
              "stack painting during E1/E2 runs.")
    save(fig, "F02_memory_totals")


# ---------------------------------------------------------------- latency paths
PATHS = [("MAIN TX 0x121", "MAIN: sample inputs -> TX mailbox (0x121)"),
         ("ABS TX 0x122", "ABS: feedback -> TX mailbox (0x122)"),
         ("AIRBAG TX 0x111", "AIRBAG: status -> TX mailbox (0x111)"),
         ("MAIN RX ISR", "MAIN: CAN RX interrupt"),
         ("MAIN RX app", "MAIN: RX application read-out"),
         ("ABS RX ISR", "ABS: CAN RX interrupt"),
         ("ABS RX app", "ABS: command read-out + processing")]


def stats(v):
    a = np.array([x["cpu"] for x in v]) / 72.0
    return a.mean(), np.percentile(a, 99), a.max(), a.std(), len(a)


def fig_paths(opt="O0"):
    D = {a: load(f"e2_{a}_{opt}.json") for a in ("autosar", "baremetal")}
    if not all(D.values()):
        return
    fig, ax = plt.subplots(figsize=(6.8, 3.6))
    h = 0.36
    y = np.arange(len(PATHS))[::-1]
    for ai, arch in enumerate(("autosar", "baremetal")):
        means, maxs = [], []
        for key, _ in PATHS:
            v = D[arch]["spans"].get(key) or []
            mu, p99, mx, sd, n = stats(v) if v else (0, 0, 0, 0, 0)
            means.append(mu)
            maxs.append(mx)
        yy = y + (0.5 - ai) * (h + 0.04)
        ax.barh(yy, means, h, color=ARCH_COLOR[arch], hatch=ARCH_HATCH[arch], edgecolor="white",
                linewidth=0.8, label=ARCH_LABEL[arch] + " (bar = mean, line = max)")
        ax.hlines(yy, means, maxs, color=TXT2, lw=1.0)
        ax.plot(maxs, yy, "|", color=TXT2, ms=6)
        for yi, mu, mx in zip(yy, means, maxs):
            ax.text(max(mu, mx) + 0.8, yi, f"{mu:.1f}", ha="left", va="center", fontsize=6.5, color=TXT)
    ax.set_yticks(y)
    ax.set_yticklabels([lab for _, lab in PATHS], fontsize=7.5)
    ax.set_xlabel("CPU time per execution (us) at 72 MHz")
    ax.set_title(f"Software path cost, nominal load (-{opt})", loc="left")
    ax.legend(loc="lower right", fontsize=7)
    note(fig, SIM_NOTE + "; 30 s run, n = 291...1499 executions per path.")
    save(fig, f"F03_path_latency_{opt}")


ATTR = [("Application & input drivers", ["Application", "Input drivers"]),
        ("CRC8 protection", ["CRC8 protection"]),
        ("RTE", ["RTE"]),
        ("COM-lite", ["COM-lite"]),
        ("PduR-lite + CanIf-lite", ["PduR-lite", "CanIf-lite"]),
        ("SchM exclusive areas", ["SchM (exclusive area)"]),
        ("CAN driver", ["CAN driver"]),
        ("Other BSW services", ["BSW services"])]


def fig_attribution(opt="O0"):
    D = {a: load(f"e2_{a}_{opt}.json") for a in ("autosar", "baremetal")}
    if not all(D.values()):
        return
    rows = [("MAIN TX path", ["MAIN TX 0x121"]), ("ABS TX path", ["ABS TX 0x122"]),
            ("MAIN RX (ISR + read-out)", ["MAIN RX ISR", "MAIN RX app"]),
            ("ABS RX (ISR + processing)", ["ABS RX ISR", "ABS RX app"])]
    fig, ax = plt.subplots(figsize=(7.0, 3.5))
    labels, ypos = [], []
    yi = 0
    for rname, keys in rows[::-1]:
        for arch in ("baremetal", "autosar"):
            tot = defaultdict(float)
            for k in keys:
                v = D[arch]["spans"][k]
                for rec in v:
                    for lay, c in rec["layers"].items():
                        tot[lay] += c / len(v) / 72.0
            left = 0
            for gi, (g, ks) in enumerate(ATTR):
                val = sum(tot.get(k, 0) for k in ks)
                if val > 0:
                    ax.barh(yi, val, 0.7, left=left, color=CAT[gi], edgecolor="white", linewidth=1.0,
                            label=g if g not in [l.get_label() for l in ax.patches[:0]] else None)
                left += val
            ax.text(left + 0.8, yi, f"{left:.1f} us", va="center", fontsize=7, color=TXT)
            labels.append(f"{rname} - {'AR' if arch == 'autosar' else 'BM'}")
            ypos.append(yi)
            yi += 1
        yi += 0.6
    h, l = ax.get_legend_handles_labels()
    seen = {}
    for hh, ll in zip(h, l):
        seen.setdefault(ll, hh)
    ax.legend([seen[g] for g, _ in ATTR if g in seen], [g for g, _ in ATTR if g in seen],
              loc="upper left", bbox_to_anchor=(1.0, 1.0), fontsize=7)
    ax.set_yticks(ypos)
    ax.set_yticklabels(labels, fontsize=7.5)
    ax.set_xlabel("Mean CPU time (us), attributed to the function that executed")
    ax.set_xlim(0, ax.get_xlim()[1] * 1.12)
    ax.set_title(f"Where the cycles go: per-layer attribution (-{opt})", loc="left")
    note(fig, SIM_NOTE + ". AR = AUTOSAR-lite, BM = bare-metal.")
    save(fig, f"F04_layer_attribution_{opt}")


# ---------------------------------------------------------------- E2E
def ecdf(ax, vals, arch, ls="-"):
    v = np.sort(vals)
    p = np.arange(1, len(v) + 1) / len(v)
    ax.step(v, p, where="post", color=ARCH_COLOR[arch], lw=2, ls=ls,
            label=f"{ARCH_LABEL[arch]} (n={len(v)})")


def fig_e2e():
    B = {a: load(f"e2e_brake_{a}_O0.json") for a in ("autosar", "baremetal")}
    C = {a: load(f"e2e_crash_{a}_O0.json") for a in ("autosar", "baremetal")}
    if not all(B.values()) or not all(C.values()):
        return
    fig, axes = plt.subplots(1, 3, figsize=(7.4, 2.7), sharey=True)
    for arch in ("autosar", "baremetal"):
        ls = "-" if arch == "autosar" else "--"
        ecdf(axes[0], [t["e2e_ms"] for t in B[arch]["trials"]], arch, ls)
        ecdf(axes[1], [t["e2e_ms"] for t in C[arch]["trials"]], arch, ls)
        ecdf(axes[2], B[arch]["throttle_latency_ms"], arch, ls)
    axes[0].set_title("Brake switch -> ABS PWM = 0", loc="left", fontsize=9)
    axes[1].set_title("Crash (>2500 mg) -> ABS PWM = 0", loc="left", fontsize=9)
    axes[2].set_title("Throttle change -> ABS command", loc="left", fontsize=9)
    for ax in axes:
        ax.set_xlabel("Latency (ms)")
    axes[0].set_ylabel("Cumulative fraction")
    axes[0].legend(loc="lower right", fontsize=6.5)
    fig.tight_layout()
    note(fig, SIM_NOTE + "; random stimulus phase per trial.")
    save(fig, "F05_e2e_cdf")

    # breakdown of mean latency
    fig, ax = plt.subplots(figsize=(6.6, 2.6))
    comps = [("Wait at sender (sampling + task period)", CAT[0]), ("CAN frame on the bus", CAT[1]),
             ("Receiver ABS (wait for loop + processing)", CAT[2])]
    rows = []
    for kind, D in (("Brake", B), ("Crash", C)):
        for arch in ("autosar", "baremetal"):
            tr = D[arch]["trials"]
            fs = np.mean([t["frame_start_ms"] for t in tr])
            fe = np.mean([t["frame_end_ms"] for t in tr])
            tot = np.mean([t["e2e_ms"] for t in tr])
            rows.append((f"{kind} - {'AR' if arch == 'autosar' else 'BM'}", [fs, fe - fs, tot - fe], tot))
    for i, (lab, parts, tot) in enumerate(rows[::-1]):
        left = 0
        for (cn, col), val in zip(comps, parts):
            ax.barh(i, val, 0.65, left=left, color=col, edgecolor="white", linewidth=1.0,
                    label=cn if i == 0 else None)
            left += val
        ax.text(left + 0.5, i, f"{tot:.1f} ms", va="center", fontsize=7, color=TXT)
    ax.set_yticks(range(len(rows)))
    ax.set_yticklabels([r[0] for r in rows[::-1]], fontsize=7.5)
    ax.set_xlabel("Mean end-to-end latency (ms)")
    ax.set_title("End-to-end latency breakdown", loc="left")
    ax.legend(loc="upper left", bbox_to_anchor=(1.0, 1.0), fontsize=7)
    note(fig, SIM_NOTE + ". Crash: sender = AIRBAG sample + 0x111 + MAIN decision + 0x121.")
    save(fig, "F06_e2e_breakdown")


# ---------------------------------------------------------------- E3 bus load
def fig_busload():
    D = {a: load(f"e3_{a}.json") for a in ("autosar", "baremetal")}
    if not all(D.values()):
        return
    fig, axes = plt.subplots(1, 2, figsize=(7.0, 2.8))
    for arch in ("autosar", "baremetal"):
        pts = [r for r in D[arch] if not r["flood"]]
        L = [r["measured_load"] * 100 for r in pts]
        ls = "-" if arch == "autosar" else "--"
        mk = "o" if arch == "autosar" else "s"
        axes[0].plot(L, [r["0x121"]["r_mean_ms"] for r in pts], ls, marker=mk, ms=4, color=ARCH_COLOR[arch],
                     lw=2, label=ARCH_LABEL[arch] + " mean")
        axes[0].plot(L, [r["0x121"]["r_max_ms"] for r in pts], ls, marker=mk, ms=4, color=ARCH_COLOR[arch],
                     lw=1, alpha=0.6, label=ARCH_LABEL[arch] + " max")
        axes[1].plot(L, [r["0x111"]["r_max_ms"] for r in pts], ls, marker=mk, ms=4, color=ARCH_COLOR[arch],
                     lw=2, label=ARCH_LABEL[arch] + " 0x111 max")
        axes[1].plot(L, [r["0x122"]["r_max_ms"] for r in pts], ls, marker=mk, ms=4, color=ARCH_COLOR[arch],
                     lw=1, alpha=0.6, label=ARCH_LABEL[arch] + " 0x122 max")
    axes[0].set_title("0x121 MAIN->ABS response time", loc="left", fontsize=9)
    axes[1].set_title("0x111 / 0x122 worst response time", loc="left", fontsize=9)
    for ax in axes:
        ax.set_xlabel("Measured bus load (%)")
        ax.set_ylabel("TXRQ -> end of frame (ms)")
        ax.legend(fontsize=6.3, loc="upper left")
    fig.tight_layout()
    note(fig, SIM_NOTE + "; background traffic: 10 IDs above and 10 IDs below the application IDs; one 5 s window per level.")
    save(fig, "F07_busload")


# ---------------------------------------------------------------- E4
def fig_faults():
    D = {a: load(f"e4_{a}.json") for a in ("autosar", "baremetal")}
    if not all(D.values()):
        return
    fig, axes = plt.subplots(1, 2, figsize=(7.0, 2.7))
    for arch in ("autosar", "baremetal"):
        ls = "-" if arch == "autosar" else "--"
        tr = D[arch]["F1"].get("trace_fine") or D[arch]["F1"]["trace"]
        full = D[arch]["F1"]
        axes[0].plot([t * 1000 for t, *_ in tr], [x[1] for x in tr], ls, color=ARCH_COLOR[arch], lw=2,
                     label=ARCH_LABEL[arch], drawstyle="steps-post")
        tr2 = D[arch]["F2"]["trace"]["MAIN"]
        axes[1].plot([(t - 4.0) * 1000 for t, *_ in tr2], [x[1] if not x[3] else 256 for x in tr2], ls,
                     color=ARCH_COLOR[arch], lw=2, label=ARCH_LABEL[arch] + " (MAIN TEC)")
    axes[0].axhline(128, color=TXT2, ls=":", lw=0.8)
    axes[0].text(25.9, 118, "Error Passive (128)", ha="right", fontsize=6.5, color=TXT2)
    axes[0].set_xlim(20, 26)
    axes[0].set_title("F1 ACK loss: MAIN alone on the bus", loc="left", fontsize=9)
    axes[0].set_xlabel("Time (ms)")
    axes[0].set_ylabel("Transmit error counter (TEC)")
    axes[1].axhline(256, color=TXT2, ls=":", lw=0.8)
    axes[1].text(380, 240, "Bus-Off (>255)", ha="right", fontsize=6.5, color=TXT2)
    axes[1].axvspan(0, 200, color=GRID, alpha=0.7)
    axes[1].text(100, 20, "bus shorted", ha="center", fontsize=6.5, color=TXT2)
    axes[1].set_title("F2 bus short 200 ms: Bus-Off and recovery", loc="left", fontsize=9)
    axes[1].set_xlabel("Time from fault (ms)")
    axes[0].legend(fontsize=6.5, loc="center right")
    axes[1].legend(fontsize=6.5, loc="center right")
    fig.tight_layout()
    note(fig, SIM_NOTE + "; bxCAN fault confinement per ISO 11898-1. F1 time axis = time since boot.")
    save(fig, "F08_can_faults")

    fig, ax = plt.subplots(figsize=(6.6, 2.7))
    cases = [("F4_MAIN", "abs_pwm_cut_ms", "MAIN lost -> ABS PWM 0"),
             ("F4_AIRBAG", "abs_pwm_cut_ms", "AIRBAG lost -> ABS PWM 0"),
             ("F4_ABS", "main_brake_frame_ms", "ABS lost -> MAIN sends BRAKE=1")]
    for ci, (k, field, lab) in enumerate(cases):
        for ai, arch in enumerate(("autosar", "baremetal")):
            vals = [r[field] for r in D[arch][k] if r.get(field) is not None]
            x = ci + (ai - 0.5) * 0.36
            bp = ax.boxplot(vals, positions=[x], widths=0.28, patch_artist=True, showfliers=True,
                            medianprops={"color": "white", "lw": 1.5}, whiskerprops={"color": TXT2},
                            capprops={"color": TXT2}, flierprops={"markersize": 3})
            for b in bp["boxes"]:
                b.set(facecolor=ARCH_COLOR[arch], edgecolor=ARCH_COLOR[arch], hatch=ARCH_HATCH[arch])
            ax.text(x, max(vals) + 8, f"{np.median(vals):.0f}", ha="center", fontsize=6.5, color=TXT)
    ax.set_xticks(range(3))
    ax.set_xticklabels([c[2] for c in cases], fontsize=7.5)
    ax.set_ylabel("Reaction time after node loss (ms)")
    ax.set_ylim(260, 560)
    ax.set_title("F4 node loss: timeout detection and safe reaction", loc="left")
    from matplotlib.patches import Patch
    ax.legend(handles=[Patch(facecolor=C_AR, label="AUTOSAR-lite"),
                       Patch(facecolor=C_BM, hatch="///", edgecolor="white", label="Bare-metal")],
              fontsize=7, loc="upper left")
    note(fig, SIM_NOTE + "; 15 trials per case, random phase. Labels = median.")
    save(fig, "F09_node_loss")


# ---------------------------------------------------------------- H2
def fig_h2():
    D = load("h2_change.json")
    if not D:
        return
    fig, axes = plt.subplots(1, 2, figsize=(7.0, 2.7))
    sc = [("S1", "S1: change CAN ID"), ("S2", "S2: add message 0x123")]
    for pi, (metric, ylab) in enumerate((("files", "Files touched"), ("lines", "Lines added + removed"))):
        ax = axes[pi]
        for si, (s, lab) in enumerate(sc):
            for ai, arch in enumerate(("autosar", "baremetal")):
                d = D[arch][s]["diff"]
                v = d["total_files"] if metric == "files" else d["total_lines"]
                x = si + (ai - 0.5) * 0.38
                ax.bar(x, v, 0.34, color=ARCH_COLOR[arch], hatch=ARCH_HATCH[arch], edgecolor="white",
                       linewidth=0.8, label=ARCH_LABEL[arch] if si == 0 else None)
                ax.text(x, v + (0.3 if metric == "files" else 2), str(v), ha="center", fontsize=7, color=TXT)
        ax.set_xticks(range(2))
        ax.set_xticklabels([l for _, l in sc], fontsize=7.5)
        ax.set_ylabel(ylab)
        ax.grid(axis="x", visible=False)
    axes[0].legend(fontsize=7, loc="upper left")
    axes[0].set_title("Change impact (measured with diff)", loc="left", fontsize=9)
    fig.tight_layout()
    note(fig, "Verified result - patches applied to copies of both code bases, compiled with -Werror, "
              "S2 checked in SIL (0x123 received).")
    save(fig, "F10_change_impact")


def size_report():
    import subprocess
    out = {}
    paths = {
        ("autosar", "MAIN"): "autosar/{o}/MAIN/main_node_autosar_lite_f103.elf",
        ("autosar", "ABS"): "autosar/{o}/ABS/abs_autosar_reg_f103.elf",
        ("autosar", "AIRBAG"): "autosar/{o}/AIRBAG/airbag_mpu6050_beep_r2.elf",
        ("baremetal", "MAIN"): "baremetal/{o}/main_bm/main_baremetal_f103.elf",
        ("baremetal", "ABS"): "baremetal/{o}/abs_bm/abs_baremetal_f103.elf",
        ("baremetal", "AIRBAG"): "baremetal/{o}/airbag_bm/airbag_baremetal_f103.elf",
    }
    for o in ("O0", "Os"):
        for (a, e), p in paths.items():
            txt = subprocess.run(["arm-none-eabi-size", "-A", str(FIRMWARE / p.format(o=o))],
                                 capture_output=True, text=True, check=True).stdout
            s = {}
            for line in txt.splitlines():
                parts = line.split()
                if len(parts) >= 2 and parts[0].startswith("."):
                    s[parts[0]] = int(parts[1])
            fl = s.get(".isr_vector", 0) + s.get(".text", 0) + s.get(".ARM.exidx", 0) + s.get(".data", 0)
            out[f"{a}/{o}/{e}"] = {"flash": fl, "ram": s.get(".data", 0) + s.get(".bss", 0),
                                   "text": s.get(".text", 0), "data": s.get(".data", 0), "bss": s.get(".bss", 0)}
    (R / "size_report.json").write_text(json.dumps(out, indent=1))


if __name__ == "__main__":
    which = sys.argv[1:] or ["all"]
    size_report()
    fig_flash_layers()
    fig_memory_totals()
    fig_paths("O0")
    fig_attribution("O0")
    fig_e2e()
    fig_busload()
    fig_faults()
    fig_h2()
