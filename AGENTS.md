# BoardSI development and CI

Apply this policy to every command without waiting for another reminder.

- Use Windows x64 for routine development. Keep shared Rust and Qt sources portable. Preserve existing Windows ARM64 and Linux checks. Do not allocate macOS runners for ordinary PRs, main pushes, documentation, or routine numerical changes.
- Before closing a major stage (including H_008) or releasing, qualify the affected product paths on Windows x64, Windows ARM64 and macOS ARM64. For a new platform dependency, Apple build change, native GUI, process, filesystem or packaging risk, qualify the affected workflow early. Reuse verified results for unchanged inputs. Do not rerun the whole suite for an isolated failure.
- The agent handling qualification must select the relevant Actions workflow and dispatch it with run_macos=true on the candidate ref. Confirm the run SHA matches the intended code. Record the SHA, run URL and actual result. With no input, dispatch runs the ordinary non-Mac set. A skipped check is never Mac evidence. If capacity is unavailable, report pending verification and keep the acceptance gate open.
- For H_008 use Numerical core, Native Worker and Qt runtime as applicable to the end-to-end test. Add other suites only for affected paths. Verify actual test coverage before declaring acceptance. Avoid duplicate PR and main qualification when the tested product, dependencies and test inputs match.
- Keep Mac allocation opt-in at job or matrix level in new workflows. Preserve branch protection and required checks. Use English for PR and commit titles.
