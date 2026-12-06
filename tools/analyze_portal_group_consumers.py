"""Conditional offline Portal consumers for C02 group captures; never query replacement."""
import argparse
from collections import Counter
from dataclasses import asdict
import json
from pathlib import Path

import analyze_portal_group_probe as p
import portal_movement_contract as m

SCENARIOS=('unbound','bound-unforced','bound-forced')


def decode_trace(raw):
    t=p.trace(raw)
    return m.c.Trace(start=tuple(t['start']),end=tuple(t['end']),normal=tuple(t['normal']),
        distance=t['distance'],plane_meta=raw[10],fraction=t['fraction'],contents=t['contents'],
        disp_flags=t['disp'],allsolid=t['allsolid'],startsolid=t['startsolid'],left=t['left'],
        surface=(f'captured-name-pointer:{raw[15]:08x}',t['surfacePropsIndex'],t['surfaceFlagsBits']),
        hitgroup=raw[17],physics_bone=raw[18]&65535,world_surface_index=raw[18]>>16,
        entity=raw[19] or None,hitbox=raw[20])


def consume_query(e):
    """Independent supplied-state alternatives. No inferred ownership or force history.

    bound-unforced corresponds to a hypothetical late handle, with allow=False;
    bound-forced corresponds to a ready handle present at movement entry.
    Auxiliary sites have alternatives but NO chosen consumer contract.
    """
    real,inner=decode_trace(e['original']),decode_trace(e['candidate'])
    site=e['site'];ground=4<=site<=7
    consumer='ground-inner' if ground else 'position-bbox' if site==8 else 'bbox' if site in (0,1) else 'unmapped-auxiliary'
    unresolved=['ownership-and-readiness-unobserved','sampled-query-order-not-force-history']
    if ground:unresolved+=['full-hull-result-unobserved','l4d2-ground-restore-argument-unobserved']
    if consumer=='unmapped-auxiliary':unresolved+=['consumer-route-unmapped']
    is_ray=bool(e['ray'][17]&255)
    if is_ray and not ground:unresolved+=['linked-point-query-unobserved']
    scenarios={}
    for name in SCENARIOS:
        if name=='unbound':trace,force=real,False
        elif ground:trace,force=inner,None # Ground never uses the force/_With gate.
        else:
            trace,force=m.c.with_environment(real,inner,force=name=='bound-forced',
                allow_force=name=='bound-forced',is_swept=bool(e['ray'][17]&256),is_ray=is_ray)
        complete=not ground and consumer!='unmapped-auxiliary' and not is_ray
        reason='core-query-only' if complete else 'consumer-evidence-incomplete'
        if consumer in ('bbox','position-bbox'):
            followup=m.bbox_followup(trace,None,touched=None,enabled=None)
            complete=complete and followup.complete
            reason=followup.reason if not followup.complete else reason
        branch=dict(trace=asdict(trace),forceAfter=force,complete=complete,reason=reason,
                    changedFields=[k for k,value in asdict(real).items() if value!=asdict(trace)[k]])
        if consumer=='position-bbox':
            branch['portalBlockedBeforeFollowup']=bool(m.position(trace,e['mask'],server=e['domain']==1).blocked_entity)
            branch['l4d2BlockedBeforeFollowup']=bool(m.position_l4d2(trace,e['mask']).blocked_entity)
        scenarios[name]=branch
    return dict(seq=e['seq'],cmd=e['cmd'],tick=e['tick'],domain=e['domain'],site=site,
        consumer=consumer,scenarios=scenarios,unresolved=unresolved,
        positionPredicateMismatch=consumer=='position-bbox' and any(
            b['portalBlockedBeforeFollowup']!=b['l4d2BlockedBeforeFollowup'] for b in scenarios.values()))


def analyze(rows,movement):
    validation=p.analyze(rows,movement)
    records=[];diagnostics=[]
    for e in rows:
        if e.get('type')!='query':continue
        if e['synthetic']:
            # A synthetic site=0 is a placeholder, NOT observed BBox consumer evidence.
            diagnostics.append(dict(domain=e['domain'],diagnostic=e['diagnostic'],
                                    observedConsumer=False,inner=asdict(decode_trace(e['candidate']))))
        else:records.append(consume_query(e))
    summary=dict(real=len(records),diagnostics=len(diagnostics),
        consumers=dict(Counter(r['consumer'] for r in records)),
        positionPredicateMismatches=sum(r['positionPredicateMismatch'] for r in records),
        scenarioChanges={s:sum(bool(r['scenarios'][s]['changedFields']) for r in records) for s in SCENARIOS},
        unresolvedBBox={s:sum(not r['scenarios'][s]['complete'] for r in records if r['consumer'] in ('bbox','position-bbox')) for s in SCENARIOS})
    return dict(schema='c02-consumers-1',epoch=rows[0]['epoch'],quality=validation['quality'],issues=validation['issues'],
        ownershipObserved=False,forceHistoryReconstructed=False,replacementApproved=False,
        scenarioMeaning={'unbound':'current handle absent or _With unready; original core trace',
                         'bound-unforced':'hypothetical ready late handle; force=false, allow=false',
                         'bound-forced':'hypothetical ready handle present at movement entry; force=allow=true'},
        limits=['no authoritative ownership/readiness or complete force sequence',
                'TraceEntity, touch/cvar, clone filters and dynamic entities unobserved',
                'ground full-hull input/restore bool and consumer return unobserved',
                'position predicate uses recorded query mask, not the later mask-provider return',
                'core output complete under a scenario is not gameplay or replacement approval'],
        summary=summary,records=records,diagnostics=diagnostics)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture',type=Path);parser.add_argument('--movement',type=Path);parser.add_argument('--out',type=Path,required=True)
    args=parser.parse_args();rows=p.v.read(args.capture)
    movement=args.movement or args.capture.parent/rows[0]['movementFile']
    result=analyze(rows,p.v.read(movement) if movement.is_file() else None)
    args.out.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(result['summary'],ensure_ascii=False))
    return 0 if result['quality']=='complete' else 3

if __name__=='__main__':raise SystemExit(main())
