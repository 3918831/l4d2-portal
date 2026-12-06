"""Validate the proposed read-only consumer capture contract, not portal acceptance.

The input schema is currently a candidate for ABI-verified hooks. Synthetic tests
exercise it independently; this module does not create, install or execute hooks.
"""
import argparse
import json
from pathlib import Path
import analyze_portal_movement_probe as m
import analyze_portal_group_consumers as gc

SITES={1:dict(mask=(0xf5815,0xf587f),position=0xf5835,
              ground=((0xf5191,0xf51ad),(0xf5268,0xf5284),(0xf533a,0xf5356),(0xf540f,0xf542b)),counter=0x7d0),
       2:dict(mask=(0xff635,0xff69f),position=0xff655,
              ground=((0x101011,0x10102d),(0x1010e8,0x101104),(0x1011ba,0x1011d6),(0x10128f,0x1012ab)),counter=0x74c)}


def decode_trace(words):
    return m.trace(dict(complete=True,valid=8,d=[0]*29+words))


def valid_trace(t):
    return (all(t[k] is not None for k in ('start','end','normal','fraction','fractionLeftSolid'))
            and 0<=t['fraction']<=1 and t['startsolid']<=1 and t['allsolid']<=1)


def analyze(rows,group_rows=None):
    base=m.analyze(rows); h=rows[0]
    m.require(h['schema']=='c03-movement-3','consumer schema required')
    events={e['seq']:e for e in rows[1:-1]}; children={n:[] for n in events}
    for e in events.values():
        if e['parent']: children[e['parent']].append(e)
    issues=list(base['issues']); missing=list(base['missingCoverage'])+base['stateGaps']
    positions=[]; grounds=[]
    def issue(e,s): issues.append(f'{s}:{e["seq"]}')
    def top_queries(e):
        # Only direct engine/list children. A list's fallback engine call is
        # the same query; its result must never become another quadrant.
        return [c for c in children[e['seq']] if c['kind'] in (9,13)]
    for e in events.values():
        k=e['kind']; d=e['d']; domain=m.DOMAINS[e['domain']]
        if k not in (14,15): continue
        q=top_queries(e)
        sites=SITES[e['domain']]; address=h[domain]
        if k==14:
            item=dict(seq=e['seq'],root=e['root'],domain=domain,cmd=e['cmd'],tick=e['tick'],
                returnedHandle=d[7] if e['complete'] and e['valid']&2 else None,
                querySeqs=[v['seq'] for v in q],queryMask=None,returnMask=None,l4d2Blocked=None,portalBlocked=None,
                traceEntity='unobserved',ownership='unobserved')
            positions.append(item)
            masks=[c for c in children[e['seq']] if c['kind']==16]
            ready=e['complete'] and e['valid']&11==11 and len(q)==1 and len(masks)==2
            if not ready:
                issue(e,'position-boundary-incomplete'); continue
            first,last=masks; query=q[0]
            if ([v['caller']-address for v in masks]!=list(sites['mask']) or
                    query['caller']-address!=sites['position'] or query['kind']!=9):
                issue(e,'position-callsite-mismatch')
            if not all(c['complete'] for c in (first,last,query)) or not (
                    first['end']<=query['begin'] and query['end']<=last['begin']):
                issue(e,'position-call-order'); continue
            item['queryMask']=query['d'][20]; item['returnMask']=last['result']
            if first['result']!=item['queryMask']: issue(e,'position-query-mask-mismatch')
            if d[5]==0 or d[6]!=d[5] or e['result']!=d[5]: issue(e,'position-return-buffer-mismatch')
            t=m.trace(e); tq=m.trace(query)
            if not valid_trace(t) or tq is None or not valid_trace(tq):
                issue(e,'position-trace-incomplete'); continue
            if query['d'][29:50]!=d[29:50]: issue(e,'position-trace-changed-after-query')
            item['l4d2Blocked']=bool(t['contents']&last['result'] and t['entity'])
            item['portalBlocked']=bool(item['l4d2Blocked'] and t['startsolid'])
            if (item['returnedHandle']!=0xffffffff)!=item['l4d2Blocked']:
                issue(e,'position-return-predicate-mismatch')
        else:
            item=dict(seq=e['seq'],root=e['root'],domain=domain,cmd=e['cmd'],tick=e['tick'],
                quadrants=len(q),querySeqs=[v['seq'] for v in q],restore=bool(d[16]),groundBefore=d[62] if e['valid']&256 else None,
                groundAfter=d[63] if e['valid']&512 else None,
                interpretation='Helper boundary handles only; SetGroundEntity runs elsewhere.')
            grounds.append(item)
            if not e['complete'] or e['valid']&255!=255 or not 1<=len(q)<=4:
                issue(e,'ground-boundary-incomplete'); continue
            minz=m.vector(d[15:16])
            if d[17]!=h[domain+'Movement']+sites['counter']: issue(e,'ground-counter-owner-mismatch')
            if minz is None or d[16] not in (0,1): issue(e,'ground-parameters-invalid'); continue
            if (d[19]-d[18])&0xffffffff!=len(q): issue(e,'ground-query-counter-mismatch')
            selected=None
            for n,query in enumerate(q):
                if query['caller']-address!=sites['ground'][n][0 if query['kind']==13 else 1]:
                    issue(e,'ground-callsite-mismatch')
                t=m.trace(query)
                if t is None or not valid_trace(t): issue(e,'ground-query-incomplete'); break
                if query['d'][20]!=d[12] or query['d'][21]!=d[13]: issue(e,'ground-query-arguments-mismatch')
                # Frozen helper has a literal double 0.7 in the third quadrant.
                threshold=0.7 if n==2 else minz[0]
                if t['entity'] and t['normal'][2]>=threshold:
                    selected=n; break
            if selected is not None and selected!=len(q)-1: issue(e,'ground-query-after-support')
            if selected is None and len(q)<4: issue(e,'ground-early-exit-without-support')
            before=decode_trace(d[20:41]); after=decode_trace(d[41:62])
            if not valid_trace(before) or not valid_trace(after): issue(e,'ground-trace-invalid'); continue
            expected=q[-1]['d'][29:50].copy()
            if d[16]: expected[3:6]=d[23:26]; expected[11]=d[31]
            if expected!=d[41:62]: issue(e,'ground-output-restore-mismatch')
    for domain in m.DOMAINS.values():
        for label,items in [('position',positions),('ground',grounds)]:
            if not any(i['domain']==domain for i in items): missing.append(f'{domain}:{label}-unobserved')
    report=dict(schema='c02-consumer-analysis-1',quality='partial' if issues else 'complete',
        officialMechanismValidated=False,missingCoverage=missing,issues=issues,
        positions=positions,grounds=grounds,groupCandidates='not supplied',
        interpretation='Observed original consumer contracts only; no ownership, TraceEntity, entity filtering or collision replacement acceptance.')
    report['originalQuality']=report['quality']
    if group_rows is not None:
        validation=gc.p.analyze(group_rows,rows)
        if validation['quality']!='complete':
            report['quality']='partial'
            report['issues'].extend(['paired-groups-partial']+['paired-groups:'+issue for issue in validation['issues']])
        grouped={e['seq']:e for e in group_rows if e.get('type')=='query' and not e['synthetic']}
        report['groupCandidates']=compare_candidates(rows,report,grouped,validation)
        report['groupCandidates']['validation']=validation
    return report


def compare_candidates(rows,report,grouped,validation=None):
    """Join an already validated group pair by invocation, never by command alone.

    Complete byte inputs still describe a hypothetical ready environment. No
    ownership is inferred, and no output here grants replacement permission.
    """
    positions=[]; grounds=[]
    paired_gaps=[]
    if validation is not None and validation['quality']!='complete':
        paired_gaps=['paired-groups-partial']+['paired-groups:'+issue for issue in validation['issues']]
    original_quality=report.get('originalQuality',report['quality'])
    for p in report['positions']:
        gaps=paired_gaps.copy(); scenarios={}; candidates=[grouped.get(n) for n in p['querySeqs']]
        if original_quality!='complete': gaps.append('original-boundary-partial')
        if len(candidates)!=1 or candidates[0] is None or p['returnMask'] is None:
            gaps.append('position-query-or-return-mask-unobserved')
        elif not paired_gaps:
            e=candidates[0]
            if e['coverageGaps']: gaps.append('spatial-coverage-unproven')
            result=gc.consume_query(e); scenarios=result['scenarios']
            for branch in scenarios.values():
                t=branch['trace']; blocked=bool(t['contents']&p['returnMask'] and t['entity'])
                branch['l4d2BlockedBeforeFollowup']=blocked
                branch['portalBlockedBeforeFollowup']=bool(blocked and t['startsolid'])
                if not branch['complete']: gaps.append(branch['reason'])
        positions.append(dict(seq=p['seq'],status='partial' if gaps else 'conditional',
            gaps=sorted(set(gaps)),returnMask=p['returnMask'],scenarios=scenarios))
    for g in report['grounds']:
        e=rows[g['seq']]; d=e['d']; gaps=paired_gaps.copy(); output=None; support=False
        if original_quality!='complete' or not e['complete'] or e['valid']&255!=255:
            gaps.append('original-boundary-partial')
        minz=m.vector(d[15:16])
        if minz is None: gaps.append('invalid-threshold')
        elif not paired_gaps:
            for n,seq in enumerate(g['querySeqs']):
                candidate=grouped.get(seq)
                if candidate is None: gaps.append('sampled-quadrant-unavailable'); break
                if candidate['coverageGaps']: gaps.append('spatial-coverage-unproven')
                output=candidate['candidate'].copy(); t=decode_trace(output)
                support=bool(t['entity'] and t['normal'][2]>=(0.7 if n==2 else minz[0]))
                if support: break
            if not support and len(g['querySeqs'])<4: gaps.append('unobserved-next-quadrant')
        if gaps: output=None
        elif output is not None and d[16]: output[3:6]=d[23:26]; output[11]=d[31]
        if output is None and not gaps: gaps.append('ground-query-unobserved')
        grounds.append(dict(seq=g['seq'],status='partial' if gaps else 'conditional',gaps=sorted(set(gaps)),
            scenario='hypothetical-ready-environment-inner-with-L4D2-restore',trace=output,
            supportEntity=output[19] if output is not None else None))
    return dict(positions=positions,grounds=grounds,ownershipObserved=False,replacementApproved=False,
                limits=['conditional states only','TraceEntity and entity filters unsupported','sparse samples are not a complete alternate execution'])


def main():
    ap=argparse.ArgumentParser(description=__doc__); ap.add_argument('path',type=Path); ap.add_argument('--output',type=Path); ap.add_argument('--groups',type=Path)
    args=ap.parse_args()
    try:
        rows=[json.loads(line) for line in args.path.read_text(encoding='utf-8').splitlines() if line.strip()]
        groups=gc.p.v.read(args.groups) if args.groups else None
        report=analyze(rows,groups)
    except (OSError,ValueError,TypeError,KeyError) as error:
        print(f'Invalid consumer capture: {error}'); return 2
    result=json.dumps(report,ensure_ascii=False,indent=2,allow_nan=False)+'\n'
    if args.output: args.output.write_text(result,encoding='utf-8')
    print(result,end='')
    return 0 if report['quality']=='complete' and not report['missingCoverage'] else 3


if __name__=='__main__': raise SystemExit(main())
