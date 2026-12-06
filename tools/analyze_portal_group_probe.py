"""Validate C02 official-group shadow captures; never approves query replacement."""
import argparse, collections, importlib.util, json, math, pathlib, struct
def load(name):
    s=importlib.util.spec_from_file_location(name,pathlib.Path(__file__).with_name(name+'.py'))
    m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
v=load('analyze_portal_query_comparison');g=load('portal_group_geometry')
require=v.require
NAMES=('world','wall','tube','hole','remote')
def words(data,count):
    require(isinstance(data,list) and len(data)==count and all(type(x) is int and 0<=x<=0xffffffff for x in data),'invalid raw words')
    return data
def vector(data):
    require(isinstance(data,list) and len(data)==3 and all(type(x) in (int,float) and math.isfinite(x) for x in data),'invalid vector')
def bits(data):return list(struct.unpack('<'+'I'*len(data),struct.pack('<'+'f'*len(data),*data)))
def trace(data):return v.decode(words(data,21))
def hit(data):
    t=trace(data);return t['fraction']<1 or t['startsolid'] or t['allsolid']
def coverage_gaps(ray,entry,exit_frame,remote):
    start,delta,extents=(v.floats(ray[i:i+3]) for i in (0,4,12))
    require(all(math.isfinite(x) for vec in (start,delta,extents) for x in vec) and all(x>=0 for x in extents),'invalid spatial Ray')
    lo=[min(a,a+b)-r-.125 for a,b,r in zip(start,delta,extents)]
    hi=[max(a,a+b)+r+.125 for a,b,r in zip(start,delta,extents)]
    corners=[tuple(hi[i] if n&(1<<i) else lo[i] for i in range(3)) for n in range(8)]
    def covered(points,frame,wall):
        low,high=((-100,-200,-200),(0,200,200)) if wall else ((0,-100,-126),(200,100,126))
        bounds=[frame.point(tuple(high[i] if n&(1<<i) else low[i] for i in range(3))) for n in range(8)]
        lower=[min(x[i] for x in bounds) for i in range(3)];upper=[max(x[i] for x in bounds) for i in range(3)]
        forward=g.mv(frame.matrix,(1,0,0));depth=[g.dot(forward,g.add(x,g.scale(frame.center,-1))) for x in points]
        distances=[-d-.01 if wall else d-.1 for d in depth]
        clipped=[x for x,d in zip(points,distances) if d>=0]
        for i in range(8):
            for axis in range(3):
                if i&(1<<axis):continue
                j=i|(1<<axis);a,b=distances[i],distances[j]
                if (a<0)==(b<0):continue
                clipped.append(g.add(points[i],g.scale(g.add(points[j],g.scale(points[i],-1)),a/(a-b))))
        return all(lower[i]-1e-6<=p[i]<=upper[i]+1e-6 for p in clipped for i in range(3))
    a,b=(g.Frame(tuple(f['center']),tuple(f['angles'])) for f in (entry,exit_frame))
    flags=(0 if covered(corners,a,False) else 1)|(0 if covered(corners,a,True) else 2)
    if remote:
        rotation,translation,_=g.link_transform(b,a)
        if not covered([g.add(g.mv(rotation,p),translation) for p in corners],b,False):flags|=4
    return flags
def meshes(pieces):
    require(isinstance(pieces,list) and len(pieces)<=512,'invalid piece inventory')
    for p in pieces:
        require(type(p['brush']) is int and -1<=p['brush'] and type(p['contents']) is int and 0<p['contents']<=0xffffffff,'invalid brush identity')
        planes=p['planes'];require(4<=len(planes)<=64,'invalid planes')
        for plane in planes:
            vector(plane['normal']);require(abs(sum(x*x for x in plane['normal'])-1)<.0001 and math.isfinite(plane['distance']),'invalid plane')
            s=plane['source'];require(len(s)==5 and all(type(x) is int for x in s) and s[4] in range(10),'invalid plane provenance')
            require(s[0]==p['brush'] if s[4]==0 else s[0]==-1,'invalid source brush')
        vertices=v.floats(p['vertices']);require(len(vertices)%3==0 and 4<=len(vertices)//3<=256 and all(math.isfinite(x) for x in vertices),'invalid vertices')
        nv=len(vertices)//3;lines=words(p['lines'],len(p['lines']));refs=words(p['refs'],len(p['refs']));poly=words(p['polygons'],len(p['polygons']))
        require(len(poly)==4*len(planes) and nv+len(planes)==len(lines)+2 and len(refs)==2*len(lines),'nonclosed topology')
        for line in lines:require(line&65535<nv and line>>16<nv and line&65535!=line>>16,'bad edge')
        uses=collections.Counter()
        for ref in refs:require(ref&65535<len(lines) and ref>>16 in (0,1),'bad edge endpoint');uses[ref&65535,ref>>16]+=1
        require(all(uses[i,0]==uses[i,1]==1 for i in range(len(lines))),'edge use mismatch')
        next_ref=0
        for i in range(len(planes)):
            first,count=poly[i*4]&65535,poly[i*4]>>16
            require(first==next_ref and count>=3 and first+count<=len(refs),'polygon range mismatch');next_ref+=count
            n=v.floats(poly[i*4+1:i*4+4]);require(all(abs(a-b)<1e-6 for a,b in zip(n,planes[i]['normal'])),'polygon normal mismatch')
        require(next_ref==len(refs),'unused references')
def attribution(a,pieces):
    require(type(a.get('overflow')) is bool and isinstance(a.get('candidates'),list) and len(a['candidates'])<=16,'invalid attribution')
    require(len({tuple(x) for x in a['candidates']})==len(a['candidates']),'duplicate attribution')
    for pair in a['candidates']:
        require(len(pair)==2 and all(type(x) is int for x in pair),'invalid face reference')
        i,j=pair;require(0<=i<len(pieces) and 0<=j<len(pieces[i]['planes']),'face reference out of range')
def select(e,metadata):
    groups=[x['trace'] for x in e['groups']];selected=-1;fraction=2
    if groups[0] is not None:selected=0;fraction=trace(groups[0])['fraction']
    hole=groups[3] is not None and hit(groups[3])
    for i in (2,1,4):
        if groups[i] is None or (i==4 and not hole):continue
        t=trace(groups[i])
        if i==2 and t['startsolid']:continue
        if t['fraction']<fraction:selected=i;fraction=t['fraction']
    if fraction>1:
        selected=-1;expected=[0]*21;expected[11]=0x3f800000
        start,offset,delta=(v.floats(e['ray'][i:i+3]) for i in (0,8,4));origin=[v.f32(a-b) for a,b in zip(start,offset)]
        expected[:6]=bits(origin+[v.f32(a+b) for a,b in zip(origin,delta)]);available=False
    else:
        expected=groups[selected].copy();available=metadata['valid']
        if available:
            for i in (12,15,16,19):expected[i]=metadata['trace'][i]
    require(e['selected']==selected and e['inHole']==hole and e['metadataAvailable']==available and e['candidate']==expected,'official selection/metadata mismatch')
def counters(footer,real):
    rows=footer['sites'];require(len(rows)==24,'missing site counters');found={};samples=collections.Counter((r['domain'],r['site']) for r in real)
    for c in rows:
        d,s=c['domain'],c['site'];require(d in (1,2) and type(s) is int and s in range(12) and (d,s) not in found,'invalid site counter')
        for key in ('seen','inside','sampled','outside','unsupported','invalid','stride','limit'):require(type(c[key]) is int and 0<=c[key]<=0xffffffff,'invalid counter')
        require(c['seen']==c['inside']+c['outside']+c['unsupported']+c['invalid'] and c['inside']==c['sampled']+c['stride']+c['limit'],'counter balance mismatch')
        require(c['sampled']==samples[d,s] and c['sampled']<=v.SITE_LIMITS[s],'sample counter mismatch');found[d,s]=c
    return found
def analyze(rows,movement=None):
    require(len(rows)>=13,'missing header/footer');h,end=rows[0],rows[-1];issues=[]
    require(h.get('schema')=='c02-group-shadow-1' and end.get('complete') is True,'schema/incomplete file')
    require(h.get('readonly') is True and h.get('replacementApproved') is False and h.get('constructor')=='polyhedron8' and h.get('traceSlot')==37,'invalid experiment contract')
    require(h.get('scope')=='world-brush-only' and h.get('metadataOrigin')=='entry-back-surface-engine-trace' and h.get('half')==[96]*3,'invalid scope')
    require(h.get('unsupported')==['displacement','static-prop','dynamic-entity','C04-proxy-lifecycle'],'missing coverage limits')
    require(h.get('entrySide') in (0,1) and type(h.get('epoch')) is int and h['epoch']>0 and type(h.get('thread')) is int and h['thread']>0 and h.get('frequency',0)>0,'invalid capture identity')
    require(h.get('moduleSha')==v._movement.MODULE_SHA+['fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'],'frozen module mismatch')
    for key in ('renderFrames','collisionFrames'):
        require(len(h[key])==2,'missing frames')
        for f in h[key]:vector(f['center']);vector(f['angles'])
    inputs={};backs={};models={};queries=[]
    for r in rows[1:-1]:
        kind=r.get('type');require(kind in ('input','back','model','query'),'unknown record')
        if kind=='input':
            s=r['side'];require(s in (0,1) and s not in inputs,'input identity');meshes(r['pieces']);inputs[s]=r['pieces']
        elif kind=='back':
            key=(r['side'],r['domain']);require(key[0] in (0,1) and key[1] in (1,2) and key not in backs,'back identity');backs[key]=r
        elif kind=='model':
            i=r['group'];require(type(i) is int and i in range(5) and i not in models,'model identity');meshes(r['pieces'])
            require(r['empty']==(not r['pieces']) and r['sourceSide']==(1-h['entrySide'] if i==4 else h['entrySide']),'model source mismatch')
            for key in ('origin','angles'):require(all(math.isfinite(x) for x in v.floats(words(r[key],3))),'nonfinite pose')
            models[i]=r
        else:queries.append(r)
    require(len(inputs)==2 and len(backs)==4 and len(models)==5,'missing model/source inventory')
    for (s,d),r in backs.items():
        require(all(r.get(k) is True for k in ('valid','nameValid','queryOk')) and isinstance(r.get('name'),str) and len(r['name'])<128,'unavailable back surface')
        words(r['ray'],20);trace(r['trace']);attribution(r['sources'],inputs[s]);require(r['sources']['candidates'] and not r['sources']['overflow'],'missing back geometry')
        candidates=r['sources']['candidates'];brush=inputs[s][candidates[0][0]]['brush'] if len(candidates)==1 else -1;require(r['brush']==brush,'back brush mismatch')
    require(end['records']==len(queries) and len(queries)<=1312,'record count mismatch')
    count=sum(not m['empty'] for m in models.values());require(end['created']==end['destroyed']==count,'model lifecycle imbalance')
    if end.get('errors')!=0 or end.get('restartRequired') is not False:issues.append('runtime-fault')
    if end.get('wrongThread') or end.get('contention'):issues.append('skipped-observations')
    by_seq={};real=[];diagnostics=[];seen=set();differences=[];source_counts=collections.Counter();unproven=0
    if movement is None:issues.append('paired-movement-unavailable')
    else:
        mr=v._movement.analyze(movement)
        if mr['quality']!='complete':issues.append('paired-movement-partial')
        require(all(h[k]==movement[0][k] for k in ('build','epoch','reason')),'paired capture identity mismatch')
        by_seq={r['seq']:r for r in movement[1:-1]}
    for e in queries:
        require(e['domain'] in (1,2) and e['thread']==h['thread'] and type(e['synthetic']) is bool,'query identity')
        words(e['ray'],20);trace(e['world']);trace(e['candidate']);require(e['ok'] is True,'query guard/native failure')
        require(len(e['groups'])==5 and [r['group'] for r in e['groups']]==list(range(5)),'group order mismatch')
        for i,r in enumerate(e['groups']):
            require((r['trace'] is None)==models[i]['empty'],'empty/native model mismatch');attribution(r['sources'],models[i]['pieces'])
            if r['trace'] is not None:trace(r['trace'])
            source_counts['ambiguous' if len(r['sources']['candidates'])>1 else 'candidate' if r['sources']['candidates'] else 'unavailable']+=1
        select(e,backs[h['entrySide'],e['domain']])
        gaps=coverage_gaps(e['ray'],h['collisionFrames'][h['entrySide']],h['collisionFrames'][1-h['entrySide']],e['inHole'])
        require(type(e.get('coverageGaps')) is int and e['coverageGaps']==gaps and e.get('spatialCoverage')==('unproven' if gaps else 'bounded'),'spatial coverage mismatch')
        unproven+=bool(gaps)
        if e['synthetic']:
            require(e['seq']==0 and e['original'] is None and e['originalUnchanged'] is None and e['diagnostic'] in range(11),'diagnostic impersonates movement');diagnostics.append(e)
        else:
            require(type(e['seq']) is int and e['seq']>0 and e['seq'] not in seen,'duplicate real query');seen.add(e['seq']);real.append(e)
            require(e['originalUnchanged'] is True,'original mutation');trace(e['original'])
            require(v.site_for(e['domain'],e['callerRva'])==e['site'] and e['kind'] in (9,13),'caller/site mismatch')
            if movement is not None:
                src=by_seq.get(e['seq']);require(src is not None,'missing movement event')
                require(all(src[k]==e[k] for k in ('cmd','tick','domain','kind','thread')) and src['complete'] and src['valid']&41==41 and src['d'][50]==1,'movement identity/state mismatch')
                require(src['d'][:20]==e['ray'] and src['d'][29:50]==e['original'] and src['d'][20]==e['mask'],'paired ray/trace/mask mismatch')
                require(src['caller']-movement[0]['server' if e['domain']==1 else 'client']==e['callerRva'],'paired caller mismatch')
        fields=v.difference(trace(e['world']),trace(e['candidate']))
        if fields:differences.append(dict(domain=e['domain'],seq=e['seq'],synthetic=e['synthetic'],diagnostic=e['diagnostic'],selected=e['selected'],fields=fields))
    require(sorted((e['domain'],e['diagnostic']) for e in diagnostics)==[(d,i) for d in (1,2) for i in range(11)],'missing/duplicate diagnostics')
    counters(end,real);coverage=collections.Counter(e['domain'] for e in real)
    if unproven:issues.append('spatial-coverage-unproven')
    for d in (1,2):
        if not coverage[d]:issues.append(f'real-movement-domain-{d}')
    return dict(schema=h['schema'],build=h['build'],epoch=h['epoch'],reason=h['reason'],quality='partial' if issues else 'complete',issues=issues,
        realSamples={str(d):coverage[d] for d in (1,2)},diagnosticSamples=len(diagnostics),models=count,lifecycle=dict(created=end['created'],destroyed=end['destroyed']),
        provenance=dict(source_counts),surfaces=[dict(side=s,domain=d,name=b['name'],brush=b['brush'],candidates=b['sources']['candidates']) for (s,d),b in backs.items()],
        differences=differences,spatiallyUnproven=unproven,unsupported=h['unsupported'],replacementApproved=False)

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('capture',type=pathlib.Path);ap.add_argument('--movement',type=pathlib.Path);ap.add_argument('--out',type=pathlib.Path);args=ap.parse_args()
    try:
        rows=v.read(args.capture);paired=args.movement or args.capture.parent/rows[0]['movementFile']
        result=analyze(rows,v.read(paired) if paired.is_file() else None)
    except (ValueError,KeyError,TypeError,IndexError,struct.error,OSError) as error:print(json.dumps(dict(error=str(error))));return 2
    text=json.dumps(result,ensure_ascii=False,indent=2)
    if args.out:args.out.write_text(text+'\n',encoding='utf-8')
    print(text);return 0 if result['quality']=='complete' else 3
if __name__=='__main__':raise SystemExit(main())
