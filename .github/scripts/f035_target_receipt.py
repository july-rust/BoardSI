"""F035 actual-target dispatch evidence. No kernel completion or causal claim."""
import copy
import json
import os
import sys
from pathlib import Path
from verify_f011_receipt import verify_f034, verify_f034_negative_cases

PREFIX = ("F033 Worker timing evidence", "F032 target page timing evidence",
          "F031 mixed 10K timing evidence")

def read_receipts(path):
    text = path.read_text(encoding="utf-8-sig", errors="strict")
    receipts = []
    for prefix in PREFIX:
        records = [json.JSONDecoder().raw_decode(line.split(prefix, 1)[1].strip())[0]
                   for line in text.splitlines() if prefix in line]
        assert len(records) == 1, (path.name, prefix, len(records))
        receipts.append(records[0])
    return receipts

def verify_dispatch(gui, dispatch):
    assert set(dispatch) == {"schema", "gui_tid", "event", "dispatch_tick",
                             "callback_tick", "matched", "native_completion"}
    assert dispatch["schema"] == "boardsi-f035-qt-dispatch-v1"
    assert dispatch["event"] == "QEvent::WinEventAct"
    assert dispatch["native_completion"] == "NOT VERIFIED"
    assert dispatch["matched"] is True
    def uint(x):
        assert type(x) is str and x.isascii() and x.isdigit()
        n = int(x)
        assert 0 < n <= 2**63-1 and str(n) == x
        return n
    tid = uint(dispatch["gui_tid"])
    assert tid <= 2**32-1
    d, c = (uint(dispatch[k]) for k in ("dispatch_tick", "callback_tick"))
    marks = {m["event"]: uint(m["tick"]) for m in gui["f034"]["marks"]}
    freq = uint(gui["f034"]["frequency"])
    assert marks["send_begin"] <= d <= marks["ready_read"] <= c <= marks["first_collect"]
    return {"gui_tid": tid, "dispatch_to_ready_read_us": (marks["ready_read"]-d)*1e6/freq,
            "native_completion": "NOT VERIFIED"}

def negatives(gui, dispatch):
    for mutation in (lambda d: d.pop("dispatch_tick"),
                     lambda d: d.update(gui_tid="0"),
                     lambda d: d.update(callback_tick="1"),
                     lambda d: d.update(matched=False)):
        altered = copy.deepcopy(dispatch)
        mutation(altered)
        try:
            verify_dispatch(gui, altered)
        except (AssertionError, KeyError, TypeError, ValueError):
            continue
        raise AssertionError("invalid dispatch receipt accepted")

def main():
    directory, sha = Path(sys.argv[1]), sys.argv[2]
    context = {k: os.environ[e] for k, e in (
        ("run","GITHUB_RUN_ID"),("attempt","GITHUB_RUN_ATTEMPT"),
        ("job","GITHUB_JOB"),("runner","RUNNER_NAME"))}
    report = {"source_sha": sha, "scope": "F035 actual target; no native completion proof",
              "root_cause": "NOT VERIFIED", "arms": {}}
    failed = False
    for arm in ("control", "diagnostic"):
        try:
            worker, gui, f031 = read_receipts(directory / (arm + ".txt"))
            args = (worker, gui, f031, sha, context)
            result = verify_f034(*args)
            verify_f034_negative_cases(*args)
            result.update(target_gap_ms=gui["max_gap_ms"], fixture_sha=gui["sha_before"],
                          combined_gap_ms=f031["combined_max_gap_ms"], raw_f034_negatives=6)
            if arm == "control":
                assert "f035_dispatch" not in gui
            else:
                dispatch = gui["f035_dispatch"]
                result.update(verify_dispatch(gui, dispatch))
                negatives(gui, dispatch)
                result["dispatch_negatives"] = 4
            result["receipt_status"] = "OBSERVED"
            report["arms"][arm] = result
        except (AssertionError, KeyError, IndexError, TypeError, ValueError, OSError) as exc:
            failed = True
            report["arms"][arm] = {"receipt_status": "NOT VERIFIED",
                                   "error_type": type(exc).__name__, "detail": str(exc)}
    # Preserve valid individual observations even when strict A/B acceptance fails.
    if failed:
        report["fixture_comparison"] = "NOT VERIFIED"
    else:
        try:
            meta = json.loads((directory / "run-meta.json").read_text(encoding="utf-8-sig"))
            expected = meta["shared_fixture_sha"]
            assert isinstance(expected, str) and len(expected) == 64
            assert all(c in "0123456789abcdef" for c in expected)
            same_fixture = (report["arms"]["control"]["fixture_sha"] ==
                            report["arms"]["diagnostic"]["fixture_sha"] ==
                            expected == meta["shared_fixture_after_sha"])
        except (AssertionError, KeyError, TypeError, ValueError, OSError):
            same_fixture = False
        report["fixture_comparison"] = "PASS" if same_fixture else "FAIL"
        if not same_fixture:
            failed = True
    report["matched_ab_accepted"] = not failed
    report["native_completion"] = "NOT VERIFIED"
    (directory / "target-summary.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 1 if failed else 0

if __name__ == "__main__":
    sys.exit(main())
