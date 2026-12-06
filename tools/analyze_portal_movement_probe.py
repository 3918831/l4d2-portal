"""Validate C03 invocation trees. Exit 0 = observed baseline chains, never portal-mechanism acceptance."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import struct

MODULE_SHA = ['677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f',
              '278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd',
              'd2553cca3a63bdd844864f5fee2c20a233ab19dee816463a90857b95309982a2']
UNVERIFIED = ['client-categorize','client-try','client-step','check-stuck-label']
KINDS = ['command','process-movement','player-move','walk-move','full-walk-move','try-player-move',
         'step-move','categorize','player-bbox','engine-ray','native-ray','setup-move','finish-move','list-ray',
         'position','ground','solid-mask']
DOMAINS = {1:'server',2:'client'}

def require(condition, message):
    if not condition: raise ValueError(message)

def integer(obj, key, minimum=0, maximum=0xffffffff):
    value=obj.get(key)
    require(type(value) is int and minimum<=value<=maximum, f'invalid integer: {key}')
    return value

def vector(words):
    values=list(struct.unpack('<'+'f'*len(words), struct.pack('<'+'I'*len(words),*words)))
    return values if all(math.isfinite(x) for x in values) else None

def trace(e):
    if not e['complete'] or not e['valid']&8: return None
    d=e['d']; fraction=vector(d[40:41]); left=vector(d[43:44])
    return dict(start=vector(d[29:32]),end=vector(d[32:35]),normal=vector(d[35:38]),
                fraction=fraction[0] if fraction else None, fractionLeftSolid=left[0] if left else None,
                allsolid=(d[42]>>16)&255,startsolid=(d[42]>>24)&255,contents=d[41],entity=d[48],hitbox=d[49])

def analyze(rows):
    require(len(rows)>=2 and all(type(r) is dict for r in rows),'missing header/footer or non-object row')
    h,f=rows[0],rows[-1]; events=rows[1:-1]
    require(h.get('schema') in ('c03-movement-1','c03-movement-2','c03-movement-3'),'schema mismatch')
    extended=h['schema']!='c03-movement-1'
    consumers=h['schema']=='c03-movement-3'
    if consumers: require(h.get('consumers') is True,'consumer capture declaration')
    ground=h.get('groundOffsets') if extended else [0,0]
    require(type(ground) is list and len(ground)==2 and all(type(x) is int and 0<=x<65536 for x in ground),'ground binding offsets')
    state_gaps=[DOMAINS[d]+':ground-unbound' for d in (1,2) if not ground[d-1]]
    if not extended: state_gaps.append('legacy:old-buttons-unobserved')
    integer(h,'epoch',1); integer(h,'frequency',1,2**63-1)
    require(type(h.get('build')) is str and bool(h['build']),'missing build')
    require(h.get('moduleSha')==MODULE_SHA,'module SHA mismatch')
    require(h.get('unverifiedStages')==UNVERIFIED,'stage coverage declaration mismatch')
    require(h.get('reason') in ('console','timeout','capacity','local-player-changed','bsp-state-changed',
                              'level-shutdown','comparison-fault','portal-pair-changed',
                              'map-generation-changed','group-query-fault'),'stop reason')
    for key in ('serverPlayer','clientPlayer','serverMovement','clientMovement','engine','server','client'):
        integer(h,key,1)
    require(integer(h,'capacity',1)<=65536,'unsupported capacity')
    require(f.get('complete') is True,'missing complete footer')
    require(integer(f,'events')==len(events)<=h['capacity'],'event count/capacity mismatch')
    for key in ('dropped','contention','incomplete','unscopedQueries'): integer(f,key)
    by_id={}; ancestors={}; active_by_root=defaultdict(list); last_begin={}
    counts={1:Counter(),2:Counter()}; commands=defaultdict(lambda:{'serverRoots':[],'clientRoots':[]})
    issues=[]; queries=[]; moves=[]; covered=set(); native_under_engine=0; callers=Counter()
    bbox={}; auxiliary=Counter()
    if f['dropped'] or f['contention'] or f['incomplete']: issues.append('lost-or-unfinished-events')
    if h['reason'] not in ('console','timeout'): issues.append('capture-stopped:'+h['reason'])
    def address(value):
        for module,size in [('engine',0x73f000),('server',0x982000),('client',0x963000)]:
            if h[module]<=value<h[module]+size: return f'{module}+0x{value-h[module]:x}'
        return f'unknown:0x{value:08x}'
    for expected,e in enumerate(events,1):
        for key in ('seq','root','parent','kind','domain','player','cmd','tick','actor','thread','frame','caller','valid','result'):
            integer(e,key)
        require(type(e.get('complete')) is bool,'complete must be boolean')
        integer(e,'begin',1,2**63-1); integer(e,'end',0,2**63-1)
        require(e['seq']==expected and e['domain'] in DOMAINS and e['kind']<(17 if consumers else 14 if extended else 13),'sequence/domain/kind')
        require(e['thread']>0 and 0<e['cmd']<=0x7fffffff,'thread/command')
        require((e['end']>=e['begin']) if e['complete'] else e['end']==0,'invalid completion interval')
        d=e.get('d'); require(type(d) is list and len(d)==80,'event words')
        require(all(type(x) is int and 0<=x<=0xffffffff for x in d),'non-word payload')
        domain=e['domain']; name=DOMAINS[domain]; kind=e['kind']; seq=e['seq']
        require(e['player']==h[name+'Player'],'local identity mismatch')
        if kind==0:
            require(e['root']==seq and e['parent']==0 and e['actor']==e['player'],'invalid root')
            ancestors[seq]=[]
            commands[e['cmd'],e['tick']][name+'Roots'].append(seq)
        else:
            require(0<e['parent']<seq and 0<e['root']<seq,'orphan or cycle')
            parent=by_id[e['parent']]; root=by_id[e['root']]
            require(root['kind']==0 and root['root']==e['root'],'root is not command')
            for key in ('root','domain','player','cmd','tick','thread'):
                require(parent[key]==e[key],f'parent mismatch: {key}')
            require(parent['begin']<=e['begin'],'child starts before parent')
            if parent['complete']:
                require(e['begin']<=parent['end'] and (not e['complete'] or e['end']<=parent['end']),'child outside parent interval')
            if 1<=kind<=8 or kind>=14: require(e['actor']==h[name+'Movement'],'movement identity mismatch')
            if kind in (11,12): require(e['actor']==e['player'],'prediction participant mismatch')
            ancestors[seq]=ancestors[e['parent']]+[e['parent']]
        # Independent command roots may themselves be nested. Within one root,
        # a completed interval still open at entry must be an ancestor, never a sibling.
        require(e['begin']>=last_begin.get(e['root'],0),'entry clock goes backwards within root')
        last_begin[e['root']]=e['begin']
        active=[n for n in active_by_root[e['root']] if by_id[n]['end']>e['begin'] or n in ancestors[seq]]
        require(all(n in ancestors[seq] for n in active),'overlapping same-thread sibling intervals')
        if e['complete']: active.append(seq)
        active_by_root[e['root']]=active
        by_id[seq]=e; counts[domain][KINDS[kind]]+=1
        movement=1<=kind<=7 or kind in (11,12)
        required=7 if kind==0 else (1023 if extended else 255) if movement else 11 if kind==8 else 41 if kind in (9,13) else 47
        if kind>=14: required={14:11,15:255,16:0}[kind]
        if kind==15 and ground[domain-1]: required|=768
        if movement and ground[domain-1]: required|=3072
        if kind in (9,10,13) and d[16]: required|=16
        if not e['complete'] or e['valid']&required!=required:
            issues.append(f'incomplete-payload:{seq}')
        if kind in (9,10,13) and e['complete'] and e['valid']&33==33 and d[50]!=1:
            issues.append(f'ray-input-changed:{seq}')
        if kind==13 and not d[22]: issues.append(f'missing-list-data:{seq}')
        float_fields=[]
        if kind==0: float_fields=[(1,1,7)]
        elif 1<=kind<=7 or kind in (11,12):
            for offset,bit in ((0,0),(16,4)):
                float_fields.extend([(bit,offset+1,offset+4),(bit+1,offset+4,offset+7),(bit+3,offset+8,offset+9)])
        elif kind==8: float_fields=[(0,0,3),(1,3,6)]
        elif kind in (9,10,13):
            float_fields=[(0,0,3),(0,4,7),(0,8,11),(0,12,15)]
            if d[16]: float_fields.append((4,52,64))
            if kind==10: float_fields.extend([(1,23,26),(2,26,29)])
        elif kind==14: float_fields=[(0,0,3)]
        elif kind==15: float_fields=[(0,0,3),(1,3,6),(2,6,9),(3,9,12)]
        for bit,start,end in float_fields:
            if e['complete'] and e['valid']&(1<<bit) and vector(d[start:end]) is None:
                issues.append(f'nonfinite-payload:{seq}:{start}')
        if 1<=kind<=7 or kind in (11,12):
            snapshots=[]
            for offset,bit in [(0,0),(16,4)]:
                valid=e['valid']>>bit
                height=vector(d[offset+8:offset+9]) if valid&8 else None
                snapshots.append(dict(move=d[offset],origin=vector(d[offset+1:offset+4]) if valid&1 else None,
                    velocity=vector(d[offset+4:offset+7]) if valid&2 else None,buttons=d[offset+7] if valid&4 else None,
                    stepHeight=height[0] if height else None,
                    oldButtons=d[offset+9] if extended and e['valid']&(1<<(8+bool(offset))) else None,
                    groundHandle=d[offset+10] if ground[domain-1] and e['valid']&(1<<(10+bool(offset))) else None))
            moves.append(dict(seq=seq,root=e['root'],kind=KINDS[kind],before=snapshots[0],after=snapshots[1]))
        if kind in (8,9,10,13):
            chain=[by_id[n]['kind'] for n in ancestors[seq]]
            caller=address(e['caller']); callers[name,KINDS[kind],caller]+=1
            t=trace(e)
            if t is not None and (any(t[k] is None for k in ('start','end','normal','fraction','fractionLeftSolid'))
                                  or t['allsolid']>1 or t['startsolid']>1 or not 0<=t['fraction']<=1):
                issues.append(f'invalid-trace-values:{seq}')
            q=dict(seq=seq,root=e['root'],parent=e['parent'],domain=name,kind=KINDS[kind],cmd=e['cmd'],tick=e['tick'],
                   chain=[KINDS[k] for k in chain],caller=caller,trace=t)
            if kind==8:
                q.update(start=vector(d[0:3]) if e['valid']&1 else None,end=vector(d[3:6]) if e['valid']&2 else None,
                         mask=d[6],collisionGroup=d[7])
                bbox[seq]=dict(seq=seq,domain=name,root=e['root'],cmd=e['cmd'],tick=e['tick'],queries=[],fallbacks=[])
            else:
                q.update(start=vector(d[0:3]) if e['valid']&1 else None,delta=vector(d[4:7]) if e['valid']&1 else None,
                         extents=vector(d[12:15]) if e['valid']&1 else None,mask=d[20],filterOrConvexInfo=d[21])
                if kind==10:
                    q.update(model=d[22],modelOrigin=vector(d[23:26]) if e['valid']&2 else None,
                             modelAngles=vector(d[26:29]) if e['valid']&4 else None)
                    if 9 in chain or 13 in chain: native_under_engine+=1
                if kind==13: q['listData']=d[22]
                if kind in (9,13):
                    nearest=next((n for n in reversed(ancestors[seq]) if by_id[n]['kind']==8),None)
                    inner=ancestors[seq][ancestors[seq].index(nearest)+1:] if nearest else ancestors[seq]
                    engine_ancestors=[n for n in inner if by_id[n]['kind'] in (9,13)]
                    if nearest:
                        if not engine_ancestors: bbox[nearest]['queries'].append(seq)
                        elif kind==9 and any(by_id[n]['kind']==13 for n in engine_ancestors): bbox[nearest]['fallbacks'].append(seq)
                    elif not engine_ancestors:
                        auxiliary[name,'movement' if 1 in chain else 'command',KINDS[kind],caller]+=1
            queries.append(q)
            if kind in (9,13) and 1 in chain and 8 in chain and chain.index(1)<chain.index(8): covered.add(domain)
    require(sum(not e['complete'] for e in events)==f['incomplete'],'incomplete footer mismatch')
    missing=[DOMAINS[d]+':movement-engine-chain' for d in (1,2) if d not in covered]
    bbox_coverage={}
    for name in DOMAINS.values():
        items=[b for b in bbox.values() if b['domain']==name]
        bbox_coverage[name]=dict(total=len(items),covered=sum(bool(b['queries']) for b in items),
            missing=sum(not b['queries'] for b in items),multiple=sum(len(b['queries'])>1 for b in items),
            direct=sum(any(by_id[n]['kind']==9 for n in b['queries']) for b in items),
            list=sum(any(by_id[n]['kind']==13 for n in b['queries']) for b in items),
            listWithFallback=sum(bool(b['fallbacks']) for b in items))
        if extended and bbox_coverage[name]['missing']: missing.append(name+':bbox-query-gaps')
    paired=sum(bool(c['serverRoots'] and c['clientRoots']) for c in commands.values())
    if not paired: missing.append('shared-command-tick')
    return dict(schema=h['schema'],build=h['build'],epoch=h['epoch'],reason=h['reason'],quality='partial' if issues else 'complete',
                officialMechanismValidated=False,missingCoverage=missing,unverifiedStages=UNVERIFIED,
                stateGaps=state_gaps,
                issues=issues,counts={DOMAINS[d]:dict(counts[d]) for d in (1,2)},events=len(events),
                losses={k:f[k] for k in ('dropped','contention','incomplete')},unscopedQueries=f['unscopedQueries'],
                commands=[dict(cmd=cmd,tick=tick,**roots) for (cmd,tick),roots in sorted(commands.items())],
                sharedCommands=paired,nativeUnderEngine=native_under_engine,
                bboxCoverage=bbox_coverage,bboxDetails=list(bbox.values()),
                auxiliaryQueries=[dict(domain=d,scope=s,kind=k,caller=c,count=n) for (d,s,k,c),n in sorted(auxiliary.items())],
                callers=[dict(domain=d,kind=k,caller=c,count=n) for (d,k,c),n in sorted(callers.items())],
                movements=moves,queries=queries,
                interpretation='Invocation correlation only. Native model traces and final engine traces are separate results; no BSP or portal collision equivalence is established.')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('path',type=Path); parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    try:
        with args.path.open(encoding='utf-8') as stream: rows=[json.loads(line) for line in stream if line.strip()]
        report=analyze(rows)
    except (OSError,ValueError,TypeError,KeyError) as error:
        print(f'Invalid C03 capture: {error}'); return 2
    if args.output: args.output.write_text(json.dumps(report,ensure_ascii=False,indent=2,allow_nan=False)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k not in ('commands','movements','queries','issues','callers','bboxDetails')},ensure_ascii=False,indent=2))
    if report['issues']: print('Issues:',len(report['issues']),'; first:',', '.join(report['issues'][:8]))
    return 0 if report['quality']=='complete' and not report['missingCoverage'] else 3

if __name__=='__main__': raise SystemExit(main())
