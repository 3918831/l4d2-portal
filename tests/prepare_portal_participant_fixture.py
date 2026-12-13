"""Preserve actual static consumer inputs for isolated, post-bake native replay.

The production and participant snapshots must be identical. Saved game pointers
are comparison data only; the replay never dereferences them.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

from prepare_portal_production_fixture import export, split_snapshots

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from analyze_portal_participant_probe import analyze


def generate(production, captures, build, out):
    records = [json.loads(line) for line in production.read_bytes().splitlines() if line.strip()]
    snapshots = split_snapshots(records, build)
    lines = ['// Actual inputs and expected values, without borrowed native pointers.',
             'static const ParticipantShot kParticipantShots[]={']
    sources = [production]
    count = 0
    for entry, capture in enumerate(captures):
        report = analyze(capture)
        if report['issues'] or report['entry'] != entry:
            raise ValueError('incomplete or wrong-entry participant capture')
        rows = [json.loads(line) for line in capture.read_bytes().splitlines() if line.strip()]
        if rows[0]['build'] != build:
            raise ValueError('participant build mismatch')
        for kind, field in [('model-input', 'models'), ('calibration', 'calibration')]:
            if [r for r in rows if r.get('type') == kind] != snapshots[entry][field]:
                raise ValueError('participant/production snapshot mismatch: ' + kind)
        requests = {r['sequence']: r for r in rows if r.get('type') == 'request'}
        originals = {r['sequence']: r for r in rows if r.get('type') == 'canonical-original'}
        for result in rows:
            if result.get('type') != 'result' or result['consumer'] != 'static':
                continue
            seq = result['sequence']
            request, original = requests[seq], originals[seq]
            if not original['ok'] or result['status'] != 3:
                raise ValueError('incomplete original or static result')
            arrays = (request['ray'], result['candidate'], original['trace'])
            if [len(a) for a in arrays] != [20, 21, 21]:
                raise ValueError('invalid frozen ray/trace length')
            scalars = (entry, seq, request['domain'], request['mask'], result['selected'])
            lines.append('{' + ','.join(str(x) + 'u' for x in scalars) + ','
                         + ('true' if result['remoteRelevant'] else 'false') + ','
                         + json.dumps(result['surface']) + ','
                         + ','.join('{' + ','.join(str(w) + 'u' for w in a) + '}' for a in arrays) + '},')
            count += 1
        sources.append(capture)
    lines.append('};')
    out.mkdir(parents=True, exist_ok=True)
    (out / 'production_fixture.h').write_text(export(records, build), encoding='utf-8')
    (out / 'participant_fixture.h').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    manifest = dict(build=build, shots=count, models=sum(len(s['models']) for s in snapshots),
                    snapshotsIdentical=True, postBake=True, gamePointersDereferenced=False,
                    inputs=[dict(path=str(p.resolve()), sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in sources])
    (out / 'participant-fixture.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('production', type=Path)
    parser.add_argument('blue', type=Path)
    parser.add_argument('orange', type=Path)
    parser.add_argument('--build', required=True)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    print(json.dumps(generate(args.production, [args.blue, args.orange], args.build, args.out)))
