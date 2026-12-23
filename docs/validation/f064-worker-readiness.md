# F_064 Worker Solver Readiness Integration

Worker contract and reproduction, 2026-12-23 KST. Baseline [F063](f063-solver-readiness.md)
at 14567babc4d04e973e0024005dec2ac855b94cdd. No physical solver authorization,
Qt, storage, U/T acceptance or PH-08 gate change.

Run `boardsi-native-file assess-solver-readiness PATH SHA256 PORT_CONFIGURATION_ID PROFILE_ID REVISION`.
One verified capture and one handoff supply all three checks. The BSI_NATIVE_FILE_V1
response retains the capture fields with the requested action. Both solver_readiness
and physical_si remain NOT_RUN.

- assessment_status is BLOCKED for any blocker, otherwise INDETERMINATE for
  incomplete evidence, otherwise PREFLIGHTS_PASSED. Each returns success.
- input, connectivity and physical_ports contain the respective F054, F057 and
  F060 diagnostic fields without repeated capture metadata or actions. Input
  retains eight exclusions and the 128-layer diagnostic cap with omission counts.
  The top-level physical_not_evaluated lists six outstanding areas.
- Capture errors, BSI_F064_HANDOFF and BSI_F064_OUTPUT_LIMIT return no receipt.
  Compact JSON before framing must be smaller than 59,000 bytes.

Run `cargo test -p boardsi-native-file --locked`. The F063 seven-file test
compares repeated process output against the capture and all three standalone
commands, including mixed faults, and verifies unchanged bytes. F064 tests
cover invalid selections, stale and corrupt sources and the byte limit.
Check Native Worker jobs separately for the PR revision and main push.
