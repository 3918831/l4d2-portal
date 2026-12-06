"""Join isolated replay to captured world/real traces without reinterpreting native flags."""
import collections
import hashlib
import importlib.util
import json
import pathlib

ROOT = pathlib.Path(__file__).resolve().parents[4]
spec = importlib.util.spec_from_file_location('replay', ROOT / 'tools/portal_c02_replay.py')
replay = importlib.util.module_from_spec(spec); spec.loader.exec_module(replay)
OUT = pathlib.Path(__file__).with_name('c02-offline-2026-10-24')
BUNDLE = ROOT / '.superpowers/sdd/2026-10-24-c02-offline-replay-and-contract.zh-CN/native/replay-input.json'
FIXED = {(0, 1250): 'wall-floor-near-zero', (0, 2294): 'server-list-vs-full-tie',
         (0, 2313): 'client-list-vs-full-tie', (0, 10319): 'near-endpoint-capture1',
         (1, 8627): 'near-endpoint-capture2', (1, 15583): 'brush118-server-miss',
         (1, 15603): 'brush118-client-hit-different-delta'}


def main():
    bundle = json.loads(BUNDLE.read_text(encoding='utf-8'))
    rows = replay.validator.read(OUT / 'native-replay.jsonl')
    checked = replay.compare(bundle, rows)
    actual = collections.defaultdict(list)
    for row in rows[1:-1]: actual[row['capture'], row['seq']].append(row)
    differences, fixed, world_hits, native_hits = [], [], 0, 0
    for ci, capture in enumerate(bundle['captures']):
        for query in capture['queries']:
            nearest, selected = replay.validator.empty_reduction(query['ray']), -1
            any_start = any_all = False
            for row in actual[ci, query['seq']]:
                t = replay.validator.decode(row['trace'])
                any_start |= t['startsolid']; any_all |= t['allsolid']
                if t['fraction'] < replay.validator.decode(nearest)['fraction'] or (selected < 0 and (t['startsolid'] or t['allsolid'])):
                    nearest, selected = row['trace'], row['brush']
            local, world, original = (replay.validator.decode(t) for t in (nearest, query['world'], query['original']))
            world_hits += world['fraction'] < 1; native_hits += local['fraction'] < 1
            fields = replay.validator.difference(world, local)
            if fields: differences.append(dict(capture=ci, seq=query['seq'], cmd=query['cmd'], fields=fields))
            key = (ci, query['seq'])
            if key in FIXED:
                fixed.append(dict(label=FIXED[key], capture=ci, seq=query['seq'], cmd=query['cmd'], domain=query['domain'],
                    rayWords=query['ray'], mask=query['mask'], selected=selected, anyStart=any_start, anyAll=any_all,
                    world=world, original=original, local=local, nativeModels=actual[key],
                    worldRaw=query['world'], originalRaw=query['original']))
    assert len(fixed) == len(FIXED)
    result = dict(schema='c02-offline-findings-1', nativeReplay=checked,
        sources=bundle['sources'], queryCount=sum(len(c['queries']) for c in bundle['captures']),
        worldHits=world_hits, nativeHits=native_hits, reportingDifferences=differences, fixed=fixed,
        limits=['world/original are recorded game results, not engine calls in the replay process',
                'strict per-brush reduction remains diagnostic; official compound models not built',
                'byte exact raw output in this run does not make cross-process pointer reuse valid'])
    (OUT / 'findings.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(dict(queryCount=result['queryCount'], nativeCalls=checked['nativeQueries'],
                         byteExact=checked['byteExact'], worldHits=world_hits, nativeHits=native_hits,
                         primaryDifferences=len(differences), fixed=len(fixed))))


if __name__ == '__main__': main()
