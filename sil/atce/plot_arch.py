import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch
from plot_all import CAT, TXT, TXT2, save

def box(ax, x, y, w, h, text, fc, sub=None):
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.02,rounding_size=0.06",
                                fc=fc, ec="white", lw=1.5))
    ax.text(x + w / 2, y + h / 2 + (0.11 if sub else 0), text, ha="center", va="center", fontsize=7.5,
            color="white" if fc not in ("#f2a600", "#ee7fac", "#00b894") else TXT, weight="bold")
    if sub:
        ax.text(x + w / 2, y + h / 2 - 0.15, sub, ha="center", va="center", fontsize=6,
                color="white" if fc not in ("#f2a600", "#ee7fac", "#00b894") else TXT)

def arrow(ax, x, y0, y1):
    ax.annotate("", xy=(x, y1), xytext=(x, y0), arrowprops=dict(arrowstyle="-|>", color=TXT2, lw=1))

fig, ax = plt.subplots(figsize=(7.2, 4.2))
ax.set_xlim(0, 10); ax.set_ylim(0, 7.6); ax.axis("off")
ax.text(2.4, 7.35, "AUTOSAR-lite (R2D142)", ha="center", fontsize=9.5, weight="bold", color=TXT)
ax.text(7.6, 7.35, "Bare-metal baseline (R2D142-BM1)", ha="center", fontsize=9.5, weight="bold", color=TXT)
AR = [("Application SWC", "MainNodeS / AbsNodeS / AirbagS", CAT[0]),
      ("RTE-lite", "Rte_Call_* / Rte_Read_*", CAT[2]),
      ("COM-lite (ComIf)", "pack / unpack, CRC8, range check", CAT[3]),
      ("PduR-lite", "PDU-ID -> CAN-ID route table", CAT[4]),
      ("CanIf-lite", "HTH mapping, checks", CAT[6]),
      ("CAN driver (MCAL)", "Can_Write / Can_RxPollIsr, SchM", CAT[1]),
      ("bxCAN registers", "3 TX mailboxes, FIFO1, ESR", "#666666")]
y = 6.45
for t, s, c in AR:
    box(ax, 0.6, y, 3.6, 0.7, t, c, s)
    if t != AR[-1][0]:
        arrow(ax, 2.4, y, y - 0.3)
    y -= 0.92
BM = [("Application (main.c)", "logic + pack/unpack + CRC8 + range check", CAT[0]),
      ("CAN driver bm_can.c", "can_send / CAN1_RX1_IRQHandler -> can_on_rx", CAT[1]),
      ("bxCAN registers", "3 TX mailboxes, FIFO1, ESR", "#666666")]
ys = [6.45, 1.85, 0.93]
for (t, s, c), yy in zip(BM, ys):
    box(ax, 5.8, yy, 3.6, 0.7, t, c, s)
arrow(ax, 7.6, 6.45, 2.47 + 0.0)
arrow(ax, 7.6, 1.85, 1.55)
ax.text(7.75, 4.4, "direct call\n(no intermediate layer)", fontsize=7, color=TXT2, va="center")
ax.text(5.0, 0.25, "Same: MCU, clock, bit timing, CAN IDs, payload, CRC8, periods, application rules, "
        "startup, linker script, compiler flags", ha="center", fontsize=6.8, color=TXT2)
save(fig, "F00_architecture_paths")
