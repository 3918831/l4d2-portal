"""Validate/read C04 schemas 1/2. Never promotes observation to collision correctness."""
import argparse, collections, json, struct
from pathlib import Path
SERVER_SHA='278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd'
PHYSICS_SHA='fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'
NAMES=['postthink','update_position','shadow_update','solver','controller_update','shadow_position','shadow_velocity','trace_box','destroy_collide','baseline']
REQUIRED_MASK=[0xff0ff,0xff3ff,0xff0ff,0,3,1,1,15,0,0xfffb]
def floats(words): return list(struct.unpack('<'+'f'*len(words),struct.pack('<'+'I'*len(words),*words)))

def baseline_sample(e,h):
    d=e['d']; valid=e['valid']
    read=lambda i:d[i] if valid&(1<<i) else None
    controller,table=read(1),read(2)
    state=0 if controller is None or (controller and table is None) else (1 if controller==0 else (2 if table==h['vphysics']+0x1607d0 else 3))
    core=(valid&0x1fb)==0x1fb and d[0]==h['server']+0x6973b4 and bool(d[3]) and d[4]==h['vphysics']+0x15fa30 and bool(d[5]) \
        and d[6]==h['server']+0x7fcfec and d[7]==h['server']+0x6249b8 and d[8]==h['server']+0x137130
    admissible=bool(core and state in (1,2))
    if e['actor']!=h['player'] or e['result']!=state or d[16]!=int(admissible):
        raise ValueError('baseline participant/state/binding contradiction')
    def integer(i):
        value=read(i)
        return None if value is None else (value if value<0x80000000 else value-0x100000000)
    return dict(seq=e['seq'],frame=e['frame'],begin=e['begin'],end=e['end'],valid=valid,
        controllerState=['read-failed','absent','present','identity-mismatch'][state],controller=controller,
        stand=read(9),crouch=read(10),activeObject=read(11),bindingAdmissible=admissible,
        sv_turbophysics=integer(13),sv_turbophysics_shadow=integer(15))
def analyze(rows):
    if len(rows)<2 or rows[0].get('schema') not in (1,2) or rows[-1].get('complete') is not True:
        raise ValueError('missing schema header or complete footer')
    h,end=rows[0],rows[-1]; events=rows[1:-1]
    if h.get('serverSha')!=SERVER_SHA or h.get('physicsSha')!=PHYSICS_SHA or h.get('frequency',0)<=0:
        raise ValueError('unknown module identity/clock')
    if not h.get('epoch') or not h.get('player'): raise ValueError('missing capture identity')
    kinds=9 if h['schema']==1 else 10
    counts=[0]*kinds; ids=set(); unavailable=collections.Counter(); overlap=changed=0; traces=[]; solver=collections.Counter(); baseline=[]
    for e in events:
        k=e.get('k',-1); d=e.get('d',[])
        if not isinstance(k,int) or not 0<=k<kinds or len(d)!=80 or any(not isinstance(v,int) or not 0<=v<=0xffffffff for v in d):
            raise ValueError('invalid event payload')
        if e['seq'] in ids or e['end']<e['begin']: raise ValueError('duplicate event/time reversal')
        ids.add(e['seq']); counts[k]+=1
        required=REQUIRED_MASK[k] | (16 if k==7 and d[16] else 0) | (4 if k==9 and d[1] else 0)
        if e['valid']&required != required: unavailable[NAMES[k]]+=1
        if k==9:
            sample=baseline_sample(e,h); baseline.append(sample)
            if not sample['bindingAdmissible']: unavailable['baseline_binding']+=1
        if k==3:
            if h['player'] not in d[2:4]: raise ValueError('solver event is not associated with the capture player')
            solver[str(e['result'])]+=1
        if k==7 and e['valid']&15==15:
            allsolid=(d[42]>>16)&255; startsolid=(d[42]>>24)&255
            overlap+=bool(startsolid); changed+=d[50]!=1
            traces.append(dict(seq=e['seq'],model=d[22],mask=d[20],callback=d[21],parent=e['parent'],caller=e['caller'],
                start=floats(d[0:3]),delta=floats(d[4:7]),extents=floats(d[12:15]),
                modelOrigin=floats(d[23:26]),modelAngles=floats(d[26:29]),fraction=floats([d[40]])[0],
                allsolid=allsolid,startsolid=startsolid,fractionleftsolid=floats([d[43]])[0],contents=d[41],
                surfaceProps=d[45]&65535,surfaceFlags=d[45]>>16,hitEntity=d[48],rayUnchanged=d[50]==1,
                axisMatrixPointer=d[16],axisMatrixValid=bool(e['valid']&16) if d[16] else True,
                axisMatrix=floats(d[52:64]) if d[16] and e['valid']&16 else None))
    if end.get('events')!=len(events) or end.get('kept')!=counts: raise ValueError('footer counts do not match records')
    drops=end.get('dropped'); contention=end.get('contention')
    if not isinstance(drops,list) or len(drops)!=kinds or any(not isinstance(x,int) or x<0 for x in drops) or not isinstance(contention,int) or contention<0:
        raise ValueError('invalid loss counters')
    destroyed={}; reused=[]
    for e in sorted(events,key=lambda e:e['seq']):
        if e['k']==8: destroyed[e['d'][0]]=e['seq']
        if e['k']==7 and e['d'][22] in destroyed:
            reused.append(dict(query=e['seq'],model=e['d'][22],previousDestroy=destroyed[e['d'][22]]))
    reason=h.get('reason','missing')
    normal=reason in ('console','timeout')
    if h['schema']==2 and not baseline: unavailable['baseline_missing']+=1
    return dict(quality='partial' if not normal or any(drops) or contention or unavailable or changed else 'complete',
        terminationReason=reason,normalCompletion=normal,
        officialMechanismValidated=False,counts=dict(zip(NAMES,counts)),missingCoreKinds=[NAMES[i] for i in [0,1,2,4,5,6] if not counts[i]],
        missingCollisionObservations=[NAMES[i] for i in [3,7] if not counts[i]],unavailable=dict(unavailable),
        dropped=dict(zip(NAMES,drops)),contention=contention,solverReturns=dict(solver),overlapQueries=overlap,inputChangedQueries=changed,
        destroyEvents=counts[8],queryAfterDestroyUnresolvedReuse=reused,
        sampledControllerStates=dict(collections.Counter(s['controllerState'] for s in baseline)),
        baselineSamples=sorted(baseline,key=lambda s:s['seq']),
        lifetimeConclusion='Frame samples are not creation/destruction hooks; transitions between frames, address reuse and references remain unresolved. No leak/UAF verdict.',
        allsolidConclusion='Raw native flags only. Geometry/movement equivalence is not established.',queries=traces)
def main():
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument('capture',type=Path); parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    try:
        result=analyze([json.loads(line) for line in args.capture.read_text(encoding='utf-8').splitlines() if line.strip()])
        text=json.dumps(result,ensure_ascii=False,indent=2,allow_nan=False)
    except (OSError,ValueError,KeyError,TypeError) as error:
        print('capture rejected:',error); return 2
    if args.output: args.output.write_text(text+'\n',encoding='utf-8')
    else: print(text)
    return 0 if result['quality']=='complete' and not result['missingCoreKinds'] and not result['missingCollisionObservations'] else 3
if __name__=='__main__': raise SystemExit(main())
