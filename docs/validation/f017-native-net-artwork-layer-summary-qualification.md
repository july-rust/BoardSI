# F_017 — Native .bsi Net Artwork Layer Summary

**Status: candidate implementation; NOT VERIFIED until exact-head actual Qt, CI,
independent review and protected main Push evidence are recorded.**

## Contract

The Native Inspector's Net Artwork Layer Summary tab lists matched, scene-visible,
and hidden primitives from the committed F015 highlight. Accepted layer names are
unique in the existing validated Artwork envelope; the layer list is the accepted
scene identity namespace, not an unvalidated display alias. A '*' shared primitive
is counted once in a separate row (not duplicated across pad layers). Visibility
uses the existing scene/filter state, not viewport clipping or physical copper
connectivity. No schema, worker protocol, geometry, importer, release, or physical
SI changes. Counts are invalidated on Clear, supersession, document or session loss.
Unknown layer metadata fails closed. NOT_RENDERED is not a zero count.

## Qualification

Existing mixed synthetic Native fixtures supply independent front-trace and via
counts, with the back-layer filter and shared bucket verified at 128/1k/10k.
The 100k structural case remains NOT_RENDERED. Existing duplicate-name fixture
checks distinct full references, multiple primitives, all hidden, Fit/Restore,
invalid layer metadata, lifecycle and unchanged file SHA. Existing F011–F016
thresholds are unchanged. The actual Qt receipt must include all six F017 keys
and match the exact source SHA in the independent verifier.

| Gate | Status |
|---|---|
| Q01–Q08 actual four-platform Qt + verifier | NOT VERIFIED |
| Exact PR HEAD CI and Codex review | NOT VERIFIED |
| Protected merge and exact main Push | NOT VERIFIED |

macOS intermittent timer gap mechanism remains not proven eliminated; F015's
100 ms gate is retained. No physical SI or hardware GPU qualification claim.
Final evidence is to be recorded in the linked PR receipt without recursive
documentation-only commits.
