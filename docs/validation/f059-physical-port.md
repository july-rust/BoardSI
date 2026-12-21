# F_059 Physical Port Validity Preflight

Call `PhysicalPortPreflight::inspect(&handoff)` on a verified F052 selection.
The receipt binds to its snapshot digest. F043 admission already checks
contact identity, net, role, order, positive impedance, each signal/reference
plane and matching normals per differential endpoint. F059 additionally
compares exact board-frame positions in metres and P/N plane offsets.
Neither configuration status nor F053 or F056 results change.

- PASS covers only the point and plane checks below.
- BLOCKED covers an invalid selection or location, coincident same-layer
  terminals (except references on the same net), or unequal P/N offsets
  at either end. The offset test uses n dot (N - P) = 0 in exact arithmetic.
- INDETERMINATE covers a signal/reference pair on different layers or
  unrepresentable plane arithmetic, unless a blocker is present.

Pairs are visited in stored port order, signal then reference (false then
true in the contact key), comparing each incoming point to earlier ones.
At most 28 contact pairs, four cross-layer diagnostics and two endpoint
diagnostics are possible. Invalid input replaces other diagnostics.
Different layer IDs alone never prove a collision. No copper extent,
clearance, vertical geometry, path continuity, field suitability, solver
readiness or SI certification is implied. Solver and physical SI stay NOT_RUN.

## Reproduction

Run `cargo test -p boardsi-native-file --test f056_electrical_connectivity f059`
and `cargo test -p boardsi-model port_configuration`. The persisted cases
cover SE, shared differential references, signal/reference and P/N collisions,
identical XY across layers, parallel displaced planes, blocker precedence,
digest binding, repeat capture and unchanged bytes.
[Review and CI evidence](https://github.com/july-rust/BoardSI/pulls?q=is%3Apr+in%3Atitle+F_059).
