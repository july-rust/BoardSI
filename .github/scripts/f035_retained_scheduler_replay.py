"""Replay retained F035 target scheduler records; partial evidence, not qualification."""
import copy
import hashlib
import json
import sys
import zipfile
from pathlib import Path


def analyse(h, rows, pid, tid, freq, start, flush, end):
    assert h['kind'] == 'header' and h['tid'] == tid
    assert h['clock'] == 1 and h['frequency'] == freq
    assert h['process_status'] == h['events_lost'] == h['buffers_lost'] == 0
    assert h['unsupported'] == h['decode_errors'] == 0 and h['overflow'] is False
    assert not h['mode'] & 2 and h['first_qpc'] < start < flush < end < h['last_qpc']
    assert 0 < len(rows) <= 8192 and h['switches'] > 0 and h['readies'] > 0
    assert all(r['kind'] == 'event' and r['tid'] == tid and type(r['qpc']) is int for r in rows)
    assert [r['qpc'] for r in rows] == sorted(r['qpc'] for r in rows)
    life = [r for r in rows if r['opcode'] in (1, 2, 3, 4)]
    assert len(life) == 2 and [r['opcode'] for r in life] == [1, 2]
    assert life[0]['pid'] == life[1]['pid'] == pid
    assert life[0]['qpc'] < start < end < life[1]['qpc']
    ev = [r for r in rows if r['opcode'] in (50, 136, 236) and life[0]['qpc'] < r['qpc'] < life[1]['qpc']]
    before = max(i for i,r in enumerate(ev) if r['qpc'] < start and r['opcode'] in (136,236))
    after = min(i for i,r in enumerate(ev) if r['qpc'] > end and r['opcode'] in (136,236))
    target = ev[before:after+1]
    assert target[0]['opcode'] == 136 and target[-1]['opcode'] == 236
    assert len({r['qpc'] for r in target}) == len(target)
    assert all(r['version'] == (2 if r['opcode']==50 else 4) for r in target)
    assert all(r['flags'] == 0 for r in target)
    # Only uniquely ordered, bracketed target intervals contribute. Preserve
    # unclassified switch-out states rather than treating them as ready/waiting.
    state = 'SCHEDULED'; cursor = target[0]['qpc']
    buckets = {name:dict.fromkeys(('SCHEDULED','READY','WAITING','UNKNOWN'),0)
               for name in ('send_to_dispatch','flush_to_dispatch')}
    for r in target[1:]:
        t, op = r['qpc'], r['opcode']
        for name, lo in (('send_to_dispatch',start),('flush_to_dispatch',flush)):
            buckets[name][state] += max(0,min(t,end)-max(cursor,lo))
        if op == 236:
            assert state == 'SCHEDULED'
            state = {1:'READY',5:'WAITING'}.get(r['old_state'],'UNKNOWN')
        elif op == 136:
            assert state != 'SCHEDULED'
            state = 'SCHEDULED'
        else:
            if state == 'WAITING': state = 'READY'
        cursor = t
    for name,lo in (('send_to_dispatch',start),('flush_to_dispatch',flush)):
        assert sum(buckets[name].values()) == end-lo
    return {'status':'PARTIAL_OBSERVATION','native_completion':'NOT VERIFIED',
            'root_cause':'NOT VERIFIED','full_qualification':False,
            'anchor_ticks':[target[0]['qpc'],target[-1]['qpc']],
            'retained_rows':len(rows),'bracketed_rows':len(target),
            'outside_bracket_timestamp_ties':len(ev)-len({r['qpc'] for r in ev}),
            'ticks':buckets,'ms':{k:{s:v*1000/freq for s,v in d.items()} for k,d in buckets.items()}}


def replay(path, expected_sha):
    assert hashlib.sha256(path.read_bytes()).hexdigest() == expected_sha
    with zipfile.ZipFile(path) as z:
        h,*rows = map(json.loads,z.read('target-scheduling.jsonl').splitlines())
        log = z.read('diagnostic.txt').decode('utf-8-sig')
        def one(prefix):
            parts=log.split(prefix+' '); assert len(parts)==2
            return json.JSONDecoder().raw_decode(parts[1])[0]
        g,w=one('F032 target page timing evidence'),one('F033 Worker timing evidence')
        meta=json.loads(z.read('run-meta.json').decode('utf-8-sig'))
        assert g['source_sha']==w['source_sha']==meta['source_sha']
        assert g['sha_before']==g['sha_after']==w['sha256']==meta['shared_fixture_sha']==meta['shared_fixture_after_sha']
        assert g['sequence']==3 and g['offset']==5000 and g['parent_index']==0
        for key in ('request','response_request','category','offset','rows','response_bytes','worker_pid'):
            assert g['identity'][key]==w[key]
        assert w['request']==w['response_request'] and w['rows']==128 and w['response_bytes']==24130
        for key in ('frequency','gui_pid','response_digest','run','attempt','job','runner'):
            assert g['f034'][key]==w['f034'][key]
        assert g['f034']['run']==meta['run'] and g['f034']['attempt']==meta['attempt']
        d=g['f035_dispatch']; assert d['matched'] is True and d['native_completion']=='NOT VERIFIED'
        assert d['event']=='QEvent::WinEventAct'
        m={r['event']:int(r['tick']) for r in g['f034']['marks']}; n={r['event']:int(r['tick']) for r in w['f034']['marks']}
        assert m['send_begin']<n['flush_end']<int(d['dispatch_tick'])<=m['ready_read']<=int(d['callback_tick'])<=m['first_collect']
        args=(h,rows,int(g['f034']['gui_pid']),int(d['gui_tid']),int(g['f034']['frequency']),m['send_begin'],n['flush_end'],int(d['dispatch_tick']))
        result=analyse(*args)
        # Reject lost trace, wrong identity/clock, missing switches, ambiguous target timestamps.
        tests=[(dict(h,events_lost=1),rows,*args[2:]),(h,rows,args[2]+1,*args[3:]),
               (dict(h,frequency=h['frequency']+1),rows,*args[2:]),
               (h,[r for r in rows if r['opcode'] not in (136,236)],*args[2:])]
        altered=copy.deepcopy(rows); index=next(i for i,r in enumerate(altered) if args[5]<r['qpc']<args[7]); altered.insert(index,dict(altered[index]));tests.append((h,altered,*args[2:]))
        for test in tests:
            try: analyse(*test)
            except (AssertionError,ValueError,KeyError): continue
            raise AssertionError('invalid trace accepted')
        result.update(artifact_sha256=expected_sha,source_sha=g['source_sha'],run=meta['run'],request=w['request'],negative_tests=len(tests))
        return result

if __name__=='__main__':
    print(json.dumps(replay(Path(sys.argv[1]),sys.argv[2]),indent=2))
