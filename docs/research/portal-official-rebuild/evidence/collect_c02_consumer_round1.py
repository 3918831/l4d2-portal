"""Reproduce consumer round 1 findings from immutable logs; no native calls."""
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'tools'))
import analyze_portal_consumer_probe as consumer
import collect_c02_group_round1_analysis as group

INPUT = ROOT / 'TestLog/官方原理复刻测试/C02/消费者/1'
OUT = Path(__file__).with_name('c02-consumer-round1')


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def counts(values):
    return dict(Counter(values))


def movement_comparison(rows, analysis):
    pairs = defaultdict(lambda: defaultdict(list))
    for e in analysis['movements']:
        if e['kind'] != 'process-movement':
            continue
        raw = rows[e['seq']]
        pairs[raw['cmd'], raw['tick']][raw['domain']].append(e)
    comparable = [v for v in pairs.values() if set(v) == {1, 2} and all(len(x) == 1 for x in v.values())]
    fields = ('origin', 'velocity', 'buttons', 'oldButtons', 'groundHandle', 'stepHeight')
    result = dict(keys=len(pairs),singleInvocationPairs=len(comparable),unpairedOrReplayed=len(pairs)-len(comparable))
    for phase in ('before', 'after'):
        result[phase] = dict(rawDifferences={k:sum(p[1][0][phase][k] != p[2][0][phase][k] for p in comparable) for k in fields},
            rawGroundPairs=counts(f'{p[1][0][phase]["groundHandle"]:08x}/{p[2][0][phase]["groundHandle"]:08x}' for p in comparable),
            buttonXors=counts(str(p[1][0][phase]['buttons'] ^ p[2][0][phase]['buttons']) for p in comparable),
            oldButtonXors=counts(str(p[1][0][phase]['oldButtons'] ^ p[2][0][phase]['oldButtons']) for p in comparable))
    result['groundHandleInterpretation'] = 'Raw domain-local handles differ. Per current SDK entry mask 0xfff both noninvalid values identify entry 0; this is not raw handle equality or a new native ABI proof.'
    return result


def summarize_consumers(rows, report):
    result = {}
    for domain in ('server', 'client'):
        ps = [p for p in report['positions'] if p['domain'] == domain]
        gs = [g for g in report['grounds'] if g['domain'] == domain]
        pseq, gseq = {p['seq'] for p in ps}, {g['seq'] for g in gs}
        pc = [p for p in report['groupCandidates']['positions'] if p['seq'] in pseq]
        gc = [g for g in report['groupCandidates']['grounds'] if g['seq'] in gseq]
        result[domain] = dict(
            position=dict(count=len(ps),originalBlocked=sum(p['l4d2Blocked'] is True for p in ps),
                rawTraceStates=counts(group.state(rows[p['seq']]['d'][29:50]) for p in ps),
                maskPairs=counts(f'{p["queryMask"]:08x}/{p["returnMask"]:08x}' for p in ps),
                returnedHandles=counts(f'{p["returnedHandle"]:08x}' for p in ps),
                candidates=counts(p['status'] for p in pc),
                candidateGaps=counts(gap for p in pc for gap in p['gaps']),
                conditionalPredicateMismatchByScenario={s:sum(s in p['scenarios'] and p['scenarios'][s]['l4d2BlockedBeforeFollowup'] != p['scenarios'][s]['portalBlockedBeforeFollowup'] for p in pc) for s in consumer.gc.SCENARIOS}),
            ground=dict(count=len(gs),quadrants=counts(str(g['quadrants']) for g in gs),
                restoreRawWords=counts(str(rows[g['seq']]['d'][64]) for g in gs),
                originalFullHullInputStates=counts(group.state(rows[g['seq']]['d'][20:41]) for g in gs),
                originalQuadrantStates=counts(group.state(rows[q]['d'][29:50]) for g in gs for q in g['querySeqs']),
                boundaryGroundPairs=counts(f'{g["groundBefore"]:08x}/{g["groundAfter"]:08x}' for g in gs),
                candidates=counts(g['status'] for g in gc),candidateGaps=counts(gap for g in gc for gap in g['gaps']),
                candidateStates=counts(group.state(g['trace']) for g in gc if g['trace'] is not None),
                candidateFinalNormals=counts(str(group.p.trace(g['trace'])['normal']) for g in gc if g['trace'] is not None),
                candidateEntityNonzero=sum(bool(g['trace'][19]) for g in gc if g['trace'] is not None),
                interpretation='A nonzero copied candidate entity (legacy report field supportEntity) does not prove support; normal and the later consumer still decide.'))
    return result


def main():
    inputs = {p.name:sha(p) for p in sorted(INPUT.iterdir()) if p.is_file()}
    pairs = sorted(INPUT.glob('*.groups.jsonl'))
    assert len(pairs) == 1, 'Expected the one delivered pair; re-evaluate if new files were added'
    path = pairs[0]
    grouped = group.p.v.read(path)
    rows = group.p.v.read(path.parent / grouped[0]['movementFile'])
    report = consumer.analyze(rows, grouped)
    movement = consumer.m.analyze(rows)
    details = group.capture(path)
    main_log = (INPUT / 'portal_l4d2_traversal.log').read_text(encoding='utf-8-sig')
    timeline = [dict(line=n,text=line) for n,line in enumerate(main_log.splitlines(),1)
                if re.search(r'\[Portal(?:ConsumerProbe|MovementProbe|GroupProbe)\]',line)]
    first_failure = next(x['line'] for x in timeline if 'preparation incomplete' in x['text'])
    starts = [x for x in timeline if '[PortalMovementProbe] starting:' in x['text']]
    successful = [x for x in timeline if '[PortalMovementProbe] started schema=' in x['text']]
    assert len(starts) == 4 and len(successful) == 1
    assert not any(x['line'] > first_failure for x in successful), 'A later restart succeeded; reassess diagnosis'
    last_frames = {}
    for n,line in enumerate(main_log.splitlines(),1):
        if n >= first_failure:
            break
        match = re.search(r'\[RuntimeOracle\].*portal=(blue|orange).*hit=\(([^)]+)\) normal=\(([^)]+)\)',line)
        if match:
            last_frames[match[1]] = dict(line=n,hit=match[2],normal=match[3])
    selected = ('schema','build','epoch','reason','quality','issues','missingCoverage','stateGaps','events',
                'counts','losses','unscopedQueries','sharedCommands','bboxCoverage','unverifiedStages')
    result = dict(schema='c02-consumer-round1-summary-1',inputs=inputs,build=rows[0]['build'],map=grouped[0]['map'],
        captureWindowSeconds=(max(e['end'] for e in rows[1:-1])-min(e['begin'] for e in rows[1:-1]))/rows[0]['frequency'],
        movement={k:movement[k] for k in selected},movementComparison=movement_comparison(rows,movement),
        consumerQuality=report['quality'],originalQuality=report['originalQuality'],consumerIssues=report['issues'],
        consumers=summarize_consumers(rows,report),groupValidation=dict(report['groupCandidates']['validation']),
        commandTimeline=timeline,startAttempts=len(starts),successfulStarts=len(successful),failureLine=first_failure,
        lastPlacementBeforeFailure=last_frames,replacementApproved=False,
        limits=['one successful wall capture only','failed preparation has no dumped mesh or native failure stage',
                'no real supporting quadrant, position overlap or remote final winner','C04 unchanged'])
    # Detailed differences already live in group-analysis; keep the summary compact.
    result['groupValidation'].pop('differences', None)
    OUT.mkdir(exist_ok=True)
    for name,value in [('consumer-analysis.json',report),('group-analysis.json',details),('summary.json',result)]:
        (OUT/name).write_text(json.dumps(value,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    assert inputs == {p.name:sha(p) for p in sorted(INPUT.iterdir()) if p.is_file()}, 'Input log changed'
    print(json.dumps(dict(events=movement['events'],consumerQuality=report['quality'],startAttempts=len(starts),
        successfulStarts=len(successful),consumers=result['consumers'],movementComparison=result['movementComparison'],
        lastPlacementBeforeFailure=last_frames),ensure_ascii=False,indent=2))


if __name__ == '__main__':
    main()
