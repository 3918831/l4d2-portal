import copy, importlib.util, pathlib, struct, unittest
import test_portal_query_comparison_log as old

ROOT=pathlib.Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('group_probe',ROOT/'tools/analyze_portal_group_probe.py')
p=importlib.util.module_from_spec(spec);spec.loader.exec_module(p)

def fixture():
    previous,movement=old.paired_v2();h=previous[0];frame=dict(center=[0,0,0],angles=[0,0,0])
    header=dict(schema='c02-group-shadow-1',build=h['build'],map='test',movementFile='movement.jsonl',reason='console',
        epoch=h['epoch'],generation=7,thread=1,entrySide=0,frequency=10000000,readonly=True,replacementApproved=False,
        constructor='polyhedron8',traceSlot=37,scope='world-brush-only',unsupported=['displacement','static-prop','dynamic-entity','C04-proxy-lifecycle'],
        metadataOrigin='entry-back-surface-engine-trace',attribution='geometric-candidates-tolerance-0.125',half=[96]*3,
        moduleSha=h['moduleSha'],renderFrames=[frame,frame],collisionFrames=[frame,frame])
    poly=p.g.polyhedron(p.g.box((-1,-1,-1),(1,1,1),'x'))
    planes=[]
    for i,(normal,distance) in enumerate([((1,0,0),1),((-1,0,0),1),((0,1,0),1),((0,-1,0),1),((0,0,1),1),((0,0,-1),1)]):
        planes.append(dict(normal=list(normal),distance=distance,source=[1,-1,-1,i,0]))
    mesh=dict(brush=1,contents=1,planes=planes,vertices=old.bits([v for row in poly['vertices'] for v in row]),
        lines=[a|(b<<16) for a,b in poly['lines']],refs=[a|(b<<16) for a,b in poly['indices']],
        polygons=[word for face in poly['polygons'] for word in [face['first']|(face['count']<<16),*old.bits(face['normal'])]])
    rows=[header]
    for side in range(2):
        rows.append(dict(type='input',side=side,pieces=[copy.deepcopy(mesh)]))
        for d in (1,2):
            tr=old.trace(.5);tr[6]=old.bits([1])[0];tr[12]=1;tr[15]=123;tr[16]=456;tr[19]=42
            rows.append(dict(type='back',side=side,domain=d,valid=True,nameValid=True,queryOk=True,brush=1,name='test_surface',
                ray=[0]*20,trace=tr,sources=dict(overflow=False,candidates=[[0,0]])))
    for i in range(5):rows.append(dict(type='model',group=i,sourceSide=1 if i==4 else 0,empty=False,origin=[0]*3,angles=[0]*3,pieces=[copy.deepcopy(mesh)]))
    real=[]
    for e in previous[2:-1]:
        r={k:e[k] for k in ('seq','cmd','tick','domain','site','kind','callerRva','mask','thread','ray','original')}
        raw=e['original'];candidate=raw.copy();candidate[12]=1;candidate[15]=123;candidate[16]=456;candidate[19]=42
        r.update(type='query',synthetic=False,diagnostic=0,ok=True,originalUnchanged=True,elapsed=12,world=raw,coverageGaps=0,spatialCoverage='bounded',
            groups=[dict(group=i,trace=raw.copy(),sources=dict(overflow=False,candidates=[])) for i in range(5)],
            selected=0,inHole=False,metadataAvailable=True,candidate=candidate)
        real.append(r)
    for d in (1,2):
        for i in range(11):
            e=copy.deepcopy(real[d-1]);e.update(synthetic=True,seq=0,cmd=0,tick=0,kind=0,site=0,callerRva=0,diagnostic=i,original=None,originalUnchanged=None);rows.append(e)
    rows+=real
    rows.append(dict(complete=True,records=24,created=5,destroyed=5,errors=0,restartRequired=False,wrongThread=0,contention=0,sites=previous[-1]['sites']))
    return rows,movement

class GroupProbeTests(unittest.TestCase):
    def test_pair_change_keeps_paired_evidence_and_partial_termination(self):
        rows,m=fixture()
        rows[0]['reason']=m[0]['reason']='portal-pair-changed'
        result=p.analyze(rows,m)
        self.assertEqual(result['quality'],'partial')
        self.assertIn('paired-movement-partial',result['issues'])
        self.assertEqual(result['realSamples'],{'1':1,'2':1})

    def test_valid_capture_is_observation_only(self):
        rows,m=fixture();r=p.analyze(rows,m);self.assertEqual(r['quality'],'complete');self.assertFalse(r['replacementApproved']);self.assertEqual(r['realSamples'],{'1':1,'2':1});self.assertEqual(r['diagnosticSamples'],22)
    def test_unsafe_or_incomplete_records_rejected(self):
        mutations=[lambda r:r[-1].update(destroyed=4),lambda r:r[-1].update(records=23),lambda r:r[-2].update(originalUnchanged=False),
            lambda r:r[-2]['candidate'].__setitem__(16,999),lambda r:r[2]['sources'].update(candidates=[[999,0]]),
            lambda r:r[-2].update(mask=456),lambda r:r[-2].update(callerRva=0),lambda r:r[-2]['groups'][0]['sources'].update(candidates=[[0,99]])]
        for change in mutations:
            rows,m=fixture();change(rows)
            with self.assertRaises(ValueError):p.analyze(rows,m)
    def test_missing_movement_or_diagnostics_not_passed(self):
        rows,m=fixture();self.assertEqual(p.analyze(rows,None)['quality'],'partial')
        rows.pop(12);rows[-1]['records']-=1
        with self.assertRaises(ValueError):p.analyze(rows,m)
    def test_runtime_fault_is_partial(self):
        rows,m=fixture();rows[-1]['errors']=1;self.assertEqual(p.analyze(rows,m)['quality'],'partial')
    def test_rotated_spatial_gap_cannot_report_complete(self):
        rows,m=fixture();rows[0]['collisionFrames'][0]=dict(center=[0,0,0],angles=[0,45,0])
        q=next(r for r in rows if r.get('type')=='query');q['ray']=[0]*20;q['ray'][0:3]=old.bits([-90,90,0]);q['ray'][4]=old.bits([20])[0];q['ray'][17]=257
        q.update(coverageGaps=1,spatialCoverage='unproven')
        r=p.analyze(rows,m);self.assertEqual(r['quality'],'partial');self.assertGreater(r['spatiallyUnproven'],0)
        q.update(coverageGaps=0,spatialCoverage='bounded')
        with self.assertRaisesRegex(ValueError,'spatial'):p.analyze(rows,m)
    def test_synthetic_never_counts_as_real(self):
        rows,m=fixture();rows=[r for r in rows if r.get('type')!='query' or r['synthetic']];rows[-1]['records']=22
        for c in rows[-1]['sites']:
            for k in ('seen','inside','sampled','outside','unsupported','invalid','stride','limit'):c[k]=0
        r=p.analyze(rows,None);self.assertEqual(r['realSamples'],{'1':0,'2':0});self.assertIn('real-movement-domain-1',r['issues'])
if __name__=='__main__':unittest.main()
