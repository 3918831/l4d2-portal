"""C02 live world-brush comparisons. Exit 0 means usable capture, never replacement approval."""
import argparse, collections, importlib.util, json, math, pathlib, struct

_movement_spec=importlib.util.spec_from_file_location('c03_validator',pathlib.Path(__file__).with_name('analyze_portal_movement_probe.py'))
_movement=importlib.util.module_from_spec(_movement_spec); _movement_spec.loader.exec_module(_movement)

ROLES=('bbox','aux-hull','ground-quadrants','position-test','other-movement')
SITES=('bbox-list','bbox-direct','hull-list','hull-direct','ground-0','ground-1','ground-2','ground-3','position','utility-hull','server-loop','other')
SITE_ROLES=(0,0,1,1,2,2,2,2,3,4,4,4)
SITE_LIMITS=(64,64,64,64,32,32,32,32,128,32,32,32)
CALLERS=((0xf56c4,0xf56e3,0xf5777,0xf579e,0xf5191,0xf5268,0xf533a,0xf540f,0xf5835,0x3d3f1,0x2a7cf9),
         (0xff454,0xff473,0xff507,0xff52e,0x101011,0x1010e8,0x1011ba,0x10128f,0xff655,0x64e61))
def require(condition,message):
    if not condition: raise ValueError(message)

def f32(value): return struct.unpack('<f',struct.pack('<f',value))[0]
def floats(words):
    require(isinstance(words,list) and all(type(w) is int and 0<=w<=0xffffffff for w in words),'invalid float words')
    return list(struct.unpack('<'+'f'*len(words),struct.pack('<'+'I'*len(words),*words)))

def decode_plane_words(words):
    require(isinstance(words,list) and 16<=len(words)<=1024 and len(words)%4==0,'invalid plane count')
    values=floats(words); require(all(math.isfinite(x) for x in values),'nonfinite plane')
    return [values[i:i+4] for i in range(0,len(values),4)]

def site_for(domain,rva):
    return CALLERS[domain-1].index(rva) if rva in CALLERS[domain-1] else 11

def validate_geometry(header,rows):
    require(type(header.get('models')) is int and 1<=header['models']<=256,'invalid model count')
    require(header.get('geometryCount')==header['models']==len(rows),'geometry count mismatch')
    require(header.get('scope')=='world-brush-only' and header.get('faceMetadata')=='unavailable','geometry scope mismatch')
    require(header.get('half')==[192]*3 and header.get('collectionHalf')==[200]*3,'unsupported region')
    require(header.get('modelAngles')==[0]*3 and header.get('compileMerge')==.01,'compile contract mismatch')
    center=header.get('center'); require(isinstance(center,list) and len(center)==3 and all(math.isfinite(v) for v in center),'invalid center')
    result={}
    for order,g in enumerate(rows):
        require(g.get('type')=='geometry' and g.get('order')==order,'geometry order mismatch')
        require(type(g.get('brush')) is int and g['brush']>=0 and g['brush'] not in result,'duplicate/invalid brush')
        require(type(g.get('contents')) is int and 0<g['contents']<=0xffffffff,'invalid brush contents')
        require(g.get('source') in ('brush','boxbrush') and g.get('faceMetadata')=='unavailable','invalid geometry source')
        require(type(g.get('firstSide')) is int and 0<=g['firstSide']<=65535,'invalid first side')
        original,native=decode_plane_words(g.get('planes')),decode_plane_words(g.get('nativePlanes'))
        require(len(original)==len(native),'native plane count mismatch')
        require(len(g.get('planeIndices',[]))==len(original)==len(g.get('sideIndices',[])),'plane provenance count mismatch')
        for i,(p,n) in enumerate(zip(original,native)):
            require(.99<sum(v*v for v in p[:3])<1.01,'invalid plane normal')
            expected=p[3]
            for axis in range(3): expected=f32(expected-f32(p[axis]*f32(center[axis])))
            require(p[:3]==n[:3] and expected==n[3],'native plane translation mismatch')
            if g['source']=='boxbrush':
                require(len(original)==6 and g['planeIndices'][i]==g['sideIndices'][i]==-1,'invalid box provenance')
            else:
                require(type(g['planeIndices'][i]) is int and g['planeIndices'][i]>=0 and g['sideIndices'][i]==g['firstSide']+i,'invalid brush provenance')
        result[g['brush']]=g
    return result

def validate_sites(end,records):
    rows=end.get('sites'); require(isinstance(rows,list) and len(rows)==24,'missing site counters')
    samples=collections.Counter((e['domain'],e['site']) for e in records)
    seen_roles=[0]*10; sampled_roles=[0]*10; totals=collections.Counter(); indexed={}
    for row in rows:
        d,s=row.get('domain'),row.get('site')
        require(d in (1,2) and type(s) is int and s in range(12) and (d,s) not in indexed,'invalid/duplicate site counter')
        for k in ('seen','inside','sampled','outside','unsupported','invalid','stride','limit'):
            require(type(row.get(k)) is int and 0<=row[k]<=0xffffffff,'invalid site counter value')
            totals[k]+=row[k]
        require(row['seen']==row['inside']+row['outside']+row['unsupported']+row['invalid'],'site seen mismatch')
        require(row['inside']==row['sampled']+row['stride']+row['limit'],'site inside mismatch')
        require(row['sampled']==samples[d,s] and row['sampled']<=SITE_LIMITS[s],'site sampled mismatch')
        if d==2 and s==10: require(row['seen']==0,'client server-loop is impossible')
        seen_roles[(d-1)*5+SITE_ROLES[s]]+=row['seen']; sampled_roles[(d-1)*5+SITE_ROLES[s]]+=row['sampled']
        indexed[d,s]=row
    require(end.get('eligibleByRole')==seen_roles and end.get('selectedByRole')==sampled_roles,'role counter mismatch')
    require(end.get('outsideOrUnsupported')==totals['outside']+totals['unsupported']+totals['invalid'],'exclusion counter mismatch')
    for k in ('stride','limit'): require(end.get(k)==totals[k],k+' counter mismatch')
    return indexed

def eligibility(source,header):
    d=source['d']
    if source['valid']&41!=41: return 'invalid'
    if d[16]: return 'unsupported'
    if d[17]&255>1 or (d[17]>>8)&255>1: return 'invalid'
    start,delta,offset,extent=(floats(d[i:i+3]) for i in (0,4,8,12))
    outside=False
    for i in range(3):
        if not all(math.isfinite(v[i]) for v in (start,delta,offset,extent)) or extent[i]<0: return 'invalid'
        a=f32(start[i]-f32(header['center'][i])); z=f32(a+delta[i])
        if not math.isfinite(a) or not math.isfinite(z): return 'invalid'
        margin=min(f32(192+f32(min(a,z)-extent[i])),f32(192-f32(max(a,z)+extent[i])))
        if not math.isfinite(margin): return 'invalid'
        outside|=margin<0
    return 'outside' if outside else 'inside'

def replay_sampling(movement,header,counters,records):
    mh=movement[0]; by={}; chains={}; expected=[]
    tally={(d,s):collections.Counter() for d in (1,2) for s in range(12)}
    for e in movement[1:-1]:
        ancestors=chains.get(e['parent'],[]); chain=ancestors+([by[e['parent']]['kind']] if e['parent'] else [])
        by[e['seq']]=e; chains[e['seq']]=chain
        if e['kind'] not in (9,13) or 1 not in chain or any(k in chain for k in (9,13)): continue
        s=site_for(e['domain'],e['caller']-mh['server' if e['domain']==1 else 'client'])
        c=tally[e['domain'],s]; c['seen']+=1
        status=eligibility(e,header); c[status]+=1
        if status!='inside': continue
        if c['sampled']>=SITE_LIMITS[s]: c['limit']+=1
        elif s!=8 and (c['inside']-1)%8: c['stride']+=1
        else: c['sampled']+=1; expected.append(e['seq'])
    require(expected==[e['seq'] for e in records],'paired sampler sequence mismatch')
    for key,c in tally.items():
        for field in ('seen','inside','sampled','outside','unsupported','invalid','stride','limit'):
            require(c[field]==counters[key][field],f'paired sampler counter mismatch: {key}:{field}')

def empty_reduction(ray):
    start,offset,delta=(floats(ray[i:i+3]) for i in (0,8,4))
    origin=[f32(a+b) for a,b in zip(start,offset)]
    end=[f32(a+b) for a,b in zip(origin,delta)]
    words=[0]*21
    words[:6]=struct.unpack('<6I',struct.pack('<6f',*origin,*end))
    words[11]=0x3f800000
    return words
def decode(words):
    if not isinstance(words,list) or len(words)!=21: raise ValueError('missing trace84')
    raw=struct.pack('<21I',*words)
    f=lambda offset: struct.unpack_from('<f',raw,offset)[0]
    values=dict(start=[f(i) for i in (0,4,8)],end=[f(i) for i in (12,16,20)],
        normal=[f(i) for i in (24,28,32)],distance=f(36),fraction=f(44),contents=words[12],
        allsolid=bool(raw[54]),startsolid=bool(raw[55]),left=f(56),
        disp=struct.unpack_from('<H',raw,52)[0],surfaceProps=raw[64:66].hex(),surfaceFlags=raw[66:68].hex(),
        surfacePropsIndex=struct.unpack_from('<h',raw,64)[0],surfaceFlagsBits=struct.unpack_from('<H',raw,66)[0],entity=words[19])
    require(all(math.isfinite(f(i)) for i in range(0,40,4)) and math.isfinite(values['fraction'])
        and math.isfinite(values['left']),'nonfinite trace')
    require(0<=values['fraction']<=1,'fraction outside range')
    return values
def difference(a,b):
    # Exact flags/contents; float tolerances are reporting thresholds, raw data is retained.
    fields=[key for key in ('startsolid','allsolid','contents','disp') if a[key]!=b[key]]
    for key,tol in (('fraction',.002),('left',.002)):
        if abs(a[key]-b[key])>tol: fields.append(key)
    for key,tol in (('start',.05),('end',.05)):
        if any(abs(x-y)>tol for x,y in zip(a[key],b[key])): fields.append(key)
    if a['fraction']<1 and b['fraction']<1 and not (a['startsolid'] or b['startsolid']):
        if any(abs(x-y)>.01 for x,y in zip(a['normal'],b['normal'])): fields.append('normal')
    return fields
def analyze(rows,movement=None):
    require(len(rows)>=2,'missing header/footer')
    h,end=rows[0],rows[-1]
    require(h.get('schema') in ('c02-live-query-1','c02-live-query-2'),'schema mismatch')
    extended=h['schema']=='c02-live-query-2'
    require(end.get('complete') is True and 'records' in end,'missing footer')
    geometry={}; counters={}
    if extended:
        count=h.get('geometryCount'); require(type(count) is int and 1<=count<=256,'invalid geometry count')
        geometry=validate_geometry(h,rows[1:count+1]); records=rows[count+1:-1]
    else: records=rows[1:-1]
    require(end['records']==len(records),'record count mismatch')
    issues=[]; diffs=[]; coverage=collections.Counter(); full_world=0; overlaps=0; zero_length=0
    site_coverage=collections.Counter(); site_hits=collections.Counter(); metadata=collections.Counter(); ties=[]
    semantics={d:dict(groundQueries=0,groundWorldHits=0,groundSupportCandidates=0,positionQueries=0,positionWorldOverlap=0,positionLocalOverlap=0) for d in (1,2)}
    if extended:
        counters=validate_sites(end,records)
        if any(c['invalid'] for c in counters.values()): issues.append('invalid source queries excluded')
        require(end.get('created')==len(geometry),'created/geometry mismatch')
    if h.get('readonly') is not True: issues.append('readonly contract absent')
    if end.get('created')!=end.get('destroyed'): issues.append('owned model release imbalance')
    if end.get('errors',0): issues.append('runtime errors')
    for key in ('wrongThread','contention'):
        if end.get(key,0): issues.append(f'excluded queries: {key}')
    by_seq={}
    if movement is not None:
        require(movement and h.get('build')==movement[0].get('build') and h.get('epoch')==movement[0].get('epoch'),'movement identity mismatch')
        validation=_movement.analyze(movement)
        if validation['quality']!='complete': issues.append('paired movement capture is partial')
        require(h.get('moduleSha')==movement[0]['moduleSha']+['fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'],'paired module identity mismatch')
        by_seq={e['seq']:e for e in movement[1:] if 'seq' in e}
        if extended: replay_sampling(movement,h,counters,records)
    seen=set()
    for e in records:
        require(e.get('type')=='query','unexpected row')
        require(e.get('domain') in (1,2) and e.get('role') in range(len(ROLES)),'invalid domain/role')
        require(e['seq'] not in seen,'duplicate source query'); seen.add(e['seq'])
        if extended:
            s=e.get('site'); require(type(s) is int and s in range(12) and SITE_ROLES[s]==e['role'],'site/role mismatch')
            require(site_for(e['domain'],e.get('callerRva'))==s,'caller/site mismatch')
            require(e.get('kind') in (9,13) and (s==11 or e['kind']==(13 if s in (0,2,4,5,6,7) else 9)),'site/query kind mismatch')
            require(e.get('thread')==h.get('thread'),'owner thread mismatch')
            require(type(e.get('mask')) is int and 0<=e['mask']<=0xffffffff,'invalid mask')
        if movement is not None:
            original=by_seq.get(e['seq']); require(original is not None,'missing movement source')
            for key in ('cmd','tick','domain','kind','thread'): require(original[key]==e[key],f'movement {key} mismatch')
            require(original['kind'] in (9,13),'source is not engine query')
            if not original['complete'] or original['valid']&41!=41 or original['d'][50]!=1:
                issues.append(f"query {e['seq']}: invalid paired source state")
            require(original['d'][:20]==e['ray'] and original['d'][29:50]==e['original'],'source Ray/trace mismatch')
            if extended:
                base=movement[0]['server' if e['domain']==1 else 'client']
                require(original['caller']==e['caller'] and e['caller']-base==e['callerRva'] and original['d'][20]==e['mask'],'paired caller/mask mismatch')
        if e.get('status')!='ok' or not all(e.get(k) is True for k in ('guards','rayUnchanged','originalUnchanged')):
            issues.append(f"query {e['seq']}: runtime contract failure"); continue
        if extended:
            expected=[g['brush'] for g in geometry.values() if g['contents']&e['mask']]
            require([m.get('brush') for m in e.get('models',[])]==expected,'native model set/order mismatch')
            nearest=None; selected=-1; any_start=any_all=False
            for model in e['models']:
                t=decode(model['trace']); any_start|=t['startsolid']; any_all|=t['allsolid']
                if t['fraction']<(decode(nearest)['fraction'] if nearest else 1) or (selected<0 and (t['startsolid'] or t['allsolid'])):
                    selected=model['brush']; nearest=model['trace']
            require(e['selected']==selected and e['anyStart']==any_start and e['anyAll']==any_all,'native reduction mismatch')
            if selected>=0: require(e['nearest']==nearest,'selected native trace mismatch')
            else: require(e['nearest']==empty_reduction(e['ray']),'no-hit default trace mismatch')
        try:
            actual,world,local=(decode(e.get(k)) for k in ('original','world','nearest'))
            require(e.get('models'),'no native models queried')
            for model in e.get('models',[]): decode(model.get('trace'))
        except (ValueError,TypeError,struct.error) as ex:
            issues.append(f"query {e['seq']}: {ex}"); continue
        coverage[(e['domain'],e['role'])]+=1
        semantic=semantics[e['domain']]
        if e['role']==2:
            semantic['groundQueries']+=1
            semantic['groundWorldHits']+=world['fraction']<1
            semantic['groundSupportCandidates']+=bool(world['entity'] and world['normal'][2]>=.7 and world['fraction']<1 and not world['startsolid'] and not world['allsolid'])
        if e['role']==3:
            semantic['positionQueries']+=1
            semantic['positionWorldOverlap']+=bool(world['startsolid'] or world['allsolid'])
            semantic['positionLocalOverlap']+=bool(e.get('anyStart') or e.get('anyAll'))
        if extended:
            site_coverage[e['domain'],e['site']]+=1
            site_hits[e['domain'],e['site']]+=world['fraction']<1 or world['startsolid'] or world['allsolid']
        if world['fraction']<1 and local['fraction']<1:
            for key,field in (('planeDistance','distance'),('surfaceProps','surfaceProps'),('surfaceFlags','surfaceFlags'),('entity','entity')):
                metadata[key]+=world[field]!=local[field]
            equal=[m['brush'] for m in e['models'] if decode(m['trace'])['fraction']==local['fraction']]
            if len(equal)>1: ties.append(dict(seq=e['seq'],brushes=equal,selected=e['selected']))
        delta=struct.unpack('<3f',struct.pack('<3I',*e['ray'][4:7]))
        zero_length+=all(v==0 for v in delta)
        fields=difference(world,local)
        if world['startsolid']!=bool(e.get('anyStart')) and 'startsolid' not in fields: fields.append('startsolid')
        if world['allsolid']!=bool(e.get('anyAll')) and 'allsolid' not in fields: fields.append('allsolid')
        if fields: diffs.append(dict(seq=e['seq'],cmd=e['cmd'],domain=e['domain'],role=ROLES[e['role']],fields=fields,world=world,local=local))
        full_world+=bool(difference(actual,world))
        overlaps+=bool(e.get('anyStart') or e.get('anyAll') or world['startsolid'] or world['allsolid'])
    missing=[f'{d}:{ROLES[r]}' for d in (1,2) for r in (0,1,2) if not coverage[d,r]]
    if not sum(coverage[d,3] for d in (1,2)): missing.append('either-domain:position-test')
    if extended:
        missing += [f'{d}:{SITES[s]}' for d in (1,2) for s in range(len(CALLERS[d-1])) if not site_coverage[d,s]]
        missing += [f'{d}:{SITES[s]}:seen-without-sample' for (d,s),c in counters.items() if c['seen'] and not site_coverage[d,s]]
    return dict(schema=h['schema'],build=h['build'],epoch=h['epoch'],reason=h['reason'],records=len(records),
        quality='partial' if issues else 'complete',issues=issues,coverage='incomplete' if missing else 'observed',
        missingCoverage=missing,byRole={f'{d}:{ROLES[r]}':n for (d,r),n in sorted(coverage.items())},
        worldLocalDifferences=len(diffs),differences=diffs,fullVsWorldDifferences=full_world,overlapSamples=overlaps,zeroLengthSamples=zero_length,
        runtimeCounters=end,replacementApproved=False,
        geometryModels=len(geometry),metadataDifferences=dict(metadata),nearestTies=ties,
        bySite={f'{d}:{SITES[s]}':dict(samples=n,worldHits=site_hits[d,s]) for (d,s),n in sorted(site_coverage.items())},
        unobservedSites=[f'{d}:{SITES[s]}' for d in (1,2) for s in range(11) if not (d==2 and s==10) and not site_coverage[d,s]] if extended else ['legacy:site-counters-unavailable'],
        semanticCoverage={_movement.DOMAINS[d]:v for d,v in semantics.items()},
        semanticGaps=['world/entry-only; no portal space transform','no surface/entity adaptation',
                      'native overlap positive samples required' if not overlaps else 'overlap results still require interpretation']+
                     [f'{_movement.DOMAINS[d]}:ground-support-unobserved' for d in (1,2) if not semantics[d]['groundSupportCandidates']]+
                     [f'{_movement.DOMAINS[d]}:position-overlap-unobserved' for d in (1,2) if not semantics[d]['positionWorldOverlap']],
        limits=['world brushes only; displacement/static props/entities not reconstructed','entry region only; no exit space',
                'nearest/any-solid reduction is diagnostic, not a movement trace combiner','C04 lifecycle remains independent'])
def read(path):
    with pathlib.Path(path).open(encoding='utf-8') as f: return [json.loads(s) for s in f if s.strip()]
def main():
    ap=argparse.ArgumentParser(description=__doc__); ap.add_argument('path',type=pathlib.Path)
    ap.add_argument('--movement',type=pathlib.Path); ap.add_argument('--json',type=pathlib.Path)
    args=ap.parse_args()
    try:
        rows=read(args.path)
        movement=args.movement or args.path.with_name(pathlib.PureWindowsPath(rows[0]['movementFile']).name)
        require(movement.exists(),'paired movement file required')
        result=analyze(rows,read(movement))
    except (ValueError,KeyError,OSError,TypeError,struct.error,OverflowError) as ex: print(f'invalid capture: {ex}'); return 2
    if args.json: args.json.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in result.items() if k!='differences'},ensure_ascii=False,indent=2))
    return 0 if result['quality']=='complete' and result['coverage']=='observed' else 3
if __name__=='__main__': raise SystemExit(main())
