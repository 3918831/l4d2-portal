"""Emit exact saved mesh/ray words for the existing verified native adapters.

This reads the mod's JSON capture format, not game binaries. No geometry is
rebuilt from planes, and no recorded pointer is dereferenced in a new process.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import analyze_portal_group_preparation as preparation
import analyze_portal_group_probe as groups


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('receipt', type=Path)
    parser.add_argument('groups', type=Path)
    parser.add_argument('out', type=Path)
    args = parser.parse_args()
    raw = args.input.read_bytes()
    ready = preparation.analyze(raw, json.loads(args.receipt.read_text(encoding='utf-8-sig')))
    groups.require(ready['preparationReady'] and not ready['geometryIssues'], 'only validated ready inputs may be replayed')
    rows = [json.loads(line) for line in raw.decode('utf-8-sig').splitlines() if line.strip()]
    capture = groups.v.read(args.groups)
    movement_path = args.groups.parent / Path(capture[0]['movementFile']).name
    movement = groups.v.read(movement_path)
    groups.require(groups.analyze(capture, movement)['quality'] == 'complete', 'complete paired query capture required')
    for key in ('build', 'map', 'generation', 'thread', 'entrySide', 'moduleSha', 'renderFrames', 'collisionFrames'):
        groups.require(rows[0][key] == capture[0][key], 'preparation/query identity differs: ' + key)
    models = rows[1:-1]
    groups.require(models == [row for row in capture if row.get('type') == 'model'], 'prepared and queried meshes differ')
    queries = [row for row in capture if row.get('type') == 'query']
    groups.require(all(q['ray'][16] == 0 for q in queries), 'cannot replay a borrowed ray axis pointer')
    groups.require(all(g['trace'] is None or g['trace'][19] == 0 for q in queries for g in q['groups']),
                   'native model traces unexpectedly contain entity pointers')

    lines = ['// Generated from validated JSON; preserves native input word order.',
             'static E::Snapshot LoadCapture() { E::Snapshot s;',
             's.version = {%du,1u}; s.mapName = %s;' % (rows[0]['generation'], json.dumps(rows[0]['map'])),
             's.calibrated=false; s.completeKinds={E::Brushes,E::Brushes};',
             's.aperture={PortalApertureQuery::Rectangle(31.36,52.92),PortalApertureQuery::Rectangle(31.36,52.92)};']
    # The old constructor used this provisional rectangular hole. It remains
    # explicitly uncalibrated and cannot publish a movement-ready environment.
    for key, member in [('renderFrames', 'render'), ('collisionFrames', 'collision')]:
        for side, frame in enumerate(rows[0][key]):
            lines.append('s.%s[%d]={{%s},{%s}};' % (member, side, ','.join(map(str, frame['center'])), ','.join(map(str, frame['angles']))))
    for i, model in enumerate(models):
        for member in ('origin', 'angles'):
            lines.append('{const unsigned w[]={%s};std::memcpy(&s.models[%d].%s,w,12);}' %
                         (','.join(str(x)+'u' for x in model[member]), i, member))
        for piece in model['pieces']:
            lines.append('{G::Piece p;p.brush=%d;p.contents=%du;' % (piece['brush'], piece['contents']))
            for member in ('vertices', 'lines', 'refs', 'polygons'):
                lines.append('{const unsigned w[]={%s};CopyWords(p.%s,w);}' %
                             (','.join(str(x)+'u' for x in piece[member]), member))
            lines.append('s.models[%d].pieces.push_back(std::move(p));}' % i)
    lines.extend(['return s;}', 'struct CapturedQuery {unsigned ray[20];bool present[5];unsigned traces[5][21];};',
                  'static const CapturedQuery kQueries[]={'])
    for query in queries:
        present = ','.join('true' if group['trace'] is not None else 'false' for group in query['groups'])
        traces = ','.join('{'+','.join(str(x)+'u' for x in (group['trace'] or [0]*21))+'}' for group in query['groups'])
        lines.append('{{%s},{%s},{%s}},' % (','.join(str(x)+'u' for x in query['ray']), present, traces))
    lines.extend(['};', 'static const char kInputSha[]="%s";' % hashlib.sha256(raw).hexdigest()])
    args.out.mkdir(parents=True, exist_ok=True)
    header = args.out / 'preparation_fixture.h'
    header.write_text('\n'.join(lines)+'\n', encoding='utf-8')
    manifest = {'input': str(args.input), 'inputSha256': hashlib.sha256(raw).hexdigest(),
                'groups': str(args.groups), 'groupsSha256': hashlib.sha256(args.groups.read_bytes()).hexdigest(),
                'headerSha256': hashlib.sha256(header.read_bytes()).hexdigest(), 'queries': len(queries),
                'calibrated': False, 'completeKinds': ['brushes-only', 'brushes-only'],
                'comparedTraceWords': [i for i in range(21) if i != 15],
                'excludedTraceField': 'surface name pointer: process address; captured text not available'}
    (args.out / 'fixture-manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8')
    print('Exact mesh/ray fixture generated:', len(queries), 'queries; no geometry reconstruction.')


if __name__ == '__main__':
    main()
