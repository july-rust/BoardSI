"""Bounded fresh-process F019 experiment; never substitutes for F013 acceptance."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

F013_GUI_GAP_LIMIT_MS = 200

FIXTURES = (("1000-trace", 1000, False), ("10000-trace", 10000, False),
            ("10000-mixed", 10000, True))
PHASES = {"paint", "retire", "retire_slice", "worker_drain", "render_turn",
          "accept_receipt", "publish_receipt", "inspector_prepare", "inspector_publish",
          "inspector_collect", "open_candidate", "dispatcher_about_to_block",
          "dispatcher_awake", "timer_callback", "rss_sample"}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def validate(data, fixture, mode, backend, digest, source):
    require(data["schema"] == "boardsi-f019-cold-open-v1", "schema")
    require(data["source_sha"] == source and data["fixture"] == fixture
            and data["mode"] == mode and data["qt_backend"] == backend, "identity")
    require(data["fixture_sha_before"] == data["fixture_sha_after"] == digest, "fixture SHA")
    require(data["accepted"] is True and data["diagnostic_valid"] is True
            and data["timeline_overflow"] is False and data["timed_out"] is False
            and data["native_loads"] == 1 and data["physical_si"] == "NOT_RUN", "actual open")
    require(data["host_arch"] in (("x86_64",) if backend == "windows" else ("arm64", "aarch64"))
            and data["qt_version"] == "6.8.3" and type(data["pid"]) is int
            and data["pid"] > 0, "runtime metadata")
    start, arm, finish = (data[key] for key in ("start_us", "arm_us", "finish_us"))
    require(all(type(v) is int for v in (start, arm, finish))
            and 0 <= start <= arm <= finish, "open timestamps")
    timeline = data["timeline"]
    require(isinstance(timeline, list) and 0 < len(timeline) <= 8192, "timeline bound")
    callbacks = []
    samples = []
    for event in timeline:
        name, begin, end = (event[key] for key in ("phase", "begin_us", "end_us"))
        require(name in PHASES and type(begin) is int and type(end) is int
                and start <= begin <= end <= finish, "phase interval")
        if name in ("timer_callback", "dispatcher_awake", "dispatcher_about_to_block"):
            require(begin == end, "marker interval")
        if name == "timer_callback":
            callbacks.append(begin)
        if name == "rss_sample":
            samples.append((begin, end))
    require(len(callbacks) == data["callbacks"] and len(callbacks) > 0
            and callbacks == sorted(callbacks) and arm <= callbacks[0], "observed callbacks")
    # Reconstruct the exact original integer-ms timer gaps from raw callbacks.
    pairs = list(zip([arm] + callbacks[:-1], callbacks))
    observed = max((b-arm)//1000-(a-arm)//1000 for a,b in pairs)
    a, b = data["worst_begin_us"], data["worst_end_us"]
    gap = data["max_gap_ms"]
    require(type(gap) is int and arm <= a <= b <= finish
            and gap == (b-arm)//1000-(a-arm)//1000
            and observed == gap, "timer maximum")
    require((a,b) in pairs, "worst interval")
    require(data["gui_timer_gap_limit_ms"] == F013_GUI_GAP_LIMIT_MS, "policy identity")
    require(data["cold_gui_gate_pass"] is (gap <= F013_GUI_GAP_LIMIT_MS)
            and data["cold_open_ms"] == (finish-start)//1000
            and data["cold_open_gate_pass"] is (data["cold_open_ms"] <= 20000), "gate math")
    require(len(samples) == (len(callbacks) if mode == "sample" else 0), "A/B isolation")
    require(mode != "no-sample" or data["worker_sampled_rss_bytes"] == -1, "no-sample mode")
    require(any(e["phase"] == "open_candidate" for e in timeline)
            and any(e["phase"] == "paint" for e in timeline)
            and any(e["phase"] == "publish_receipt" for e in timeline), "actual phase evidence")
    # Nested scopes overlap. Report overlap only, never sum them or infer cause.
    overlaps = sorted({e["phase"] for e in timeline
                       if e["begin_us"] < b and e["end_us"] > a})
    return {"fixture": fixture, "mode": mode, "backend": backend, "pid": data["pid"],
            "fixture_sha": digest, "gap_ms": gap, "cold_open_ms": data["cold_open_ms"],
            "gui_gate_pass": data["cold_gui_gate_pass"],
            "open_gate_pass": data["cold_open_gate_pass"], "overlapping_phases": overlaps}


def selftest():
    from copy import deepcopy
    source, digest = "a"*40, "b"*64
    events = [
        {"phase": "open_candidate", "begin_us": 0, "end_us": 1000},
        {"phase": "publish_receipt", "begin_us": 2000, "end_us": 9000},
        {"phase": "timer_callback", "begin_us": 11000, "end_us": 11000},
        {"phase": "rss_sample", "begin_us": 11000, "end_us": 12000},
        {"phase": "paint", "begin_us": 20000, "end_us": 212000},
        {"phase": "timer_callback", "begin_us": 213000, "end_us": 213000},
        {"phase": "rss_sample", "begin_us": 213000, "end_us": 214000},
    ]
    sample = dict(schema="boardsi-f019-cold-open-v1", source_sha=source, fixture="1000-trace",
                  mode="sample", qt_backend="cocoa", fixture_sha_before=digest,
                  fixture_sha_after=digest, accepted=True, diagnostic_valid=True,
                  timeline_overflow=False, timed_out=False, native_loads=1,
                  physical_si="NOT_RUN", host_arch="arm64", qt_version="6.8.3", pid=1,
                  start_us=0, arm_us=1000, finish_us=215000, timeline=events,
                  callbacks=2, worst_begin_us=11000, worst_end_us=213000,
                  max_gap_ms=202, cold_open_ms=215, gui_timer_gap_limit_ms=200, cold_gui_gate_pass=False,
                  cold_open_gate_pass=True, worker_sampled_rss_bytes=1000)
    row = validate(sample, "1000-trace", "sample", "cocoa", digest, source)
    require(row["gap_ms"] == 202 and row["gui_gate_pass"] is False
            and "paint" in row["overlapping_phases"], "positive FAIL receipt retained")
    no_sample = dict(sample, mode="no-sample", worker_sampled_rss_bytes=-1,
                     timeline=[e for e in events if e["phase"] != "rss_sample"])
    validate(no_sample, "1000-trace", "no-sample", "cocoa", digest, source)
    mutations = (
        {"source_sha": "c"*40}, {"fixture_sha_after": "d"*64}, {"max_gap_ms": 201},
        {"cold_gui_gate_pass": True}, {"callbacks": 3}, {"timeline_overflow": True},
        {"host_arch": "x86_64"}, {"native_loads": 2}, {"worst_begin_us": 10000},
        {"timeline": events[:-1]}, {"qt_backend": "offscreen"}, {"accepted": False},
        {"timeline": events + [{"phase": "unknown", "begin_us": 1, "end_us": 2}]},
    )
    for change in mutations:
        bad = deepcopy(sample)
        bad.update(change)
        try:
            validate(bad, "1000-trace", "sample", "cocoa", digest, source)
        except ValueError:
            continue
        raise AssertionError("accepted invalid synthetic receipt: " + str(change))
    print("F019 independent verifier selftest: 2 positive / 13 negative cases PASS")


def main():
    selftest()
    preview, worker, out, source, native_backend = sys.argv[1:]
    preview, worker, out = Path(preview).resolve(), Path(worker).resolve(), Path(out).resolve()
    require(re.fullmatch("[0-9a-f]{40}", source) is not None, "source SHA")
    require(native_backend in ("cocoa", "windows"), "native platform")
    out.mkdir(parents=True, exist_ok=False)
    results, errors = [], []
    # 6 native trials/fixture; on macOS 4 additional offscreen trials match
    # the historical F013 backend. Maximum 10 cold opens per fixture.
    populations = [(native_backend, ("sample", "no-sample", "no-sample", "sample",
                                     "sample", "no-sample"))]
    if native_backend == "cocoa":
        populations.append(("offscreen", ("sample", "no-sample", "no-sample", "sample")))
    env = dict(os.environ, BOARDSI_SOURCE_HEAD_SHA=source)
    env.pop("BOARDSI_ARTWORK_REQUEST", None)
    for fixture, count, mixed in FIXTURES:
        board = out / (fixture + ".bsi")
        command = [worker.as_posix(), "f011-seed", board.as_posix(), str(count)]
        if mixed:
            command.append("mixed")
        try:
            seed = subprocess.run(command, env=env, capture_output=True, timeout=120)
            (out / (fixture + "-seed.log")).write_bytes(seed.stdout + b"\n" + seed.stderr)
            require(seed.returncode == 0 and board.is_file(), "fixture seed")
            oracle = json.loads(seed.stdout)
            require(oracle["traces"] == ((count+1)//2 if mixed else count)
                    and oracle["vias"] == (count//2 if mixed else 0), "fixture oracle")
            digest = sha(board)
            for backend, order in populations:
                for index, mode in enumerate(order, 1):
                    tag = f"{fixture}-{backend}-{index:02d}-{mode}"
                    receipt = out / (tag + ".json")
                    try:
                        trial = subprocess.run(
                            [str(preview), "--f019-cold-open-diagnostic", worker.as_posix(),
                             board.as_posix(), fixture, mode, receipt.as_posix()],
                            env=dict(env, QT_QPA_PLATFORM=backend), capture_output=True, timeout=150)
                        (out / (tag + ".log")).write_bytes(trial.stdout + b"\n" + trial.stderr)
                        require(trial.returncode == 0 and receipt.is_file(), "trial execution")
                        row = validate(json.loads(receipt.read_text(encoding="utf-8")),
                                       fixture, mode, backend, digest, source)
                        require(sha(board) == digest, "post-trial fixture SHA")
                        results.append(dict(row, trial=index))
                    except (ValueError, KeyError, TypeError, OSError, subprocess.TimeoutExpired) as exc:
                        errors.append(f"{tag}: {exc}")
                        if isinstance(exc, subprocess.TimeoutExpired):
                            (out / (tag + ".log")).write_bytes((exc.stdout or b"") + b"\n" + (exc.stderr or b""))
        except (ValueError, KeyError, TypeError, OSError, subprocess.TimeoutExpired) as exc:
            errors.append(f"{fixture}: {exc}")
        finally:
            # Fixture bytes are independently hashed before/after each trial;
            # raw evidence is retained without distributing synthetic databases.
            if board.is_file():
                board.unlink()
    expected = len(FIXTURES) * sum(len(order) for _, order in populations)
    summary = {"source_sha": source, "native_backend": native_backend, "expected": expected,
               "diagnostic_valid": not errors and len(results) == expected,
               "results": results, "errors": errors, "root_cause": "NOT_VERIFIED",
               "scope": "fresh GUI process; not cold host or prior-scene reopen",
               "note": "Diagnostic trial failures remain failures; F013 suite remains mandatory."}
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary))
    return 0 if summary["diagnostic_valid"] else 1


if __name__ == "__main__":
    sys.exit(main())
