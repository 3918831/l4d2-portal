"""Reproduce round-two observations. Reads immutable captures; writes only this round's evidence."""
from collections import Counter, defaultdict
import hashlib
import importlib.util
import json
import math
from pathlib import Path

ROOT=Path(__file__).resolve().parents[4]
CAPTURES=ROOT/'TestLog/官方原理复刻测试/C03/2'
spec=importlib.util.spec_from_file_location('c03_parser',ROOT/'tools/analyze_portal_movement_probe.py')
parser=importlib.util.module_from_spec(spec); spec.loader.exec_module(parser)
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def counts(values): return dict(Counter(str(v) for v in values))
def semantic_trace(e): return e['d'][29:39]+e['d'][40:44]
def ray_geometry(e):
    d=e['d']
    return d[:3]+d[4:7]+d[8:11]+d[12:15]+[d[17]&0xffff,d[20]]+(d[52:64] if d[16] else [])
def grounded(word): return word!=0xffffffff
def bounds(values):
    return dict(min=[min(v[i] for v in values) for i in range(3)],max=[max(v[i] for v in values) for i in range(3)]) if values else None

lines=(CAPTURES/'portal_l4d2_traversal.log').read_text(encoding='utf-8-sig').splitlines()
report=dict(inputDirectory=CAPTURES.relative_to(ROOT).as_posix(),parserSha256=sha(ROOT/'tools/analyze_portal_movement_probe.py'),
    inputs=[dict(file=p.name,bytes=p.stat().st_size,sha256=sha(p)) for p in sorted(CAPTURES.iterdir()) if p.is_file()],
    userFeedback=dict(bothManuallySaved=True,noticeableStutter=False,noticeableJitter=False,otherObservedAnomalies=False),
    timeline=[dict(line=n,text=s) for n,s in enumerate(lines,1) if any(k in s for k in ('[PortalMovementProbe]','[PortalBsp][Phase1Status]','[PortalNativeFallStateProbe]','[PortalFileLog] build'))],
    captures=[])
for path in sorted(CAPTURES.glob('*.jsonl')):
    rows=[json.loads(s) for s in path.read_text().splitlines() if s.strip()]
    h,footer=rows[0],rows[-1]; es=rows[1:-1]; r=parser.analyze(rows)
    assert h['schema']=='c03-movement-2' and h['build']=='pe-6ADB5763'
    by={e['seq']:e for e in es}; keyed=defaultdict(list)
    for e in es: keyed[e['domain'],e['cmd'],e['tick'],e['kind']].append(e)
    def chain(e):
        result=[]
        while e:
            result.append(dict(seq=e['seq'],line=e['seq']+1,kind=parser.KINDS[e['kind']],cmd=e['cmd'],tick=e['tick']))
            e=by.get(e['parent'])
        return list(reversed(result))
    c=dict(file=path.name,header=h,footer=footer,recordCount=len(es),sampleSpanSeconds=(max(e['end'] for e in es)-min(e['begin'] for e in es))/h['frequency'],
        dataQuality=r['quality'],issues=r['issues'],parserExitCode=0 if r['quality']=='complete' and not r['missingCoverage'] else 3,
        missingCoverage=r['missingCoverage'],stateGaps=r['stateGaps'],counts=r['counts'],sharedCommands=r['sharedCommands'],
        threads=counts(e['thread'] for e in es),bboxCoverage=r['bboxCoverage'],auxiliaryQueries=r['auxiliaryQueries'],callers=r['callers'],domains={},
        fallbackEvents=[q['seq'] for q in r['queries'] if q['kind']=='engine-ray' and 'list-ray' in q['chain']],
        officialMechanismValidated=False)
    for domain,name in parser.DOMAINS.items():
        roots=[e for e in es if e['domain']==domain and e['kind']==0]
        moves=[e for e in es if e['domain']==domain and e['kind']==1]
        bboxes=[b for b in r['bboxDetails'] if b['domain']==name]
        queries=[q for q in r['queries'] if q['domain']==name]
        lists=[q for q in queries if q['kind']=='list-ray']
        grouped=defaultdict(list)
        for q in queries: grouped[q['kind'],q['caller']].append(q)
        c['domains'][name]=dict(rootCount=len(roots),commandRange=[min(e['cmd'] for e in roots),max(e['cmd'] for e in roots)],
            executionsPerCommand=counts(len(v) for (d,cmd,t,k),v in keyed.items() if d==domain and k==0),
            hasBeenPredicted=counts(e['d'][7]&255 for e in roots),
            bboxTrace84ExactMatches=sum(len(b['queries'])==1 and by[b['seq']]['d'][29:50]==by[b['queries'][0]]['d'][29:50] for b in bboxes),
            listPointers=counts(hex(q['listData']) for q in lists),queryActors=counts(hex(by[q['seq']]['actor']) for q in lists),
            groundTransitions=counts((hex(e['d'][10]),hex(e['d'][26])) for e in moves),
            groundBecameInvalid=sum(grounded(e['d'][10]) and not grounded(e['d'][26]) for e in moves),
            groundBecameValid=sum(not grounded(e['d'][10]) and grounded(e['d'][26]) for e in moves),
            afterOriginBounds=bounds([parser.vector(e['d'][17:20]) for e in moves]),afterVelocityBounds=bounds([parser.vector(e['d'][20:23]) for e in moves]),
            queryProfiles=[dict(kind=k,caller=caller,count=len(v),hits=sum(q['trace']['fraction']<1 for q in v),
                startsolid=sum(bool(q['trace']['startsolid']) for q in v),allsolid=sum(bool(q['trace']['allsolid']) for q in v),
                masks=counts(hex(q['mask']) for q in v),extents=counts(tuple(q['extents']) for q in v if 'extents' in q),
                zeroDelta=sum(q.get('delta')==[0.0,0.0,0.0] for q in v),
                parentKinds=counts(parser.KINDS[by[by[q['seq']]['parent']]['kind']] for q in v)) for (k,caller),v in grouped.items()],
            examples=[dict(chain=chain(by[b['queries'][0]]),trace=parser.trace(by[b['seq']]),
                extents=parser.vector(by[b['queries'][0]]['d'][12:15])) for b in bboxes[:1]])
    deltas=[]; movement_diff=[]; button_diff=[]; state_diff=Counter(); raw_ground_diff=Counter(); ground_diff=[]
    bbox_pair=dict(pairs=0,countDifferentCommands=[],inputDifferentPairs=[],outputDifferentPairs=[])
    list_pair=dict(pairs=0,countDifferentCommands=[],inputDifferentPairs=[],outputDifferentPairs=[])
    other_root_diffs=[]
    for command in r['commands']:
        cmd,tick=command['cmd'],command['tick']
        if len(command['serverRoots'])!=1 or len(command['clientRoots'])!=1: continue
        sr,cr=by[command['serverRoots'][0]],by[command['clientRoots'][0]]
        if sr['d'][1:7]!=cr['d'][1:7]: other_root_diffs.append(cmd)
        sm,cm=keyed[1,cmd,tick,1],keyed[2,cmd,tick,1]
        if len(sm)==len(cm)==1:
            s,t=sm[0],cm[0]
            delta=[math.dist(parser.vector(s['d'][i:i+3]),parser.vector(t['d'][i:i+3])) for i in (1,4,17,20)]
            deltas.append(delta)
            if max(delta)>0: movement_diff.append(dict(cmd=cmd,tick=tick,server=s['seq'],client=t['seq'],deltas=delta))
            for name,offset in [('buttonsBefore',7),('buttonsAfter',23),('oldButtonsBefore',9),('oldButtonsAfter',25)]:
                if s['d'][offset]!=t['d'][offset]: state_diff[name]+=1
            for label,offset in [('before',10),('after',26)]:
                if s['d'][offset]!=t['d'][offset]: raw_ground_diff[label]+=1
                if grounded(s['d'][offset])!=grounded(t['d'][offset]): ground_diff.append(dict(cmd=cmd,stage=label))
            if sr['d'][0]!=cr['d'][0]:
                button_diff.append(dict(cmd=cmd,tick=tick,serverSeq=s['seq'],clientSeq=t['seq'],
                    rootButtons=[hex(sr['d'][0]),hex(cr['d'][0])],xor=hex(sr['d'][0]^cr['d'][0]),
                    moveButtonsBefore=[hex(s['d'][7]),hex(t['d'][7])],oldButtonsBefore=[hex(s['d'][9]),hex(t['d'][9])],
                    groundBefore=[hex(s['d'][10]),hex(t['d'][10])],bothAirborne=not grounded(s['d'][10]) and not grounded(t['d'][10]),
                    jumpRisingEdges=[bool(e['d'][7]&2 and not e['d'][9]&2) for e in (s,t)]))
        for kind,comparison,input_values in ((8,bbox_pair,lambda e:e['d'][:8]),(13,list_pair,ray_geometry)):
            a,b=keyed[1,cmd,tick,kind],keyed[2,cmd,tick,kind]
            if len(a)!=len(b): comparison['countDifferentCommands'].append(dict(cmd=cmd,server=len(a),client=len(b))); continue
            for n,(x,y) in enumerate(zip(a,b)):
                comparison['pairs']+=1; ref=dict(cmd=cmd,index=n,serverSeq=x['seq'],clientSeq=y['seq'])
                if input_values(x)!=input_values(y): comparison['inputDifferentPairs'].append(ref)
                if semantic_trace(x)!=semantic_trace(y): comparison['outputDifferentPairs'].append(ref)
    c['pairComparison']=dict(movementPairs=len(deltas),movementMaxDeltas=dict(zip(('beforeOrigin','beforeVelocity','afterOrigin','afterVelocity'),[max(d[i] for d in deltas) for i in range(4)])),
        movementDifferentCommands=movement_diff,stateDifferentCounts=dict(state_diff),rootButtonDifferences=button_diff,
        otherRootPayloadDifferentCommands=other_root_diffs,rawGroundHandleDifferentCounts=dict(raw_ground_diff),groundedStateDifferentCommands=ground_diff,
        bbox=bbox_pair,listRay=list_pair,
        comparisonScope='Single execution per cmd/tick, equal-count queries paired in invocation order; geometry/mask/trace compared, domain pointers/padding excluded. Query role equivalence not universally proven.')
    report['captures'].append(c)
report['totals']=dict(events=sum(c['recordCount'] for c in report['captures']),sharedCommands=sum(c['sharedCommands'] for c in report['captures']),
    bbox=sum(d['total'] for c in report['captures'] for d in c['bboxCoverage'].values()),
    bboxCovered=sum(d['covered'] for c in report['captures'] for d in c['bboxCoverage'].values()),
    bboxTrace84ExactMatches=sum(d['bboxTrace84ExactMatches'] for c in report['captures'] for d in c['domains'].values()),
    listRay=sum(c['counts'][d]['list-ray'] for c in report['captures'] for d in parser.DOMAINS.values()),
    auxiliaryListRay=sum(q['count'] for c in report['captures'] for q in c['auxiliaryQueries'] if q['kind']=='list-ray'),
    movementDifferentCommands=sum(len(c['pairComparison']['movementDifferentCommands']) for c in report['captures']),
    rootButtonDifferentCommands=sum(len(c['pairComparison']['rootButtonDifferences']) for c in report['captures']))
out=ROOT/'docs/research/portal-official-rebuild/evidence/c03-round2-analysis.json'
out.write_text(json.dumps(report,ensure_ascii=False,indent=2,allow_nan=False)+'\n',encoding='utf-8')
print(json.dumps(report['totals'],indent=2))
for c in report['captures']:
    p=c['pairComparison']
    print(c['file'],c['dataQuality'],c['parserExitCode'],c['sampleSpanSeconds'], 'BBox:',p['bbox'],
        'List:',{k:(len(v) if isinstance(v,list) else v) for k,v in p['listRay'].items()})
