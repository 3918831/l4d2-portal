"""Synthetic parser fixtures only; none is game evidence."""
import importlib.util, json, unittest
from pathlib import Path
path=Path(__file__).resolve().parents[1]/'tools/analyze_portal_physics_probe.py'
spec=importlib.util.spec_from_file_location('probe',path)
probe=importlib.util.module_from_spec(spec); spec.loader.exec_module(probe)
class LogTests(unittest.TestCase):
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
