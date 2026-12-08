"""F019 Q02 matched trace-on/off experiment; no product or acceptance gate changes."""
from copy import deepcopy
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import sys

from f019_cold_open import require, sha, validate, F013_GUI_GAP_LIMIT_MS

CASES = (("1000-trace", 1000, False, "cocoa"),
         ("10000-trace", 10000, False, "cocoa"),
         ("10000-mixed", 10000, True, "cocoa"),
         ("1000-trace", 1000, False, "offscreen"))
ORDER = ("trace-on", "trace-off", "trace-off", "trace-on", "trace-on", "trace-off")


def verify(data, fixture, mode, backend, digest, source):
    enabled = mode == "trace-on"
    require(mode in ("trace-on", "trace-off") and data["mode"] == mode
            and data["trace_enabled"] is enabled and data["callback_overflow"] is False,
            "trace arm identity")
    require(data["schema"] == "boardsi-f019-cold-open-v1" and data["source_sha"] == source
            and data["fixture"] == fixture and data["qt_backend"] == backend
            and data["fixture_sha_before"] == data["fixture_sha_after"] == digest, "source/fixture")
    require(data["accepted"] is True and data["diagnostic_valid"] is True
            and data["timed_out"] is False and data["timeline_overflow"] is False
            and data["native_loads"] == 1 and data["physical_si"] == "NOT_RUN"
            and data["host_arch"] in ("arm64", "aarch64") and data["qt_version"] == "6.8.3"
            and type(data["pid"]) is int and data["pid"] > 0, "actual native open")
    start, arm, finish = (data[k] for k in ("start_us", "arm_us", "finish_us"))
    callbacks = data["callback_timestamps_us"]
    require(all(type(x) is int for x in (start, arm, finish))
            and 0 <= start <= arm <= finish, "clock bounds")
    require(isinstance(callbacks, list) and 0 < len(callbacks) <= 8192
            and len(callbacks) == data["callbacks"]
            and all(type(x) is int and arm <= x <= finish for x in callbacks)
            and callbacks == sorted(callbacks), "callback oracle")
    pairs = list(zip([arm]+callbacks[:-1], callbacks))
    maximum = max((b-arm)//1000-(a-arm)//1000 for a,b in pairs)
    a,b = data["worst_begin_us"],data["worst_end_us"]
    require((a,b) in pairs and maximum == data["max_gap_ms"]
            and maximum == (b-arm)//1000-(a-arm)//1000, "exact timer math")
    require(data["gui_timer_gap_limit_ms"] == F013_GUI_GAP_LIMIT_MS, "policy identity")
    require(data["cold_gui_gate_pass"] is (maximum <= F013_GUI_GAP_LIMIT_MS)
            and data["cold_open_ms"] == (finish-start)//1000
            and data["cold_open_gate_pass"] is (data["cold_open_ms"] <= 20000), "gate math")
    require(type(data["worker_sampled_rss_bytes"]) is int
            and data["worker_sampled_rss_bytes"] > 0, "RSS held enabled in both arms")
    if enabled:
        require(callbacks == [e["begin_us"] for e in data["timeline"]
                              if e["phase"] == "timer_callback"], "trace/callback identity")
        require(any(e["phase"] == "dispatcher_awake" for e in data["timeline"]), "dispatcher trace")
        validate(dict(data, mode="sample"), fixture, "sample", backend, digest, source)
    else:
        require(data["timeline"] == [], "trace-off must have no phase records")
    return dict(fixture=fixture, mode=mode, backend=backend, pid=data["pid"],
                fixture_sha=digest, gap_ms=maximum, cold_open_ms=data["cold_open_ms"],
                gui_gate_pass=data["cold_gui_gate_pass"], open_gate_pass=data["cold_open_gate_pass"],
                callback_count=len(callbacks), trace_records=len(data["timeline"]))


def selftest():
    source,digest = "a"*40,"b"*64
    d = dict(schema="boardsi-f019-cold-open-v1",source_sha=source,fixture="1000-trace",
             mode="trace-off",trace_enabled=False,callback_overflow=False,
             qt_backend="cocoa",fixture_sha_before=digest,fixture_sha_after=digest,
             accepted=True,diagnostic_valid=True,timed_out=False,timeline_overflow=False,
             native_loads=1,physical_si="NOT_RUN",host_arch="arm64",qt_version="6.8.3",pid=1,
             start_us=0,arm_us=1000,finish_us=215000,callbacks=2,
             callback_timestamps_us=[11000,213000],worst_begin_us=11000,worst_end_us=213000,
             max_gap_ms=202,cold_open_ms=215,gui_timer_gap_limit_ms=200,cold_gui_gate_pass=False,cold_open_gate_pass=True,
             worker_sampled_rss_bytes=1000,timeline=[])
    require(verify(d,"1000-trace","trace-off","cocoa",digest,source)["gui_gate_pass"] is False,
            "retain real comparison failure")
    on = dict(d,mode="trace-on",trace_enabled=True,timeline=[
        dict(phase="open_candidate",begin_us=0,end_us=1000),
        dict(phase="publish_receipt",begin_us=2000,end_us=9000),
        dict(phase="dispatcher_awake",begin_us=10000,end_us=10000),
        dict(phase="timer_callback",begin_us=11000,end_us=11000),
        dict(phase="rss_sample",begin_us=11000,end_us=12000),
        dict(phase="paint",begin_us=20000,end_us=212000),
        dict(phase="timer_callback",begin_us=213000,end_us=213000),
        dict(phase="rss_sample",begin_us=213000,end_us=214000)])
    verify(on,"1000-trace","trace-on","cocoa",digest,source)
    mutations = ({"trace_enabled":True},{"callback_overflow":True},{"timeline":on["timeline"]},
                 {"callback_timestamps_us":[11000,212000]},{"callbacks":3},{"max_gap_ms":201},
                 {"cold_gui_gate_pass":True},{"worker_sampled_rss_bytes":-1},
                 {"fixture_sha_after":"c"*64},{"source_sha":"c"*40})
    for change in mutations:
        bad=deepcopy(d)
        bad.update(change)
        try:
            verify(bad,"1000-trace","trace-off","cocoa",digest,source)
        except ValueError:
            continue
        raise AssertionError("accepted invalid trace-off receipt")
    bad=deepcopy(on)
    bad["callback_timestamps_us"]=[12000,213000]
    try:
        verify(bad,"1000-trace","trace-on","cocoa",digest,source)
    except ValueError:
        pass
    else:
        raise AssertionError("accepted inconsistent trace-on receipt")
    print("F019 Q02 trace oracle selftest: 2 positive / 11 negative PASS")


def main():
    selftest()
    preview,worker,out,source=sys.argv[1:]
    preview,worker,out=Path(preview).resolve(),Path(worker).resolve(),Path(out).resolve()
    require(re.fullmatch("[0-9a-f]{40}",source) is not None,"source SHA")
    out.mkdir(parents=True,exist_ok=False)
    env=dict(os.environ,BOARDSI_SOURCE_HEAD_SHA=source)
    env.pop("BOARDSI_ARTWORK_REQUEST",None)
    rows,errors=[],[]
    for fixture,count,mixed,backend in CASES:
        tag=f"{fixture}-{backend}"
        board=out/(tag+".bsi")
        try:
            command=[worker.as_posix(),"f011-seed",board.as_posix(),str(count)]
            if mixed:
                command.append("mixed")
            seed=subprocess.run(command,env=env,capture_output=True,timeout=120)
            (out/(tag+"-seed.log")).write_bytes(seed.stdout+b"\n"+seed.stderr)
            require(seed.returncode==0 and board.is_file(),"seed")
            oracle=json.loads(seed.stdout)
            require(oracle["traces"]==((count+1)//2 if mixed else count)
                    and oracle["vias"]==(count//2 if mixed else 0),"seed oracle")
            digest=sha(board)
            for idx,mode in enumerate(ORDER,1):
                trial_tag=f"{tag}-{idx:02d}-{mode}"
                receipt=out/(trial_tag+".json")
                try:
                    trial=subprocess.run([str(preview),"--f019-cold-open-diagnostic",worker.as_posix(),
                                          board.as_posix(),fixture,mode,receipt.as_posix()],
                                         env=dict(env,QT_QPA_PLATFORM=backend),
                                         capture_output=True,timeout=150)
                    (out/(trial_tag+".log")).write_bytes(trial.stdout+b"\n"+trial.stderr)
                    require(trial.returncode==0 and receipt.is_file(),"trial execution")
                    row=verify(json.loads(receipt.read_text(encoding="utf-8")),fixture,mode,backend,digest,source)
                    require(sha(board)==digest,"post-trial SHA")
                    rows.append(dict(row,trial=idx))
                except (ValueError,KeyError,TypeError,OSError,subprocess.TimeoutExpired) as exc:
                    errors.append(f"{trial_tag}: {exc}")
                    if isinstance(exc,subprocess.TimeoutExpired):
                        (out/(trial_tag+".log")).write_bytes((exc.stdout or b"")+b"\n"+(exc.stderr or b""))
        except (ValueError,KeyError,TypeError,OSError,subprocess.TimeoutExpired) as exc:
            errors.append(f"{tag}: {exc}")
        finally:
            if board.is_file():
                board.unlink()
    comparisons=[]
    for fixture,_,_,backend in CASES:
        group=[r for r in rows if r["fixture"]==fixture and r["backend"]==backend]
        if len(group)!=len(ORDER):
            continue
        on=[r for r in group if r["mode"]=="trace-on"]
        off=[r for r in group if r["mode"]=="trace-off"]
        # AB, BA, AB: report paired differences rather than asserting a universal overhead bound.
        deltas=[(a["gap_ms"]-b["gap_ms"],a["cold_open_ms"]-b["cold_open_ms"])
                for a,b in zip(on,off)]
        comparisons.append(dict(fixture=fixture,backend=backend,
                                on_gap_ms=[r["gap_ms"] for r in on],
                                off_gap_ms=[r["gap_ms"] for r in off],
                                on_cold_ms=[r["cold_open_ms"] for r in on],
                                off_cold_ms=[r["cold_open_ms"] for r in off],
                                paired_gap_delta_ms=[d[0] for d in deltas],
                                paired_cold_delta_ms=[d[1] for d in deltas],
                                median_gap_delta_ms=median(d[0] for d in deltas),
                                median_cold_delta_ms=median(d[1] for d in deltas)))
    summary=dict(schema="boardsi-f019-q02-overhead-v1",source_sha=source,
                 expected=len(CASES)*len(ORDER),diagnostic_valid=not errors and len(rows)==len(CASES)*len(ORDER),
                 results=rows,comparisons=comparisons,errors=errors,
                 scope="incremental phase trace vs common minimal timer and RSS oracle; not zero-instrumentation or cold-host proof",
                 root_cause="NOT_VERIFIED")
    (out/"summary.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")
    print(json.dumps(summary))
    return 0 if summary["diagnostic_valid"] else 1


if __name__=="__main__":
    sys.exit(main())
