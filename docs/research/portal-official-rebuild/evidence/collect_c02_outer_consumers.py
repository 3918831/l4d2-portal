"""Reproduce bounded C02 outer-consumer evidence; no game/native/REA execution."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'tools'))
import analyze_portal_group_consumers as c
import analyze_portal_consumer_positives as positive

BASE = Path(__file__).with_name('c02-outer-2026-10-25')
INPUT = ROOT / 'TestLog/官方原理复刻测试/C02/官方分组/1'
BSP = 'f32267b7a16ce56b4505305fb97f44d4b25584e9'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def write(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')


def main():
    # Fail closed against the round1 input receipt and this turn's file baseline.
    previous = read(Path(__file__).with_name('c02-group-round1-analysis.json'))
    inputs = {name: sha(INPUT/name) for name in previous['inputs']}
    if inputs != previous['inputs']:
        raise ValueError('original round1 inputs changed')
    baseline = read(BASE/'baseline.json')
    changed = [name for name, digest in baseline.items() if sha(ROOT/name) != digest]
    if changed:
        raise ValueError(f'pre-existing code/policy assets changed: {changed}')
    branch = subprocess.check_output(['git','branch','--show-current'], cwd=ROOT, text=True).strip()
    bsp = subprocess.check_output(['git','rev-parse','codex/bsp-portal-traversal'], cwd=ROOT, text=True).strip()
    if branch != 'codex/portal-official-mechanism' or bsp != BSP:
        raise ValueError('branch preservation check failed')

    captures=[]; kinds=Counter(); geometry=Counter(); fields=Counter()
    for path in sorted(INPUT.glob('*.groups.jsonl')):
        rows=c.p.v.read(path)
        result=c.analyze(rows,c.p.v.read(path.parent/rows[0]['movementFile']))
        write(BASE/(path.stem+'.consumers.json'),result)
        captures.append(dict(file=path.name,epoch=result['epoch'],quality=result['quality'],
                             issues=result['issues'],summary=result['summary']))
        kinds.update(result['summary']['consumers'])
        for record in result['records']:
            for scenario, value in record['scenarios'].items():
                fields.update(f'{scenario}:{field}' for field in value['changedFields'])
                if set(value['changedFields']) & {'start','end','normal','fraction','startsolid','allsolid','left'}:
                    geometry[scenario]+=1
    if len(captures)!=4:
        raise ValueError('expected four captured epochs')
    bundle=read(BASE/'group-input.json'); native=c.p.v.read(BASE/'native.jsonl')
    receipt=read(BASE/'native-receipt.json')
    if receipt['nativeExit']!=0 or receipt['gameAttached'] or receipt['nativeSha256']!=sha(BASE/'native.jsonl'):
        raise ValueError('native execution receipt mismatch')
    old=positive.e.evaluate(bundle,native)
    result=positive.evaluate(bundle,native)
    if not result['passed']:
        raise ValueError('positive consumer checks failed')
    write(BASE/'native-result.json',old)
    write(BASE/'consumer-positives.json',result)

    rea={}
    for domain in ('server','client'):
        path=BASE/f'rea-{domain}.json'
        if not path.is_file():
            rea[domain]=dict(available=False)
            continue
        export=read(path)
        instructions=[dict(evidence=r['evidence_id'],**{k:r['normalized_result'].get(k)
                      for k in ('address','bytes','length','raw_disassembly','status')})
                      for r in export['records'] if r['operation']=='inspect_native_instruction']
        rea[domain]=dict(available=True,artifacts=export['artifacts'],instructions=instructions,
                         exportSha256=sha(path),recordCount=len(export['records']))
    # Instruction observations are provider evidence, not a new binary decoder.
    server_addresses={r['address'].lower() for r in rea['server']['instructions']}
    if not {'100f587f','100f5884'} <= {s.removeprefix('0x') for s in server_addresses}:
        raise ValueError('server position decision evidence absent')

    sources=[ROOT/'tools'/name for name in ('portal_trace_contract.py','portal_movement_contract.py',
        'analyze_portal_group_consumers.py','analyze_portal_consumer_positives.py',
        'analyze_portal_group_probe.py','portal_group_experiment.py')]
    sources += [ROOT/'Reference Code/portal-sdk-2013/src/game/shared/portal'/name
                for name in ('portal_gamemovement.cpp','portal_util_shared.cpp')]
    sources += list(BASE.glob('*.json')) + [BASE/'native.jsonl',Path(__file__)]
    summary=dict(real=sum(x['summary']['real'] for x in captures),
        diagnostics=sum(x['summary']['diagnostics'] for x in captures),consumers=dict(kinds),
        positionPredicateMismatches=sum(x['summary']['positionPredicateMismatches'] for x in captures),
        scenarioGeometryChanges=dict(geometry),scenarioFieldChanges=dict(fields),
        unresolvedBBox={s:sum(x['summary']['unresolvedBBox'][s] for x in captures) for s in c.SCENARIOS})
    output=dict(schema='c02-outer-evidence-1',branch=branch,bspRef=bsp,
        unchangedBaselineFiles=len(baseline),inputs=inputs,captures=captures,summary=summary,
        native=dict(queries=old['nativeQueries'],models=old['modelCount'],
                    passed=old['passed'],consumerChecks=len(result['checks']),consumerCounts=result['counts']),
        rea=rea,assetSha256={p.relative_to(ROOT).as_posix():sha(p) for p in sources},
        replacementApproved=False,
        limits=['scenarios are hypothetical supplied states, not captured ownership/force history',
                'position predicates use query masks; later mask-provider returns were not captured',
                'only core traces; missing TraceEntity/touch/cvar/ground restore and auxiliary routes remain unknown',
                'native geometry is measured; fixture surface/entity identities are symbolic'])
    write(Path(__file__).with_name('c02-outer-consumers-analysis.json'),output)
    print(json.dumps(dict(summary=summary,native=output['native'],
                         unchangedBaselineFiles=len(baseline)),ensure_ascii=False))


if __name__=='__main__':
    main()
