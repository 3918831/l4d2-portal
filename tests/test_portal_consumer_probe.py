"""Synthetic consumer invocation contracts; never evidence of in-game hooks."""
import copy
import contextlib
import io
import json
import sys
import unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from test_portal_movement_probe_log import list_fixture
import analyze_portal_consumer_probe as p

SITES={1:dict(mask=(0xf5815,0xf587f),position=0xf5835,ground=(0xf5191,0xf5268,0xf533a,0xf540f),counter=0x7d0),
       2:dict(mask=(0xff635,0xff69f),position=0xff655,ground=(0x101011,0x1010e8,0x1011ba,0x10128f),counter=0x74c)}


def fixture(*, quadrants=2, restore=True, blocked=False):
    rows=list_fixture(); h=rows[0]; h.update(schema='c03-movement-3',consumers=True)
    events=rows[1:-1]
    for domain in (1,2,2):
        base=len(events)*100+3000; clock=base; root=len(events)+1
        def begin(kind,parent=0):
            nonlocal clock
            clock+=1; e=dict(seq=len(events)+1,root=root,parent=parent,kind=kind,domain=domain,
                player=11 if domain==1 else 22,cmd=101,tick=51,actor=(11 if domain==1 else 22) if kind==0 else (33 if domain==1 else 44),
                thread=1,frame=1,caller=h['server' if domain==1 else 'client']+0x1234,
                valid={0:7,1:4095,14:11,15:1023,16:0,13:41,9:41}[kind],result=0,
                begin=clock,end=0,complete=True,d=[0]*80)
            events.append(e); return e
        def end(e):
            nonlocal clock
            clock+=1; e['end']=clock
        command=begin(0); move=begin(1,command['seq']); move['d'][0]=move['d'][16]=55
        pos=begin(14,move['seq']); pos['d'][4]=800; pos['d'][5]=pos['d'][6]=900
        for n in range(2):
            mask=begin(16,pos['seq']); mask['result']=1
            mask['caller']=h['server' if domain==1 else 'client']+SITES[domain]['mask'][n]; end(mask)
            if n==0:
                ray=begin(9,pos['seq']); ray['actor']=66; ray['d'][20]=1; ray['d'][22]=88; ray['d'][50]=1
                ray['caller']=h['server' if domain==1 else 'client']+SITES[domain]['position']
                ray['d'][40]=0x3f800000; ray['d'][41]=1; ray['d'][48]=777 if blocked else 0
                end(ray)
        pos['d'][29:50]=ray['d'][29:50]; pos['d'][7]=123 if blocked else 0xffffffff; pos['result']=900
        end(pos)
        ground=begin(15,move['seq']); ground['d'][12]=1; ground['d'][13]=700; ground['d'][14]=88
        ground['d'][15]=0x3f333333; ground['d'][16]=int(restore)
        ground['d'][17]=ground['actor']+SITES[domain]['counter']
        ground['d'][18]=10; ground['d'][19]=10+quadrants
        ground['d'][23:26]=[0x3f800000]*3; ground['d'][31]=0x3f000000
        for n in range(quadrants):
            ray=begin(13,ground['seq']); ray['actor']=66; ray['d'][20]=1; ray['d'][21]=700
            ray['caller']=h['server' if domain==1 else 'client']+SITES[domain]['ground'][n]
            ray['d'][22]=88; ray['d'][50]=1; ray['d'][40]=0x3f800000
            if n==quadrants-1 and quadrants<4:
                ray['d'][37]=0x3f800000; ray['d'][48]=777
            end(ray)
        ground['d'][41:62]=ray['d'][29:50]
        if restore:
            ground['d'][44:47]=ground['d'][23:26]; ground['d'][52]=ground['d'][31]
        end(ground); end(move); end(command)
    rows=[h]+events+[rows[-1]]; rows[-1]['events']=len(events)
    return rows


def paired_fixture():
    from test_portal_group_probe_log import fixture as group_fixture
    groups, previous = group_fixture()
    rows = fixture(quadrants=4)
    rows[1:19] = previous[1:-1]
    template = next(e for e in groups if e.get('type') == 'query' and not e['synthetic'])
    additions = []
    for q in rows[1:-1]:
        if q['kind'] not in (9, 13) or rows[q['parent']]['kind'] not in (14, 15):
            continue
        e = copy.deepcopy(template)
        for k in ('seq', 'cmd', 'tick', 'domain', 'kind', 'thread'):
            e[k] = q[k]
        e['callerRva'] = q['caller'] - rows[0]['server' if q['domain'] == 1 else 'client']
        e['site'] = p.gc.p.v.site_for(q['domain'], e['callerRva'])
        e['mask'] = q['d'][20]
        e['ray'] = q['d'][:20]
        e['original'] = e['world'] = q['d'][29:50].copy()
        for group in e['groups']:
            group['trace'] = e['original'].copy()
        e['candidate'] = e['original'].copy()
        for index, value in ((12, 1), (15, 123), (16, 456), (19, 42)):
            e['candidate'][index] = value
        additions.append(e)
    groups[-1:-1] = additions
    groups[-1]['records'] += len(additions)
    for e in additions:
        counter = next(c for c in groups[-1]['sites'] if (c['domain'], c['site']) == (e['domain'], e['site']))
        for key in ('seen', 'inside', 'sampled'):
            counter[key] += 1
    return rows, groups


class ConsumerTests(unittest.TestCase):
    def test_paired_group_faults_invalidate_candidates_but_preserve_original_quality(self):
        rows, groups = paired_fixture()
        healthy = p.analyze(rows, groups)
        self.assertEqual(healthy['quality'], 'complete')
        self.assertEqual(healthy['missingCoverage'], [])
        self.assertTrue(all(g['status'] == 'conditional' for g in healthy['groupCandidates']['grounds']))
        for field, value, issue in (('errors', 1, 'runtime-fault'), ('restartRequired', True, 'runtime-fault'),
                                    ('wrongThread', 1, 'skipped-observations'), ('contention', 1, 'skipped-observations')):
            with self.subTest(field=field):
                damaged = copy.deepcopy(groups)
                damaged[-1][field] = value
                r = p.analyze(rows, damaged)
                self.assertEqual(r['quality'], 'partial')
                self.assertEqual(r['originalQuality'], 'complete')
                self.assertIn('paired-groups:' + issue, r['issues'])
                for candidate in r['groupCandidates']['positions'] + r['groupCandidates']['grounds']:
                    self.assertEqual(candidate['status'], 'partial')
                    self.assertIn('paired-groups:' + issue, candidate['gaps'])
                    self.assertNotIn('original-boundary-partial', candidate['gaps'])
                self.assertTrue(all(g['trace'] is None for g in r['groupCandidates']['grounds']))
                self.assertTrue(all(not g['scenarios'] for g in r['groupCandidates']['positions']))

    def test_cli_returns_partial_for_faulty_paired_groups(self):
        rows, groups = paired_fixture()
        groups[-1]['errors'] = 1
        text = ''.join(json.dumps(e) + '\n' for e in rows)
        with patch.object(sys, 'argv', ['analyze_portal_consumer_probe.py', 'movement.jsonl', '--groups', 'movement.groups.jsonl']), \
                patch.object(Path, 'read_text', return_value=text), patch.object(p.gc.p.v, 'read', return_value=groups), \
                contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(p.main(), 3)

    def test_two_domains_and_reprediction_stay_separate(self):
        r=p.analyze(fixture())
        self.assertEqual(r['quality'],'complete'); self.assertEqual(r['missingCoverage'],[])
        self.assertEqual(len(r['positions']),3); self.assertEqual(len(r['grounds']),3)
        self.assertEqual(len({x['seq'] for x in r['positions']}),3)
        self.assertFalse(r['officialMechanismValidated'])

    def test_clear_trace_with_contents_is_not_silently_normalized(self):
        r=p.analyze(fixture(blocked=True)); v=r['positions'][0]
        self.assertTrue(v['l4d2Blocked']); self.assertFalse(v['portalBlocked'])
        self.assertEqual(v['returnedHandle'],123)
        self.assertEqual(r['quality'],'complete')

    def test_missing_mask_query_or_payload_stays_partial(self):
        for kind,edit in ((16,lambda e:e.update(kind=14,valid=0)),(13,lambda e:e.update(valid=0)),
                          (14,lambda e:e.update(valid=1))):
            rows=fixture(); e=next(e for e in rows[19:-1] if e['kind']==kind); edit(e)
            self.assertEqual(p.analyze(rows)['quality'],'partial')

    def test_second_mask_is_used_not_query_mask(self):
        rows=fixture(blocked=True); pos=next(e for e in rows[1:-1] if e['kind']==14)
        masks=[e for e in rows[1:-1] if e['parent']==pos['seq'] and e['kind']==16]
        masks[-1]['result']=0; pos['d'][7]=0xffffffff
        r=p.analyze(rows); self.assertFalse(r['positions'][0]['l4d2Blocked'])
        self.assertEqual(r['quality'],'complete')

    def test_ground_early_exit_and_both_restore_values(self):
        for n in (1,2,3,4):
            for restore in (False,True):
                with self.subTest(n=n,restore=restore):
                    r=p.analyze(fixture(quadrants=n,restore=restore))
                    self.assertEqual(r['quality'],'complete')
                    self.assertEqual(r['grounds'][0]['quadrants'],n)

    def test_ground_wrong_restore_or_counter_is_partial(self):
        for index,value in ((44,0),(19,999),(16,2)):
            rows=fixture(); g=next(e for e in rows[1:-1] if e['kind']==15); g['d'][index]=value
            self.assertEqual(p.analyze(rows)['quality'],'partial')

    def test_wrong_actor_or_old_schema_rejected(self):
        rows=fixture(); next(e for e in rows[1:-1] if e['kind']==15)['actor']=0
        with self.assertRaises(ValueError): p.analyze(rows)
        with self.assertRaises(ValueError): p.analyze(list_fixture())

    def test_invalid_return_and_missing_ground_binding_do_not_pass(self):
        rows=fixture(); pos=next(e for e in rows[1:-1] if e['kind']==14); pos['result']=901
        self.assertEqual(p.analyze(rows)['quality'],'partial')
        rows=fixture(); rows[0]['groundOffsets'][0]=0
        self.assertIn('server:ground-unbound',p.analyze(rows)['missingCoverage'])

    def test_consumer_callsite_identity_is_required(self):
        for kind in (9,13,16):
            rows=fixture(); e=next(e for e in rows[19:-1] if e['kind']==kind); e['caller']=1
            self.assertEqual(p.analyze(rows)['quality'],'partial')

    def test_ground_wrong_counter_owner_is_partial(self):
        rows=fixture(); next(e for e in rows[1:-1] if e['kind']==15)['d'][17]=1
        self.assertEqual(p.analyze(rows)['quality'],'partial')

    def test_sparse_candidates_do_not_invent_missing_quadrants(self):
        rows=fixture(); report=p.analyze(rows)
        result=p.compare_candidates(rows,report,{})
        self.assertTrue(all(x['status']=='partial' for x in result['positions']+result['grounds']))

    def test_candidate_position_uses_observed_return_mask(self):
        rows=fixture(); report=p.analyze(rows); position=report['positions'][0]
        q=rows[position['querySeqs'][0]]; raw=q['d'][29:50].copy(); raw[12]=1; raw[19]=42
        e=dict(seq=q['seq'],cmd=q['cmd'],tick=q['tick'],domain=q['domain'],site=8,mask=1,
               ray=q['d'][:20],original=q['d'][29:50],candidate=raw,coverageGaps=0)
        position['returnMask']=0
        result=p.compare_candidates(rows,report,{q['seq']:e})['positions'][0]
        self.assertFalse(result['scenarios']['bound-forced']['l4d2BlockedBeforeFollowup'])
        self.assertEqual(result['status'],'partial') # TraceEntity still absent.

    def test_ground_candidate_clearing_original_support_needs_unseen_future_query(self):
        rows=fixture(quadrants=1); report=p.analyze(rows); ground=report['grounds'][0]
        q=rows[ground['querySeqs'][0]]; raw=q['d'][29:50].copy(); raw[19]=0
        e=dict(seq=q['seq'],candidate=raw,coverageGaps=0)
        result=p.compare_candidates(rows,report,{q['seq']:e})['grounds'][0]
        self.assertEqual(result['status'],'partial'); self.assertIn('unobserved-next-quadrant',result['gaps'])


if __name__=='__main__': unittest.main()
