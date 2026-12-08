"""Independently reconstruct the GUI TID's observed scheduling states.
No inference of pipe completion, Qt event-post timestamp, or root cause.
"""
import json
import subprocess
import sys
from pathlib import Path
from f035_target_receipt import read_receipts, verify_dispatch

def analyse(header, rows, pid, tid, freq, start, end):
    assert header["kind"] == "header" and header["tid"] == tid
    assert header["clock"] == 1 and header["frequency"] == freq
    assert header["process_status"] == header["events_lost"] == header["buffers_lost"] == 0
    assert header["unsupported"] == header["decode_errors"] == 0, "unsupported/decode errors: " + str((header["unsupported"], header["decode_errors"]))
    assert header["overflow"] is False and not header["mode"] & 2
    assert header["first_qpc"] < start < end < header["last_qpc"]
    assert header["switches"] > 0 and header["readies"] > 0
    assert 0 < len(rows) <= 8192
    assert all(r["kind"] == "event" and r["tid"] == tid for r in rows)
    assert all(type(r["qpc"]) is int and r["qpc"] > 0 for r in rows)
    assert [r["qpc"] for r in rows] == sorted(r["qpc"] for r in rows)
    life = [r for r in rows if r["opcode"] in (1,2,3,4)]
    begins = [r for r in life if r["opcode"] == 1 and r["qpc"] < start]
    ends = [r for r in life if r["opcode"] == 2 and r["qpc"] > end]
    assert begins and ends
    begin, finish = begins[-1], ends[0]
    assert begin["pid"] == finish["pid"] == pid
    assert not any(begin["qpc"] < r["qpc"] < finish["qpc"] for r in life)
    timeline = [r for r in rows if r["opcode"] in (50,136,236)
                and begin["qpc"] < r["qpc"] < finish["qpc"]]
    assert timeline and any(r["qpc"] < start and r["opcode"] in (136,236) for r in timeline)
    assert any(r["qpc"] > end and r["opcode"] in (136,236) for r in timeline)
    assert len({r["qpc"] for r in timeline}) == len(timeline)
    state = "UNKNOWN"
    cursor = start
    totals = dict.fromkeys(("RUNNING","READY","WAITING","UNKNOWN"), 0)
    at_start = None
    for r in timeline:
        qpc, op = r["qpc"], r["opcode"]
        if qpc > end:
            break
        if qpc >= start:
            if at_start is None:
                at_start = state
                assert at_start == "RUNNING"  # actual GUI send marker
            totals[state] += qpc - cursor
            cursor = qpc
        if op == 136:
            assert state != "RUNNING"
            state = "RUNNING"
        elif op == 236:
            assert state in ("RUNNING","UNKNOWN")
            state = {1:"READY",5:"WAITING"}.get(r["old_state"],"UNKNOWN")
        elif op == 50:
            assert r["flags"] & ~7 == 0
            if r["flags"] & 6:
                state = "UNKNOWN"
            elif state == "WAITING":
                state = "READY"
            # Duplicate ready notifications or priority adjustments do not
            # prove a new state when the thread is already running/ready.
    if at_start is None:
        assert state == "RUNNING"
    assert state == "RUNNING"  # actual GUI dispatch marker
    totals[state] += end - cursor
    assert sum(totals.values()) == end-start
    assert totals["UNKNOWN"] == 0
    return {"status":"OBSERVED", "gui_pid":pid, "gui_tid":tid,
            "send_tick":start,"dispatch_tick":end,"frequency":freq,
            "ticks_by_state":totals,
            "ms_by_state":{k:v*1000/freq for k,v in totals.items()},
            "native_completion":"NOT VERIFIED", "root_cause":"NOT VERIFIED"}

def selftest():
    header = dict(kind="header",tid=7,clock=1,frequency=1000,
                  process_status=0,events_lost=0,buffers_lost=0,unsupported=0,
                  decode_errors=0,overflow=False,mode=1,first_qpc=1,last_qpc=500,
                  switches=4,readies=1)
    def row(t,op,pid=0,state=0,flags=0):
        return dict(kind="event",tid=7,qpc=t,opcode=op,pid=pid,old_state=state,flags=flags)
    rows = [row(2,1,9),row(5,136),row(20,236,state=5),row(50,50),
            row(70,136),row(100,236,state=1),row(120,2,9)]
    result=analyse(header,rows,9,7,1000,10,90)
    assert result["ticks_by_state"]==dict(RUNNING=30,READY=20,WAITING=30,UNKNOWN=0)
    cases = (
        (dict(header,events_lost=1), rows,9,7,1000,10,90),
        (header, rows,8,7,1000,10,90),
        (dict(header,frequency=999), rows,9,7,1000,10,90),
        (header, [r for r in rows if r["opcode"]!=136],9,7,1000,10,90),
    )
    for args in cases:
        try:
            analyse(*args)
        except AssertionError:
            continue
        raise AssertionError("invalid scheduling receipt accepted")
    print("F035 scheduling verifier synthetic positive and four negatives PASS")

def main():
    selftest()
    directory, decoder, etl = map(Path,sys.argv[1:4])
    report={"status":"NOT VERIFIED","native_completion":"NOT VERIFIED",
            "root_cause":"NOT VERIFIED"}
    try:
        _, gui, _ = read_receipts(directory/"diagnostic.txt")
        dispatch=gui["f035_dispatch"]
        verify_dispatch(gui,dispatch)
        freq=int(gui["f034"]["frequency"])
        pid=int(gui["f034"]["gui_pid"])
        tid=int(dispatch["gui_tid"])
        start=int(next(m["tick"] for m in gui["f034"]["marks"] if m["event"]=="send_begin"))
        end=int(dispatch["dispatch_tick"])
        path=directory/"target-scheduling.jsonl"
        with path.open("wb") as out, (directory/"target-scheduling-decoder.stderr").open("wb") as err:
            proc=subprocess.run([str(decoder),str(etl),str(tid),str(max(1,start-freq)),
                                 str(end+freq)],stdout=out,stderr=err,timeout=180)
        assert proc.returncode==0
        lines=path.read_text(encoding="utf-8").splitlines()
        assert 1<len(lines)<=8193
        header,*rows=map(json.loads,lines)
        report["header"]=header
        report["retained_rows"]=len(rows)
        report=analyse(header,rows,pid,tid,freq,start,end)
        report.update(request=gui["identity"]["request"],fixture_sha=gui["sha_before"],
                      source_sha=gui["source_sha"],run=gui["f034"]["run"],
                      attempt=gui["f034"]["attempt"],header=header)
    except (AssertionError,KeyError,TypeError,ValueError,OSError,StopIteration,
            subprocess.TimeoutExpired) as exc:
        report["error_type"]=type(exc).__name__
        report["detail"]=str(exc)
        import traceback
        report["failure_line"]=traceback.extract_tb(exc.__traceback__)[-1].lineno
    (directory/"target-scheduling-summary.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    print(json.dumps(report,indent=2))
    return 0 if report["status"]=="OBSERVED" else 1

if __name__=="__main__":
    if sys.argv[1:]==["--selftest"]:
        selftest()
    else:
        sys.exit(main())
