"""Repository paths shared by the SIL experiments."""
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPOSITORY = HERE.parents[1]
AUTOSAR_SOURCE = REPOSITORY / "hardware" / "r2d142" / "cdp_code"
BAREMETAL_SOURCE = REPOSITORY / "hardware" / "baremetal-r2-bm1"
OUTPUT = HERE / "build"
FIRMWARE = OUTPUT / "firmware"
RESULTS = OUTPUT / "results"
FIGURES = OUTPUT / "figs"
H2 = OUTPUT / "h2"
