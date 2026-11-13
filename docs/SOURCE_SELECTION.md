# Source selection

## R2D141 hardware package import

The current hardware-oriented source comes from the supplied `AT_TB6612_R2D141_REPORT1` package. Its three ECU projects live together under `hardware/r2d141/cdp_code/`, preserving the original relative paths and all 204 MCU build inputs byte-for-byte. The original `source_manifest.json` and `RELEASE_MANIFEST.json` retain their original bytes and revision status. `hardware/r2d141/delivery_manifest.json` is a new manifest for the selected Git distribution, rather than the original archive's inventory.

Included material consists of MCU source/headers, startup assembly, linker scripts, Makefiles, embedded host fixtures, the complete host regression suite, release/capture/audit/export tools, CMD wrappers, hardware/protocol contracts and the 70-case system test plan. The plan contains historical and pending statuses; its number of cases is not a hardware pass count.

Portable tooling resolves local compiler paths, supports firmware builds without GNU Make, stores journals in ignored reports and requires an explicitly selected probe serial for flashing. These are tooling changes, not MCU firmware changes. Exact-byte Git attributes preserve the source and delivery guards across Windows and Linux checkouts. Run `python tools/hardware_manifest.py` to verify both inventories. After reviewing intentional tool/doc changes, `--write` refreshes only the distribution inventory; changed MCU inputs are rejected and require a separately reviewed firmware revision.

Excluded material includes compiled firmware and PC executables, archives, third-party reference PDFs, old full evidence trees, the known-corrupt raw UART capture, personal machine paths and the long chronological handoff journal. Compact historical R2D140 build/readback JSONs are retained in `evidence/r2d140_baseline/` with their revision and limitations. Current repository validation lives separately in `evidence/r2d141/`.

The original hardware package directory is unchanged. See `hardware_import.json` for provenance and `HARDWARE_VALIDATION.md` for the checks performed on this Git distribution.

## Earlier six-firmware comparison snapshot

The remainder of this document describes the older `benchmark/` import and its original validation evidence. Those sources and results have not been substituted with R2D141 files.

The project title is an English translation of the title in the supplied research document. That document was used only for the title. Implementation descriptions and validation results come from the current code and newly executed software checks.

## Included

- All `.c`, `.h`, startup `.s`, linker `.ld` and Makefile files from the six current `benchmark/{main,abs,airbag}_{baremetal,autosar}` firmware projects.
- The self-contained `tools/all3_ecu_host_test` native test suite for the current Main F103, ABS F103 and MPU6050 Airbag firmware.
- The existing CAN bus-load estimation script and UART benchmark-log parser.
- English repository documentation, a convenience build helper, a Git ignore file and newly regenerated validation evidence.

Firmware files are copied unchanged. The package intentionally retains the original folder layout so source lists, includes and test-runner paths remain valid.

## Excluded from this initial repository snapshot

- Compiled objects, firmware ELF/BIN/MAP files, PC executables and shared libraries. These are reproducible build outputs.
- ZIP archives, backup copies, editor settings with machine-specific paths and temporary files.
- The `reference`, `mpu6050_port` and `profiling` source snapshots. These are separate historical, migration or instrumentation variants and are not needed to reproduce the selected current firmware.
- Historical result folders and previous resource tables. The evidence here is regenerated from the current source rather than mixing board/sensor revisions.
- The older `can_closedloop` native testbed, whose Airbag build still references `Lis331hhIf.c`. The selected current Airbag uses `Mpu6050If.c`; including that older tool as a working integration test would misrepresent its compatibility.
- The complete research document, personal/student metadata and proposal-only objectives.

The original project directory is not changed by preparing this repository.
