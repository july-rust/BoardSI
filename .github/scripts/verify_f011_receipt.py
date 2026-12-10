"""Verify the actual F011 GUI-generated receipt, never a console-only PASS."""
import hashlib
import json
import sys
from pathlib import Path

F013_GUI_GAP_LIMIT_MS = 200
F013_GUI_GAP_WARNING_MS = 100


def verify_f031(evidence, mixed, source_sha):
    """Recompute phase maxima from the actual per-request observations."""
    assert evidence["source_sha"] == source_sha
    assert evidence["fixture_count"] == mixed["count"] == 10000
    assert mixed["exact_oracle"] is True
    pid = evidence["worker_pid"]
    assert isinstance(pid, str) and pid.isascii() and pid.isdigit()
    assert int(pid) == mixed["session_pid"] > 0
    for key in ("sha_before", "sha_after"):
        digest = evidence[key]
        assert isinstance(digest, str) and len(digest) == 64
        assert all(c in "0123456789abcdef" for c in digest)
    assert evidence["sha_before"] == evidence["sha_after"]
    pre, warm = evidence["pre_warm_requests"], evidence["warm_requests"]
    assert isinstance(pre, list) and isinstance(warm, list)
    assert len(pre) == 9 and len(warm) == mixed["samples"] == 100
    assert pre[0]["category"] == "nets" and pre[-1]["category"] == "layers"
    assert all(r["category"] == "net-members:" for r in pre[1:-1])
    # The fixed 10K fixture's first member page is all traces; the first
    # via page at offset 5000 is mandatory, not an optional measurement.
    assert [r["offset"] for r in pre] == [0, 0, 5000, 128, 128, 128, 128, 128, 0]
    assert pre[0]["parent_index"] == pre[-1]["parent_index"] == 0
    assert all(r["parent_index"] == pre[1]["parent_index"] for r in pre[1:-1])
    keys = {"phase", "sequence", "category", "parent_index", "offset",
            "max_gap_ms", "elapsed_ms", "worker_pid"}
    for i, r in enumerate(pre + warm, 1):
        assert set(r) == keys
        assert r["phase"] == ("pre_warm" if i <= len(pre) else "warm")
        assert type(r["sequence"]) is int and r["sequence"] == i
        assert r["worker_pid"] == pid
        assert all(type(r[k]) is int and r[k] >= 0 for k in
                   ("parent_index", "offset", "max_gap_ms", "elapsed_ms"))
        assert r["max_gap_ms"] <= r["elapsed_ms"]
    assert [r["elapsed_ms"] for r in warm] == mixed["warm_ms"]
    kinds = ("traces", "vias", "drills", "trace-points:", "net-members:", "layer-members:")
    for i, r in enumerate(warm):
        mode = i % 6
        size = 10000 if mode == 4 else 5000
        first = (0, size // 2, size - 1)[i // 6 % 3]
        assert r["category"] == kinds[mode]
        assert r["offset"] == (1 if mode == 3 else first)
        if mode == 3:
            assert r["parent_index"] == first
        elif mode in (0, 1, 2):
            assert r["parent_index"] == 0
        elif mode == 4:
            assert r["parent_index"] == pre[1]["parent_index"]
        else:
            assert r["parent_index"] == warm[5]["parent_index"]
    # Python max returns the first maximum, matching the declared tie policy.
    for phase, requests in (("pre_warm", pre), ("warm", warm)):
        peak = max(requests, key=lambda r: r["max_gap_ms"])
        measured = evidence[phase + "_max_gap_ms"]
        assert type(measured) is int and measured == peak["max_gap_ms"]
        assert evidence[phase + "_peak"] == peak
    combined = evidence["combined_max_gap_ms"]
    assert type(combined) is int
    assert combined == max(evidence["pre_warm_max_gap_ms"], evidence["warm_max_gap_ms"])
    assert combined == mixed["max_timer_gap_ms"] <= F013_GUI_GAP_LIMIT_MS


def verify_f031_negative_cases(evidence, mixed, source_sha):
    """Mutate copies only; these are verifier tests, not native receipts."""
    from copy import deepcopy

    def wrong_max(e):
        e["combined_max_gap_ms"] += 1

    def missing_request_field(e):
        del e["warm_requests"][0]["category"]

    def invalid_measurement(e):
        e["pre_warm_requests"][0]["max_gap_ms"] = -1

    def over_gate(e):
        r = e["pre_warm_requests"][0]
        over = F013_GUI_GAP_LIMIT_MS + 1
        r["max_gap_ms"] = over
        r["elapsed_ms"] = max(over, r["elapsed_ms"])
        e["pre_warm_max_gap_ms"] = over
        e["pre_warm_peak"] = dict(r)
        e["combined_max_gap_ms"] = over

    def wrong_peak(e):
        e["warm_peak"]["sequence"] += 1

    def missing_via_request(e):
        # Remove the mandatory request and repair the sequence and maxima,
        # so only the incomplete schedule itself can cause rejection.
        del e["pre_warm_requests"][2]
        for i, r in enumerate(e["pre_warm_requests"] + e["warm_requests"], 1):
            r["sequence"] = i
        for phase in ("pre_warm", "warm"):
            peak = max(e[phase + "_requests"], key=lambda r: r["max_gap_ms"])
            e[phase + "_peak"] = dict(peak)
            e[phase + "_max_gap_ms"] = peak["max_gap_ms"]
        e["combined_max_gap_ms"] = max(e["pre_warm_max_gap_ms"], e["warm_max_gap_ms"])

    # Exercise the inclusive new boundary with internally coherent data.
    boundary, baseline = deepcopy(evidence), deepcopy(mixed)
    over_gate(boundary)
    boundary["pre_warm_requests"][0]["max_gap_ms"] = F013_GUI_GAP_LIMIT_MS
    boundary["pre_warm_peak"] = dict(boundary["pre_warm_requests"][0])
    boundary["pre_warm_max_gap_ms"] = F013_GUI_GAP_LIMIT_MS
    boundary["combined_max_gap_ms"] = F013_GUI_GAP_LIMIT_MS
    baseline["max_timer_gap_ms"] = F013_GUI_GAP_LIMIT_MS
    verify_f031(boundary, baseline, source_sha)

    for mutate in (wrong_max, missing_request_field, invalid_measurement, over_gate,
                   wrong_peak, missing_via_request):
        altered, baseline = deepcopy(evidence), deepcopy(mixed)
        mutate(altered)
        if mutate in (over_gate, missing_via_request):
            baseline["max_timer_gap_ms"] = altered["combined_max_gap_ms"]
        try:
            verify_f031(altered, baseline, source_sha)
        except (AssertionError, KeyError):
            continue
        raise AssertionError(f"F031 verifier accepted {mutate.__name__}")


def verify_f032(e, f031, source_sha):
    """Compare GUI-clock observations only; overlap is not proof of causation."""
    target = f031["pre_warm_requests"][2]
    assert e["source_sha"] == f031["source_sha"] == source_sha
    for key in ("sequence", "category", "parent_index", "offset",
                "worker_pid", "elapsed_ms", "max_gap_ms"):
        assert e[key] == target[key]
    assert (e["sequence"], e["category"], e["parent_index"], e["offset"]) == (3, "net-members:", 0, 5000)
    assert e["sha_before"] == e["sha_after"] == f031["sha_before"] == f031["sha_after"]
    assert e["overflow"] is False and e["callback_overflow"] is False
    identity = e["identity"]
    request = identity["request"]
    assert isinstance(request, str) and len(request) == 32
    assert all(c in "0123456789abcdef" for c in request)
    assert request == identity["response_request"]
    assert identity["category"] == identity["response_category"] == "net-members:0"
    assert identity["offset"] == identity["response_offset"] == 5000
    assert identity["worker_pid"] == e["worker_pid"]
    assert identity["sha256"] == identity["response_sha256"] == e["sha_before"]
    assert type(identity["rows"]) is int and identity["rows"] > 0
    assert type(identity["response_bytes"]) is int and 0 < identity["response_bytes"] < 60000
    elapsed = e["elapsed_ms"]
    callbacks = e["callbacks_ms"]
    assert isinstance(callbacks, list) and 0 < len(callbacks) <= 4096
    assert all(type(t) is int and 0 <= t <= elapsed for t in callbacks)
    assert callbacks == sorted(callbacks)
    gaps = list(zip([0] + callbacks[:-1], callbacks))
    peak = max(gaps, key=lambda pair: pair[1] - pair[0])
    assert peak[1] - peak[0] == e["max_gap_ms"]
    events = e["events"]
    assert isinstance(events, list) and 0 < len(events) <= 4096
    assert all(set(v) == {"event", "ms"} and type(v["ms"]) is int
               and 0 <= v["ms"] <= elapsed for v in events)
    times = [v["ms"] for v in events]
    assert times == sorted(times)
    names = [v["event"] for v in events]
    assert names[:3] == ["request_begin", "send_begin", "send_end"]
    spans = [("request_setup", times[0], times[1]), ("send", times[1], times[2])]
    i = 3

    def pair(name):
        nonlocal i
        assert names[i:i + 2] == [name + "_begin", name + "_end"]
        spans.append((name, times[i], times[i + 1]))
        i += 2

    first_collect = times[i]
    while i < len(names) and names[i] == "collect_begin":
        pair("collect")
    assert i > 3
    pair("parse")
    pair("validate")
    pair("prepare")
    slices = 0
    while i < len(names) and names[i] == "slice_begin":
        pair("slice")
        slices += 1
    assert slices > 0 and names[i:] == ["publication_complete"]
    assert times[-1] <= callbacks[-1]
    publication = e["publication"]
    assert type(publication["slices"]) is int and publication["slices"] == slices
    for field in ("prepare_ms", "max_slice_ms"):
        assert type(publication[field]) is int and 0 <= publication[field] <= elapsed
    # Existing inner clocks are distinct elapsed counters, not exact endpoints.
    assert publication["prepare_ms"] <= next(b-a for n,a,b in spans if n == "prepare") + 1
    assert publication["max_slice_ms"] <= max(b-a for n,a,b in spans if n == "slice") + 1
    overlap = {}
    for name, a, b in spans:
        overlap[name] = overlap.get(name, 0) + max(0, min(b, peak[1]) - max(a, peak[0]))
    assert sum(overlap.values()) <= peak[1] - peak[0]
    return {"target_gap_ms": e["max_gap_ms"], "peak_interval_ms": list(peak),
            "send_to_first_collect_ms": first_collect-times[2],
            "collect_ms": sum(b-a for n,a,b in spans if n == "collect"),
            "parse_ms": sum(b-a for n,a,b in spans if n == "parse"),
            "validate_ms": sum(b-a for n,a,b in spans if n == "validate"),
            "prepare_ms": publication["prepare_ms"],
            "max_slice_ms": publication["max_slice_ms"], "slices": slices,
            "overlap_ms": overlap, "unattributed_peak_ms": peak[1]-peak[0]-sum(overlap.values()),
            "worker_execution_ms": "NOT MEASURED", "root_cause": "NOT VERIFIED"}


def verify_f033(e, gui, f031, source_sha):
    """Request-correlated durations only; independent clock epochs are not aligned."""
    g = verify_f032(gui, f031, source_sha)
    identity = gui["identity"]
    assert e["schema"] == "boardsi-f033-worker-v1"
    assert e["source_sha"] == source_sha == gui["source_sha"]
    for field in ("request", "response_request", "category", "response_category",
                  "offset", "response_offset", "sha256", "response_sha256",
                  "worker_pid", "rows", "response_bytes"):
        assert type(e[field]) is type(identity[field]) and e[field] == identity[field], field
    marks = e["marks_us"]
    durations = e["durations_us"]
    assert isinstance(marks, list) and len(marks) == 8
    assert all(type(v) is int and v >= 0 for v in marks)
    assert marks[0] == 0 and marks == sorted(marks)
    calculated = [b-a for a, b in zip(marks, marks[1:])]
    assert isinstance(durations, list) and len(durations) == 7
    assert all(type(v) is int for v in durations) and durations == calculated
    assert type(e["elapsed_us"]) is int and e["elapsed_us"] == marks[-1] == sum(calculated)
    phases = ("decode", "dispatch_validation", "member_query", "response_prepare",
              "serialize", "write", "flush")
    return {"worker_elapsed_us": marks[-1], "worker_phase_us": dict(zip(phases, calculated)),
            "gui_send_to_first_collect_ms": g["send_to_first_collect_ms"],
            "gui_target_gap_ms": g["target_gap_ms"],
            "stdin_wait": "NOT MEASURED", "root_cause": "NOT VERIFIED"}


def verify_f033_negative_cases(e, gui, f031, source_sha):
    from copy import deepcopy
    mutations = (
        ("wrong request", lambda a: a.update(response_request="0"*32)),
        ("wrong pid", lambda a: a.update(worker_pid="0")),
        ("wrong source", lambda a: a.update(source_sha="0"*40)),
        ("missing phase", lambda a: a["marks_us"].pop(3)),
        ("invalid order", lambda a: a["marks_us"].__setitem__(3, -1)),
        ("wrong duration", lambda a: a["durations_us"].__setitem__(2, a["durations_us"][2]+1)),
    )
    for label, mutate in mutations:
        altered = deepcopy(e)
        mutate(altered)
        try:
            verify_f033(altered, gui, f031, source_sha)
        except (AssertionError, KeyError, IndexError, TypeError):
            continue
        raise AssertionError("F033 verifier accepted " + label)


def verify_f034(worker, gui, f031, source_sha, context):
    """Same-host QPC boundary observations; no OS delivery/scheduling decomposition."""
    verify_f033(worker, gui, f031, source_sha)
    w, g = worker["f034"], gui["f034"]
    fields = {"schema", "clock", "frequency", "marks", "response_digest",
              "gui_pid", "run", "attempt", "job", "runner"}
    assert set(w) == set(g) == fields
    assert w["schema"] == "boardsi-f034-worker-qpc-v1"
    assert g["schema"] == "boardsi-f034-gui-qpc-v1"
    assert w["clock"] == g["clock"] == "windows-qpc"

    def uint(s):
        assert type(s) is str and s.isascii() and s.isdigit() and len(s) <= 19
        n = int(s)
        assert 0 < n <= 2**63-1 and str(n) == s
        return n

    freq = uint(w["frequency"])
    assert freq == uint(g["frequency"])
    assert uint(w["gui_pid"]) == uint(g["gui_pid"]) != uint(worker["worker_pid"])
    for key in ("run", "attempt", "job", "runner"):
        assert type(g[key]) is str and g[key] and w[key] == g[key] == context[key], key
    digest = g["response_digest"]
    assert type(digest) is str and len(digest) == 64 and all(c in "0123456789abcdef" for c in digest)
    assert w["response_digest"] == digest

    def marks(obj, names):
        assert type(obj["marks"]) is list and len(obj["marks"]) == len(names)
        assert all(type(m) is dict and set(m) == {"event", "tick"} for m in obj["marks"])
        assert [m["event"] for m in obj["marks"]] == list(names)
        ticks = [uint(m["tick"]) for m in obj["marks"]]
        assert ticks == sorted(ticks)
        return dict(zip(names, ticks))

    a = marks(g, ("send_begin", "write_return", "ready_read", "first_collect",
                  "complete_collect", "validate_end"))
    b = marks(w, ("receive_complete", "decode_begin", "write_begin", "write_end", "flush_end"))
    # QPC timestamps from different threads within one tick may be ambiguously ordered.
    # Do not require write return before reception or flush before readyRead.
    assert b["receive_complete"] >= a["send_begin"] - 1
    assert a["ready_read"] >= b["write_begin"] - 1
    assert a["complete_collect"] >= b["write_begin"] - 1
    # The GUI marks lie inside the independently timed F032 ask.
    assert (a["validate_end"]-a["send_begin"])*1000 <= (gui["elapsed_ms"]+2)*freq

    def us(start, end):
        return (end-start)*1_000_000 / freq

    return {"frequency_hz": freq, "tick_us": 1_000_000/freq,
            "send_to_receive_us": us(a["send_begin"], b["receive_complete"]),
            "receive_to_decode_us": us(b["receive_complete"], b["decode_begin"]),
            "decode_to_flush_us": us(b["decode_begin"], b["flush_end"]),
            "write_us": us(b["write_begin"], b["write_end"]),
            "flush_us": us(b["write_end"], b["flush_end"]),
            "write_start_to_ready_read_us": us(b["write_begin"], a["ready_read"]),
            "ready_read_to_first_collect_us": us(a["ready_read"], a["first_collect"]),
            "first_to_complete_collect_us": us(a["first_collect"], a["complete_collect"]),
            "gui_send_to_complete_us": us(a["send_begin"], a["complete_collect"]),
            "gui_complete_to_validate_us": us(a["complete_collect"], a["validate_end"]),
            "pipe_vs_scheduling": "UNATTRIBUTED", "root_cause": "NOT VERIFIED"}


def verify_f034_negative_cases(worker, gui, f031, source_sha, context):
    from copy import deepcopy
    mutations = (
        ("missing boundary", lambda w, g: w["f034"]["marks"].pop()),
        ("frequency mismatch", lambda w, g: w["f034"].update(frequency=str(int(g["f034"]["frequency"])+1))),
        ("impossible order", lambda w, g: w["f034"]["marks"][0].update(tick=str(int(w["f034"]["marks"][1]["tick"])+1))),
        ("wrong request", lambda w, g: w.update(response_request="0"*32)),
        ("wrong response digest", lambda w, g: w["f034"].update(response_digest="0"*64)),
        ("duplicate boundary", lambda w, g: g["f034"]["marks"].__setitem__(2, deepcopy(g["f034"]["marks"][1]))),
    )
    for label, mutate in mutations:
        w, g = deepcopy(worker), deepcopy(gui)
        mutate(w, g)
        try:
            verify_f034(w, g, f031, source_sha, context)
        except (AssertionError, KeyError, IndexError, TypeError, ValueError):
            continue
        raise AssertionError("F034 verifier accepted " + label)


def verify_f032_negative_cases(e, f031, source_sha):
    from copy import deepcopy
    mutations = (
        ("wrong request", lambda a: a["identity"].update(response_request="0"*32)),
        ("negative timestamp", lambda a: a["events"][0].update(ms=-1)),
        ("missing slice", lambda a: a["events"].pop(next(i for i,v in enumerate(a["events"]) if v["event"] == "slice_begin"))),
        ("wrong gap", lambda a: a.update(max_gap_ms=a["max_gap_ms"]+1)),
        ("wrong source", lambda a: a.update(source_sha="0"*40)),
        ("wrong pid", lambda a: a["identity"].update(worker_pid="0")),
        ("wrong digest", lambda a: a.update(sha_after="0"*64)),
        ("missing callbacks", lambda a: a.update(callbacks_ms=[])),
    )
    for label, mutate in mutations:
        altered = deepcopy(e)
        mutate(altered)
        try:
            verify_f032(altered, f031, source_sha)
        except (AssertionError, KeyError, IndexError, TypeError):
            continue
        raise AssertionError("F032 verifier accepted " + label)


def main() -> None:
    data = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
    assert data["schema"] == "boardsi-f011-qualification-v1", data
    assert data["pass"] is True and data["physical_si"] == "NOT_RUN", data
    assert data["source_sha"] == sys.argv[2], data
    assert data["f013_gui_timer_gap_limit_ms"] == F013_GUI_GAP_LIMIT_MS, data
    assert data["f013_gui_timer_gap_warning_ms"] == F013_GUI_GAP_WARNING_MS, data
    cases = data["cases"]
    expected = [
        (128, False), (129, False), (1000, False),
        (10000, False), (10000, True), (10001, False), (100000, False),
        (128, True), (129, True), (1000, True), (10001, True), (100000, True),
    ]
    assert [(c["count"], c["mixed"]) for c in cases] == expected, data
    for c in cases:
        assert c["rendered"] == (c["count"] <= 10000), c
        assert c["source_absent"] is True and c["physical_si"] == "NOT_RUN", c
        assert 0 < c["stream_bytes"] <= 16 * 1024 * 1024, c
        assert c["batch_count"] > 0 if c["rendered"] else c["batch_count"] == 0, c
        assert c["open_ms"] >= 0 and 0 <= c["max_timer_gap_ms"] <= F013_GUI_GAP_LIMIT_MS, c
        assert c["qt_process_peak_rss_bytes"] > 0, c
    pairs = data["transport_ab"]
    assert len(pairs) == 3 and all(p["exact_receipt_equal"] for p in pairs), data
    assert all(p["legacy_bytes"] > 0 and p["framed_bytes"] > 0 for p in pairs), data
    closed = data["close_reopen"]
    assert [(c["mixed"], c["repeat"]) for c in closed] == [
        (False, 1), (False, 2), (True, 1), (True, 2)
    ], data
    assert all(c["closed_scene_items"] == 0 for c in closed), data
    # F012 shares the same actual Main Qt fixture and exact-head receipt.
    records = data["f012_inspection"]
    assert records, data
    if records:
        counts = [128, 129, 1000, 10000, 10001, 100000]
        assert [(c["count"], c["offset"]) for c in records] == [
            (count, offset) for count in counts for offset in (0, count - 1, 0)
        ], records
        for c in records:
            assert c["mode"] == "persistent-read-only-worker" and c["physical_si"] == "NOT_RUN", c
            assert c["session_pid"] > 0, c
            assert 0 < c["response_bytes"] < 60000 and 1 <= c["rows"] <= 128, c
            assert c["rows"] == 1 if c["offset"] == c["count"] - 1 else True, c
            assert 0 <= c["page_ms"] <= (20000 if c["count"] <= 10000 else 60000), c
            assert 0 <= c["max_timer_gap_ms"] <= 500, c
            assert 0 < c["qt_peak_or_sampled_rss_bytes"] <= 1073741824, c
            assert -1 <= c["worker_sampled_peak_rss_bytes"] <= 1073741824, c
            if c["count"] >= 10000:
                assert c["worker_sampled_peak_rss_bytes"] > 0, c
        for i in range(0, len(records), 3):
            assert len({c["session_pid"] for c in records[i:i + 3]}) == 1, records
        assert data["f012_lifecycle"] == {
            "cancel": True, "timeout": True, "crash": True,
            "close_reopen": True, "unchanged_sha": True,
        }, data
        print("F013 persistent-worker regression and actual lifecycle measurements verified")
    performance = data["f013_performance"]
    assert [(r["count"], r["samples"]) for r in performance] == [
        (128, 1000), (1000, 100), (10000, 100), (100000, 100),
    ], performance
    mixed = data["f013_mixed"]
    assert [(r["count"], r["samples"]) for r in mixed] == [
        (n, 100) for n in (10000, 128, 129, 1000, 10001, 100000)
    ], mixed
    for r in mixed:
        assert r["mixed"] is True and r["exact_oracle"] is True, r
        assert r["traces"] == (r["count"] + 1) // 2, r
        assert r["vias"] == r["drills"] == r["count"] // 2, r
    for r in performance + mixed:
        timings = sorted(r["warm_ms"])
        n = r["samples"]
        assert len(timings) == n and all(t >= 0 for t in timings), r
        assert r["p95_ms"] == timings[(95 * n + 99) // 100 - 1], r
        assert r["maximum_ms"] == timings[-1], r
        assert r["p95_ms"] <= (100 if r["count"] <= 1000 else 250 if r["count"] <= 10000 else 500), r
        assert r["count"] != 100000 or r["maximum_ms"] <= 1000, r
        assert r["cold_open_ms"] <= (20000 if r["count"] <= 10000 else 60000), r
        assert 0 <= r["max_timer_gap_ms"] <= F013_GUI_GAP_LIMIT_MS and 0 <= r["cold_open_timer_gap_ms"] <= F013_GUI_GAP_LIMIT_MS, r
        assert 0 < r["worker_sampled_rss_bytes"] <= 1073741824, r
        assert 0 < r["qt_peak_or_sampled_rss_bytes"] <= 1073741824, r
        assert 0 < r["max_response_bytes"] < 60000, r
        assert r["session_pid"] > 0 and r["native_loads"] == 1, r
        assert r["physical_si"] == "NOT_RUN", r
    assert data["f013_stress"] == {
        "rapid_selections": 100, "close_reopen": 20, "closed_worker_count": 0,
        "burst_publications": 1, "stale_publications": 0,
        "partial_publication_cancel": True,
        "dense_mixed_overview": True, "dense_trace_overview": True,
    }, data["f013_stress"]
    ab = data["f013_ab"]
    assert [(r["count"], r["offset"]) for r in ab] == [
        (n, offset) for n in (1000, 10000, 100000) for offset in (0, n - 1, 0)
    ], ab
    assert all(r["exact_rows_equal"] and r["fresh_worker_cli_ms"] >= 0
               and r["persistent_qt_page_ms"] >= 0 for r in ab), ab
    search = data["f014_search"]
    assert [(r["net_count"], r["samples"]) for r in search] == [
        (1000, 100), (10000, 100), (100000, 100)
    ], search
    for r in search:
        timings = sorted(r["warm_ms"])
        assert len(timings) == 100 and all(t >= 0 for t in timings), r
        assert r["p95_ms"] == timings[94] <= 500, r
        assert r["maximum_ms"] == timings[-1] <= 1000, r
        assert 0 <= r["max_timer_gap_ms"] <= 100, r
        assert 0 < r["max_response_bytes"] < 60000, r
        assert 0 < r["worker_sampled_rss_bytes"] <= 1073741824, r
        assert 0 < r["qt_peak_or_sampled_rss_bytes"] <= 1073741824, r
        assert r["same_worker"] is True and r["exact_oracle"] is True, r
        assert r["unchanged_sha"] is True, r
    assert data["f014_lifecycle"] == {
        "cancel": True, "timeout": True, "crash": True,
        "close_reopen": True, "unchanged_sha": True,
    }, data["f014_lifecycle"]
    highlights = data["f015_highlight"]
    assert [(r["count"], r["samples"]) for r in highlights] == [
        (10000, 30), (128, 30), (1000, 30)
    ], highlights
    for r in highlights:
        timings = sorted(r["warm_ms"])
        assert len(timings) == 30 and all(t >= 0 for t in timings), r
        assert r["p95_ms"] == timings[28] <= 500, r
        assert r["maximum_ms"] == timings[-1] <= 1000, r
        assert 0 <= r["max_timer_gap_ms"] <= 100, r
        assert 0 < r["max_response_bytes"] < 60000, r
        assert 0 < r["worker_sampled_rss_bytes"] <= 1073741824, r
        assert 0 < r["qt_peak_or_sampled_rss_bytes"] <= 1073741824, r
        assert r["same_worker"] is True and r["exact_oracle"] is True, r
        assert r["unchanged_sha"] is True, r
    assert data["f015_lifecycle"] == {
        "duplicate_latest_nonmember_multi_primitive": True,
        "queued_selection_invalidation": True,
        "cancel": True, "timeout": True, "crash": True,
        "close_reopen": True, "unchanged_sha": True,
        "file_replacement": ("DENIED_BY_READ_GUARD" if data["host_os"] == "windows"
                             else "INVALIDATED_ON_REPLACE"),
    }, data["f015_lifecycle"]
    assert data["f016_view_restore"] == {
        "failed_fit_no_checkpoint": True,
        "first_fit_restores_zoom_and_center_once": True,
        "net_switch_discards_checkpoint": True,
        "clear_discards_checkpoint": True,
        "close_reopen_discards_checkpoint_and_preserves_sha": True,
    }, data["f016_view_restore"]
    assert data["f017_layer_summary"] == {
        "not_rendered": True,
        "layer_and_shared_filter_oracle": True,
        "invalid_layer_fail_closed": True,
        "fit_restore_invariant": True,
        "duplicate_and_multi_primitive": True,
        "lifecycle_and_sha": True,
    }, data["f017_layer_summary"]
    assert data["f018_layer_navigation"] == {
        "not_rendered": True, "filter_and_shared_oracle": True,
        "invalid_rows": True, "clear": True, "invalid_layer": True,
        "net_switch": True, "lifecycle_and_sha": True,
        "existing_scene_selection": True,
    }, data["f018_layer_navigation"]
    navigation = data["f018_timings"]
    assert [r["count"] for r in navigation] == [10000, 128, 1000], navigation
    assert all(len(r["action_ms"]) == 10 and all(t >= 0 for t in r["action_ms"])
               for r in navigation), navigation
    assert data["f020_member_reveal"] == {
        "not_rendered": True, "rejected_stale_unselectable_invalid_layer": True,
        "shared_via_disabled": True, "highlight_and_checkpoint": True,
        "clear_and_sha": True, "duplicate_net_and_ambiguous_primitive": True,
        "cancel_timeout_crash_close_reopen": True,
    }, data["f020_member_reveal"]
    reveal = data["f020_timings"]
    assert [r["count"] for r in reveal] == [10000, 128], reveal
    assert all(len(r["action_ms"]) == 5 and all(type(t) is int and t >= 0 for t in r["action_ms"])
               and r["same_worker"] is True and r["exact_reference"] is True
               and r["state_preserved"] is True for r in reveal), reveal
    assert data["f021_return"] == {
        "nonzero_offset_and_search_edits": True, "superseded_return": True,
        "duplicate_exact_identity": True, "lifecycle_and_sha": True,
    }, data["f021_return"]
    returns = data["f021_cases"]
    assert sorted(r["count"] for r in returns) == [128, 10000, 100000], returns
    for r in returns:
        assert r["mode"] == ("partial" if r["count"] == 100000 else "exact"), r
        assert all(r[k] is True for k in ("exact_page_and_reference",
                   "artwork_state_preserved", "same_worker", "unchanged_sha")), r
    assert data["f022_return"] == {
        "nonzero_offset_direct": True, "missing_and_duplicate_rejected": True,
        "superseded_return": True, "external_selection_clear": True,
        "duplicate_net_exact_member_and_stale_rejected": True,
        "cancel_timeout_crash_hide_close_reopen": True,
    }, data["f022_return"]
    members = data["f022_cases"]
    assert sorted(r["count"] for r in members) == [128, 10000, 100000], members
    for r in members:
        assert all(r[k] is True for k in ("exact_detail_and_page", "artwork_state_preserved",
                   "same_worker", "unchanged_sha", "search_context_restored")), r
    pagination = data["f023_cases"]
    assert sorted(r["count"] for r in pagination) == [128, 10000, 100000], pagination
    for r in pagination:
        assert type(r["first_size"]) is int and 0 < r["first_size"] <= 128, r
        assert all(r[k] is True for k in ("bidirectional", "range_verified", "state_and_sha", "member_return")), r
    boundaries = data["f023_boundaries"]
    assert [r["total"] for r in boundaries] == [0, 1, 127, 128, 129, 255, 256, 257, 300], boundaries
    for r in boundaries:
        starts, sizes, total = r["starts"], r["sizes"], r["total"]
        assert starts and len(starts) == len(sizes) and starts[0] == 0, r
        assert all(type(s) is int and (0 if total == 0 else 1) <= s <= 128 for s in sizes), r
        assert all(starts[i] + sizes[i] == starts[i + 1] for i in range(len(starts) - 1)), r
        assert starts[-1] + sizes[-1] == total and sum(sizes) == total, r
        assert r["byte_budget"] is (total == 300) and r["exact_rows_and_reverse"] is True and r["unchanged_sha"] is True, r
        if total == 300:
            assert sizes[0] < 128 and len(starts) >= 3, r
        else:
            assert sizes == ([0] if total == 0 else [min(128, total - s) for s in range(0, total, 128)]), r
    negative = data["f023_negative"]
    assert set(negative) == {"manual_and_empty_end", "superseded", "bad_offset_total_reference",
                            "cancel_timeout_crash_hide_close_reopen", "file_replacement"}, negative
    assert all(negative[k] is True for k in negative if k != "file_replacement"), negative
    assert negative["file_replacement"] in ("DENIED_BY_READ_GUARD", "INVALIDATED_ON_REPLACE"), negative
    def verify_search_page_ids(r, large=False):
        prefix = "f014-net-" if large else "f024-net-"
        suffix = "x" * 460 if r["byte_budget"] else ""
        expected = [
            hashlib.sha256("".join(
                f"{prefix}{i + 1:06d}{suffix}\n" for i in range(start, start + size)
            ).encode("utf-8")).hexdigest()
            for start, size in zip(r["starts"], r["sizes"])
        ]
        assert r["page_source_id_sha256"] == expected, r

    search_pages = data["f024_boundaries"]
    assert [r["total"] for r in search_pages] == [0, 1, 127, 128, 129, 255, 256, 257, 300], search_pages
    for r in search_pages:
        starts, sizes, total = r["starts"], r["sizes"], r["total"]
        assert starts and len(starts) == len(sizes) and starts[0] == 0, r
        assert all(type(s) is int and (0 if total == 0 else 1) <= s <= 128 for s in sizes), r
        assert all(starts[i] + sizes[i] == starts[i + 1] for i in range(len(starts) - 1)), r
        assert starts[-1] + sizes[-1] == total and sum(sizes) == total, r
        assert r["byte_budget"] is (total == 300), r
        verify_search_page_ids(r)
        assert all(r[k] is True for k in ("exact_rows_and_reverse", "same_worker", "unchanged_sha")), r
        if total == 300:
            assert sizes[0] < 128 and len(starts) >= 3, r
        else:
            assert sizes == ([0] if total == 0 else [min(128, total - s) for s in range(0, total, 128)]), r
    large_search = data["f024_large"]
    assert [r["total"] for r in large_search] == [10000, 99999], large_search
    for r in large_search:
        assert r["starts"] == [0, 128, 256] and r["sizes"] == [128, 128, 128], r
        assert r["byte_budget"] is False, r
        verify_search_page_ids(r, large=True)
        assert all(r[k] is True for k in ("exact_rows_and_reverse", "same_worker", "unchanged_sha")), r
    search_negative = data["f024_negative"]
    assert set(search_negative) == {"bounded_trail", "duplicate_partial_return_history", "manual_and_empty_end", "superseded",
                                    "bad_offset_total_reference_query", "cancel_timeout_crash_hide_close_reopen",
                                    "file_replacement"}, search_negative
    assert all(search_negative[k] is True for k in search_negative if k != "file_replacement"), search_negative
    assert search_negative["file_replacement"] in ("DENIED_BY_READ_GUARD", "INVALIDATED_ON_REPLACE"), search_negative
    search_state = data["f025_state"]
    assert set(search_state) == {"text_edit_exact_restore", "mode_edit_exact_restore",
                                 "fresh_submission", "edit_during_request", "edit_during_publication",
                                 "latest_submission", "malformed_mode_request", "lifecycle_and_sha"}, search_state
    assert all(value is True for value in search_state.values()), search_state
    revision = data["f026_state"]
    assert set(revision) == {"text_aba", "mode_aba", "publication_aba",
                             "queued_aba", "fresh_submission", "same_value_no_invalidation",
                             "completed_restore_and_back", "lifecycle_and_sha"}, revision
    assert all(value is True for value in revision.values()), revision
    highlight_revision = data["f027_state"]
    assert set(highlight_revision) == {"highlight_text_aba", "highlight_mode_aba", "pending_highlight_aba",
                                       "multibatch_staging_abort", "fresh_highlight", "same_value_no_invalidation",
                                       "committed_state_preserved", "lifecycle_and_sha"}, highlight_revision
    assert all(value is True for value in highlight_revision.values()), highlight_revision
    highlight_evidence = data["f027_evidence"]
    assert set(highlight_evidence) == {"multibatch", "fresh"}, highlight_evidence
    batch = highlight_evidence["multibatch"]
    assert batch["fixture_count"] == 10000 and 0 < batch["staged_before"] < 10000, batch
    assert batch["staged_after"] == batch["committed_after"] == batch["matched_after"] == 0, batch
    assert batch["same_worker"] is True and batch["unchanged_sha"] is True, batch
    fresh = highlight_evidence["fresh"]
    assert fresh["same_worker"] is True and fresh["matched"] == 1, fresh
    assert fresh["net"]["category"] == "nets" and fresh["net"]["id"]["kind"] == "Net", fresh
    assert fresh["net"]["id"]["source_object"] == "f015-net-a", fresh
    members = fresh["members"]
    assert len(members) == 2 and members[0] == members[1], fresh
    assert all(m["category"] == "traces" and m["id"]["kind"] == "Trace" and
               m["id"]["source_index"] == 0 and m["id"]["source_object"] == "f015-trace-a" for m in members), fresh
    cancelled = data["f028_state"]
    assert set(cancelled) == {"valid_cancel_discard", "valid_supersession_latest_only",
                              "invalid_cancelled_tuple_fail_closed", "invalid_cancelled_group_fail_closed",
                              "invalid_cancelled_multibatch_total_fail_closed",
                              "invalid_cancelled_multibatch_order_fail_closed"}, cancelled
    assert all(value is True for value in cancelled.values()), cancelled
    cancelled_evidence = data["f028_evidence"]
    assert set(cancelled_evidence) == {"cancel", "supersession", "tuple", "group", "total", "order"}
    for key in ("cancel", "tuple", "group", "total", "order"):
        case = cancelled_evidence[key]
        assert case["staged_after"] == case["committed_after"] == case["matched_after"] == case["commits"] == 0, case
        assert case["unchanged_sha"] is True, case
        assert case["frames"] == (1 if key in ("cancel", "tuple") else 2), case
        if key == "cancel":
            assert case["same_worker"] is True, case
        else:
            assert case["same_worker"] is False and case["session_ready"] is False and case["pending"] is False, case
            assert case["reason"] == {
                "tuple": "FAILED / Net highlight compact receipt",
                "group": "FAILED / Net highlight grouped receipt",
                "total": "FAILED / Net highlight membership receipt",
                "order": "FAILED / Net highlight compact receipt",
            }[key], case
            if key != "tuple":
                assert case["fixture_count"] == 10000 and 0 < case["staged_before"] < 10000, case
    latest = cancelled_evidence["supersession"]
    assert latest["frames"] == 2 and latest["commits"] == 1, latest
    assert latest["same_worker"] is True and latest["unchanged_sha"] is True, latest
    assert latest["net"] == fresh["net"] and latest["members"] == fresh["members"], latest
    assert latest["staged_after"] == 0 and latest["committed_after"] == 2 and latest["matched_after"] == 1, latest
    search_cancelled = data["f029_state"]
    search_cancelled_keys = {"valid_cancel", "latest_submission", "cancelled_total_mismatch",
                             "superseded_total_mismatch"}
    assert set(search_cancelled) == search_cancelled_keys | {"inherited_regression_and_sha"}
    assert all(v is True for v in search_cancelled.values()), search_cancelled
    search_cancelled_evidence = data["f029_evidence"]
    assert set(search_cancelled_evidence) == search_cancelled_keys
    for key, case in search_cancelled_evidence.items():
        fault = key.endswith("total_mismatch")
        latest_search = key == "latest_submission"
        assert case["offset"] == 128 and case["expected_total"] == 257, case
        assert case["received_total"] == (258 if fault else 257), case
        assert case["row_count"] == 128 and case["next"] == 256, case
        assert case["offset"] + case["row_count"] == case["next"] < case["received_total"], case
        assert case["receipts"] == (2 if latest_search else 1), case
        assert case["publications"] == (1 if latest_search else 0) and case["published_rows"] == 0, case
        assert case["same_worker"] is (not fault) and case["session_ready"] is (not fault), case
        assert case["pending"] is False and case["unchanged_sha"] is True, case
        assert case["range"] == ("0 / 0" if latest_search else ""), case
        if fault:
            assert case["reason"] == "FAILED / inconsistent Net Search total", case
        elif latest_search:
            assert case["reason"].startswith("Net Search /"), case
        else:
            assert case["reason"] == "Inspection selection cleared", case
    member_cancelled = data["f030_state"]
    member_keys = {"valid_cancel", "latest_submission", "cancelled_total_mismatch",
                   "superseded_total_mismatch"}
    assert set(member_cancelled) == member_keys | {"inherited_regression_and_sha"}
    assert all(value is True for value in member_cancelled.values()), member_cancelled
    member_evidence = data["f030_evidence"]
    assert set(member_evidence) == member_keys
    for key, case in member_evidence.items():
        fault = key.endswith("total_mismatch")
        latest = key == "latest_submission"
        expected = {"offset": 128, "expected_total": 257, "received_total": 258 if fault else 257,
                    "row_count": 128, "next": 256, "member_receipts": 1, "member_publications": 0,
                    "search_receipts": int(latest), "search_publications": int(latest),
                    "search_dispatches": int(latest), "published_rows": 0}
        for field, value in expected.items():
            assert type(case[field]) is int and case[field] == value, (key, field, case)
        assert case["offset"] + case["row_count"] == case["next"] < case["received_total"], case
        for field in ("worker_before", "worker_after"):
            assert isinstance(case[field], str) and case[field].isascii() and case[field].isdigit(), case
        assert int(case["worker_before"]) > 0, case
        assert int(case["worker_after"]) == (0 if fault else int(case["worker_before"])), case
        assert case["same_worker"] is (not fault) and case["session_ready"] is (not fault), case
        assert case["pending"] is False and case["unchanged_sha"] is True, case
        for field in ("sha_before", "sha_after"):
            assert isinstance(case[field], str) and len(case[field]) == 64 and all(c in "0123456789abcdef" for c in case[field]), case
        assert case["sha_before"] == case["sha_after"], case
        assert case["range"] == ("0 / 0" if latest else ""), case
        if fault:
            assert case["reason"] == "FAILED / inconsistent Net Member total", case
        elif latest:
            assert case["reason"].startswith("Net Search /") and case["fresh_exact_member_oracle"] is True, case
        else:
            assert case["reason"] == "Inspection selection cleared", case
    verify_f031(data["f031_evidence"], mixed[0], data["source_sha"])
    verify_f031_negative_cases(data["f031_evidence"], mixed[0], data["source_sha"])
    print("F032 target page timing:", json.dumps(verify_f032(data["f032_evidence"], data["f031_evidence"], data["source_sha"]), sort_keys=True))
    verify_f032_negative_cases(data["f032_evidence"], data["f031_evidence"], data["source_sha"])
    print("F032 independent verifier: eight negatives rejected")
    print("F033 Worker timing:", json.dumps(verify_f033(data["f033_evidence"], data["f032_evidence"], data["f031_evidence"], data["source_sha"]), sort_keys=True))
    verify_f033_negative_cases(data["f033_evidence"], data["f032_evidence"], data["f031_evidence"], data["source_sha"])
    print("F033 independent verifier: six negatives rejected")
    import os
    is_windows_x64 = data["host_os"] == "windows" and data["host_arch"] == "x86_64"
    if os.environ.get("RUNNER_OS") == "Windows" and os.environ.get("RUNNER_ARCH") == "X64":
        assert is_windows_x64, "Windows x64 receipt host mismatch"
    if is_windows_x64:
        context = {key: os.environ[env] for key, env in
                   (("run", "GITHUB_RUN_ID"), ("attempt", "GITHUB_RUN_ATTEMPT"),
                    ("job", "GITHUB_JOB"), ("runner", "RUNNER_NAME"))}
        args = (data["f033_evidence"], data["f032_evidence"], data["f031_evidence"],
                data["source_sha"], context)
        print("F034 QPC boundaries:", json.dumps(verify_f034(*args), sort_keys=True))
        verify_f034_negative_cases(*args)
        print("F034 independent verifier: six negatives rejected")
    else:
        assert "f034" not in data["f033_evidence"] and "f034" not in data["f032_evidence"]
        print("F034 QPC: N/A (not Windows x64)")
    print("F031 actual mixed 10K phase maxima, request attribution and six verifier negatives verified")
    print("F030 actual Native cancelled Net Member page receipt verified")
    print("F029 actual Native cancelled Net Search page receipt verified")
    print("F028 actual Native cancelled Highlight compact receipt verified")
    print("F027 actual Native Net Highlight ABA receipt verified")
    print("F026 actual Native Net Search ABA receipt verified")
    print("F025 actual Native Net Search query-state receipt verified")
    print("F024 actual Native Net Search pagination receipt verified")
    print("F023 actual Native Net Member pagination receipt verified")
    print("F022 actual Native Net Member return receipt verified")
    print("F021 actual Native Net Search return receipt verified")
    print("F020 actual Native Net Member Layer reveal receipt verified")
    print("F018 actual Native Artwork layer navigation receipt verified")
    print("F017 actual Native Artwork layer summary receipt verified")
    print("F016 actual Native pre-fit view restore receipt verified")
    print("F015 bounded Native Net Highlight receipt verified")
    print("F014 exact-head distinct-Net search performance and lifecycle receipt verified")
    assert data["f036_evidence"] == {"dialog_cancel": True, "dialog_accept": True,
                                    "save_as": True, "source_unchanged": True,
                                    "reopen_exact": True}, data
    print("F036 exact-head actual Main Qt material dialog and new-only Save As verified")
    assert data["f037_evidence"] == {"dialog_cancel": True, "dialog_accept": True,
                                    "save_as": True, "source_unchanged": True,
                                    "reopen_exact": True}, data
    print("F037 exact-head actual Main Qt thickness dialog and new-only Save As verified")
    assert data["f038_evidence"] == {"dialog_cancel": True, "stale_preview_rejected": True,
                                     "exact_preview": True, "dialog_accept": True,
                                     "save_as": True, "source_unchanged": True,
                                     "reopen_exact": True}, data
    print("F038 exact-head actual Main Qt exact Z preview, reflow and new-only Save As verified")
    assert data["f039_evidence"] == {"dialog_cancel": True, "stale_preview_rejected": True,
                                     "exact_preview": True, "dialog_accept": True,
                                     "save_as": True, "source_unchanged": True,
                                     "reopen_exact": True}, data
    print("F039 exact-head actual Main Qt Copper thickness reflow and new-only Save As verified")
    print("F013 provisional gate 200 ms; 100 ms target retained as warning")
    print("F013 exact-head cold/warm and lifecycle receipt verified")
    print("F011 exact-head durable qualification receipt verified")


if __name__ == "__main__":
    main()
