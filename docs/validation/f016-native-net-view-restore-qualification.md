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
