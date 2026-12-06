"""Reproduce the group round1 analysis from untouched game logs; no native calls."""
from collections import Counter, defaultdict
import copy
import hashlib
import json
import math
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'tools'))
import analyze_portal_group_probe as p

INPUT = ROOT / 'TestLog/官方原理复刻测试/C02/官方分组/1'
OUT = Path(__file__).with_name('c02-group-round1-analysis.json')
NAMES = p.NAMES
CUTS = ('original','world-front','wall-back','hole-sides','upper','lower','left','right','tube','hole')
DIAGNOSTICS = ('center','hold','withdraw','rim-left','rim-right','rim-top','rim-bottom',
               'tube-left','tube-right','tube-top','tube-bottom')

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def counts(items):
    return dict(Counter(items))

def stats(items):
    a = sorted(items)
    if not a: return dict(n=0)
    return dict(n=len(a), min=a[0], max=a[-1], total=sum(a),
                p50=a[(len(a)-1)//2], p95=a[math.ceil(.95*len(a))-1], p99=a[math.ceil(.99*len(a))-1])

def state(raw):
    if raw is None: return 'empty-model'
    t = p.trace(raw)
    if t['startsolid'] or t['allsolid']: return 'overlap'
    return 'hit' if t['fraction'] < 1 else 'clear'

def brief(raw):
    if raw is None: return None
    t = p.trace(raw)
    return dict(state=state(raw), **{k:t[k] for k in ('fraction','normal','startsolid','allsolid','contents')})

def ray_key(words):
    # Padding contains uninitialized caller bytes, and is not part of query identity.
    return tuple(words[i] for i in (*range(3),*range(4,7),*range(8,11),*range(12,15),16)) + (words[17]&65535,)

def candidate_key(e):
    # The local world entity pointers differ between the server and client domains.
    return tuple(e['candidate'][:19]+e['candidate'][20:])

def locate(pieces, ray, raw):
    """Re-evaluate the recorded geometric attribution policy, not engine face IDs."""
    if state(raw)!='hit': return dict(overflow=False,candidates=[])
    t=p.trace(raw); f=p.v.f32
    start,delta,extent=(p.v.floats(ray[i:i+3]) for i in (0,4,12))
    center=[f(a+f(b*t['fraction'])) for a,b in zip(start,delta)]
    candidates=[]
    for i,piece in enumerate(pieces):
        gaps=[p.g.dot(q['normal'],center)-q['distance']-sum(abs(n)*x for n,x in zip(q['normal'],extent)) for q in piece['planes']]
        if any(gap>.125 for gap in gaps): continue
        for j,(plane,gap) in enumerate(zip(piece['planes'],gaps)):
            if p.g.dot(plane['normal'],t['normal'])<.9999 or abs(gap)>.125: continue
            if len(candidates)==16: return dict(overflow=True,candidates=candidates)
            candidates.append([i,j])
    return dict(overflow=False,candidates=candidates)

def located_models(models,header):
    result={i:copy.deepcopy(m['pieces']) for i,m in models.items()}
    entry,exit=(p.g.Frame(tuple(header['collisionFrames'][s]['center']),tuple(header['collisionFrames'][s]['angles'])) for s in (header['entrySide'],1-header['entrySide']))
    rotation,translation,_=p.g.link_transform(entry,exit)
    for piece in result[4]:
        for plane in piece['planes']:
            normal=p.g.mv(rotation,plane['normal'])
            plane['distance']=p.v.f32(plane['distance']+p.g.dot(normal,translation))
            plane['normal']=[p.v.f32(x) for x in normal]
    return result

def summarize_queries(queries, models):
    group_stats = {}
    for i, name in enumerate(NAMES):
        selected = [e for e in queries if e['selected']==i]
        refs = [e['groups'][i] for e in queries]
        source_states = Counter()
        source_cuts = Counter()
        for r in refs:
            s = state(r['trace']); candidates = r['sources']['candidates']
            attribution = 'multiple' if len(candidates)>1 else 'single' if candidates else 'none'
            source_states[s+':'+attribution] += 1
            for piece, plane in candidates:
                source_cuts[CUTS[models[i]['pieces'][piece]['planes'][plane]['source'][4]]] += 1
        group_stats[name] = dict(states=counts(state(r['trace']) for r in refs),
            selected=len(selected), selectedStates=counts(state(e['candidate']) for e in selected),
            attributionByState=dict(source_states), sourceCandidateCuts=dict(source_cuts),
            overflow=sum(r['sources']['overflow'] for r in refs))
    field_counts = Counter()
    for e in queries:
        field_counts.update(p.v.difference(p.trace(e['world']),p.trace(e['candidate'])))
    geometric_keys = {'startsolid','allsolid','fraction','left','start','end','normal'}
    differences = [e for e in queries if geometric_keys.intersection(p.v.difference(p.trace(e['world']),p.trace(e['candidate'])))]
    transitions = counts(state(e['world'])+'->'+state(e['candidate']) for e in queries)
    remote=[]
    for e in queries:
        r=e['groups'][4]['trace']
        if r is None or not p.hit(r): continue
        fraction=p.trace(r)['fraction']; best=p.trace(e['candidate'])['fraction']
        remote.append('hole-miss' if not e['inHole'] else 'later' if fraction>best else 'tie' if fraction==best else 'earlier')
    return dict(n=len(queries), groups=group_stats, transitions=transitions,
                worldCandidateDifferenceFields=dict(field_counts), geometricDifferenceQueries=len(differences),
                inHole=sum(e['inHole'] for e in queries), spatialUnproven=sum(bool(e['coverageGaps']) for e in queries),
                metadataAvailable=sum(e['metadataAvailable'] for e in queries), remoteHitSelection=counts(remote))

def capture(path):
    rows = p.v.read(path); header, footer = rows[0], rows[-1]
    movement = p.v.read(path.parent / header['movementFile'])
    validation = p.analyze(rows, movement)
    mv = p.v._movement.analyze(movement)
    models = {r['group']:r for r in rows if r.get('type')=='model'}
    inputs = {r['side']:r for r in rows if r.get('type')=='input'}
    queries = [r for r in rows if r.get('type')=='query']
    real = [e for e in queries if not e['synthetic']]
    synthetic = [e for e in queries if e['synthetic']]
    lines = {id(r):line for line,r in enumerate(rows,1)}
    located=located_models(models,header)
    attribution_checks=0
    for e in queries:
        for i,group in enumerate(e['groups']):
            assert locate(located[i],e['ray'],group['trace'])==group['sources'], (path.name,e['seq'],e['diagnostic'],i,'attribution mismatch')
            attribution_checks+=1
    for r in rows:
        if r.get('type')=='back':
            assert locate(inputs[r['side']]['pieces'],r['ray'],r['trace'])==r['sources'], 'back attribution mismatch'
            attribution_checks+=1
    diagnostics = []
    for i in range(11):
        a,b = (next(e for e in synthetic if e['domain']==d and e['diagnostic']==i) for d in (1,2))
        diagnostics.append(dict(name=DIAGNOSTICS[i],line=lines[id(a)],ray=p.v.floats(a['ray'][:3]+a['ray'][4:7]+a['ray'][12:15]),
            world=brief(a['world']), candidate=brief(a['candidate']), selected=NAMES[a['selected']] if a['selected']>=0 else 'none',
            inHole=a['inHole'], groups={NAMES[x['group']]:brief(x['trace']) for x in a['groups']},
            domainsEqual=ray_key(a['ray'])==ray_key(b['ray']) and a['groups']==b['groups'] and candidate_key(a)==candidate_key(b)))
    backs = []
    for r in rows:
        if r.get('type')!='back': continue
        t=p.trace(r['trace'])
        backs.append(dict(side=r['side'],domain=r['domain'],brush=r['brush'],name=r['name'],line=lines[id(r)],
            sourceFaces=[inputs[r['side']]['pieces'][i]['planes'][j]['source'] for i,j in r['sources']['candidates']],
            trace=t))
    # Retain replay multiplicity: compare sets for equal command/tick/site/semantic Ray, never arbitrary zip.
    paired = defaultdict(lambda:defaultdict(list))
    for e in real: paired[e['cmd'],e['tick'],e['site'],e['mask'],ray_key(e['ray'])][e['domain']].append(e)
    both = [v for v in paired.values() if 1 in v and 2 in v]
    unequal = []
    for pair in both:
        group_sets = [{json.dumps(e['groups'],sort_keys=True) for e in pair[d]} for d in (1,2)]
        candidate_sets = [{candidate_key(e) for e in pair[d]} for d in (1,2)]
        if group_sets[0]!=group_sets[1] or candidate_sets[0]!=candidate_sets[1]:
            unequal.append(dict(serverSeq=[e['seq'] for e in pair[1]], clientSeq=[e['seq'] for e in pair[2]]))
    sites = []
    for d in (1,2):
        for site,name in enumerate(p.v.SITES):
            subset = [e for e in real if e['domain']==d and e['site']==site]
            c = next(c for c in footer['sites'] if c['domain']==d and c['site']==site)
            sites.append(dict(domain=d,name=name,counters=c,worldStates=counts(state(e['world']) for e in subset),
                candidateStates=counts(state(e['candidate']) for e in subset),
                candidateUpwardHits=sum(state(e['candidate'])=='hit' and p.trace(e['candidate'])['normal'][2]>=.7 for e in subset),
                zeroLength=sum(all(x==0 for x in p.v.floats(e['ray'][4:7])) for e in subset)))
    examples = defaultdict(list)
    for e in real:
        tags=[]
        if state(e['world'])=='hit' and state(e['candidate'])=='clear':tags.append('wall-hit-candidate-clear')
        if state(e['groups'][2]['trace'])=='overlap':tags.append('tube-overlap-excluded')
        if state(e['groups'][4]['trace']) in ('hit','overlap'):tags.append('remote-contact')
        if any(len(g['sources']['candidates'])>1 for g in e['groups']):tags.append('ambiguous-source')
        if e['site'] in range(4,8) and state(e['candidate']) in ('hit','overlap'):tags.append('ground-candidate-contact')
        for tag in tags:
            if len(examples[tag])<3:
                examples[tag].append(dict(seq=e['seq'],line=lines[id(e)],domain=e['domain'],site=p.v.SITES[e['site']],
                    world=brief(e['world']),candidate=brief(e['candidate']),selected=e['selected'],inHole=e['inHole'],groups=e['groups']))
    return dict(file=path.name,header=header,validation={k:v for k,v in validation.items() if k!='differences'},
        movement=dict(quality=mv['quality'],issues=mv['issues'],missingCoverage=mv['missingCoverage'],
                      footer=movement[-1],eventKinds=counts(p.v._movement.KINDS[e['kind']] for e in movement[1:-1])),
        real=summarize_queries(real,models),diagnosticSummary=summarize_queries(synthetic,models),diagnostics=diagnostics,
        nativeQueries=sum(r['trace'] is not None for e in queries for r in e['groups']),
        geometricAttributionChecks=attribution_checks,
        models=[dict(group=NAMES[i],pieces=len(r['pieces']),brushes=sorted({p['brush'] for p in r['pieces']}),
                     empty=r['empty'],origin=p.v.floats(r['origin']),angles=p.v.floats(r['angles'])) for i,r in models.items()],
        surfaces=backs, sites=sites, pairedReal=dict(keys=len(both),unequal=unequal),
        originalWorldRawEqual=sum(e['original']==e['world'] for e in real),
        runtime=dict(created=footer['created'],destroyed=footer['destroyed'],errors=footer['errors'],
                     restartRequired=footer['restartRequired'],wrongThread=footer['wrongThread'],contention=footer['contention']),
        elapsedMs=dict(real=stats(e['elapsed']*1000/header['frequency'] for e in real),
                       diagnostics=stats(e['elapsed']*1000/header['frequency'] for e in synthetic)),examples=dict(examples))

def main():
    files=sorted(INPUT.iterdir())
    before={f.name:sha(f) for f in files if f.is_file()}
    captures=[capture(p) for p in sorted(INPUT.glob('*.groups.jsonl'))]
    result=dict(schema='c02-group-round1-analysis-1',inputs=before,captures=captures,
        total=dict(captures=len(captures),events=sum(c['movement']['footer']['events'] for c in captures),
            real=sum(c['real']['n'] for c in captures),diagnostics=sum(c['diagnosticSummary']['n'] for c in captures),
            nativeGroupQueries=sum(c['nativeQueries'] for c in captures),
            modelsCreated=sum(c['runtime']['created'] for c in captures),modelsDestroyed=sum(c['runtime']['destroyed'] for c in captures),
            originalWorldRawEqual=sum(c['originalWorldRawEqual'] for c in captures),
            pairedRealKeys=sum(c['pairedReal']['keys'] for c in captures),
            pairedRealUnequal=sum(len(c['pairedReal']['unequal']) for c in captures)),
        replacementApproved=False)
    assert before=={f.name:sha(f) for f in files if f.is_file()}, 'capture changed during analysis'
    OUT.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(result['total'],ensure_ascii=False))
    for c in captures:
        print(json.dumps(dict(epoch=c['header']['epoch'],quality=c['validation']['quality'],issues=c['validation']['issues'],
            movementIssues=c['movement']['issues'],real=c['real']['n'],models=c['models'],realGroups=c['real']['groups'],
            transitions=c['real']['transitions'],geometricDiff=c['real']['geometricDifferenceQueries'],
            timing=c['elapsedMs']['real'],paired=c['pairedReal']),ensure_ascii=False))

if __name__=='__main__': main()
