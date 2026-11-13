# Historical R2D140 baseline

These compact records were selected from the supplied R2D141 REPORT1 package. They describe **R2D140**, not the R2D141 source under `hardware/`. Original record bytes are preserved; `docs/hardware_import.json` records their provenance and SHA-256 values.

- `FREEZE_MANIFEST.json` identifies the historical run-profile build and its image hashes.
- `accepted_run/result.json` contains the original ARM build/vector/memory checks.
- `host/freeze_artifact_audit.json` and `host/freeze_source_audit.json` contain the supplied artifact/source audits.
- `reports/flash_*/result.json` are the four small flash/readback summaries extracted from `OPT2_EVIDENCE_20261105_152425.zip`. Their reported image/readback hashes agree with the accepted build.

The ZIP, firmware binaries, ELF/MAP files and raw capture archives are deliberately omitted. Paths inside these historical records identify artifacts in the original package; they are not claims that those artifacts are bundled here. The original archive hash is recorded in the provenance file.

Flash/readback results retain `physical_testing: PENDING` and `explicit_reset_run: false`. They establish programming integrity within the supplied records. The accompanying original review reports bench observations, but those observations were not repeated during this Git import. Physical fault injection, clean UART endurance, timing and runtime stack qualification are still outside these records' scope.
