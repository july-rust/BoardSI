# F_060 Worker Physical Port Preflight Integration

Run `boardsi-native-file preflight-physical-port PATH SHA256 PORT_CONFIGURATION_ID PROFILE_ID REVISION`.

One F050 capture supplies both the receipt and the F052 handoff inspected by
[F059](f059-physical-port.md). The BSI_NATIVE_FILE_V1 receipt retains all capture
fields except action. The new action is `preflight-physical-port`.
`physical_port_status` is PASS, BLOCKED or INDETERMINATE. All three are successful
requests. Only PASS has an empty `issues` array. A blocking finding takes precedence
over incomplete evidence. Preserve Core order without truncating diagnostics.

| code | Payload |
| --- | --- |
| COINCIDENT_CONTACTS | first and second each contain port number and role SIGNAL or REFERENCE |
| CROSS_LAYER | port number |
| OFFSET_PLANES | endpoint NEAR or FAR |
| UNRESOLVED_PLANE | endpoint NEAR or FAR |
| INVALID_INPUT | No additional fields |

Capture errors, BSI_F060_HANDOFF and BSI_F060_OUTPUT_LIMIT fail without a success
receipt. The compact receipt must be smaller than 59,000 bytes before framing.
No Qt or storage changes. PASS covers point geometry and differential terminal
planes only. Connectivity is separate. solver_readiness and physical_si stay NOT_RUN.

## Regression checks

Run `cargo test -p boardsi-native-file`. The F059 persisted fixtures compare
repeated process output with the complete capture and ordered Core findings,
including shared references, collisions, cross-layer evidence, offset planes
and mixed severity. Check unchanged source bytes. The shared F057 harness rejects
invalid selections, changed files and corrupt data. Unit tests cover the size
boundary and fallback diagnostics.
