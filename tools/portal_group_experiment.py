"""Prepare numeric fixtures and evaluate actual grouped native traces, never game hooks."""
import argparse
import hashlib
import importlib.util
import json
import math
import pathlib
import struct

ROOT = pathlib.Path(__file__).resolve().parents[1]


def _load(name):
    spec = importlib.util.spec_from_file_location(name, pathlib.Path(__file__).with_name(name + '.py'))
    module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
    return module


g = _load('portal_group_geometry')
c = _load('portal_trace_contract')
v = _load('analyze_portal_query_comparison')
NAMES = ('world', 'wall', 'tube', 'hole', 'remote', 'remote-baked', 'original')


def canonical(x): return json.dumps(x, sort_keys=True, separators=(',', ':'), allow_nan=False)
def words(values): return list(struct.unpack('<' + 'I'*len(values), struct.pack('<' + 'f'*len(values), *values)))


def seal(bundle):
    bundle['digest'] = hashlib.sha256(canonical({k: x for k,x in bundle.items() if k != 'digest'}).encode()).hexdigest()
    return bundle


def ray(center, end, extents=(16, 16, 36), offset=(0, 0, -36)):
    center, end, extents, offset = [tuple(map(g.f32, values)) for values in (center, end, extents, offset)]
    delta = tuple(g.f32(b-a) for a,b in zip(center, end))
    result = []
    for values in (center, delta, offset, extents): result += words(values + (0,))
    return result + [0, int(g.dot(extents, extents) < 1e-6) | (int(any(delta)) << 8), 0, 0]


def decode_ray(raw):
    return {k: v.floats(raw[i:i+3]) for k,i in (('start',0),('delta',4),('offset',8),('extents',12))}


def _model(pieces, name, scene, origin=(0,0,0), angles=(0,0,0)):
    return dict(name=name, scene=scene, origin=list(origin), angles=list(angles),
        pieces=[dict(brush=p.brush, contents=p.contents,
                     planes=[list(plane.normal)+( [plane.dist]) for plane in p.planes],
                     sources=[plane.source for plane in p.planes]) for p in pieces])


def prepare():
    result = dict(schema='c02-group-input-1', builder='polyhedron', scenes=[], models=[], queries=[])
    configurations = [('wall', (0,0,0), (0,90,0)), ('floor', (-90,0,0), (0,45,0)),
                      ('ceiling', (90,0,0), (0,-60,0)), ('oblique', (23,37,11), (-31,121,17))]
    for name, a, b in configurations:
        for blocked in (False, True):
            _scene(result, name + ('-blocked' if blocked else '-open'),
                   g.Frame((128,-64,80), a), g.Frame((-96,160,48), b), blocked)
    _scene(result, 'ground-support', g.Frame((0,0,54), (0,0,0)), g.Frame((256,128,54), (0,90,0)), False, ground=True)
    return seal(result)


def _scene(bundle, label, entry, exit_frame, blocked, ground=False):
    si = len(bundle['scenes'])
    wall = g.box((-16,-100,-100), (0,100,100), 'entry-wall')
    post = g.box((90,-80,-40), (100,-60,40), 'front-post')
    local = [g.transform(p, entry.matrix, entry.center) for p in (wall, post)]
    if ground: local += [g.box((26,2,-8), (38,14,0), 'support-patch')]
    remote_sources = [g.transform(p, exit_frame.matrix, exit_frame.center) for p in (wall, post)]
    remote_sources.append(g.transform(g.box((90,-10,70),(100,10,90),'exit-upper-post'),exit_frame.matrix,exit_frame.center))
    if blocked:
        remote_sources.append(g.transform(g.box((40,-96,-100), (48,96,100), 'exit-obstacle'), exit_frame.matrix, exit_frame.center))
    local_groups = g.build_groups(local, entry)
    remote_groups = g.build_groups(remote_sources, exit_frame)
    rotation, translation, angles = g.link_transform(entry, exit_frame)
    models = {name: _model(local_groups[name], name, si) for name in NAMES[:4]}
    models['remote'] = _model(remote_groups['world'], 'remote', si, translation, angles)
    models['remote-baked'] = _model([g.transform(p, rotation, translation) for p in remote_groups['world']], 'remote-baked', si)
    models['original'] = _model(local, 'original', si)
    ids = {}
    for name in NAMES:
        ids[name] = len(bundle['models']); bundle['models'].append(models[name])
    scene = dict(label=label, models=ids, blocked=blocked, entry=dict(center=entry.center, angles=entry.angles),
                 exit=dict(center=exit_frame.center, angles=exit_frame.angles))
    bundle['scenes'].append(scene)
    if ground:
        # True world-AABB full hull and --, ++, -+, +- ground rays. Only ++
        # overlaps the support patch; the other quadrants have a 2-unit gap.
        hulls = [((-16,-16,0),(16,16,72)), ((-16,-16,0),(0,0,72)),
                 ((0,0,0),(16,16,72)), ((-16,0,0),(0,16,72)), ((0,-16,0),(16,0,72))]
        for i,(lo,hi) in enumerate(hulls):
            mid = tuple((a+b)/2 for a,b in zip(lo,hi)); extent = tuple((b-a)/2 for a,b in zip(lo,hi))
            raw = ray(g.add((24,0,1),mid), g.add((24,0,-1),mid), extent, g.scale(mid,-1))
            _query(bundle, si, 'ground-full' if i == 0 else f'ground-{i-1}', raw, 'hit' if i in (0,2) else 'clear')
        return
    cases = [('center',(60,0,0),(-60,0,0),False,'hit' if blocked else 'clear'),
             ('hold',(0,0,0),(0,0,0),False,'clear'), ('withdraw',(0,0,0),(60,0,0),False,'clear')]
    for name, y, z in [('left',40,0),('right',-40,0),('upper',0,64),('lower',0,-64)]:
        cases.append(('rim-'+name,(60,y,z),(-60,y,z),False,'hit'))
    for name, y, z in [('left',32.15,0),('right',-32.15,0),('upper',0,54.15),('lower',0,-54.15)]:
        cases.append(('tube-'+name,(2,y,z),(-2,y,z),True,'tube'))
    cases += [('outside-hole',(60,60,0),(-60,60,0),True,'outside'),
              ('world-front',(120,-70,0),(60,-70,0),True,'world'),
              ('overlap-exit',(-44,0,0),(-90,0,0),False,'overlap' if blocked else 'clear'),
              ('exit-end',(-90,0,0),(-90,0,0),False,'clear')]
    # Diverging rays enter the hole near its center, then reach an asymmetric
    # exit post. They expose a reversed left axis or an unwanted up-axis flip.
    for name,end,occupied in [('left',(-120,90,0),True),('right',(-120,-90,0),False),
                             ('upper',(-120,0,100),True),('lower',(-120,0,-100),False)]:
        cases.append(('remote-'+name,(2,0,0),end,True,'hit' if blocked or occupied else 'clear'))
    for name,start,end,point,expect in cases:
        raw = ray(entry.point(start), entry.point(end), (0,0,0) if point else (16,16,36), (0,0,0) if point else (0,0,-36))
        _query(bundle, si, name, raw, expect)


def _query(bundle, scene, label, raw, expected):
    bundle['queries'].append(dict(id=len(bundle['queries']), scene=scene, label=label, ray=raw, expected=expected))


def validate(bundle):
    v.require(bundle.get('schema') == 'c02-group-input-1', 'input schema mismatch')
    v.require(bundle.get('builder','planes') in ('planes','polyhedron'), 'unknown native constructor')
    v.require(bundle.get('digest') == hashlib.sha256(canonical({k:x for k,x in bundle.items() if k != 'digest'}).encode()).hexdigest(), 'input digest mismatch')
    v.require(0 < len(bundle['scenes']) <= 64 and len(bundle['models']) <= 512, 'unsupported experiment size')
    for i, scene in enumerate(bundle['scenes']):
        v.require(set(scene['models']) == set(NAMES) and len(set(scene['models'].values())) == 7, 'missing/aliased group')
        for name, mi in scene['models'].items():
            v.require(type(mi) is int and 0 <= mi < len(bundle['models']), 'bad model index')
            v.require(bundle['models'][mi]['name'] == name and bundle['models'][mi]['scene'] == i, 'model identity mismatch')
    for model in bundle['models']:
        g.finite3(model['origin']); g.finite3(model['angles'])
        v.require(len(model['pieces']) <= 256, 'too many convexes')
        for piece in model['pieces']:
            v.require(len(piece['planes']) == len(piece['sources']), 'missing plane provenance')
            g.Convex(tuple(g.Plane(tuple(p[:3]), p[3], source) for p,source in zip(piece['planes'],piece['sources'])), piece['brush'],piece['contents'])
    for i,q in enumerate(bundle['queries']):
        v.require(q['id'] == i and type(q['scene']) is int and 0 <= q['scene'] < len(bundle['scenes']), 'query identity mismatch')
        raw = q['ray']; v.require(len(raw) == 20, 'Ray80 required'); v.floats(raw)
        decoded = decode_ray(raw)
        for vec in decoded.values(): g.finite3(vec)
        v.require(all(x >= 0 for x in decoded['extents']) and raw[16] == 0, 'invalid hull/axis')
        expected_flags = int(g.dot(decoded['extents'],decoded['extents']) < 1e-6) | (int(any(decoded['delta'])) << 8)
        v.require(raw[17] == expected_flags and all(raw[j] == 0 for j in (3,7,11,15,18,19)), 'invalid Ray flags/padding')
        v.require(q['expected'] in ('clear','hit','tube','outside','world','overlap'), 'unknown expectation')


def jobs(bundle):
    return [(q, bundle['scenes'][q['scene']]['models'][name]) for q in bundle['queries'] for name in NAMES]


def emit_header(bundle):
    validate(bundle)
    arr = lambda xs: '{' + ','.join('0x%08xu' % x for x in xs) + '}'
    lines = ['#pragma once', '// Generated numeric fixtures; coordinates and float words preserved.',
             'struct NumericPolygon { unsigned short first, count; unsigned normal[3]; };',
             'struct GroupPiece { unsigned count; const unsigned* planes; unsigned vertices, lines, indices, polygons; const unsigned* vertexData; const unsigned* lineData; const unsigned* indexData; const NumericPolygon* polygonData; };',
             'struct GroupModel { unsigned count; const GroupPiece* pieces; unsigned origin[3], angles[3]; };',
             'struct GroupQuery { unsigned scene, ray[20], models[7]; };', f'static const char kDigest[] = "{bundle["digest"]}";',
             f'static const bool kUsePolyhedron = {str(bundle.get("builder","planes")=="polyhedron").lower()};']
    for mi,m in enumerate(bundle['models']):
        layouts = []
        for pi,p in enumerate(m['pieces']):
            lines.append(f'static const unsigned p{mi}_{pi}[] = {arr(words([n for plane in p["planes"] for n in plane]))};')
            poly = g.polyhedron(g.Convex(tuple(g.Plane(tuple(x[:3]),x[3],s) for x,s in zip(p['planes'],p['sources'])),p['brush'],p['contents']))
            tag = f's{mi}_{pi}'
            lines += [f'static const unsigned {tag}v[] = {arr(words([n for vertex in poly["vertices"] for n in vertex]))};',
                      f'static const unsigned {tag}l[] = {arr([a | b<<16 for a,b in poly["lines"]])};',
                      f'static const unsigned {tag}i[] = {arr([a | b<<16 for a,b in poly["indices"]])};',
                      f'static const NumericPolygon {tag}p[] = {{' + ','.join('{%du,%du,%s}' % (f['first'],f['count'],arr(words(f['normal']))) for f in poly['polygons']) + '};']
            layouts.append('{%du,p%d_%d,%du,%du,%du,%du,%sv,%sl,%si,%sp}' % (len(p['planes']),mi,pi,
                len(poly['vertices']),len(poly['lines']),len(poly['indices']),len(poly['polygons']),tag,tag,tag,tag))
        if m['pieces']:
            lines.append(f'static const GroupPiece pieces{mi}[] = {{' + ','.join(layouts) + '};')
    lines.append('static const GroupModel kModels[] = {')
    for mi,m in enumerate(bundle['models']):
        lines.append('{%du,%s,%s,%s},' % (len(m['pieces']), f'pieces{mi}' if m['pieces'] else 'nullptr', arr(words(m['origin'])), arr(words(m['angles']))))
    lines.append('};\nstatic const GroupQuery kQueries[] = {')
    for q in bundle['queries']:
        lines.append('{%du,%s,%s},' % (q['scene'], arr(q['ray']), arr([bundle['scenes'][q['scene']]['models'][name] for name in NAMES])))
    lines.append('};')
    return '\n'.join(lines) + '\n'


def empty_rows(bundle):
    """Shape-valid synthetic misses for validator tests ONLY, never native evidence."""
    rows = [dict(type='header',schema='c02-groups-native-1',digest=bundle['digest'],fpControl=0,mxcsr=0)]
    for q,mi in jobs(bundle):
        raw = v.empty_reduction(q['ray']) if bundle['models'][mi]['pieces'] else None
        rows.append(dict(type='trace',query=q['id'],model=mi,guards=True,rayUnchanged=True,trace=raw))
    count = sum(bool(m['pieces']) for m in bundle['models'])
    rows.append(dict(type='footer',complete=True,created=count,destroyed=count,records=len(rows)-1,
                     queries=sum(bool(bundle['models'][mi]['pieces']) for _,mi in jobs(bundle))))
    return rows


def _trace(raw):
    d = v.decode(raw)
    return c.Trace(start=tuple(d['start']),end=tuple(d['end']),normal=tuple(d['normal']),distance=d['distance'],
        plane_meta=raw[10], fraction=d['fraction'],contents=d['contents'],disp_flags=d['disp'],
        allsolid=d['allsolid'],startsolid=d['startsolid'],left=d['left'],
        surface=('native-name',d['surfacePropsIndex'],d['surfaceFlagsBits']),hitgroup=raw[17],
        physics_bone=raw[18]&65535,world_surface_index=raw[18]>>16,entity=None if not raw[19] else 'raw-entity',hitbox=raw[20])


def hit(t): return t.fraction < 1 or t.startsolid or t.allsolid


def evaluate(bundle, rows):
    validate(bundle)
    v.require(len(rows) >= 2 and rows[0].get('schema') == 'c02-groups-native-1' and rows[0].get('digest') == bundle['digest'], 'native identity mismatch')
    h,end = rows[0],rows[-1]
    for name in ('fpControl','mxcsr'): v.require(type(h.get(name)) is int and 0 <= h[name] <= 0xffffffff, 'missing FP state')
    expected = jobs(bundle); model_count = sum(bool(m['pieces']) for m in bundle['models'])
    native_count = sum(bool(bundle['models'][mi]['pieces']) for _,mi in expected)
    v.require(end.get('type') == 'footer' and end.get('complete') is True and end.get('created') == end.get('destroyed') == model_count
              and end.get('queries') == native_count and end.get('records') == len(expected) == len(rows)-2, 'incomplete native output/model imbalance')
    by = {}
    for row,(q,mi) in zip(rows[1:-1],expected):
        v.require(row.get('type') == 'trace' and (row.get('query'),row.get('model')) == (q['id'],mi), 'native row identity/order mismatch')
        v.require(row.get('guards') is True and row.get('rayUnchanged') is True, 'native guard/Ray failure')
        raw = row.get('trace')
        if not bundle['models'][mi]['pieces']:
            v.require(raw is None, 'empty model emitted native trace')
        else:
            v.require(isinstance(raw,list) and len(raw)==21 and all(type(w) is int and 0<=w<=0xffffffff for w in raw), 'invalid trace84')
            v.decode(raw); v.require((raw[13]>>16&255)<=1 and raw[13]>>24<=1, 'invalid solid flags')
        by[q['id'],mi] = raw
    checks, results, adapted = [], [], {}
    for q in bundle['queries']:
        scene = bundle['scenes'][q['scene']]; raw = {name:by[q['id'],mi] for name,mi in scene['models'].items()}
        traces = {name:_trace(value) if value is not None else None for name,value in raw.items()}
        in_hole = hit(traces['hole']) if traces['hole'] else False
        rd = decode_ray(q['ray'])
        metadata = c.Metadata(1, ('backbrush',47,0), f'world:entry:{q["scene"]}')
        result = c.environment(metadata=metadata,local_world=traces['world'],tube=traces['tube'],local_wall=traces['wall'],
            remote_world=traces['remote'],in_hole=in_hole,ray_start=rd['start'],ray_offset=rd['offset'],ray_delta=rd['delta'])
        adapted[q['id']] = result
        selected = 'world'; best = traces['world'].fraction if traces['world'] else 2
        for name in ('tube','wall','remote'):
            t = traces[name]
            if t is None or (name=='tube' and t.startsolid) or (name=='remote' and not in_hole): continue
            if t.fraction < best: selected,best = name,t.fraction
        expectation = q['expected']; ok = not hit(result) if expectation=='clear' else hit(result)
        if expectation in ('world','tube'): ok &= selected == expectation
        if expectation=='outside': ok &= not in_hole and selected != 'remote'
        if expectation=='overlap': ok &= result.startsolid
        checks.append(dict(query=q['id'],check='scenario',passed=bool(ok)))
        if q['label'].startswith('tube-'):
            forward = g.mv(g.rotation(scene['entry']['angles']),(1,0,0))
            tube = traces['tube']
            checks.append(dict(query=q['id'],check='tube-front-normal',passed=bool(tube and hit(tube) and
                max(abs(a-b) for a,b in zip(tube.normal,forward)) < .01)))
        if q['label'].startswith('remote-') and expectation=='hit':
            checks.append(dict(query=q['id'],check='remote-asymmetric-selected',passed=selected=='remote' and in_hole))
        if q['label']=='center':
            checks.append(dict(query=q['id'],check='original-wall-blocks',passed=bool(traces['original'] and hit(traces['original']))))
            if scene['blocked']: checks.append(dict(query=q['id'],check='exit-geometry-selected',passed=selected=='remote'))
        pose_fields = []
        if traces['remote'] is not None and traces['remote-baked'] is not None:
            pose_fields = v.difference(v.decode(raw['remote']),v.decode(raw['remote-baked']))
            if hit(traces['remote']) != hit(traces['remote-baked']): pose_fields += ['hit']
        elif traces['remote'] != traces['remote-baked']: pose_fields = ['availability']
        checks.append(dict(query=q['id'],check='remote-pose-vs-baked',passed=not pose_fields,fields=pose_fields))
        results.append(dict(query=q['id'],scene=scene['label'],label=q['label'],expected=expectation,selected=selected,inHole=in_hole,
            fraction=result.fraction,end=result.end,normal=result.normal,startsolid=result.startsolid,allsolid=result.allsolid,
            entity=result.entity,surface=result.surface,raw=raw,
            poseWordDifferences=[i for i,(a,b) in enumerate(zip(raw['remote'] or [],raw['remote-baked'] or [])) if a!=b]))
    ground_queries = [q for q in bundle['queries'] if bundle['scenes'][q['scene']]['label']=='ground-support']
    v.require(len(ground_queries)==5, 'missing ground fixtures')
    full = adapted[ground_queries[0]['id']]
    ground,accepted,index = c.ground(full,[adapted[q['id']] for q in ground_queries[1:]])
    checks.append(dict(check='native-ground-quadrant-positive',passed=bool(accepted and index==1 and ground.fraction==full.fraction and ground.end==full.end)))
    return dict(schema='c02-groups-result-1',digest=bundle['digest'],passed=all(x['passed'] for x in checks),
        modelCount=model_count,nativeQueries=native_count,samples=len(results),checks=checks,results=results,
        limits=['bounded synthetic brushes, not a game/map capture', 'halfspace fixture kernel differs numerically from official CPolyhedron',
                'unmasked native group queries match official overload; dynamic entity filtering not implemented',
                'no movement execution, force lifecycle, BSP modification or C04 proxy lifecycle'],replacementApproved=False)


def main():
    ap = argparse.ArgumentParser(description=__doc__); sub = ap.add_subparsers(dest='action',required=True)
    p = sub.add_parser('prepare'); p.add_argument('--out',type=pathlib.Path,required=True)
    p.add_argument('--input',type=pathlib.Path,help='Existing sealed numeric fixture for a controlled diagnostic')
    p = sub.add_parser('evaluate'); p.add_argument('bundle',type=pathlib.Path); p.add_argument('native',type=pathlib.Path); p.add_argument('--out',type=pathlib.Path,required=True)
    args = ap.parse_args()
    if args.action=='prepare':
        bundle=json.loads(args.input.read_text(encoding='utf-8')) if args.input else prepare()
        validate(bundle); args.out.mkdir(parents=True,exist_ok=True)
        (args.out/'group-input.json').write_text(canonical(bundle)+'\n',encoding='utf-8')
        (args.out/'group_inputs.h').write_text(emit_header(bundle),encoding='utf-8')
        print(json.dumps(dict(digest=bundle['digest'],scenes=len(bundle['scenes']),models=len(bundle['models']),samples=len(bundle['queries']))))
    else:
        result=evaluate(json.loads(args.bundle.read_text(encoding='utf-8')),v.read(args.native))
        args.out.write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
        print(json.dumps({k:x for k,x in result.items() if k not in ('results','checks')}))
        print(json.dumps([x for x in result['checks'] if not x['passed']]))
        return 0 if result['passed'] else 3
    return 0


if __name__=='__main__': raise SystemExit(main())
