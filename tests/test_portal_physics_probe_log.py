"""Synthetic parser fixtures only; none is game evidence."""
import importlib.util, json, unittest
from pathlib import Path
path=Path(__file__).resolve().parents[1]/'tools/analyze_portal_physics_probe.py'
spec=importlib.util.spec_from_file_location('probe',path)
probe=importlib.util.module_from_spec(spec); spec.loader.exec_module(probe)
class LogTests(unittest.TestCase):
    def baseline_fixture(self):
        h=self.fixture()[0]; h['schema']=2
        d=[0]*80
        d[:16]=[0x106973b4,0,0,0x4000,0x2015fa30,0x5000,0x107fcfec,0x106249b8,0x10137130,
                0,0,0,0x6000,1,0x7000,0]
        d[16]=1 # binding admissible; d[17]=0 is the start sample
        e=dict(k=9,seq=1,thread=1,frame=10,cmd=0,parent=0,actor=123,caller=0,valid=0xfffb,
               result=1,begin=100,end=101,d=d)
        return [h,e,dict(complete=True,events=1,contention=0,kept=[0]*9+[1],dropped=[0]*10)]
    def test_valid_absent_controller_is_observation_not_mechanism_pass(self):
        r=probe.analyze(self.baseline_fixture())
        self.assertEqual(r['quality'],'complete')
        self.assertEqual(r['sampledControllerStates'],{'absent':1})
        self.assertEqual(r['baselineSamples'][0]['sv_turbophysics'],1)
        self.assertEqual(r['baselineSamples'][0]['sv_turbophysics_shadow'],0)
        self.assertIn('controller_update',r['missingCoreKinds'])
        self.assertIn('solver',r['missingCollisionObservations'])
        self.assertFalse(r['officialMechanismValidated'])
    def test_baseline_failed_read_is_not_valid_absence(self):
        rows=self.baseline_fixture(); rows[1]['valid'] &= ~2; rows[1]['result']=0; rows[1]['d'][16]=0
        r=probe.analyze(rows)
        self.assertEqual(r['quality'],'partial')
        self.assertEqual(r['sampledControllerStates'],{'read-failed':1})
        self.assertIsNone(r['baselineSamples'][0]['controller'])
    def test_baseline_unread_cvar_is_unknown(self):
        rows=self.baseline_fixture(); rows[1]['valid'] &= ~(1<<15)
        r=probe.analyze(rows)
        self.assertEqual(r['quality'],'partial')
        self.assertIsNone(r['baselineSamples'][0]['sv_turbophysics_shadow'])
    def test_baseline_wrong_participant_or_fabricated_state_is_rejected(self):
        for mutate in [lambda e:e.update(actor=456),lambda e:e.update(result=2),lambda e:e['d'].__setitem__(16,0)]:
            rows=self.baseline_fixture(); mutate(rows[1])
            with self.assertRaises(ValueError): probe.analyze(rows)
    def test_schema2_without_baseline_is_partial(self):
        rows=self.baseline_fixture(); rows.pop(1); rows[-1].update(events=0,kept=[0]*10)
        r=probe.analyze(rows); self.assertEqual(r['quality'],'partial')
        self.assertEqual(r['baselineSamples'],[])
    def test_baseline_pointer_change_remains_sampling_not_lifetime_proof(self):
        rows=self.baseline_fixture(); e=json.loads(json.dumps(rows[1])); e.update(seq=2,frame=11,result=2,valid=65535,begin=200,end=201)
        e['d'][1]=0x9000; e['d'][2]=0x201607d0; rows.insert(2,e)
        rows[-1].update(events=2,kept=[0]*9+[2])
        r=probe.analyze(rows)
        self.assertEqual(r['sampledControllerStates'],{'absent':1,'present':1})
        self.assertFalse(r['officialMechanismValidated'])
    def fixture(self):
        h=dict(schema=1,epoch=1,server=0x10000000,vphysics=0x20000000,player=123,frequency=1000000,
               serverSha=probe.SERVER_SHA,physicsSha=probe.PHYSICS_SHA,build='synthetic-test',reason='console')
        rows=[]
        for k in range(8):
            rows.append(dict(k=k,seq=k+1,thread=1,frame=1,cmd=0,parent=0,actor=123,caller=0,valid=0xfffff,
                result=1,begin=k*10+1,end=k*10+2,d=[0]*80))
        rows[3]['d'][2]=123
        rows[7]['d'][50]=1
        return [h]+rows+[dict(complete=True,events=8,contention=0,kept=[1]*8+[0],dropped=[0]*9)]
    def test_valid_fixture_reports_coverage_not_mechanism_pass(self):
        r=probe.analyze(self.fixture()); self.assertEqual(r['quality'],'complete'); self.assertFalse(r['officialMechanismValidated'])
        self.assertEqual(r['missingCoreKinds'],[]); self.assertEqual(r['destroyEvents'],0)
    def test_truncated(self):
        with self.assertRaises(ValueError): probe.analyze(self.fixture()[:-1])
    def test_empty_is_not_pass(self):
        rows=self.fixture(); rows=rows[:1]+[dict(complete=True,events=0,contention=0,kept=[0]*9,dropped=[0]*9)]
        self.assertTrue(probe.analyze(rows)['missingCoreKinds'])
    def test_drops_and_contention(self):
        rows=self.fixture(); rows[-1]['dropped'][7]=1
        self.assertEqual(probe.analyze(rows)['quality'],'partial')
        rows=self.fixture(); rows[-1]['contention']=1
        self.assertEqual(probe.analyze(rows)['quality'],'partial')
    def test_wrong_version_and_count(self):
        rows=self.fixture(); rows[0]['serverSha']='unknown'
        with self.assertRaises(ValueError): probe.analyze(rows)
        rows=self.fixture(); rows[-1]['events']=9
        with self.assertRaises(ValueError): probe.analyze(rows)
    def test_allsolid_preserved_and_failed_read_not_zero(self):
        rows=self.fixture(); rows[8]['d'][42]=0x01010000
        self.assertEqual(probe.analyze(rows)['overlapQueries'],1)
        rows[8]['valid']=0
        r=probe.analyze(rows); self.assertEqual(r['quality'],'partial'); self.assertEqual(r['overlapQueries'],0)
    def test_input_modified_is_visible(self):
        rows=self.fixture(); rows[8]['d'][50]=0
        self.assertEqual(probe.analyze(rows)['inputChangedQueries'],1)
        self.assertEqual(probe.analyze(rows)['quality'],'partial')
    def test_invalidated_capture_is_never_complete(self):
        for reason in ['binding-changed','local-player-changed','bsp-state-changed','level-shutdown','unknown']:
            rows=self.fixture(); rows[0]['reason']=reason
            result=probe.analyze(rows)
            self.assertEqual(result['quality'],'partial',reason)
            self.assertEqual(result['terminationReason'],reason)
        for reason in ['console','timeout']:
            rows=self.fixture(); rows[0]['reason']=reason
            self.assertEqual(probe.analyze(rows)['quality'],'complete')
    def test_axis_matrix_requires_read_and_is_reported(self):
        rows=self.fixture(); rows[8]['d'][16]=4096; rows[8]['valid']=15
        result=probe.analyze(rows)
        self.assertEqual(result['quality'],'partial')
        self.assertFalse(result['queries'][0]['axisMatrixValid'])
        self.assertIsNone(result['queries'][0]['axisMatrix'])
        rows[8]['valid']=31
        result=probe.analyze(rows)
        self.assertEqual(result['quality'],'complete')
        self.assertTrue(result['queries'][0]['axisMatrixValid'])
if __name__=='__main__': unittest.main()
