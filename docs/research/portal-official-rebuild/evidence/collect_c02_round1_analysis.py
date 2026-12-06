"""Reproduce C02 round-one findings without modifying captures or runtime code."""
from collections import Counter, defaultdict
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[4]
INPUT = ROOT / 'TestLog/官方原理复刻测试/C02/1'
spec = importlib.util.spec_from_file_location('c02', ROOT / 'tools/analyze_portal_query_comparison.py')
c02 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(c02)
c03 = c02._movement


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def floats(words):
    return list(struct.unpack('<' + 'f' * len(words), struct.pack('<' + 'I' * len(words), *words)))


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def count(values):
    return dict(sorted(Counter(str(v) for v in values).items()))


def stats(values):
    a = sorted(values)
    if not a:
        return None
    return dict(n=len(a), min=a[0], median=a[(len(a)-1)//2],
                p95=a[math.ceil(len(a)*.95)-1], p99=a[math.ceil(len(a)*.99)-1],
                max=a[-1], mean=sum(a)/len(a))


def bounds(values):
    return dict(min=[min(v[i] for v in values) for i in range(3)],
                max=[max(v[i] for v in values) for i in range(3)]) if values else None


CALLERS = {
    1: ({0xf56c4, 0xf56e3}, {0xf5777, 0xf579e}, {0xf5191, 0xf5268, 0xf533a, 0xf540f}, {0xf5835}),
    2: ({0xff454, 0xff473}, {0xff507, 0xff52e}, {0x101011, 0x1010e8, 0x1011ba, 0x10128f}, {0xff655}),
}


def role(e, header):
    rva = e['caller'] - header['server' if e['domain'] == 1 else 'client']
    return next((r for r, callers in enumerate(CALLERS[e['domain']]) if rva in callers), 4)


def region_test(e, header):
    d = e['d']
    if e['valid'] & 41 != 41:
        return ['invalid-payload']
    if d[16] or (d[17] & 255) > 1 or ((d[17] >> 8) & 255) > 1:
        return ['unsupported-ray']
    start, delta, extent, offset = (floats(d[a:a+3]) for a in (0, 4, 12, 8))
    bad = []
    for i in range(3):
        if not all(math.isfinite(v[i]) for v in (start, delta, extent, offset)) or extent[i] < 0:
            return ['invalid-ray']
        a = f32(start[i] - f32(header['center'][i]))
        z = f32(a + delta[i])
        if not math.isfinite(z):
            return ['invalid-ray']
        if f32(min(a, z) - extent[i]) < -header['half'][i] or f32(max(a, z) + extent[i]) > header['half'][i]:
            bad.append('xyz'[i])
    return bad


def detail(e, header):
    d = e['d']
    return dict(seq=e['seq'], line=e['seq']+1, cmd=e['cmd'], tick=e['tick'], domain=e['domain'],
                callerRva=hex(e['caller'] - header['server' if e['domain'] == 1 else 'client']),
                start=floats(d[:3]), delta=floats(d[4:7]), offset=floats(d[8:11]),
                extents=floats(d[12:15]), mask=hex(d[20]), trace=c02.decode(d[29:50]))


lines = (INPUT / 'portal_l4d2_traversal.log').read_text(encoding='utf-8-sig').splitlines()
report = dict(
    inputDirectory=INPUT.relative_to(ROOT).as_posix(),
    inputs=[dict(file=p.name, bytes=p.stat().st_size, sha256=sha(p)) for p in sorted(INPUT.iterdir()) if p.is_file()],
    analysisSources=[dict(file=p.relative_to(ROOT).as_posix(), sha256=sha(p)) for p in (
        Path(__file__).resolve(), ROOT/'tools/analyze_portal_query_comparison.py',
        ROOT/'tools/analyze_portal_movement_probe.py', ROOT/'src/Portal/PortalQueryComparisonPolicy.cpp',
        ROOT/'src/Portal/PortalQueryComparison.cpp')],
    timeline=[dict(line=i, text=s) for i, s in enumerate(lines, 1) if any(k in s for k in (
        '[PortalMovementProbe]', '[PortalQueryProbe]', '[PortalBsp][QueryInit]',
        '[PortalBsp][Phase1Status]', '[PortalFileLog] build'))],
    userFeedback='No additional subjective performance or movement report supplied with this round.',
    captures=[])
manifest_path = ROOT / '.superpowers/artifacts/c02-startup-fix-2026-10-23/manifest.json'
manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
report['frozenCandidate'] = dict(build=manifest['buildId'], branch=manifest['branch'], head=manifest['head'],
    bspBranch=manifest['bspBranchUnchanged'], manifestSha256=sha(manifest_path), inputsChecked=len(manifest['inputs']),
    mismatches=[i['path'] for i in manifest['inputs'] if sha(ROOT/i['path']) != i['sha256']])
assert not report['frozenCandidate']['mismatches']

for path in sorted(INPUT.glob('*.c02.jsonl')):
    rows = c02.read(path)
    h, footer = rows[0], rows[-1]
    samples = rows[1:-1]
    movement_path = INPUT / h['movementFile']
    movement = c02.read(movement_path)
    mh, mf = movement[0], movement[-1]
    events = movement[1:-1]
    validated = c02.analyze(rows, movement)
    mv = c03.analyze(movement)
    assert h['build'] == 'pe-6ADB7B95' and validated['quality'] == 'complete'
    by = {e['seq']: e for e in events}
    ancestors = {}
    for e in events:
        ancestors[e['seq']] = ancestors.get(e['parent'], []) + ([e['parent']] if e['parent'] else [])
    natural = [e for e in events if e['kind'] in (9, 13)
               and any(by[n]['kind'] == 1 for n in ancestors[e['seq']])
               and not any(by[n]['kind'] in (9, 13) for n in ancestors[e['seq']])]
    by_role = defaultdict(list)
    seen, selected = [0]*10, [0]*10
    selections = Counter()
    decisions = {}
    predicted = []
    for e in natural:
        r = role(e, mh)
        k = (e['domain']-1)*5+r
        seen[k] += 1
        outside = region_test(e, h)
        if outside:
            outcome = 'outsideOrUnsupported'
        elif selected[k] >= 128:
            outcome = 'limit'
        elif r != 3 and (seen[k]-1) % 8:
            outcome = 'stride'
        else:
            outcome = 'sample'
            selected[k] += 1
            predicted.append(e['seq'])
        selections[outcome] += 1
        decisions[e['seq']] = outcome
        by_role[e['domain'], r].append((e, outside, outcome))
    assert seen == footer['eligibleByRole'], (h['epoch'], 'seen mismatch', seen)
    assert selected == footer['selectedByRole'], (h['epoch'], 'selected mismatch', selected)
    assert predicted == [e['seq'] for e in samples], (h['epoch'], 'sample sequence mismatch')
    for key in ('outsideOrUnsupported', 'stride', 'limit'):
        assert selections[key] == footer[key]

    cap = dict(file=path.name, movementFile=movement_path.name, header=h, footer=footer,
               validation={k: v for k, v in validated.items() if k != 'differences'},
               movement=dict(events=len(events), footer=mf, quality=mv['quality'], issues=mv['issues'],
                             missingCoverage=mv['missingCoverage'], counts=mv['counts'],
                             sharedCommands=mv['sharedCommands'], bboxCoverage=mv['bboxCoverage'],
                             stateGaps=mv['stateGaps']),
               sampleSpanSeconds=(max(e['end'] for e in events)-min(e['begin'] for e in events))/mh['frequency'],
               samplerReplayExact=True, naturalMovementQueries=len(natural), roleCoverage={}, differences=[],
               modelIds=sorted({m['brush'] for e in samples for m in e['models']}),
               nativeModelQueries=sum(len(e['models']) for e in samples),
               comparisonMicroseconds=stats(e['elapsed']*1e6/h['frequency'] for e in samples),
               masks=count(hex(e['mask']) for e in samples),
               sampleExtents=count(tuple(floats(e['ray'][12:15])) for e in samples))
    for (domain, r), items in sorted(by_role.items()):
        group = dict(natural=len(items), decisions=count(x[2] for x in items),
                     outsideAxes=count('+'.join(x[1]) for x in items if x[1]),
                     callers=count(hex(e['caller']-mh['server' if domain == 1 else 'client']) for e, _, _ in items),
                     referenceOriginBounds=bounds([list(map(sum, zip(floats(e['d'][:3]), floats(e['d'][8:11])))) for e, _, _ in items]),
                     extents=count(tuple(floats(e['d'][12:15])) for e, _, _ in items),
                     originalHits=sum(c02.decode(e['d'][29:50])['fraction'] < 1 for e, _, _ in items),
                     originalOverlap=sum(c02.decode(e['d'][29:50])['startsolid'] or c02.decode(e['d'][29:50])['allsolid'] for e, _, _ in items))
        if r in (2, 4):
            group['examples'] = [dict(**detail(e, mh), exclusion=outside, selection=outcome)
                                 for e, outside, outcome in items[:4]]
        if r == 2:
            # Counterfactual only: removes the region gate, preserving observed caller order.
            # This exposes four-call periodicity versus a shared stride of eight.
            group['counterfactualAllInsideStride8Callers'] = count(
                hex(e['caller']-mh['server' if domain == 1 else 'client']) for e, _, _ in items[::8])
            group['delta'] = count(tuple(floats(e['d'][4:7])) for e, _, _ in items)
        group['sampledCallers'] = count(hex(e['caller']-mh['server' if domain == 1 else 'client'])
                                       for e, _, outcome in items if outcome == 'sample')
        cap['roleCoverage'][f'{domain}:{c02.ROLES[r]}'] = group

    hit_samples = []
    exact_raw = 0
    primary = defaultdict(list)
    extras = Counter()
    nearest_ties = []
    for index, e in enumerate(samples, 2):
        w, l = c02.decode(e['world']), c02.decode(e['nearest'])
        exact_raw += e['world'] == e['original']
        for key in ('fraction', 'left'):
            primary[key].append(abs(w[key]-l[key]))
        for key in ('start', 'end'):
            primary[key].append(max(abs(a-b) for a, b in zip(w[key], l[key])))
        if w['fraction'] < 1 and l['fraction'] < 1 and not w['startsolid'] and not l['startsolid']:
            hit_samples.append(e)
            primary['normal'].append(max(abs(a-b) for a, b in zip(w['normal'], l['normal'])))
            primary['planeDistanceHitOnly'].append(abs(w['distance']-l['distance']))
            for key in ('distance', 'surfaceProps', 'surfaceFlags'):
                extras[key] += w[key] != l[key]
            tied = [dict(brush=m['brush'], trace=c02.decode(m['trace'])) for m in e['models']
                    if c02.decode(m['trace'])['fraction'] == l['fraction']]
            if len(tied) > 1:
                nearest_ties.append(dict(seq=e['seq'], brushes=[m['brush'] for m in tied],
                                         contents=[hex(m['trace']['contents']) for m in tied]))
        fields = c02.difference(w, l)
        if fields:
            cap['differences'].append(dict(sidecarLine=index, seq=e['seq'], cmd=e['cmd'], tick=e['tick'],
                domain=e['domain'], role=c02.ROLES[e['role']], fields=fields, selected=e['selected'],
                original=c02.decode(e['original']), world=w, nearest=l, ray=detail(by[e['seq']], mh),
                chain=[dict(seq=n, kind=c03.KINDS[by[n]['kind']]) for n in ancestors[e['seq']]],
                hitModels=[dict(brush=m['brush'], trace=c02.decode(m['trace'])) for m in e['models']
                           if c02.decode(m['trace'])['fraction'] < 1]))
    cap['comparisonDetails'] = dict(originalWorldTrace84Exact=exact_raw,
        worldHits=sum(c02.decode(e['world'])['fraction']<1 for e in samples),
        localHits=sum(c02.decode(e['nearest'])['fraction']<1 for e in samples),
        worldNormals=count(tuple(c02.decode(e['world'])['normal']) for e in hit_samples),
        absoluteDeltas={k: stats(v) for k, v in primary.items()},
        hitMetadataDifferent=dict(extras), nearestTies=nearest_ties,
        rawPointerIdentityNotEquivalence=True)

    roots = defaultdict(list)
    for e in events:
        if e['kind'] == 1:
            roots[e['domain'], e['cmd'], e['tick']].append(e)
    pairs = []
    for (d, cmd, tick), s in roots.items():
        client = roots.get((2, cmd, tick), [])
        if d == 1 and len(s) == len(client) == 1:
            pairs.append((s[0], client[0]))
    cap['movement']['oneToOneProcessPairs'] = len(pairs)
    cap['movement']['originVelocityDifferences'] = [dict(cmd=s['cmd'], tick=s['tick'], serverSeq=s['seq'], clientSeq=c['seq'])
        for s, c in pairs if any(floats(s['d'][a:a+6]) != floats(c['d'][a:a+6]) for a in (1, 17))]
    cap['movement']['processOriginBounds'] = {str(d): bounds([floats(e['d'][1:4]) for e in events if e['kind']==1 and e['domain']==d]) for d in (1,2)}
    cap['movement']['commandsWithRepeatedProcess'] = sum(len(es)>1 for es in roots.values())
    cap['movement']['outerQueryKindCounts'] = count(c03.KINDS[e['kind']] for e in natural)
    cap['movement']['nestedEngineQueryCount'] = sum(e['kind'] in (9,13) and any(by[n]['kind'] in (9,13) for n in ancestors[e['seq']]) for e in events)
    bbox_items = [e for e in events if e['kind'] == 8]
    bbox_queries = defaultdict(list)
    for query in natural:
        for parent in ancestors[query['seq']]:
            if by[parent]['kind'] == 8:
                bbox_queries[parent].append(query)
    cap['movement']['bboxTrace84ExactMatches'] = sum(
        len(children := bbox_queries[e['seq']]) == 1
        and children[0]['d'][29:50] == e['d'][29:50] for e in bbox_items)
    report['captures'].append(cap)

report['totals'] = dict(
    captures=len(report['captures']), samples=sum(c['footer']['records'] for c in report['captures']),
    movementEvents=sum(c['movement']['events'] for c in report['captures']),
    naturalMovementQueries=sum(c['naturalMovementQueries'] for c in report['captures']),
    nativeModelQueries=sum(c['nativeModelQueries'] for c in report['captures']),
    created=sum(c['footer']['created'] for c in report['captures']),
    destroyed=sum(c['footer']['destroyed'] for c in report['captures']),
    differences=sum(len(c['differences']) for c in report['captures']),
    originalWorldTrace84Exact=sum(c['comparisonDetails']['originalWorldTrace84Exact'] for c in report['captures']),
    processPairs=sum(c['movement']['oneToOneProcessPairs'] for c in report['captures']),
    processOriginVelocityDifferences=sum(len(c['movement']['originVelocityDifferences']) for c in report['captures']),
    replacementApproved=False)
report['totals']['roles'] = {
    role_name: dict(natural=sum(v['natural'] for c in report['captures'] for k, v in c['roleCoverage'].items() if k.endswith(':'+role_name)),
                    sampled=sum(v['decisions'].get('sample', 0) for c in report['captures'] for k, v in c['roleCoverage'].items() if k.endswith(':'+role_name)))
    for role_name in c02.ROLES}
output = Path(__file__).with_name('c02-round1-analysis.json')
output.write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
print(json.dumps(report['totals'], ensure_ascii=False, indent=2))
for c in report['captures']:
    print(json.dumps(dict(epoch=c['header']['epoch'], seconds=c['sampleSpanSeconds'],
        samplerReplayExact=c['samplerReplayExact'], timing=c['comparisonMicroseconds'],
        bboxTrace84ExactMatches=c['movement']['bboxTrace84ExactMatches']), ensure_ascii=False, indent=2))
