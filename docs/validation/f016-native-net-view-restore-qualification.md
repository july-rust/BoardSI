# F_016 — Native .bsi Net Fit View Restore

## Scope

Use **Restore Pre-Fit View** next to **Fit Selected Net** to return to the
zoom and PCB position from before the first successful Fit of the current
highlight. Repeated Fits do not replace that checkpoint. Restore consumes it;
it does not clear the highlight or change the current layer filter. Qt may
round or clamp the restored center to the current viewport and scene bounds.

Only one transient viewport checkpoint is kept. A failed Fit does not create
a checkpoint. Clearing or replacing the highlight, closing/reopening the
document or invalidating the accepted inspection session discards the
checkpoint. It is not saved in the .bsi file or shared between documents.

No reader, writer, schema, worker protocol, geometry, layer visibility,
net-membership algorithm or physical SI behavior changes. No release requested.

## Acceptance

The existing actual Main Qt Native self-test uses the two duplicate-name Nets
on different layers and checks a failed Fit with hidden members, exact restored
zoom and center within two viewport pixels at unchanged viewport dimensions,
repeated Fit, one-shot restore, Net switch, Clear and close/reopen. Reopening
must not restore stale state; the source-free .bsi SHA-256 must remain
unchanged. The receipt verifier requires all five F_016 results on the exact
test SHA. F_011–F_015 regression gates remain unchanged. The change is qualified
only once the linked GitHub pull request and main Push runs pass.

## Final acceptance — 2026-12-03 KST

**Implementation and code-main qualification: PASS (scoped to F_016).**

| Gate | Verified result |
|---|---|
| Final PR HEAD | `a4f4772dc29c0d6f18d9ba76601b18b10798cb84` |
| PR CI | 14/14 workflows PASS |
| Exact-head independent Codex | Completed; no findings; no unresolved review threads |
| Code-main squash | `a9276158f52f902e6fe1da3750891f7ed7526deb`, 2026-12-03 11:53:28 KST |
| Code-main push CI | 12/12 workflows PASS; 44/44 jobs per final PR receipt |
| Actual Qt and independent receipt verification | PASS on Windows x64, Windows ARM64, macOS ARM64 and provisional Linux x64, both PR and code-main |
| Native file integrity and regression | All five F_016 receipt fields PASS; prior F_011–F_015 gates retained |

The five receipt fields are `failed_fit_no_checkpoint`,
`first_fit_restores_zoom_and_center_once`,
`net_switch_discards_checkpoint`, `clear_discards_checkpoint`, and
`close_reopen_discards_checkpoint_and_preserves_sha`.
The two-pixel center tolerance applies at unchanged viewport dimensions.

The initial test scenario left Net B outside the fitted viewport; the test
now invokes the existing Fit to View action before checking a different
Net paints. Intermittent macOS F_015 timer gaps of 242 and 292 ms exceeded
the existing 100 ms gate. Bounded phase diagnostics were added without
relaxing that gate. A subsequent run measured 36 ms (P95 203 ms, maximum
206 ms for 10k objects); the underlying intermittent delay mechanism is
not proven eliminated. The separate macOS job-wide 20-minute timeout
during E_029 was addressed by setting the aggregate job budget to 30
minutes, matching Windows ARM64; individual test limits and criteria were
unchanged. The final PR and code-main suites passed. A canceled code-main
macOS compatibility job was rerun successfully on the same SHA.

Evidence: [PR #690 final acceptance](https://github.com/july-rust/BoardSI/pull/690#issuecomment-7367038622) ·
[Codex exact-head receipt](https://github.com/july-rust/BoardSI/pull/690#issuecomment-7364894501) ·
[PR Qt](https://github.com/july-rust/BoardSI/actions/runs/47015398628) ·
[code-main Qt](https://github.com/july-rust/BoardSI/actions/runs/47023330437) ·
[compatibility rerun](https://github.com/july-rust/BoardSI/actions/runs/47023330410/job/143983824205).

This is a viewport-only acceptance, not a physical SI or actual GPU
qualification, and not a release. Final documentation reconciliation is
recorded separately by its protected documentation PR and push checks.
