# R2D141 Git distribution validation

Validation date: 2026-11-13. All 204 MCU build inputs match the original R2D141 source manifest. `python tools/hardware_manifest.py --revision r2d141` also verifies the selected Git distribution's tool and document hashes.

The original package's `RELEASE_MANIFEST.json` remains unchanged as provenance: its ARM and board statuses describe the package before this Git import. Fresh compiler and host results belong to `evidence/r2d141/` and do not imply hardware acceptance.

## Fresh Windows ARM builds

Both `logic` and `run` compiled and linked all three ECU images successfully with Arm GNU Toolchain 15.3.Rel1 / GCC 15.3.1. The Python backend uses the actual checked-in Makefile source lists, flags, assembly and linker recipes. It was selected because the installed executable named `make` is an incompatible Proteus tool.

| Profile | ECU | Flash image bytes | Static RAM bytes | BIN/ELF and vector checks |
| --- | --- | ---: | ---: | --- |
| logic | Main | 18,828 | 2,584 | PASS |
| logic | ABS | 21,151 | 2,520 | PASS |
| logic | Airbag | 14,987 | 2,344 | PASS |
| run | Main | 18,828 | 2,584 | PASS |
| run | ABS | 21,375 | 2,528 | PASS |
| run | Airbag | 14,987 | 2,344 | PASS |

Each image passed the official 64 KiB Flash / 20 KiB RAM checks with a minimum 2 KiB stack reserve. Static RAM and compiler per-function stack frames are not runtime stack high-water measurements. These results use a different compiler from the historical R2D140 package and should not be used as a controlled revision-size comparison.

Results, image hashes, tool versions and full compile/link logs are under [`evidence/r2d141/windows_arm/`](../evidence/r2d141/windows_arm/). Machine-specific repository prefixes in logs are normalized to `$REPO_ROOT`. Binaries, object files and isolated build-source copies remain local and are ignored by Git.

## Native regression and continuous validation

The Windows host run compiled its first native suite, but the operating system blocked execution with `WinError 4551` (Application Control), including outside the Codex sandbox. This is recorded as an environment block in [`windows_validation.json`](../evidence/r2d141/windows_validation.json), not a successful host run.

The repository's [Hardware source validation workflow](../.github/workflows/hardware-validation.yml) runs the exact-byte checks, all native suites with UBSan, tool/flash-guard models and all three ARM builds for both profiles on Ubuntu. It uploads JSON and text reports as an Actions artifact.

The [first published CI run](https://github.com/Binum95h1/stm32-can-autosar-lite/actions/runs/43367090600) **passed** on source commit `6df7cfcfb316357d3c10971025f85b20e88364a7`. It completed **51 native suites / 422 process runs with UBSan**, plus the I2C receive model (718), buzzer model (102), quiet GPIO/startup models (28) and EcuM link guards (2), UART auditor (31), portable-build/release/flash models (24 combined groups), drive auditor (16), capture model (7) and UART exporter (5). Both ARM profiles passed **3/3 images**, using the GNU Make backend on Linux.

[`ci_summary.json`](../evidence/r2d141/ci_summary.json) records the run, source commit and per-suite counts; [`ci_validation.log`](../evidence/r2d141/ci_validation.log) retains the validation section of the Actions job log. Complete compiler/regression reports are also available as the workflow's `r2d141-validation-reports` artifact, subject to the configured 30-day retention. The Windows Python backend and Linux GNU Make backend were each exercised successfully; the results are compiler-specific and are not claims of byte-identical images across toolchains.

## Scope

No board was flashed or reset during this import. No serial port was opened. R2D141 hardware acceptance, raw UART transport integrity, physical fault injection, CAN electrical behavior, execution-time/jitter bounds and runtime stack high water remain pending. The 70 system cases are a plan with explicitly scoped historical results, rather than 70 physical passes.
