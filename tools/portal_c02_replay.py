"""Prepare exact schema2 inputs for an isolated x86 vphysics replay; compare raw outputs."""
import argparse
import hashlib
import importlib.util
import json
import pathlib
import struct

_spec = importlib.util.spec_from_file_location('c02_validator', pathlib.Path(__file__).with_name('analyze_portal_query_comparison.py'))
validator = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(validator)
require = validator.require


def canonical(value):
    return json.dumps(value, ensure_ascii=True, sort_keys=True, separators=(',', ':'), allow_nan=False)


def sha(path):
    return hashlib.sha256(pathlib.Path(path).read_bytes()).hexdigest()


def words(values):
    return list(struct.unpack('<' + 'I' * len(values), struct.pack('<' + 'f' * len(values), *values)))


def validate_capture(rows, movement):
    require(rows and rows[0].get('schema') == 'c02-live-query-2', 'schema2 required')
    result = validator.analyze(rows, movement)
    require(result['quality'] == 'complete', 'incomplete paired capture: ' + str(result['issues']))
    h = rows[0]
    records = rows[h['geometryCount'] + 1:-1]
    for q in records:
        require(len(q['ray']) == 20, 'Ray80 required')
        validator.floats(q['ray'])  # validates every raw word, including padding
        require(q['ray'][16] == 0, 'axis pointer cannot be replayed')
    return dict(header=h, geometry=rows[1:h['geometryCount'] + 1], queries=records,
                centerWords=words(h['center']))


def prepare(captures):
    require(captures, 'no captures')
    result = dict(schema='c02-replay-input-1', captures=[], sources=[], nativeQueries=0)
    seen = set()
    for name in captures:
        path = pathlib.Path(name).resolve()
        require(path not in seen, 'duplicate capture'); seen.add(path)
        rows = validator.read(path)
        paired = path.with_name(pathlib.PureWindowsPath(rows[0]['movementFile']).name)
        capture = validate_capture(rows, validator.read(paired))
        result['captures'].append(capture)
        result['sources'].append(dict(capture=path.name, captureSha=sha(path), movement=paired.name, movementSha=sha(paired)))
        result['nativeQueries'] += sum(len(q['models']) for q in capture['queries'])
    result['digest'] = hashlib.sha256(canonical(result).encode()).hexdigest()
    return result


def validate_bundle(bundle):
    value = {k: v for k, v in bundle.items() if k != 'digest'}
    require(bundle.get('schema') == 'c02-replay-input-1' and
            bundle.get('digest') == hashlib.sha256(canonical(value).encode()).hexdigest(), 'bundle digest mismatch')


def emit_header(bundle):
    validate_bundle(bundle)
    lines = ['// Generated numeric data; do not edit.', '#pragma once',
             'struct ReplayModel { unsigned brush, contents, count; const unsigned* planes; };',
             'struct ReplayQuery { unsigned seq, mask; unsigned ray[20]; };',
             'struct ReplayCapture { unsigned center[3], modelCount, queryCount; const ReplayModel* models; const ReplayQuery* queries; };',
             'static const char kBundleSha[] = "' + bundle['digest'] + '";']
    array = lambda a: '{' + ','.join('0x%08xu' % w for w in a) + '}'
    for ci, c in enumerate(bundle['captures']):
        for mi, m in enumerate(c['geometry']):
            lines.append(f'static const unsigned p{ci}_{mi}[] = {array(m["nativePlanes"])};')
        models = ['{%du,%du,%du,p%d_%d}' % (m['brush'], m['contents'], len(m['nativePlanes']) // 4, ci, mi)
                  for mi, m in enumerate(c['geometry'])]
        lines.append(f'static const ReplayModel m{ci}[] = {{' + ','.join(models) + '};')
        lines.append(f'static const ReplayQuery q{ci}[] = {{')
        lines += ['{%du,%du,%s},' % (q['seq'], q['mask'], array(q['ray'])) for q in c['queries']]
        lines.append('};')
    lines.append('static const ReplayCapture kCaptures[] = {')
    lines += ['{%s,%du,%du,m%d,q%d},' % (array(c['centerWords']), len(c['geometry']), len(c['queries']), ci, ci)
              for ci, c in enumerate(bundle['captures'])]
    lines.append('};')
    return '\n'.join(lines) + '\n'


def compare(bundle, rows):
    validate_bundle(bundle)
    require(len(rows) >= 2, 'missing replay header/footer')
    h, end = rows[0], rows[-1]
    require(h.get('type') == 'header' and h.get('schema') == 'c02-native-replay-1' and
            h.get('bundleSha') == bundle['digest'] and h.get('rayBytes') == 80 and h.get('traceBytes') == 84,
            'replay identity mismatch')
    for field in ('fpControl', 'mxcsr'):
        require(type(h.get(field)) is int and 0 <= h[field] <= 0xffffffff, 'missing FP state')
    models = sum(len(c['geometry']) for c in bundle['captures'])
    expected = [(ci, q, m) for ci, c in enumerate(bundle['captures']) for q in c['queries'] for m in q['models']]
    require(end.get('type') == 'footer' and end.get('complete') is True and
            end.get('created') == end.get('destroyed') == models and
            end.get('queries') == len(expected) == bundle['nativeQueries'] == len(rows) - 2,
            'incomplete replay or model imbalance')
    diffs = []
    for actual, (ci, q, m) in zip(rows[1:-1], expected):
        require(actual.get('type') == 'trace' and
                (actual.get('capture'), actual.get('seq'), actual.get('brush')) == (ci, q['seq'], m['brush']),
                'replay query/model order mismatch')
        require(actual.get('guards') is True and actual.get('rayUnchanged') is True, 'native guard failure')
        raw = actual.get('trace')
        require(isinstance(raw, list) and len(raw) == 21 and
                all(type(w) is int and 0 <= w <= 0xffffffff for w in raw), 'invalid trace84 words')
        a = validator.decode(raw); b = validator.decode(m['trace'])
        require((raw[13] >> 16 & 255) <= 1 and (raw[13] >> 24) <= 1, 'invalid solid flags')
        indices = [i for i, (x, y) in enumerate(zip(raw, m['trace'])) if x != y]
        if indices:
            diffs.append(dict(capture=ci, seq=q['seq'], brush=m['brush'], wordIndices=indices,
                              reportingFields=validator.difference(a, b),
                              hitChanged=(a['fraction'] < 1) != (b['fraction'] < 1),
                              actual=raw, recorded=m['trace']))
    return dict(schema='c02-replay-comparison-1', bundleSha=bundle['digest'], nativeQueries=len(expected),
                models=models, fpState={k: h[k] for k in ('fpControl', 'mxcsr')}, byteExact=not diffs,
                differingQueries=len(diffs), differences=diffs, replacementApproved=False,
                limits=['isolated native replay, not an engine BSP replay', 'capture has no FP control state',
                        'pointer fields are process-specific; raw differences are retained',
                        'no surface/entity adaptation; C04 lifecycle not tested'])


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest='action', required=True)
    prep = sub.add_parser('prepare'); prep.add_argument('captures', nargs='+', type=pathlib.Path)
    prep.add_argument('--out', required=True, type=pathlib.Path)
    comp = sub.add_parser('compare'); comp.add_argument('bundle', type=pathlib.Path)
    comp.add_argument('native', type=pathlib.Path); comp.add_argument('--out', required=True, type=pathlib.Path)
    args = ap.parse_args()
    if args.action == 'prepare':
        bundle = prepare(args.captures); args.out.mkdir(parents=True, exist_ok=True)
        (args.out / 'replay-input.json').write_text(canonical(bundle) + '\n', encoding='utf-8')
        (args.out / 'replay_inputs.h').write_text(emit_header(bundle), encoding='utf-8')
        print(json.dumps(dict(digest=bundle['digest'], nativeQueries=bundle['nativeQueries'])))
    else:
        result = compare(json.loads(args.bundle.read_text(encoding='utf-8')), validator.read(args.native))
        args.out.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(json.dumps({k: v for k, v in result.items() if k != 'differences'}))
    return 0


if __name__ == '__main__': raise SystemExit(main())
