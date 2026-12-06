"""Synthetic correlation protocol cases, never game evidence."""
import copy
import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location('movement_probe', Path(__file__).resolve().parents[1]/'tools/analyze_portal_movement_probe.py')
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)

def fixture():
    header = dict(schema='c03-movement-1', epoch=1, build='synthetic', frequency=1000000, reason='console',
                  serverPlayer=11, clientPlayer=22, serverMovement=33, clientMovement=44,
                  engine=0x10000000, server=0x20000000, client=0x30000000, capacity=65536,
                  moduleSha=probe.MODULE_SHA, unverifiedStages=probe.UNVERIFIED)
    events=[]
    # Three independent roots: one server execution, two client predictions of the same command.
    for domain in (1,2,2):
        root=len(events)+1
        for n, kind in enumerate((0,1,2,8,9,10)):
            seq=len(events)+1
            d=[0]*80
            valid={0:7,1:255,2:255,8:11,9:41,10:47}[kind]
            if kind in (1,2):
                d[0]=d[16]=55
            if kind in (8,9,10):
                d[40]=0x3f800000 # trace84 fraction is at byte 44 (payload word 29+11)
            if kind in (9,10):
                d[50]=1
            actor=11 if domain==1 else 22
            if 1<=kind<=8: actor=33 if domain==1 else 44
            if kind>=9: actor=66 if kind==9 else 77
            events.append(dict(seq=seq,root=root,parent=0 if n==0 else seq-1,kind=kind,domain=domain,
                               player=11 if domain==1 else 22,cmd=100,tick=50,actor=actor,thread=1,frame=1,
                               caller=header['engine']+0x1234,valid=valid,result=0,
                               begin=root*100+n,end=root*100+20-n,complete=True,d=d))
    return [header]+events+[dict(complete=True,events=len(events),dropped=0,contention=0,incomplete=0,unscopedQueries=7)]

def list_fixture():
    rows=fixture(); rows[0]['schema']='c03-movement-2'
    rows[0]['groundOffsets']=[256,512]
    for e in rows[1:-1]:
        if e['kind'] in (1,2):
            e['valid'] |= 3840
            e['d'][9]=12; e['d'][25]=14
            e['d'][10]=0xffffffff; e['d'][26]=3
        if e['kind']==9:
            e['kind']=13; e['d'][22]=88
    return rows

class MovementProbeTests(unittest.TestCase):
    def test_group_stop_reasons_remain_partial_but_are_parseable(self):
        for reason in ('portal-pair-changed','map-generation-changed','group-query-fault'):
            rows=list_fixture(); rows[0]['reason']=reason
            with self.subTest(reason=reason):
                result=probe.analyze(rows)
                self.assertEqual(result['quality'],'partial')
                self.assertIn('capture-stopped:'+reason,result['issues'])
        rows=list_fixture(); rows[0]['reason']='unknown-stop-reason'
        with self.assertRaisesRegex(ValueError,'stop reason'): probe.analyze(rows)

    def test_ground_invalid_handle_missing_binding_and_failed_read_differ(self):
        rows=list_fixture(); r=probe.analyze(rows)
        self.assertEqual(r['movements'][0]['before']['groundHandle'],0xffffffff)
        self.assertEqual(r['movements'][0]['after']['groundHandle'],3)
        rows[2]['valid'] &= ~1024
        r=probe.analyze(rows)
        self.assertEqual(r['quality'],'partial')
        self.assertIsNone(r['movements'][0]['before']['groundHandle'])
        rows=list_fixture(); rows[0]['groundOffsets'][0]=0
        for e in rows[1:-1]:
            if e['domain']==1 and e['kind'] in (1,2): e['valid'] &= ~3072
        r=probe.analyze(rows)
        self.assertEqual(r['quality'],'complete')
        self.assertIsNone(r['movements'][0]['before']['groundHandle'])
        self.assertIn('server:ground-unbound',r['stateGaps'])
        rows[0]['groundOffsets']=[-1,512]
        with self.assertRaises(ValueError): probe.analyze(rows)

    def test_list_queries_cover_each_bbox_without_native_requirement(self):
        r=probe.analyze(list_fixture())
        self.assertEqual(r['missingCoverage'],[])
        self.assertEqual(r['bboxCoverage']['server']['covered'],1)
        self.assertEqual(r['bboxCoverage']['client']['covered'],2)
        self.assertEqual(r['bboxCoverage']['client']['list'],2)
        self.assertEqual(r['bboxDetails'][0]['queries'],[5])
        self.assertEqual(r['nativeUnderEngine'],3)
        self.assertEqual(next(q for q in r['queries'] if q['seq']==5)['listData'],88)

    def test_list_fallback_is_nested_and_never_double_counts_bbox(self):
        rows=list_fixture()
        for e in rows[1:-1]:
            if e['kind']==10: e.update(kind=9,valid=41,actor=66)
        r=probe.analyze(rows)
        self.assertEqual(r['bboxCoverage']['client']['total'],2)
        self.assertEqual(r['bboxCoverage']['client']['covered'],2)
        self.assertEqual(r['bboxCoverage']['client']['listWithFallback'],2)
        self.assertEqual(r['bboxDetails'][0]['fallbacks'],[6])
        self.assertEqual(r['auxiliaryQueries'],[])

    def test_one_missing_bbox_does_not_pass_because_another_was_covered(self):
        rows=list_fixture()
        rows[10]['end']=704
        rows[11].update(parent=9,begin=705)
        rows[12]['begin']=706
        r=probe.analyze(rows)
        self.assertIn('client:bbox-query-gaps',r['missingCoverage'])
        self.assertEqual(r['bboxCoverage']['client']['missing'],1)
        self.assertEqual(r['bboxDetails'][1]['queries'],[])
        self.assertEqual(r['auxiliaryQueries'],[dict(domain='client',scope='movement',kind='list-ray',caller='engine+0x1234',count=1)])

    def test_old_buttons_before_after_and_failed_read_are_distinct(self):
        rows=list_fixture(); r=probe.analyze(rows)
        self.assertEqual(r['movements'][0]['before']['oldButtons'],12)
        self.assertEqual(r['movements'][0]['after']['oldButtons'],14)
        rows[2]['valid'] &= ~256
        r=probe.analyze(rows)
        self.assertEqual(r['quality'],'partial')
        self.assertIsNone(r['movements'][0]['before']['oldButtons'])
        self.assertEqual(r['movements'][0]['after']['oldButtons'],14)

    def test_list_payload_is_not_assumed_valid_and_legacy_remains_legacy(self):
        for change in (lambda e:e['d'].__setitem__(22,0),lambda e:e.update(valid=1),
                       lambda e:e['d'].__setitem__(50,0)):
            rows=list_fixture(); change(rows[5])
            self.assertEqual(probe.analyze(rows)['quality'],'partial')
        legacy=probe.analyze(fixture())
        self.assertEqual(legacy['quality'],'complete')
        self.assertEqual(legacy['missingCoverage'],[])
        self.assertIsNone(legacy['movements'][0]['before']['oldButtons'])
        rows=list_fixture(); rows[0]['schema']='c03-movement-1'
        with self.assertRaises(ValueError): probe.analyze(rows)

    def test_nested_chains_and_replay_are_not_collapsed(self):
        r=probe.analyze(fixture())
        self.assertEqual(r['quality'],'complete')
        self.assertEqual(r['missingCoverage'],[])
        self.assertEqual(r['commands'][0]['serverRoots'],[1])
        self.assertEqual(r['commands'][0]['clientRoots'],[7,13])
        self.assertEqual(r['nativeUnderEngine'],3)
        self.assertFalse(r['officialMechanismValidated'])
        self.assertEqual(len(r['queries']),9)

    def test_conflicting_metadata_rejected(self):
        for key,value in [('root',7),('parent',99),('domain',2),('player',99),('cmd',101),
                          ('tick',51),('thread',2),('begin',0),('end',99999),('seq',99)]:
            rows=fixture(); rows[5][key]=value
            with self.subTest(key=key), self.assertRaises(ValueError): probe.analyze(rows)

    def test_forged_root_and_movement_identity_rejected(self):
        for index,key,value in [(1,'actor',99),(2,'actor',44),(1,'parent',1),(2,'root',2),
                                (2,'kind',0),(1,'cmd',0),(2,'complete',1),(2,'domain',True)]:
            rows=fixture(); rows[index][key]=value
            with self.subTest(index=index,key=key), self.assertRaises(ValueError): probe.analyze(rows)

    def test_truncation_bad_footer_hash_and_schema(self):
        for change in [lambda r:r.pop(),lambda r:r[-1].update(events=0),lambda r:r[-1].update(incomplete=1),
                       lambda r:r[0].update(moduleSha=['x']*3),lambda r:r[0].update(schema='c03-movement-0'),
                       lambda r:r[0].update(capacity=1),lambda r:r[0].update(epoch=0)]:
            rows=fixture(); change(rows)
            with self.assertRaises(ValueError): probe.analyze(rows)

    def test_loss_and_missing_reads_are_partial(self):
        for field in ('dropped','contention'):
            rows=fixture(); rows[-1][field]=1
            self.assertEqual(probe.analyze(rows)['quality'],'partial')
        rows=fixture(); rows[5]['valid'] &= ~8
        result=probe.analyze(rows)
        self.assertEqual(result['quality'],'partial')
        self.assertIsNone(next(q for q in result['queries'] if q['seq']==5)['trace'])
        rows=fixture(); rows[5]['d'][50]=0
        self.assertEqual(probe.analyze(rows)['quality'],'partial')

    def test_unclosed_ancestor_keeps_children_but_is_partial(self):
        rows=fixture(); rows[1].update(complete=False,end=0,valid=0,d=[0]*80); rows[-1]['incomplete']=1
        result=probe.analyze(rows)
        self.assertEqual(result['quality'],'partial')
        self.assertEqual(result['nativeUnderEngine'],3)

    def test_missing_domain_and_direct_command_query_do_not_pass(self):
        rows=fixture(); rows=rows[:7]+[rows[-1]]; rows[-1]['events']=6
        self.assertIn('client:movement-engine-chain',probe.analyze(rows)['missingCoverage'])
        rows=fixture(); rows[5]['parent']=1; rows[6]['parent']=5
        # This direct query runs after movement returns, while the command is still active.
        rows[2]['end']=108; rows[3]['end']=107; rows[4]['end']=106
        rows[5].update(begin=110,end=115); rows[6].update(begin=111,end=114)
        self.assertIn('server:movement-engine-chain',probe.analyze(rows)['missingCoverage'])

    def test_native_is_optional_and_unverified_stages_remain_explicit(self):
        rows=fixture()
        # Turn the native children into another engine query: no claim of native observation.
        for e in rows[1:-1]:
            if e['kind']==10: e['kind']=9; e['valid']=41
        result=probe.analyze(rows)
        self.assertEqual(result['nativeUnderEngine'],0)
        self.assertEqual(result['missingCoverage'],[])
        self.assertEqual(result['unverifiedStages'],probe.UNVERIFIED)

    def test_native_and_engine_results_are_distinct_observations(self):
        rows=fixture(); rows[6]['d'][40]=0x3f000000
        result=probe.analyze(rows)
        self.assertEqual(result['quality'],'complete')
        fractions={q['seq']:q['trace']['fraction'] for q in result['queries']}
        self.assertEqual(fractions[5],1.0); self.assertEqual(fractions[6],0.5)

    def test_empty_and_capacity_stop_are_not_success(self):
        rows=fixture(); rows=rows[:1]+[rows[-1]]; rows[-1]['events']=0
        self.assertTrue(probe.analyze(rows)['missingCoverage'])
        rows=fixture(); rows[0]['reason']='capacity'
        self.assertEqual(probe.analyze(rows)['quality'],'partial')

    def test_closed_sibling_cannot_be_parent_and_axis_read_is_required(self):
        rows=fixture(); rows[3].update(begin=rows[2]['end']+1,end=rows[2]['end']+2)
        with self.assertRaises(ValueError): probe.analyze(rows)
        rows=fixture(); rows[5]['d'][16]=123
        self.assertEqual(probe.analyze(rows)['quality'],'partial')

    def test_overlapping_siblings_are_not_a_valid_invocation_tree(self):
        rows=fixture(); rows[4]['parent']=2
        with self.assertRaises(ValueError): probe.analyze(rows)

    def test_nested_independent_roots_and_unfinished_siblings_are_allowed(self):
        rows=fixture()
        for n,e in enumerate(rows[1:7]): e['end']=200-n
        for n,e in enumerate(rows[7:13]): e.update(begin=140+n,end=160-n)
        self.assertEqual(probe.analyze(rows)['quality'],'complete')
        # A lost exit is unknown, not proof that the function is still executing.
        rows=fixture(); rows[3].update(complete=False,end=0); rows[4]['parent']=2; rows[-1]['incomplete']=1
        self.assertEqual(probe.analyze(rows)['quality'],'partial')

    def test_nonfinite_readable_payload_never_passes(self):
        for row,word in [(1,1),(2,1),(2,4),(2,8),(2,17),(4,0),(4,3),(5,0),(5,4),(5,12),
                         (6,23),(6,26),(5,52)]:
            for invalid in (0x7fc00000,0x7f800000):
                rows=fixture(); rows[row]['d'][word]=invalid
                if word==52: rows[row]['d'][16]=123; rows[row]['valid']|=16
                with self.subTest(row=row,word=word,invalid=invalid):
                    self.assertEqual(probe.analyze(rows)['quality'],'partial')

if __name__=='__main__': unittest.main()
