# F038 Native Stackup Z Reflow qualification

**Status: implemented scope qualified; original command partially verified.** Base Main: 394bdb81419ab9037a2d1dc939adb4e3e6875280. F_037 is complete in its defined scope; its thickness editor intentionally did not reflow downstream Z. F038 adds a separate, explicitly selected dielectric-thickness reflow operation. This report is a candidate implementation contract until the Worker, independent SQLite, real Main Qt, four-target CI, independent review, protected merge and exact-Main checks have all passed.

## Scope and exact calculation contract

- The selected object must be an existing Dielectric Layer with a known upper-face z_m and Missing/Assumed thickness_m. Confirmed thickness is immutable.
- The complete Layers page is required. The Worker independently loads and validates the full Native model; the UI page is not treated as the data authority.
- Every upstream pair through the selected layer must already be exactly contiguous: upper.z + upper.thickness == lower.z.
- The selected upper-face Z is retained. The new thickness is parsed from ASCII decimal millimetres (maximum 30 characters, no sign, exponent or locale separator) into checked i128 Rational metres.
- Every downstream layer must have a known positive thickness. A missing downstream thickness blocks the entire operation.
- Each downstream upper-face Z is computed in order using checked Rational addition. Missing/Assumed Z becomes Assumed with F038 derivation provenance. Confirmed Z is preserved only when it exactly equals the computed value; a mismatch rejects the entire operation. No Confirmed value is silently overwritten or downgraded.
- The final model is revalidated before publication. Any arithmetic overflow, source inconsistency, invalid reference or validation error fails closed.

The implementation exposes a read-only Worker preview (preview-layer-thickness-reflow) and a new-file publication operation (save-layer-thickness-reflow). The existing F037 operation and its Missing-downstream-Z restriction remain unchanged.

## Synthetic numerical oracle

The public synthetic five-layer fixture starts as a valid, contiguous stackup:

| Layer | Initial upper-face Z | Initial thickness |
|---|---:|---:|
| L1 Copper | 0.000 mm | 0.035 mm |
| D1 Core | 0.035 mm | 0.100 mm |
| L2 Copper | 0.135 mm | 0.035 mm |
| D2 Prepreg | 0.170 mm | 0.200 mm |
| L3 Copper | 0.370 mm | 0.035 mm |

Changing D1 from 0.100 mm to 0.125 mm must produce:

| Layer | Expected upper-face Z | Result |
|---|---:|---|
| L1 Copper | 0.000 mm | unchanged |
| D1 Core | 0.035 mm | thickness becomes Assumed 0.125 mm |
| L2 Copper | 0.160 mm | derived Assumed |
| D2 Prepreg | 0.195 mm | derived Assumed |
| L3 Copper | 0.395 mm | derived Assumed |
| Total Stackup thickness | 0.430 mm | exact sum |

Exact Rational values in metres: D1 thickness 1/8000; L2 Z 1/6250; D2 Z 39/200000; L3 Z 79/200000; total thickness 43/100000.

This fixture is synthetic qualification data, not CAD importer evidence, a manufactured board measurement or physical SI validation.

## Safety and publication

- Source SHA-256 is checked before and after Native load and again immediately before publication.
- Existing F037 guarded new-only Save As writer and drill-evidence preservation are reused.
- Source/target alias, existing target, symlink/hardlink alias, target race, unknown extensions and source mutation remain fail-closed.
- SQLite v1 and BSIG v1 are unchanged. No schema migration, geometry edit, copper edit, layer insertion/deletion or general-purpose Stackup editor is introduced.
- The original source remains byte-identical on success and on rejection. The output is reopened through the Native Reader and independently compared.

## Qualification gates

| Gate | Required evidence | Current status |
|---|---|---|
| Exact parser and checked Rational reflow | Decimal boundary tests, upstream continuity, downstream exact Z and total | Implemented; execution pending |
| Independent SQLite oracle | Stored Z and Thickness statuses, little-endian numerators/denominators, property provenance and SQLite-derived total thickness compared independently | Implemented; execution pending |
| Negative/fail-closed cases | Missing selected Z, Missing downstream thickness, Confirmed conflict, Confirmed selected thickness, checked Rational overflow, invalid input, stale SHA, alias and existing target | Implemented; execution pending |
| Publication race | Existing F003 staged source-mutation and target-race pause on four targets | Implemented; execution pending |
| Actual Main Qt | Complete Layers page, dialog Cancel, in-flight preview input mutation rejection, exact Worker preview, Save As, reopen and exact downstream values | Implemented; execution pending |
| Four-target Worker/SQLite | Linux x64, Windows x64, Windows ARM64, macOS ARM64 via F004 compatibility workflow | Workflow extended; execution pending |
| Four-target Main Qt | Existing F011 actual Main Qt qualification path extended with F038 | Test path extended; execution pending |
| Exact-head CI and independent Codex | All required PR workflows, zero unresolved review threads | PENDING |
| Protected merge and exact-Main checks | SHA-guarded protected squash and all required Main Push checks | PENDING |

## Explicit exclusions

No automatic change to Confirmed downstream Z. A Confirmed Z conflict blocks the edit and requires an explicit source-data decision outside this operation. No physical Stackup validation, dielectric material edit, solver readiness, RLGC/S-parameter calculation, electrical connectivity, actual GPU/display qualification or formal U/T product acceptance is claimed. F013 #46 / EB-02 remains outside this scope.

## Final acceptance receipt

To be completed on the same implementation PR after exact-head CI, independent review, protected merge, exact-Main checks and actual post-merge Worker/Qt evidence. Do not mark F038 100% COMPLETE until every required gate above is verified.

## Exact-Main evidence reconciliation (2026-12-10 KST)

[Final acceptance receipt](https://github.com/july-rust/BoardSI/pull/715#issuecomment-7569276735): reviewed HEAD 55bb3bc72e7d00e23fa8653965458494c3a0ee86; protected Main deb8bda59f9b38881abc6da52a3cffec30ba0212, 12/12 workflows and 48/48 checks; Worker/SQLite 16/16 and actual Qt 4/4. The original command's separate 4/6/8-layer cases, repeated edit, other enumerated negatives and requested preview columns remain not independently evidenced. Do not label original F038 command 100% complete. Historical failures preserved.
