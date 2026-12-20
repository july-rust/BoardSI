# F_055 — Qt Solver Input Preflight Integration

Baseline `856718cc81967a0bb5b975b1dbebd2223478bc9d`. See the [F_055 PR](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+F_055) for final revision review and Main push qualification.

## Inspector

Select a Port Configuration and click **Use Port for Snapshot**. Select the saved Frequency Sweep and click **Check Solver Input**. The [F_051](f051-qt-snapshot-capture.md) asynchronous path calls the [F_054 Worker](f054-worker-preflight.md) once. A separate Capture click is unnecessary. The Inspector clears its page during suspension. Reselect the sweep to repeat.

- CHECKS_PASSED means the scoped input checks passed. Solver readiness and physical SI remain NOT_RUN. The report lists eight unevaluated physical checks.
- BLOCKED is a completed inspection. Review global issues, total and blocked counts, and dimension and material errors by zero-based stackup position. At most 128 blocked layers appear. Omitted counts include all remaining blocked layers.
- A failed or cancelled request publishes no report. Changing selection, replacing the document or invalidating the source watch clears the previous result. The displayed digest identifies the captured snapshot only.

## Qualification

The [Qt runtime selftest](../../apps/boardsi-qt-prototype/f011_selftest.h) compares five actual Worker runs to direct CLI results, using wide decimal IDs, linear and logarithmic sweeps, DC variants, missing properties, an invalid material band and 130 blocked layers. It checks malformed receipts, cancellation, category ABA, source invalidation, document replacement, source preservation and the 200 ms GUI event gap. Fixture creation is qualification-only. No Solver execution, persistence or schema changes.
