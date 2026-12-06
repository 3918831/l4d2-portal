"""Reproduce the C02 round2 report from untouched captures and frozen source."""
import collections
import hashlib
import json
import math
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'tools'))
import analyze_portal_query_comparison as q
import analyze_portal_movement_probe as m

INPUT = ROOT / 'TestLog/官方原理复刻测试/C02/2'
PACKAGE = ROOT / '.superpowers/artifacts/c02-coverage-snapshot-2026-10-24'
sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
manifest = json.loads((PACKAGE / 'manifest.json').read_text(encoding='utf-8-sig'))
assert manifest['buildId'] == 'pe-6ADB8A12'
for item in manifest['inputs']:
    assert sha(ROOT / item['path']) == item['sha256'], item['path']

def counts(items):
    return dict(collections.Counter(str(x) for x in items))

def stats(items):
    values = sorted(items)
    if not values:
        return dict(n=0)
    return dict(n=len(values), minimum=values[0], maximum=values[-1], total=sum(values),
                mean=sum(values)/len(values), p50=values[(len(values)-1)//2],
                p95=values[math.ceil(len(values)*.95)-1], p99=values[math.ceil(len(values)*.99)-1])

def point_delta(a, b):
    return max(abs(x-y) for x, y in zip(a, b))

def ray(words):
    return dict(start=q.floats(words[:3]), delta=q.floats(words[4:7]),
                offset=q.floats(words[8:11]), extents=q.floats(words[12:15]),
                axis=words[16], isRay=words[17]&255, isSwept=(words[17]>>8)&255)

def reference_general_brush_clip(words, planes):
    """Narrow diagnostic of the cited general-brush formula, NOT L4D2 execution.

    This case has a swept hull, zero axis, and starts outside. Do not use this
    diagnostic as a complete collision implementation or for overlap acceptance.
    """
    p=ray(words); f=q.f32
    assert not p['isRay'] and p['isSwept'] and not p['axis']
    end=[f(a+b) for a,b in zip(p['start'],p['delta'])]
    dot=lambda a,b:f(f(f(a[0]*b[0])+f(a[1]*b[1]))+f(a[2]*b[2]))
    enter,leave=-1.0,1.0; lead=leave_side=None; crossing=[]
    start_out=False
    for i,plane in enumerate(planes):
        n=plane[:3]; dist=f(plane[3]+dot(list(map(abs,n)),p['extents']))
        a=f(dot(p['start'],n)-dist); b=f(dot(end,n)-dist)
        start_out|=a>0
        if a>0 and b>0:
            return dict(hit=False,reason='both-endpoints-outside',plane=i,d1=a,d2=b)
        if a<=0 and b<=0:continue
        if a>b:
            t=f(max(f(a-.03125),0.0)/f(a-b))
            if t>enter:enter,lead=t,i
            crossing.append(dict(plane=i,kind='enter',fraction=t,d1=a,d2=b))
        else:
            t=f(f(a+.03125)/f(a-b))
            if t<leave:leave,leave_side=t,i
            crossing.append(dict(plane=i,kind='leave',fraction=t,d1=a,d2=b))
    assert start_out,'overlap cases intentionally outside this diagnostic'
    return dict(hit=enter<leave and enter>-1,enter=enter,leave=leave,enterPlane=lead,leavePlane=leave_side,crossings=crossing)

report = dict(inputDirectory=INPUT.relative_to(ROOT).as_posix(),
              inputs=[dict(file=p.name, bytes=p.stat().st_size, sha256=sha(p)) for p in sorted(INPUT.iterdir()) if p.is_file()],
              analysisSources=[dict(file=p.relative_to(ROOT).as_posix(), sha256=sha(p)) for p in
                  (Path(__file__), ROOT/'tools/analyze_portal_query_comparison.py', ROOT/'tools/analyze_portal_movement_probe.py')],
              candidateManifestSha256=sha(PACKAGE/'manifest.json'), verifiedCandidateInputs=len(manifest['inputs']),
              userObservation='测试过程一切正常', captures=[])
main_log=(INPUT/'portal_l4d2_traversal.log').read_text(encoding='utf-8-sig')
report['timeline']=[dict(line=i, text=line) for i,line in enumerate(main_log.splitlines(),1)
    if any(tag in line for tag in ('build id=', '[Phase1Status]', '[PortalQueryProbe] prepared',
        '[PortalQueryProbe] started','[PortalQueryProbe] saved','[PortalMovementProbe] saved'))]
report['referenceFormulaSources']=[dict(file=p.relative_to(ROOT).as_posix(),sha256=sha(p)) for p in
    (ROOT/'Reference Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp',
     ROOT/'Reference Code/CSGO-Source-Code/cstrike15_src/public/coordsize.h')]
for path in sorted(INPUT.glob('*.c02.jsonl')):
    rows=q.read(path); h,end=rows[0],rows[-1]
    geometry={g['brush']:g for g in rows if g.get('type')=='geometry'}
    samples=[e for e in rows if e.get('type')=='query']
    movement_path=INPUT/h['movementFile']; movement=q.read(movement_path)
    mh,mf=movement[0],movement[-1]; events=movement[1:-1]
    result=q.analyze(rows,movement); mv=m.analyze(movement)
    assert result['quality']=='complete' and mv['quality']=='complete'
    assert h['build']==manifest['buildId'] and h['reason']=='console'
    assert all(e['guards'] and e['originalUnchanged'] and e['rayUnchanged'] for e in samples)
    by={e['seq']:e for e in events}; chains={}
    for e in events:
        chains[e['seq']]=chains.get(e['parent'],[])+([e['parent']] if e['parent'] else [])
    natural=[e for e in events if e['kind'] in (9,13)
             and any(by[n]['kind']==1 for n in chains[e['seq']])
             and not any(by[n]['kind'] in (9,13) for n in chains[e['seq']])]
    site=lambda e:q.site_for(e['domain'],e['caller']-mh['server' if e['domain']==1 else 'client'])
    cap=dict(file=path.name, header=h, footer=end,
        validation={k:v for k,v in result.items() if k not in ('differences','runtimeCounters')},
        movement={k:mv[k] for k in ('events','quality','issues','losses','counts','sharedCommands','bboxCoverage','stateGaps','missingCoverage')},
        seconds=(max(e['end'] for e in events)-min(e['begin'] for e in events))/mh['frequency'],
        naturalMovementQueries=len(natural), samplerReplayExact=True, siteCoverage={},
        geometry=list(geometry.values()), nativeQueries=sum(len(e['models']) for e in samples),
        timingMicroseconds=stats(e['elapsed']*1e6/h['frequency'] for e in samples),
        differences=[], originalWorldDifferences=[], masks=counts(hex(e['mask']) for e in samples))
    for c in end['sites']:
        d,s=c['domain'],c['site']
        es=[e for e in natural if e['domain']==d and site(e)==s]
        traces=[q.decode(e['d'][29:50]) for e in es]
        cap['siteCoverage'][f'{d}:{q.SITES[s]}']=dict(**c, originalHits=sum(t['fraction']<1 for t in traces),
            originalOverlap=sum(t['startsolid'] or t['allsolid'] for t in traces),
            insideOriginalHits=sum(q.eligibility(e,h)=='inside' and t['fraction']<1 for e,t in zip(es,traces)),
            masks=counts(hex(e['d'][20]) for e in es))
    primary=collections.defaultdict(list); metadata=collections.Counter()
    world_hits=local_hits=raw_equal=normal_floor=normal_wall=normal_slope=0
    local_plane_end=[]; ties=[]
    for line,e in enumerate(rows,1):
        if e.get('type')!='query':continue
        o,w,l=(q.decode(e[k]) for k in ('original','world','nearest'))
        raw_equal+=e['original']==e['world']; world_hits+=w['fraction']<1; local_hits+=l['fraction']<1
        primary['fraction'].append(abs(w['fraction']-l['fraction']))
        for key in ('start','end'):primary[key].append(point_delta(w[key],l[key]))
        if w['fraction']<1 and l['fraction']<1:
            primary['normal'].append(point_delta(w['normal'],l['normal']))
            primary['planeDistance'].append(abs(w['distance']-l['distance']))
            for key in ('distance','surfaceProps','surfaceFlags','entity'):metadata[key]+=w[key]!=l[key]
            normal_floor+=w['normal'][2]>=.99
            normal_wall+=abs(w['normal'][2])<.01
            normal_slope+=.01<=abs(w['normal'][2])<.99
            local_plane_end.append(abs(l['distance']-sum(a*b for a,b in zip(l['normal'],l['end']))))
            equal=[model['brush'] for model in e['models'] if q.decode(model['trace'])['fraction']==l['fraction']]
            if len(equal)>1:ties.append(dict(seq=e['seq'],selected=e['selected'],brushes=equal))
        a,b=q.difference(w,l),q.difference(o,w)
        if not a and not b:continue
        detail=dict(line=line,seq=e['seq'],cmd=e['cmd'],tick=e['tick'],domain=e['domain'],site=q.SITES[e['site']],
            mask=hex(e['mask']),fields=a,originalWorldFields=b,selected=e['selected'],
            original=o,world=w,local=l,ray=ray(e['ray']),rawRay=e['ray'],
            chain=[dict(seq=n,kind=m.KINDS[by[n]['kind']]) for n in chains[e['seq']]],
            models=[dict(brush=model['brush'],trace=q.decode(model['trace'])) for model in e['models'] if q.decode(model['trace'])['fraction']<1],
            maxEndDelta=point_delta(w['end'],l['end']))
        if a:cap['differences'].append(detail)
        if b:cap['originalWorldDifferences'].append(detail)
    cap['comparison']=dict(originalWorldTrace84Exact=raw_equal,worldHits=world_hits,localHits=local_hits,
        worldHitNormals=dict(floor=normal_floor,wall=normal_wall,slope=normal_slope),
        absoluteDeltas={k:stats(v) for k,v in primary.items()},hitMetadataDifferent=dict(metadata),
        localPlaneMinusDotNormalEnd=stats(local_plane_end),nearestTies=ties)
    roots=collections.defaultdict(list)
    for e in events:
        if e['kind']==1:roots[e['domain'],e['cmd'],e['tick']].append(e)
    pairs=[(es[0],roots[2,cmd,tick][0]) for (d,cmd,tick),es in list(roots.items())
        if d==1 and len(es)==len(roots.get((2,cmd,tick),[]))==1]
    diffs=[]
    for s,c in pairs:
        if any(s['d'][a:a+6]!=c['d'][a:a+6] for a in (1,17)):
            diffs.append(dict(cmd=s['cmd'],tick=s['tick'],serverSeq=s['seq'],clientSeq=c['seq'],
                beforeServer=q.floats(s['d'][1:7]),beforeClient=q.floats(c['d'][1:7]),
                afterServer=q.floats(s['d'][17:23]),afterClient=q.floats(c['d'][17:23])))
    cap['movement'].update(oneToOneProcessPairs=len(pairs),originVelocityDifferences=diffs,
        commandsWithRepeatedProcess=sum(len(es)>1 for es in roots.values()),
        nestedEngineQueries=sum(e['kind'] in (9,13) and any(by[n]['kind'] in (9,13) for n in chains[e['seq']]) for e in events))
    if diffs:
        affected={item['cmd']+i for item in diffs for i in (-1,0,1,2)}
        cap['movement']['divergenceContext']=[dict(seq=e['seq'],cmd=e['cmd'],domain=e['domain'],
            before=q.floats(e['d'][1:7]),after=q.floats(e['d'][17:23]),buttons=[e['d'][7],e['d'][23]],
            oldButtons=[e['d'][9],e['d'][25]],groundRaw=[e['d'][10],e['d'][26]])
            for e in events if e['kind']==1 and e['cmd'] in affected]
    if h['epoch']==2:
        diagnostic=[]
        for seq in (15583,15603):
            e=next(e for e in samples if e['seq']==seq)
            replay=reference_general_brush_clip(e['ray'],q.decode_plane_words(geometry[118]['planes']))
            native=next(q.decode(model['trace']) for model in e['models'] if model['brush']==118)
            world=q.decode(e['world'])
            assert replay['hit']==(world['fraction']<1)
            if replay['hit']:assert abs(replay['enter']-world['fraction'])<1e-7
            diagnostic.append(dict(seq=seq,cmd=e['cmd'],domain=e['domain'],mask=hex(e['mask']),ray=ray(e['ray']),
                brush=118,reference=replay,world=world,native=native))
        cap['referenceFormulaReplay']=dict(scope='Captured general brush118 only; reference formula, not frozen L4D2 binary execution',
            epsilon=.03125,results=diagnostic,conclusion='reference BSP entry/exit interval reproduces server miss and client hit; native hit on both')
    bboxes=[e for e in events if e['kind']==8]
    bbox_query=collections.defaultdict(list)
    for e in natural:
        for n in chains[e['seq']]:
            if by[n]['kind']==8:bbox_query[n].append(e)
    cap['movement']['bboxTrace84ExactMatches']=sum(len(ch:=bbox_query[e['seq']])==1 and e['d'][29:50]==ch[0]['d'][29:50] for e in bboxes)
    cap['movement']['bboxCount']=len(bboxes)
    report['captures'].append(cap)

cs=report['captures']
report['totals']=dict(captures=len(cs),samples=sum(c['footer']['records'] for c in cs),
    movementEvents=sum(c['movement']['events'] for c in cs),naturalQueries=sum(c['naturalMovementQueries'] for c in cs),
    nativeQueries=sum(c['nativeQueries'] for c in cs),created=sum(c['footer']['created'] for c in cs),destroyed=sum(c['footer']['destroyed'] for c in cs),
    processPairs=sum(c['movement']['oneToOneProcessPairs'] for c in cs),
    processOriginVelocityDifferences=sum(len(c['movement']['originVelocityDifferences']) for c in cs),
    primaryDifferences=sum(len(c['differences']) for c in cs),differenceFields=counts(f for c in cs for e in c['differences'] for f in e['fields']),
    originalWorldTrace84Exact=sum(c['comparison']['originalWorldTrace84Exact'] for c in cs),
    worldHits=sum(c['comparison']['worldHits'] for c in cs),localHits=sum(c['comparison']['localHits'] for c in cs),
    replacementApproved=False)
report['totals']['sites']={q.SITES[s]:{field:sum(c['siteCoverage'][f'{d}:{q.SITES[s]}'][field] for c in cs for d in (1,2))
    for field in ('seen','inside','sampled','outside','stride','limit','originalHits','insideOriginalHits','originalOverlap')} for s in range(12)}
report['totals']['hitMetadataDifferent']={k:sum(c['comparison']['hitMetadataDifferent'].get(k,0) for c in cs)
    for k in ('distance','surfaceProps','surfaceFlags','entity')}
out=Path(__file__).with_name('c02-round2-analysis.json')
out.write_text(json.dumps(report,ensure_ascii=False,indent=2,allow_nan=False)+'\n',encoding='utf-8')
print(json.dumps(report['totals'],ensure_ascii=False,indent=2))
for c in cs:
    print(json.dumps(dict(epoch=c['header']['epoch'],seconds=c['seconds'],timing=c['timingMicroseconds'],
        processDifferences=c['movement']['originVelocityDifferences'],bboxExact=c['movement']['bboxTrace84ExactMatches'],
        geometrySources=counts(g['source'] for g in c['geometry'])),ensure_ascii=False))
