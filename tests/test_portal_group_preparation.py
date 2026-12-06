import copy
import hashlib
import importlib
import json
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from test_portal_group_probe_log import fixture as group_fixture


def fixture():
    old,_=group_fixture(); h=old[0]
    rows=[dict(schema='c02-group-preparation-1',type='input',build=h['build'],map=h['map'],attempt=1,
               generation=h['generation'],entrySide=0,thread=1,readonly=True,captureStarted=False,
               moduleSha=h['moduleSha'],renderFrames=h['renderFrames'],collisionFrames=h['collisionFrames'])]
    rows += [copy.deepcopy(e) for e in old if e.get('type')=='model']
    rows[2]['pieces'].append(copy.deepcopy(rows[2]['pieces'][0]))
    rows.append(dict(complete=True,models=5))
    raw=('\n'.join(json.dumps(e) for e in rows)+'\n').encode()
    failure=dict(stage='create-convex',reason='null-result',piece=1,convexesCreated=1,exceptionCode=0,
                 result=0,expectedVtable=0,observedVtable=0,ownershipKnown=False)
    blocked=dict(failure,stage='release-model',reason='poisoned',piece=0xffffffff,convexesCreated=0,result=123)
    receipt=dict(schema='c02-group-preparation-1',type='receipt',attempt=1,build=h['build'],generation=h['generation'],
        inputFile='input.jsonl',inputSha256=hashlib.sha256(raw).hexdigest(),captureStarted=False,ready=False,
        reason='native-build',failedGroup=1,firstFailure=failure,created=1,destroyed=0,errors=1,
        restartRequired=True,ownershipKnown=False,models=[123,0,0,0,0],
        cleanup=[dict(group=0,before=123,after=123,ok=False,failure=blocked)],complete=True)
    return raw,receipt


class PreparationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls): cls.p=importlib.import_module('analyze_portal_group_preparation')

    def test_native_failure_is_complete_evidence_not_success(self):
        raw,r=fixture(); a=self.p.analyze(raw,r)
        self.assertEqual(a['quality'],'complete');self.assertFalse(a['preparationReady'])
        self.assertFalse(a['captureStarted']);self.assertEqual(a['retainedModels'],1)

    def test_corrupt_pair_or_missing_geometry_rejected(self):
        raw,r=fixture()
        for edit in (lambda x:x.update(inputSha256='0'*64),lambda x:x.update(attempt=2),
                     lambda x:x['firstFailure'].update(stage='none'),lambda x:x.update(captureStarted=True),
                     lambda x:x.update(destroyed=1),lambda x:x.update(ownershipKnown=True)):
            bad=copy.deepcopy(r);edit(bad)
            with self.assertRaises(ValueError):self.p.analyze(raw,bad)
        rows=[json.loads(s) for s in raw.splitlines()]
        for badrows in (rows[:-1],rows[:2]+rows[3:]):
            b=('\n'.join(json.dumps(e) for e in badrows)+'\n').encode();r['inputSha256']=hashlib.sha256(b).hexdigest()
            with self.assertRaises(ValueError):self.p.analyze(b,r)

    def test_ready_is_preparation_only(self):
        raw,r=fixture();none=dict(r['firstFailure'],stage='none',reason='none',piece=0xffffffff,convexesCreated=0,ownershipKnown=True)
        r.update(ready=True,reason='ready',failedGroup=0xffffffff,firstFailure=none,created=5,destroyed=0,errors=0,
                 restartRequired=False,ownershipKnown=True,models=[1,2,3,4,5],cleanup=[])
        a=self.p.analyze(raw,r);self.assertTrue(a['preparationReady']);self.assertFalse(a['captureStarted'])

    def test_first_precheck_survives_cleanup_exception(self):
        raw,r=fixture();r['firstFailure'].update(stage='precheck',reason='invalid-input',convexesCreated=0,ownershipKnown=True)
        r['cleanup'][0]['failure'].update(reason='exception',exceptionCode=0xc0000005)
        a=self.p.analyze(raw,r);self.assertEqual(a['firstFailure']['stage'],'precheck')
        self.assertEqual(a['cleanup'][0]['failure']['reason'],'exception')

    def test_invalid_native_input_is_preserved_for_diagnosis(self):
        raw,r=fixture();rows=[json.loads(s) for s in raw.splitlines()]
        rows[2]['pieces'][1]['vertices']=[]
        raw=('\n'.join(json.dumps(e) for e in rows)+'\n').encode();r['inputSha256']=hashlib.sha256(raw).hexdigest()
        r['firstFailure'].update(stage='precheck',reason='invalid-input',convexesCreated=0,ownershipKnown=True)
        r['cleanup'][0]['failure'].update(reason='exception',exceptionCode=0xc0000005)
        a=self.p.analyze(raw,r);self.assertFalse(a['preparationReady'])
        self.assertEqual(a['geometryIssues'][0]['group'],1)

    def test_receipt_write_refusal_is_not_native_failure(self):
        raw,r=fixture();none=dict(r['firstFailure'],stage='none',reason='none',piece=0xffffffff,convexesCreated=0,ownershipKnown=True)
        r.update(reason='receipt-write',failedGroup=0xffffffff,firstFailure=none,created=5,destroyed=5,errors=0,
                 restartRequired=False,ownershipKnown=True,models=[0]*5,
                 cleanup=[dict(group=i,before=i+1,after=0,ok=True,failure=none) for i in range(5)])
        a=self.p.analyze(raw,r);self.assertFalse(a['preparationReady']);self.assertEqual(a['retainedModels'],0)

    def test_unreached_cleanup_group_rejected(self):
        raw,r=fixture();r['models']=[0,0,0,0,123];r['cleanup'][0]['group']=4
        with self.assertRaises(ValueError):self.p.analyze(raw,r)

    def test_validation_result_requires_matching_cleanup(self):
        raw,r=fixture();r['firstFailure'].update(stage='validate-model',reason='unexpected-vtable',piece=0xffffffff,
            convexesCreated=2,result=456,expectedVtable=7,observedVtable=8)
        with self.assertRaises(ValueError):self.p.analyze(raw,r)
        failed=dict(r['cleanup'][0],group=1,before=456,after=456,failure=dict(r['cleanup'][0]['failure'],result=456))
        r['cleanup'].append(failed);r['models'][1]=456;r['errors']=2
        self.assertEqual(self.p.analyze(raw,r)['retainedModels'],2)
        failed['before']=failed['after']=r['models'][1]=457;failed['failure']['result']=457
        with self.assertRaises(ValueError):self.p.analyze(raw,r)

    def test_compile_failure_requires_all_convexes(self):
        raw,r=fixture();r['firstFailure'].update(stage='compile-model',piece=0xffffffff,convexesCreated=0)
        with self.assertRaises(ValueError):self.p.analyze(raw,r)
        r['firstFailure']['convexesCreated']=2
        self.assertFalse(self.p.analyze(raw,r)['preparationReady'])

    def test_cleanup_failure_pointer_must_match_inventory(self):
        raw,r=fixture();r['cleanup'][0]['failure']['result']=124
        with self.assertRaises(ValueError):self.p.analyze(raw,r)


if __name__=='__main__':unittest.main()
