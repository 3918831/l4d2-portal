"""Export owned production values and exact query words for isolated replay.

Consumes our JSONL, never a host binary or saved host pointer. Remote models in
the persisted snapshot are already baked; replay must not transform them twice.
"""
import argparse
import hashlib
import json
from pathlib import Path
from analyze_portal_production_capture import analyze, words


def split_snapshots(records, build):
    report = analyze(records, build)
    if not report['executionComplete'] or report['schema'] != 'portal-production-2':
        raise ValueError('complete schema-2 execution required')
    snapshots = []
    for row in records:
        kind = row.get('type')
        if kind == 'snapshot':
            snapshots.append({'header': row, 'calibration': [], 'models': [], 'shots': []})
        elif kind in ('calibration', 'model-input', 'query-input', 'query-result'):
            if not snapshots:
                raise ValueError('record before snapshot')
            target = snapshots[-1]
            if kind == 'calibration':
                target['calibration'].append(row)
            elif kind == 'model-input':
                target['models'].append(row)
            elif kind == 'query-input':
                target['shots'].append({'input': row})
            else:
                shot = target['shots'][-1] if target['shots'] else {}
                if 'output' in shot or shot.get('input', {}).get('sequence') != row['sequence']:
                    raise ValueError('unpaired query')
                shot['output'] = row
    for direction, snapshot in enumerate(snapshots):
        if snapshot['header']['direction'] != direction or [r['side'] for r in snapshot['calibration']] != [0, 1]:
            raise ValueError('snapshot calibration order')
        models = snapshot['models']
        if [r['model'] for r in models] != list(range(snapshot['header']['models'])):
            raise ValueError('model sequence')
        for model in models:
            if not words(model['origin'], 3) or not words(model['angles'], 3):
                raise ValueError('model transform words')
            if model['querySpace'] != (model['group'] == 4):
                raise ValueError('persisted remote space')
            if not model['pieces'] and not model['triangles']:
                raise ValueError('empty model')
            for piece in model['pieces']:
                for field, stride in (('vertices', 3), ('lines', 1), ('refs', 1), ('polygons', 4)):
                    payload = piece[field]
                    if not payload or len(payload) % stride or not words(payload, len(payload)):
                        raise ValueError('invalid native value words')
            if model['faces'] and (len(model['faces']) != len(model['pieces']) or any(
                    len(faces) != len(piece['planes']) or any(index >= len(model['surfaces']) for index, _ in faces)
                    for faces, piece in zip(model['faces'], model['pieces']))):
                raise ValueError('incomplete face map')
        if len(snapshot['shots']) != 24 or any('output' not in shot for shot in snapshot['shots']):
            raise ValueError('incomplete query pairs')
    return snapshots


def query_pairs(records,prefix):
    pairs=[];pending=None
    for row in records:
        if row.get('type')==prefix+'input':
            if pending is not None or row.get('sequence')!=len(pairs):raise ValueError('invalid query input order')
            pending=row
        elif row.get('type')==prefix+'result':
            if pending is None or row.get('sequence')!=pending['sequence']:raise ValueError('unpaired query output')
            pairs.append((pending,row));pending=None
    if pending is not None:raise ValueError('missing query output')
    return pairs


def export(records, build):
    snapshots = split_snapshots(records, build)
    vec = lambda v: '{' + ','.join(repr(x) for x in v) + '}'
    frame = lambda f: '{' + vec(f['center']) + ',' + vec(f['angles']) + '}'
    text = lambda s: json.dumps(s, ensure_ascii=True)
    boolean = lambda b: 'true' if b else 'false'
    out = ['// Generated owned values from production JSONL. No host address is dereferenced.']
    for direction, snapshot in enumerate(snapshots):
        for model in snapshot['models']:
            name = f'LoadModel_{direction}_{model["model"]}'
            out.append(f'static void {name}(E::Model& model,S::Item& item) {{')
            for field in ('origin', 'angles'):
                out.append('SetWords(model.' + field + ',{' + ','.join(str(w)+'u' for w in model[field]) + '});')
            for piece in model['pieces']:
                out.append('{G::Piece p;p.brush=' + str(piece['brush']) + ';p.contents=' + str(piece['contents']) + 'u;')
                for plane in piece['planes']:
                    source = plane['source']
                    out.append('p.planes.push_back({' + vec(plane['normal']) + ',' + repr(plane['distance'])
                        + ',{' + ','.join(str(v) for v in source[:4]) + ',G::Cut(' + str(source[4]) + ')}});')
                for field in ('vertices', 'lines', 'refs', 'polygons'):
                    out.append('SetVector(p.' + field + ',{' + ','.join(str(w)+'u' for w in piece[field]) + '});')
                out.append('for(auto v:p.vertices)p.points.push_back({v.x,v.y,v.z});model.pieces.push_back(std::move(p));}')
            for t in model['triangles']:
                out.append('{PortalStaticGeometry::Triangle t;')
                for field, key in (('source','source'),('primitive','primitive'),('contents','contents'),('flags','flags'),
                                   ('triangleFlags','triangleFlags'),('surface','surface'),('surfaceBack','surfaceBack')):
                    out.append('t.'+field+'='+str(t[key])+('ull' if field=='source' else '')+';')
                for n, point in enumerate(t['points']):
                    out.append(f't.points[{n}]='+vec(point)+';')
                out.append('model.triangles.push_back(t);}')
            for field, code in (('model',str(model['model'])+'u'),('group',f'G::Group({model["group"]})'),
                    ('kind',f'S::Kind({model["kind"]})'),('sourceIndex',str(model['source'])+'u'),
                    ('contents',str(model['contents'])+'u'),('surfaceMap',str(model['surfaceMap'])+'ull')):
                out.append('item.'+field+'='+code+';')
            for field in ('contentsKnown','querySpace','rayEnabled','hullEnabled'):
                out.append('item.'+field+'='+boolean(model[field])+';')
            for s in model['surfaces']:
                out.append('item.surfaces.push_back({'+boolean(s['complete'])+','+text(s['name'])+','
                    +','.join(str(s[k]) for k in ('props','flags','disp'))+'});')
            for faces in model['faces']:
                out.append('item.faces.push_back({'+','.join('{'+str(i)+','+boolean(b)+'}' for i,b in faces)+'});')
            out.append('}')
        out.append(f'static void LoadSnapshot_{direction}(E::Snapshot& models,S::Scene& scene) {{')
        h=snapshot['header']
        out.append('models.version={'+str(h['mapGeneration'])+','+str(h['pair'])+'};scene.version={models.version.map,models.version.pair};')
        out.append('models.mapName='+text(h['mapName'])+';models.calibrated=scene.calibrated=true;')
        out.append(f'models.models.resize({len(snapshot["models"])});scene.items.resize({len(snapshot["models"])});')
        for side, cal in enumerate(snapshot['calibration']):
            out.append(f'models.render[{side}]='+frame(cal['render'])+';')
            out.append(f'models.collision[{side}]=scene.collision[{side}]='+frame(cal['collision'])+';')
            out.append(f'models.completeKinds[{side}]={cal["completeKinds"]};scene.coverage[{side}]={{'
                +str(cal['completeKinds'])+',{'+vec(cal['bounds'][0])+','+vec(cal['bounds'][1])+'}};')
            out.append(f'models.aperture[{side}].count={len(cal["outline"])};')
            for i, point in enumerate(cal['outline']):
                out.append(f'models.aperture[{side}].vertices[{i}]='+vec(point)+';')
            out.append(f'scene.aperture[{side}]=models.aperture[{side}];')
        for model in snapshot['models']:
            i=model['model'];out.append(f'LoadModel_{direction}_{i}(models.models[{i}],scene.items[{i}]);')
        out.append('}')
    out.append('static std::vector<PortalStaticGeometry::Triangle> LoadTerrain(unsigned side) {std::vector<PortalStaticGeometry::Triangle> result;')
    for row in records:
        if row.get('type')!='displacement-source':continue
        t=row['triangle'];out.append('if(side=='+str(row['side'])+'){PortalStaticGeometry::Triangle t;')
        for field in ('source','primitive','contents','flags','triangleFlags','surface','surfaceBack'):
            out.append('t.'+field+'='+str(t[field])+('ull' if field=='source' else '')+';')
        for n,point in enumerate(t['points']):out.append(f't.points[{n}]='+vec(point)+';')
        out.append('result.push_back(t);}')
    out.append('return result;}')
    out.append('static const Shot kShots[]={')
    for direction, snapshot in enumerate(snapshots):
        for shot in snapshot['shots']:
            q,r=shot['input'],shot['output']
            out.append('{'+','.join(str(v)+'u' for v in (direction,q['sequence'],q['kind'],q['mask'],r['status'],r['selected']))
                +','+text(r['surface'])+','+','.join('{'+','.join(str(v)+'u' for v in value)+'}'
                for value in (q['ray'],r['candidate'],r['original']))+'},')
    out.append('};')
    out.append('static const std::vector<Shot> kTerrainShots={')
    for q,r in query_pairs(records,'terrain-oracle-'):
        out.append('{'+','.join(str(v)+'u' for v in (q['direction'],q['sequence'],q['kind'],q['mask'],r['status'],r['selected']))
            +','+text(r['surface'])+','+','.join('{'+','.join(str(v)+'u' for v in value)+'}'
            for value in (q['ray'],r['candidate'],r['original']))+'},')
    out.append('};')
    return '\n'.join(out)+'\n'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture',type=Path)
    parser.add_argument('--build',required=True)
    parser.add_argument('--out',type=Path,required=True)
    args=parser.parse_args()
    raw=args.capture.read_bytes()
    records=[json.loads(line) for line in raw.splitlines() if line.strip()]
    header=export(records,args.build)
    args.out.mkdir(parents=True,exist_ok=True)
    path=args.out/'production_fixture.h';path.write_text(header,encoding='utf-8')
    manifest={'capture':str(args.capture.resolve()),'sha256':hashlib.sha256(raw).hexdigest(),
        'headerSha256':hashlib.sha256(path.read_bytes()).hexdigest(),'build':args.build,
        'models':sum(r.get('type')=='model-input' for r in records),'shots':48,
        'terrainShots':len(query_pairs(records,'terrain-oracle-')),
        'geometryWordsPreserved':True,'remoteAlreadyBaked':True,'runtimeHostPointersConsumed':False}
    (args.out/'fixture-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(manifest))


if __name__=='__main__': main()
