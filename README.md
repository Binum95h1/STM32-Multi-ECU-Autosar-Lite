# STM32 CAN AUTOSAR-lite — Multi-ECU System

A three-ECU STM32F103C8 project with register-level CAN drivers and a handwritten, reduced AUTOSAR Classic-inspired architecture. The hardware setup connects a driver-input/LCD Main ECU, a TB6612 motor/encoder ABS ECU, and an MPU6050/buzzer Airbag ECU over a 500 kbit/s CAN bus.

The current AUTOSAR-lite firmware is **R2D142 TB6612 PCB1**, in [`hardware/r2d142`](hardware/r2d142). It raises the ABS motor stall detection threshold from 15% to 35% PWM to address false faults during slow throttle application on the 2S battery PCB. The matching PCB-R2 baseline is [bare-metal R2D142-BM1](hardware/baremetal-r2-bm1), with firmware for all three ECUs. [R2D141](hardware/r2d141) and [`benchmark`](benchmark) are historical snapshots.

The [ATCE software-in-the-loop comparison](sil/atce) runs both sets of firmware ELFs in the same Cortex-M3, peripheral and CAN models. It includes the [comparison report](sil/atce/SIM_RESULTS.md), source, JSON results and figures.

## Hardware and application flow

[Browse the PCB-R2 design files](docs/designs/README.md) for the system block diagram, firmware flowcharts, SCH-R5 schematics, board renders and drill map.

![PCB-R2 top view](docs/designs/pcb_3d_renders/05_system_top.png)

![Three-ECU hardware connections over CAN](docs/images/multi-ecu-hardware.png)

Main combines driver inputs, peer freshness and fault status before sending motor commands. ABS applies command validation, neutral-arm and timeout interlocks, drives one GA25-370 motor through a TB6612, and reports encoder feedback. Airbag samples an MPU6050 and latches a collision indication; its educational actuator is a buzzer.

| ECU | Current project | Main interfaces |
| --- | --- | --- |
| Main | `main_autosar_f103c8_port` | Throttle PA4, brake PB0, direction PB1, LCD I2C PB6/PB7 |
| ABS | `abs_autosar_f103c8_can_r1` | TB6612 PWM PA10, direction PB0/PB1, encoder PA0/PA1 |
| Airbag | `airbag_mpu6050_beep_r2` | MPU6050 I2C PB6/PB7, buzzer PA10 |

All three use STM32F103C8, an 8 MHz HSE / 72 MHz system clock, CAN RX/TX PA11/PA12 and UART TX PA2. The run profile selects one motor and an 80% PWM cap. See [wiring](hardware/r2d141/WIRING_DIRECT.md) and the [PCB interface contract](hardware/r2d141/PCB_INTERFACE_CONTRACT.md) for the complete setup.

The software follows `SWC -> RTE -> ComIf -> PduR -> CanIf -> MCAL`, with cooperative scheduling, diagnostics and peer monitoring. This is an academic AUTOSAR-lite implementation; it does not claim full AUTOSAR Classic compliance or automotive deployment qualification.

![AUTOSAR-lite CAN communication layers in each ECU](docs/images/autosar-lite-communication.png)

The communication diagram shows the CAN path in each ECU; local I/O abstractions, scheduling and diagnostic services are omitted for clarity. Editable SVG versions: [hardware](docs/images/multi-ecu-hardware.svg) and [communication layers](docs/images/autosar-lite-communication.svg).

## CAN application protocol v2

| Standard ID | Direction | Nominal period | Purpose |
| --- | --- | --- | --- |
| `0x121` | Main -> ABS | 20 ms | Throttle, brake and direction command |
| `0x122` | ABS -> Main | 100 ms | Speed, motor state and fault feedback |
| `0x111` | Airbag -> Main | 50 ms | Collision latch and sensor health |
| `0x211` / `0x212` / `0x213` | ECU diagnostics | See contract | Diagnostic snapshots |

Application frames require DLC 8, version 2, sequence/session checks and a custom CRC8. All three ECUs must use the matching protocol revision. The previous benchmark payloads are separate. Read the [byte layout and recovery rules](hardware/r2d141/CAN_CONTRACT.md).

## Build and test the current source

Requirements: Python 3.10+, Arm GNU Toolchain (`arm-none-eabi-gcc`, `objcopy`, `nm`, `size`) for firmware builds, and native GCC for host tests. Add the compilers to `PATH`, or use `--arm-bin` and `--gcc`. The release tool supports a Python build backend so GNU Make is optional.

From the repository root:

```sh
python tools/hardware_manifest.py
cd hardware/r2d142
python tools/release.py check
python tools/release.py test --out reports/host_local
python tools/release.py build --profile logic --out reports/logic_local
python tools/release.py build --profile run --out reports/run_local
```

Choose fresh output directory names for each run. Outputs stay under ignored `reports/`. These commands compile and test locally without programming or resetting a board. Optional Windows CMD wrappers are also included. See the [R2D142 package README](hardware/r2d142/README.md) for revision details and tool documentation.

## Evidence and revision status

| Snapshot | Evidence scope |
| --- | --- |
| R2D142 PCB1 | The source package records 51 host suites and 438 runs with UBSan, plus successful ARM builds for all three ECUs in both `logic` and `run`. See the [release manifest](hardware/r2d142/RELEASE_MANIFEST.json). |
| ATCE comparison | The supplied SIL results record 14/14 E1 criteria passing per architecture at both `-O0` and `-Os`. [ATCE results](sil/atce/SIM_RESULTS.md) |
| R2D140 historical hardware baseline | Supplied build and matching flash/readback records; the original review also reports bench observations. Selected historical JSON summaries are retained in [`evidence/r2d140_baseline`](evidence/r2d140_baseline). |
| R2D141 REPORT1 | Fresh checks passed: 51 host suites / 422 process runs with UBSan in GitHub Actions, and 3/3 ARM images for both `logic` and `run` on Windows and Linux. Board acceptance remains pending. Details: [`docs/HARDWARE_VALIDATION.md`](docs/HARDWARE_VALIDATION.md). |
| Earlier six-firmware comparison | Saved ARM build and native parity results under the original `evidence/` directories; see [benchmark documentation](docs/BENCHMARK.md). |

Programming/readback verifies image integrity; it does not establish runtime acceptance. Host tests use deterministic mocks and register models. Physical fault injection, UART transport integrity, timing/jitter, runtime stack high water and complete endurance acceptance remain open. Historical R2D140 evidence must not be relabelled as R2D141 hardware results.

## PCB-R2 runtime status

On 2026-12-07, the project owner confirmed that firmware was flashed and ran on the physical PCB-R2. The report records successful board operation with the firmware revision and test cases unspecified. The comparison tables report build and SIL results.

## Repository layout

```text
hardware/r2d142/         Current three-ECU source, tools and tests
hardware/baremetal-r2-bm1/
                        Three-ECU bare-metal baseline for the PCB-R2 comparison
hardware/r2d141/         Previous hardware revision and PCB/CAN contracts
sil/atce/                ELF co-simulation source, analysis, results and figures
benchmark/              Earlier six-firmware bare-metal / AUTOSAR-lite comparison
tools/hardware_manifest.py
                        Frozen-source and Git distribution integrity check
docs/                   Source selection, validation and comparison documentation
evidence/r2d140_baseline/
                        Selected historical build/readback summaries
evidence/r2d141/         Validation of the imported source and portable tooling
```

The 204 MCU build inputs are imported byte-for-byte and checked against the supplied source manifest. Git-specific changes are limited to packaging, tooling and documentation. Generated firmware, executables, archives, machine settings and the long private handoff journal are excluded. See [source selection and provenance](docs/SOURCE_SELECTION.md).
