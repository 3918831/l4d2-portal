"""Apply consumer contracts to bounded, measured native fixtures, not live movement."""
from collections import Counter
from dataclasses import replace
import portal_group_experiment as e
import portal_movement_contract as m
from analyze_portal_group_consumers import decode_trace


def evaluate(bundle,rows):
    baseline=e.evaluate(bundle,rows)
    if not baseline['passed']:raise ValueError('native scenarios failed')
    checks=[];adapted={}
    def check(name,ok,query=None,**detail):
        checks.append(dict(check=name,passed=bool(ok),query=query,**detail))
    for q,result in zip(bundle['queries'],baseline['results']):
        scene=bundle['scenes'][q['scene']];raw=result['raw']
        traces={k:decode_trace(v) if v is not None else None for k,v in raw.items()}
        rd=e.decode_ray(q['ray'])
        # Names/entities are explicit symbolic fixtures; only geometry/solid
        # fields below come from actual native execution. No borrowed pointers.
        metadata=m.c.Metadata(1,('entry-fixture',47,0),'entry-world')
        inner=m.c.environment(metadata=metadata,local_world=traces['world'],tube=traces['tube'],
            local_wall=traces['wall'],remote_world=traces['remote'],in_hole=result['inHole'],
            ray_start=rd['start'],ray_offset=rd['offset'],ray_delta=rd['delta'])
        adapted[q['id']]=inner
        original=traces['original']
        real=replace(original,surface=('original-fixture',12,8),entity='local-world' if e.hit(original) else None)
        forced,_=m.c.with_environment(real,inner,force=True,allow_force=True)
        check('unbound-preserves-original',m.c.with_environment(real,inner,ready=False)[0]==real,q['id'])
        if forced.fraction<1:
            check('outer-restores-real-metadata',forced.contents==real.contents and forced.surface==real.surface
                  and forced.entity==inner.entity and forced.normal==inner.normal,q['id'])
        if q['label']=='center' and scene['blocked']:
            check('blocked-center-remote',result['selected']=='remote' and result['inHole'] and e.hit(forced),q['id'],scene=scene['label'])
        if q['label'].startswith('remote-') and q['expected']=='hit':
            check('asymmetric-remote',result['selected']=='remote' and result['inHole'],q['id'])
        if q['label']=='outside-hole':
            check('hole-outside',not result['inHole'] and result['selected']!='remote',q['id'])
        if q['label']=='hold':
            check('hold-position-mismatch',not e.hit(inner) and not m.position(inner,1,server=True).blocked_entity
                  and m.position_l4d2(inner,1).blocked_entity is not None,q['id'])
        if q['label']=='withdraw':
            check('withdraw-keeps-clear',not e.hit(forced),q['id'])
        if q['label']=='overlap-exit' and scene['blocked']:
            check('native-overlap-position',inner.startsolid and inner.allsolid and
                  m.position(inner,1,server=True).blocked_entity is not None,q['id'])
            check('outer-keeps-native-overlap',forced.startsolid and forced.allsolid,q['id'])
            if real.contents==0:
                proxy=m.position(forced,1,server=True,simulator_entity=True)
                check('outer-zero-contents-needs-proxy-identity',forced.contents==0 and
                      not proxy.blocked_entity and proxy.mark_portal_stuck,q['id'])
        if q['label']=='center':
            # Counterfactual clear original isolates the force decision. It is
            # deliberately not presented as an extra measured engine query.
            clear=m.c.Trace()
            unforced,_=m.c.with_environment(clear,inner,force=False,allow_force=False)
            force_result,_=m.c.with_environment(clear,inner,force=True,allow_force=True)
            check('counterfactual-force-gate',unforced==clear and force_result.fraction==inner.fraction,q['id'])
    ground=[q for q in bundle['queries'] if bundle['scenes'][q['scene']]['label']=='ground-support']
    full=adapted[ground[0]['id']]
    final,accepted,index=m.c.ground(full,[adapted[q['id']] for q in ground[1:]])
    support=adapted[ground[2]['id']]
    check('ground-positive',accepted and index==1 and final==replace(support,fraction=full.fraction,end=full.end),
          ground[2]['id'],fullFraction=full.fraction,quadrantFraction=support.fraction,normal=final.normal)
    return dict(schema='c02-consumer-positives-1',digest=bundle['digest'],passed=all(c['passed'] for c in checks),
        counts=dict(Counter(c['check'] for c in checks)),checks=checks,nativeQueries=baseline['nativeQueries'],
        models=baseline['modelCount'],replacementApproved=False,
        limits=['native geometry fixtures, not a live game capture or actual player movement',
                'surface/entity fixture identities are symbolic, not measured engine metadata',
                'TraceEntity result and C04 proxy ownership/filtering remain unimplemented',
                'counterfactual-force-gate uses an explicitly constructed clear original'])
