# F_057 Worker Connectivity Preflight

`preflight-connectivity <source> <expected SHA-256> <port ID> <profile ID> <profile revision>`

The command uses one [F050 capture](f050-worker-snapshot-capture.md), one F052 handoff and one [F056 inspection](f056-electrical-connectivity.md). Match the BSI_NATIVE_FILE_V1 snapshot digest to the current selection before displaying historical results. All F050 fields except action are preserved.

- connectivity_status PASS means explicit graph paths exist. INDETERMINATE means insufficient evidence. BLOCKED means invalid input during inspection. All three are completed inspections. Neither physical opens nor isolation are established. Solver readiness and physical SI remain NOT_RUN.
- issues preserves Core order (up to five). MISSING_SIGNAL carries role SINGLE, POSITIVE or NEGATIVE. MISSING_REFERENCE and DIFFERENT_REFERENCE carry the physical port number in port. INVALID_INPUT carries only code.
- Admission errors retain F050 codes. Handoff rejection (BSI_F057_HANDOFF) and JSON size at or above 59,000 bytes (BSI_F057_OUTPUT_LIMIT) fail before publication. No partial receipt.

## Verification

Run `cargo test -p boardsi-native-file --test f056_electrical_connectivity` and `cargo test -p boardsi-native-file --bin boardsi-native-file`. The [process assertions](../../apps/boardsi-native-file/tests/f057/mod.rs) extend the persisted F056 fixtures. WC01–09 cover SE, P/N, reference paths, via and area evidence and five ordered issues. WC10–12 reject invalid or stale requests. WC13–15 compare repeated responses, F050 identity and source bytes. WC16 uses the existing F054 regression suite. WC17 covers bounded output and empty stdout on rejection. WC18 checks NOT_RUN.

[PR review and Main evidence](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+F_057). No change to F054, Qt, schema or solver.
