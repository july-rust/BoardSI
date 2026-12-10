# F040 Integrated Native Stackup qualification

**Implementation candidate / execution pending.** Baseline Main `1144746bd5cc2f31d11f87a318251f9c89d4e951`.

F038 and F039 are merged and qualified in their implemented scope; original exhaustive requirements remain PARTIAL until directly evidenced. F039 final receipt: https://github.com/july-rust/BoardSI/pull/716#issuecomment-7575692935. F038: https://github.com/july-rust/BoardSI/pull/715#issuecomment-7569276735.

## Candidate evidence mapping

- F040-01/02: `f040_multilayer_repeated_worker_roundtrip_with_rich_geometry` — 4/6/8 copper layers (7/11/15 Canonical layers), F036 Material followed by F038/F039 repeated new-only saves, integer micrometre independent oracle.
- F040-03/05: same test — populated trace, arc, area, padstack, pad, via, plated drill, outline, pins, net; Canonical comparison and independent raw SQLite/BSIG rows, full layer property-source fields.
- F040-04: existing F038/F039 tests; F040 decimal boundary/overflow/upstream missing/discontinuity and hardlink/symlink tests. Windows symlink privilege denial is explicitly NOT VERIFIED and printed in CI via nocapture. F008 required extension explicitly prohibits known Z/thickness and multilayer geometry: direct Gerber reflow must fail closed; new test checks preview/save rejection, original bytes and evidence unchanged. No extension/schema expansion.
- F040-06: existing F038/F039 real Qt harness extended for exact dielectric previous total, delta, property states and thickness. Actual platform execution pending; candidate 1024x768 logical window/dialog layout check (not a physical display/DPI claim).
- F040-07: candidate direct F012 Native inspection compares populated net, trace, arc, area, pad, via, drill rows and layer identity after final reopen; candidate actual indexed F013 session compares six stored Net member identities and detail rows against independent SQLite after repeated Save As.
- F040-08 through F040-12: existing required CI, exact-head independent review, protected merge, exact-main evidence and scope reconciliation pending.

No schema, physical SI, U/T promotion, reference assignment or solver change. No unexecuted test is PASS. Historical failures remain in prior ledgers and PR records.

## Candidate failure history

- `56dfb01`: 8/14 PR workflows passed, 6 failed. F004/F003 logs identified Rust 1.75 rustfmt differences before execution of F040 tests. Qt runtime succeeded. Exact-head Codex P2 found high-precision dielectric summary subtraction could reject previously valid F038 edits. Correct actual rustfmt differences, fix test-only i128 constructor, reduce display-summary operands and explicitly distinguish missing/unavailable summary; add real Worker high-precision regression. New-head CI and review pending.

- `b1cee63`: 11/14 PR workflows passed. F004 four targets passed all new Worker tests (two F040 tests and high-precision F038 regression per target); Qt runtime four targets passed. Exact-head Codex no findings; previous P2 administrative thread pending. Three remaining workflows failed with E0599 because test-only BoardModel has no Clone implementation. Use independent fixture construction, not a production Clone change. Add targeted Gerber source-only rejection, F013 indexed session, compact logical Qt layout, and explicit symlink execution evidence. New-head CI pending.
