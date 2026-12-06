"""Reproduce C03 round-one findings from immutable game captures; no game or source mutations."""
from collections import Counter, defaultdict
import hashlib
import importlib.util
import json
import math
from pathlib import Path

ROOT=Path(__file__).resolve().parents[4]
CAPTURES=ROOT/'TestLog/官方原理复刻测试/C03/1'
spec=importlib.util.spec_from_file_location('c03_parser',ROOT/'tools/analyze_portal_movement_probe.py')
parser=importlib.util.module_from_spec(spec); spec.loader.exec_module(parser)
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def count(values): return dict(Counter(str(v) for v in values))
def bounds(vectors):
    return dict(min=[min(v[i] for v in vectors) for i in range(3)],max=[max(v[i] for v in vectors) for i in range(3)]) if vectors else None
def semantic_trace(e): return e['d'][29:39]+e['d'][40:44] # no padding, surface strings or domain-specific entity pointers

log=CAPTURES/'portal_l4d2_traversal.log'
lines=log.read_text(encoding='utf-8-sig').splitlines()
report=dict(inputDirectory=CAPTURES.relative_to(ROOT).as_posix(),parserSha256=sha(ROOT/'tools/analyze_portal_movement_probe.py'),
    inputs=[dict(file=p.name,bytes=p.stat().st_size,sha256=sha(p)) for p in sorted(CAPTURES.iterdir()) if p.is_file()],
    timeline=[dict(line=n,text=s) for n,s in enumerate(lines,1) if '[PortalMovementProbe]' in s or '[PortalBsp][Phase1Status]' in s],captures=[])
for path in sorted(CAPTURES.glob('*.jsonl')):
    rows=[json.loads(line) for line in path.read_text(encoding='utf-8').splitlines() if line.strip()]
    h,footer=rows[0],rows[-1]; events=rows[1:-1]; analyzed=parser.analyze(rows)
    assert h['build']=='pe-6AD8E120'
    by={e['seq']:e for e in events}; children=defaultdict(list); keyed=defaultdict(list)
    for e in events:
        children[e['parent']].append(e); keyed[e['domain'],e['cmd'],e['tick'],e['kind']].append(e)
    def chain(e):
        result=[]
        while e:
            result.append(dict(seq=e['seq'],line=e['seq']+1,kind=parser.KINDS[e['kind']],cmd=e['cmd'],tick=e['tick']))
            e=by.get(e['parent'])
        return list(reversed(result))
    entry=dict(file=path.name,header=h,footer=footer,sampleSpanSeconds=(max(e['end'] for e in events)-min(e['begin'] for e in events))/h['frequency'],
        recordCount=len(events),dataQuality=analyzed['quality'],issues=analyzed['issues'],
        parserExitCode=0 if analyzed['quality']=='complete' and not analyzed['missingCoverage'] else 3,
        missingCoverage=analyzed['missingCoverage'],counts=analyzed['counts'],sharedCommands=analyzed['sharedCommands'],
        threads=count(e['thread'] for e in events),unverifiedStages=analyzed['unverifiedStages'],domains={},
        callers=analyzed['callers'],officialMechanismValidated=False)
    for domain,name in ((1,'server'),(2,'client')):
        roots=[e for e in events if e['domain']==domain and e['kind']==0]
        moves=[e for e in events if e['domain']==domain and e['kind']==1]
        bbox=[e for e in events if e['domain']==domain and e['kind']==8]
        engines=[e for e in events if e['domain']==domain and e['kind']==9]
        bbox_engine=[e for e in engines if by[e['parent']]['kind']==8]
        hits=[e for e in bbox if parser.trace(e)['fraction']<1]
        chains=Counter(tuple(x['kind'] for x in chain(e)) for e in engines)
        entry['domains'][name]=dict(
            rootCount=len(roots),distinctCommands=len({(e['cmd'],e['tick']) for e in roots}),
            executionsPerCommand=count(len(v) for (d,c,t,k),v in keyed.items() if d==domain and k==0),
            commandRange=[min(e['cmd'] for e in roots),max(e['cmd'] for e in roots)],
            commandButtons=count(hex(e['d'][0]) for e in roots),hasBeenPredicted=count(e['d'][7]&255 for e in roots),
            originAfterBounds=bounds([parser.vector(e['d'][17:20]) for e in moves]),
            velocityAfterBounds=bounds([parser.vector(e['d'][20:23]) for e in moves]),
            movingCommands=sum(any(abs(x)>0.01 for x in parser.vector(e['d'][20:23])) for e in moves),
            bboxCount=len(bbox),bboxHitCount=len(hits),bboxStartsolid=sum(bool(parser.trace(e)['startsolid']) for e in bbox),
            bboxAllsolid=sum(bool(parser.trace(e)['allsolid']) for e in bbox),bboxMaskCounts=count(hex(e['d'][6]) for e in bbox),
            bboxCollisionGroups=count(e['d'][7] for e in bbox),engineCount=len(engines),
            engineChildOfBBox=len(bbox_engine),bboxWithEngineChild=len({e['parent'] for e in bbox_engine}),
            bboxWithoutEngineChild=len(bbox)-len({e['parent'] for e in bbox_engine}),
            bboxAndEngineTrace84ExactMatches=sum(e['d'][29:50]==by[e['parent']]['d'][29:50] for e in bbox_engine),
            engineChains=[dict(chain=list(k),count=n) for k,n in chains.items()],
            nativeCount=sum(e['domain']==domain and e['kind']==10 for e in events),
            examples=[dict(chain=chain(e),trace=parser.trace(e),extents=parser.vector(e['d'][12:15]),mask=hex(e['d'][20])) for e in bbox_engine[:1]])
    movement_differences=[]; deltas=[]; root_button_diff=Counter(); root_other_diff=[]
    bbox_pairs=0; bbox_arg_diff=[]; bbox_result_diff=[]; bbox_count_diff=[]
    for command in analyzed['commands']:
        cmd,tick=command['cmd'],command['tick']
        if len(command['serverRoots'])!=1 or len(command['clientRoots'])!=1: continue
        a,b=by[command['serverRoots'][0]],by[command['clientRoots'][0]]
        if a['d'][0]!=b['d'][0]: root_button_diff[hex(a['d'][0]),hex(b['d'][0])]+=1
        if a['d'][1:7]!=b['d'][1:7]: root_other_diff.append(cmd)
        server=keyed[1,cmd,tick,1]; client=keyed[2,cmd,tick,1]
        if len(server)==len(client)==1:
            a,b=server[0],client[0]
            ds=[math.dist(parser.vector(a['d'][i:i+3]),parser.vector(b['d'][i:i+3])) for i in (1,4,17,20)]
            deltas.append(ds)
            if max(ds)>0.0001:
                detail=dict(cmd=cmd,tick=tick,serverSeq=a['seq'],clientSeq=b['seq'],beforeOriginDelta=ds[0],beforeVelocityDelta=ds[1],
                    afterOriginDelta=ds[2],afterVelocityDelta=ds[3],serverAfterOrigin=parser.vector(a['d'][17:20]),clientAfterOrigin=parser.vector(b['d'][17:20]),
                    serverAfterVelocity=parser.vector(a['d'][20:23]),clientAfterVelocity=parser.vector(b['d'][20:23]))
                following=[e for e in events if e['cmd']==cmd+1 and e['kind'] in (1,11)]
                detail['nextCommandStates']=[dict(seq=e['seq'],domain=parser.DOMAINS[e['domain']],kind=parser.KINDS[e['kind']],
                    beforeOrigin=parser.vector(e['d'][1:4]),afterOrigin=parser.vector(e['d'][17:20]),
                    beforeVelocity=parser.vector(e['d'][4:7]),afterVelocity=parser.vector(e['d'][20:23])) for e in following]
                movement_differences.append(detail)
        a,b=keyed[1,cmd,tick,8],keyed[2,cmd,tick,8]
        if len(a)!=len(b): bbox_count_diff.append(dict(cmd=cmd,tick=tick,server=len(a),client=len(b))); continue
        for index,(x,y) in enumerate(zip(a,b)):
            bbox_pairs+=1; ref=dict(cmd=cmd,index=index,serverSeq=x['seq'],clientSeq=y['seq'])
            if x['d'][:8]!=y['d'][:8]: bbox_arg_diff.append(ref)
            if semantic_trace(x)!=semantic_trace(y): bbox_result_diff.append(ref)
    entry['pairComparison']=dict(movementPairs=len(deltas),movementMaxDeltas=dict(zip(('beforeOrigin','beforeVelocity','afterOrigin','afterVelocity'),[max(d[i] for d in deltas) for i in range(4)])),
        movementDifferentCommands=movement_differences,commandButtonDifferences=[dict(server=a,client=b,count=n) for (a,b),n in root_button_diff.items()],
        otherCommandPayloadDifferentCommands=root_other_diff,bboxOrderedPairs=bbox_pairs,bboxCountDifferentCommands=bbox_count_diff,
        bboxInputDifferentPairs=bbox_arg_diff,bboxOutputDifferentPairs=bbox_result_diff,
        bboxComparisonScope='Within same command/tick and equal-count BBox list, pair in invocation order; compare inputs and geometric trace words, not cross-domain pointers. Not all future query roles proven equivalent.')
    report['captures'].append(entry)
report['totals']=dict(events=sum(c['recordCount'] for c in report['captures']),sharedCommands=sum(c['sharedCommands'] for c in report['captures']),
    domains={name:{key:sum(c['domains'][name][key] for c in report['captures']) for key in ('rootCount','bboxCount','bboxHitCount','engineCount','engineChildOfBBox','bboxWithoutEngineChild','nativeCount')} for name in ('server','client')})
out=ROOT/'docs/research/portal-official-rebuild/evidence/c03-round1-analysis.json'
out.write_text(json.dumps(report,ensure_ascii=False,indent=2,allow_nan=False)+'\n',encoding='utf-8')
for c in report['captures']:
    print(json.dumps({k:c[k] for k in ('file','recordCount','sampleSpanSeconds','dataQuality','parserExitCode','missingCoverage','sharedCommands')},ensure_ascii=False))
print(json.dumps(report['totals'],ensure_ascii=False,indent=2))
