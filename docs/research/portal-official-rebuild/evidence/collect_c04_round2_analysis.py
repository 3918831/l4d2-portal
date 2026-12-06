import collections
import hashlib
import importlib.util
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
CAPTURES = ROOT / 'TestLog/官方原理复刻测试/C04/2'
spec = importlib.util.spec_from_file_location('probe_parser', ROOT / 'tools/analyze_portal_physics_probe.py')
parser = importlib.util.module_from_spec(spec)
spec.loader.exec_module(parser)

def count(values):
    return dict(collections.Counter(str(x) for x in values))

def bounds(vectors):
    return {'min': [min(v[i] for v in vectors) for i in range(3)], 'max': [max(v[i] for v in vectors) for i in range(3)]} if vectors else None

log = CAPTURES / 'portal_l4d2_traversal.log'
lines = log.read_text(encoding='utf-8-sig').splitlines()
engine = int(re.search(r'\[PortalBsp\]\[EngineTrace\] moduleBase=([0-9A-F]+)', '\n'.join(lines))[1], 16)
timeline = [{'line': i, 'text': line} for i, line in enumerate(lines, 1) if '[PortalPhysicsProbe]' in line]
report = {'inputDirectory': CAPTURES.relative_to(ROOT).as_posix(),
    'parserSha256': hashlib.sha256((ROOT / 'tools/analyze_portal_physics_probe.py').read_bytes()).hexdigest(),
    'inputs': [], 'timeline': timeline, 'captures': []}
for path in sorted(CAPTURES.iterdir()):
    if path.is_file():
        report['inputs'].append({'file': path.name, 'bytes': path.stat().st_size, 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()})
for path in sorted(CAPTURES.glob('*.jsonl')):
    rows = [json.loads(line) for line in path.read_text(encoding='utf-8').splitlines() if line.strip()]
    h, footer = rows[0], rows[-1]
    events = rows[1:-1]
    analyzed = parser.analyze(rows)
    posts = [e for e in events if e['k'] == 0]
    traces = [e for e in events if e['k'] == 7]
    baselines = [e for e in events if e['k'] == 9]
    queries = analyzed['queries']
    assert h['build'] == 'pe-6AD8D016'
    assert analyzed['quality'] == 'complete'
    assert all(s['controllerState'] == 'absent' and s['bindingAdmissible'] for s in analyzed['baselineSamples'])
    seqs = {e['seq'] for e in events}
    event_map = {e['seq']: e for e in events}
    entry = {
        'file': path.name, 'header': h,
        'sampleSpanSeconds': (max(e['end'] for e in events) - min(e['begin'] for e in events)) / h['frequency'],
        'recordCount': len(events), 'dataQuality': analyzed['quality'],
        'parserExitCode': 0 if analyzed['quality'] == 'complete' and not analyzed['missingCoreKinds'] and not analyzed['missingCollisionObservations'] else 3,
        'counts': analyzed['counts'], 'unavailable': analyzed['unavailable'], 'dropped': analyzed['dropped'], 'contention': analyzed['contention'],
        'missingCoreKinds': analyzed['missingCoreKinds'], 'missingCollisionObservations': analyzed['missingCollisionObservations'],
        'sequenceGapsInsideRecordedRange': len(set(range(min(seqs), max(seqs)+1)) - seqs),
        'threads': count(e['thread'] for e in events),
        'baseline': {
            'states': analyzed['sampledControllerStates'], 'validMasks': count(hex(e['valid']) for e in baselines),
            'allWordsIdentical': len({tuple(e['d'][:16]) for e in baselines}) == 1,
            'firstWordsHex': [f'0x{x:08x}' for x in baselines[0]['d'][:16]],
            'sourceCounts': count(e['d'][17] for e in baselines),
            'sv_turbophysics': count(s['sv_turbophysics'] for s in analyzed['baselineSamples']),
            'sv_turbophysics_shadow': count(s['sv_turbophysics_shadow'] for s in analyzed['baselineSamples']),
            'stand': count(s['stand'] for s in analyzed['baselineSamples']),
            'crouch': count(s['crouch'] for s in analyzed['baselineSamples']),
            'activeObject': count(s['activeObject'] for s in analyzed['baselineSamples']),
        },
        'postthink': {
            'callerRvasInServer': count(f'0x{e["caller"]-h["server"]:x}' for e in posts),
            'commandZero': sum(e['cmd'] == 0 for e in posts),
            'allProxyWordsZeroBeforeAndAfter': all(e['d'][:4] == [0]*4 and e['d'][12:16] == [0]*4 for e in posts),
            'allTargetWordsZeroBeforeAndAfter': all(e['d'][4:10] == [0]*6 and e['d'][16:22] == [0]*6 for e in posts),
            'targetChangedWithinCall': sum(e['d'][4:10] != e['d'][16:22] for e in posts),
            'originChangedWithinCall': sum(e['d'][32:35] != e['d'][44:47] for e in posts),
            'velocityChangedWithinCall': sum(e['d'][35:38] != e['d'][47:50] for e in posts),
            'originBounds': bounds([parser.floats(e['d'][32:35]) for e in posts]),
            'velocityBounds': bounds([parser.floats(e['d'][35:38]) for e in posts]),
            'flagsBefore': count(hex(e['d'][10]) for e in posts), 'flagsAfter': count(hex(e['d'][22]) for e in posts),
        },
        'trace': {
            'callerAddresses': count(f'0x{e["caller"]:08x}' for e in traces),
            'callerRvasInEngine': count(f'0x{e["caller"]-engine:x}' for e in traces),
            'actors': count(f'0x{e["actor"]:08x}' for e in traces),
            'commandZero': sum(e['cmd'] == 0 for e in traces),
            'nonzeroParents': sum(e['parent'] != 0 for e in traces),
            'parentKinds': count(parser.NAMES[event_map[e['parent']]['k']] if e['parent'] in event_map else ('none' if e['parent'] == 0 else 'unrecorded') for e in traces),
            'modelAddresses': count(f'0x{q["model"]:08x}' for q in queries),
            'masks': count(f'0x{q["mask"]:08x}' for q in queries),
            'callbackAddresses': count(f'0x{q["callback"]:08x}' for q in queries),
            'extents': count(tuple(q['extents']) for q in queries),
            'modelOrigins': count(tuple(q['modelOrigin']) for q in queries),
            'modelAngles': count(tuple(q['modelAngles']) for q in queries),
            'startsolid': count(q['startsolid'] for q in queries), 'allsolid': count(q['allsolid'] for q in queries),
            'fractionBounds': [min(q['fraction'] for q in queries), max(q['fraction'] for q in queries)] if queries else None,
            'hitFractionsBelowOne': sum(q['fraction'] < 1 for q in queries),
            'contents': count(hex(q['contents']) for q in queries),
            'surfacePropsRaw': count(q['surfaceProps'] for q in queries), 'surfaceFlagsRaw': count(q['surfaceFlags'] for q in queries),
            'hitEntityRaw': count(hex(q['hitEntity']) for q in queries),
            'axisMatrixNonNull': sum(bool(q['axisMatrixPointer']) for q in queries),
            'inputChangedQueries': analyzed['inputChangedQueries'],
            'rayIsRay': count(e['d'][17] & 255 for e in traces), 'rayIsSwept': count((e['d'][17] >> 8) & 255 for e in traces),
        },
        'destroyEvents': analyzed['destroyEvents'], 'officialMechanismValidated': False,
    }
    report['captures'].append(entry)
report['totals'] = {'events': sum(c['recordCount'] for c in report['captures']),
    'counts': dict(sum((collections.Counter(c['counts']) for c in report['captures']), collections.Counter()))}
output = ROOT / 'docs/research/portal-official-rebuild/evidence/c04-round2-analysis.json'
output.write_text(json.dumps(report, ensure_ascii=False, indent=2, allow_nan=False)+'\n', encoding='utf-8')
for c in report['captures']:
    print(json.dumps({k: c[k] for k in ('file', 'sampleSpanSeconds', 'recordCount', 'dataQuality', 'parserExitCode', 'counts')}, ensure_ascii=False))
print(json.dumps({'totals': report['totals'], 'output': str(output)}, ensure_ascii=False, indent=2))
