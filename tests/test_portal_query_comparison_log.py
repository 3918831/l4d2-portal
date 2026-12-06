import copy, importlib.util, pathlib, struct, unittest, subprocess, tempfile, json
import test_portal_movement_probe_log as movement_tests
spec=importlib.util.spec_from_file_location('query_compare',pathlib.Path(__file__).resolve().parents[1]/'tools/analyze_portal_query_comparison.py')
probe=importlib.util.module_from_spec(spec); spec.loader.exec_module(probe)
def trace(fraction=1,solid=False):
    data=[0]*21; data[11]=struct.unpack('<I',struct.pack('<f',fraction))[0]
    data[13]=(0x01010000 if solid else 0)
    return data
def fixture():
    h=dict(schema='c02-live-query-1',build='test',epoch=1,models=1,movementFile='movement.jsonl',generation=7,reason='console',readonly=True)
    events=[]
    for domain in (1,2):
        for role in (0,1,2,3):
            events.append(dict(type='query',seq=len(events)+1,cmd=44,tick=50,domain=domain,role=role,kind=13,
                status='ok',original=trace(.5),world=trace(.5),nearest=trace(.5),selected=1,
                anyStart=False,anyAll=False,ray=[0]*20,guards=True,rayUnchanged=True,originalUnchanged=True,
                models=[dict(brush=1,trace=trace(.5))],elapsed=12))
    return [h,*events,dict(complete=True,records=len(events),created=1,destroyed=1,errors=0)]
def paired_fixture():
    movement=movement_tests.list_fixture()
    h=copy.deepcopy(fixture()[0]); h['build']=movement[0]['build']
    h['moduleSha']=movement[0]['moduleSha']+['fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf']
    events=[]
    for src in movement[1:-1]:
        if src['kind']!=13: continue
        e=copy.deepcopy(fixture()[1])
        for key in ('seq','cmd','tick','domain','kind','thread'): e[key]=src[key]
        e['ray']=src['d'][:20]; e['original']=src['d'][29:50]
        e['world']=e['nearest']=e['original']; e['models'][0]['trace']=e['original']
        events.append(e)
    footer=copy.deepcopy(fixture()[-1]); footer['records']=len(events)
    return [h,*events,footer],movement

def bits(values): return list(struct.unpack('<'+'I'*len(values),struct.pack('<'+'f'*len(values),*values)))
def fixture_v2():
    h=fixture()[0]; h.update(schema='c02-live-query-2',frequency=10000000,thread=1,map='maps/test.bsp',
        center=[0,0,0],half=[192]*3,collectionHalf=[200]*3,compileMerge=.01,modelAngles=[0]*3,
        geometryCount=1,faceMetadata='unavailable',scope='world-brush-only')
    planes=bits([1,0,0,20,-1,0,0,20,0,1,0,20,0,-1,0,20,0,0,1,20,0,0,-1,20])
    g=dict(type='geometry',order=0,brush=1,contents=1,source='boxbrush',firstSide=0,
        planes=planes,nativePlanes=planes.copy(),planeIndices=[-1]*6,sideIndices=[-1]*6,faceMetadata='unavailable')
    caller=((0xf56c4,0xf56e3,0xf5777,0xf579e,0xf5191,0xf5268,0xf533a,0xf540f,0xf5835,0x3d3f1,0x2a7cf9),
            (0xff454,0xff473,0xff507,0xff52e,0x101011,0x1010e8,0x1011ba,0x10128f,0xff655,0x64e61))
    rows=[]; counters=[]; seen=[0]*10
    for d in (1,2):
        for site in range(12):
            active=site<len(caller[d-1]); role=0 if site<2 else 1 if site<4 else 2 if site<8 else 3 if site==8 else 4
            counters.append(dict(domain=d,site=site,seen=int(active),inside=int(active),sampled=int(active),outside=0,unsupported=0,invalid=0,stride=0,limit=0))
            if not active: continue
            e=copy.deepcopy(fixture()[1]); e.update(seq=len(rows)+1,domain=d,role=role,site=site,thread=1,
                callerRva=caller[d-1][site],caller=0x10000000+caller[d-1][site],mask=1,
                kind=13 if site in (0,2,4,5,6,7) else 9)
            rows.append(e); seen[(d-1)*5+role]+=1
    footer=fixture()[-1]; footer.update(records=len(rows),sites=counters,eligibleByRole=seen,selectedByRole=seen.copy(),
        outsideOrUnsupported=0,stride=0,limit=0)
    return [h,g,*rows,footer]

def paired_v2():
    movement=movement_tests.list_fixture(); rows=fixture_v2(); h,g=rows[:2]
    h.update(build=movement[0]['build'],moduleSha=movement[0]['moduleSha']+['fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'])
    output=[]
    for src in movement[1:-1]:
        if src['kind']!=13: continue
        rva=0xf56c4 if src['domain']==1 else 0xff454
        src['caller']=movement[0]['server' if src['domain']==1 else 'client']+rva; src['d'][20]=1
        if src['seq']==17: continue # second client query is stride-excluded
        e=copy.deepcopy(rows[2]); e.update(caller=src['caller'],callerRva=rva,selected=-1)
        for key in ('seq','cmd','tick','domain','kind','thread'): e[key]=src[key]
        e['ray']=src['d'][:20]; e['original']=src['d'][29:50]
        e['world']=e['nearest']=e['original']; e['models'][0]['trace']=e['original']; output.append(e)
    footer=rows[-1]; footer['records']=2
    for c in footer['sites']:
        for key in ('seen','inside','sampled','outside','unsupported','invalid','stride','limit'): c[key]=0
        if c['site']==0:
            c.update(seen=c['domain'],inside=c['domain'],sampled=1,stride=c['domain']-1)
    footer['eligibleByRole']=[1,0,0,0,0,2,0,0,0,0]
    footer['selectedByRole']=[1,0,0,0,0,1,0,0,0,0]; footer['stride']=1
    return [h,g,*output,footer],movement
class QueryComparisonTests(unittest.TestCase):
    def test_v2_corrupt_no_hit_reduction_is_rejected(self):
        for field,value in ((11,bits([.5])[0]),(0,bits([1.0])[0]),(19,123)):
            rows,movement=paired_v2()
            rows[2]['nearest']=rows[2]['nearest'].copy(); rows[2]['nearest'][field]=value
            with self.assertRaisesRegex(ValueError,'no-hit'): probe.analyze(rows,movement)
    def test_v2_direct_and_loop_paths_are_mandatory_coverage(self):
        rows=fixture_v2(); omitted=(1,3,9,10)
        rows=[e for e in rows if e.get('type')!='query' or e['site'] not in omitted]
        rows[-1]['records']=14
        for c in rows[-1]['sites']:
            if c['site'] in omitted: c['seen']=c['inside']=c['sampled']=0
        rows[-1]['eligibleByRole']=[1,1,4,1,0]*2; rows[-1]['selectedByRole']=[1,1,4,1,0]*2
        result=probe.analyze(rows)
        self.assertEqual(result['coverage'],'incomplete')
        for key in ('1:bbox-direct','2:hull-direct','1:server-loop'):
            self.assertIn(key,result['missingCoverage'])
    def test_v2_miss_only_path_coverage_is_not_positive_semantic_evidence(self):
        rows=fixture_v2()
        for e in rows[2:-1]:
            e['original']=trace(); e['world']=trace(); e['nearest']=trace(); e['models'][0]['trace']=trace(); e['selected']=-1
        result=probe.analyze(rows)
        self.assertEqual(result['coverage'],'observed') # inputs covered, not physics acceptance
        self.assertIn('server:ground-support-unobserved',result['semanticGaps'])
        self.assertIn('client:position-overlap-unobserved',result['semanticGaps'])
        self.assertEqual(result['semanticCoverage']['server']['positionWorldOverlap'],0)
        self.assertFalse(result['replacementApproved'])
    def test_v2_paired_sampler_replays_unsampled_queries_too(self):
        rows,movement=paired_v2()
        self.assertEqual(probe.analyze(rows,movement)['quality'],'complete')
        # Change only an unsampled input: matching sampled bytes cannot hide bad counters.
        movement[17]['d'][0]=bits([500.0])[0]
        with self.assertRaisesRegex(ValueError,'paired sampler counter'): probe.analyze(rows,movement)
    def test_v2_paired_caller_and_mask_are_bound_to_source(self):
        for key in ('caller','mask'):
            rows,movement=paired_v2(); rows[2][key]+=1
            with self.assertRaises(ValueError,msg=key): probe.analyze(rows,movement)
    def test_v2_all_sites_and_geometry_validate(self):
        r=probe.analyze(fixture_v2()); self.assertEqual(r['quality'],'complete'); self.assertEqual(r['coverage'],'observed')
        self.assertEqual(r['geometryModels'],1)
    def test_v2_only_first_ground_quadrant_is_not_coverage(self):
        rows=fixture_v2()
        # A real partial capture, with its counters consistently describing missing calls.
        rows=[e for e in rows if e.get('type')!='query' or e['site'] not in (5,6,7)]
        rows[-1]['records']=len(rows)-3
        for c in rows[-1]['sites']:
            if c['site'] in (5,6,7): c['seen']=c['inside']=c['sampled']=0
        rows[-1]['eligibleByRole'][2]=rows[-1]['selectedByRole'][2]=1
        rows[-1]['eligibleByRole'][7]=rows[-1]['selectedByRole'][7]=1
        r=probe.analyze(rows); self.assertEqual(r['coverage'],'incomplete')
        self.assertIn('1:ground-3',r['missingCoverage'])
    def test_v2_bad_geometry_caller_and_counters_are_rejected(self):
        for fault in ('missing','duplicate','native','nan','reference','caller','count','selected','mask'):
            rows=fixture_v2()
            if fault=='missing': rows.pop(1)
            if fault=='duplicate': rows.insert(2,copy.deepcopy(rows[1])); rows[0]['geometryCount']=rows[0]['models']=2
            if fault=='native': rows[1]['nativePlanes'][3]=bits([19.0])[0]
            if fault=='nan': rows[1]['planes'][0]=bits([float('nan')])[0]
            if fault=='reference': rows[2]['models'][0]['brush']=99
            if fault=='caller': rows[2]['callerRva']=0xf5191
            if fault=='count': rows[-1]['sites'][0]['inside']=9
            if fault=='selected': rows[2]['selected']=99
            if fault=='mask': rows[2]['mask']=0
            with self.assertRaises(ValueError,msg=fault): probe.analyze(rows)
    def test_metadata_differences_do_not_disappear_in_geometric_tolerances(self):
        rows=fixture(); rows[1]['nearest'][9]=bits([16.03125])[0]
        rows[1]['world'][16]=0x08000023; rows[1]['world'][19]=123
        result=probe.analyze(rows)
        self.assertEqual(result['worldLocalDifferences'],0)
        self.assertEqual(result['metadataDifferences']['planeDistance'],1)
        self.assertEqual(result['metadataDifferences']['surfaceProps'],1)
        self.assertEqual(result['metadataDifferences']['surfaceFlags'],1)
        self.assertEqual(result['metadataDifferences']['entity'],1)
    def test_cpp_capture_writer_preserves_geometry_and_counters(self):
        executable=pathlib.Path(__file__).resolve().parent/'PortalQueryComparisonTests.exe'
        if not executable.exists(): self.skipTest('run C++ query comparison runner first')
        with tempfile.TemporaryDirectory(dir=executable.parent/'obj') as directory:
            path=pathlib.Path(directory)/'capture.jsonl'
            subprocess.run([str(executable),str(path)],check=True,capture_output=True)
            self.assertTrue(path.exists(),'C++ writer did not emit the capture')
            rows=probe.read(path)
            self.assertEqual(rows[0]['map'],'maps/test"map.bsp')
            geometry=rows[1]
            self.assertEqual(geometry['planeIndices'],[-1]*6)
            self.assertEqual(probe.decode_plane_words(geometry['nativePlanes'])[0],[1.0,0.0,0.0,10.0])
            result=probe.analyze(rows)
            self.assertEqual(result['quality'],'complete')
            self.assertEqual(result['coverage'],'incomplete')
    def test_complete_capture_has_coverage_but_not_official_mechanism_approval(self):
        result=probe.analyze(fixture())
        self.assertEqual(result['quality'],'complete')
        self.assertEqual(result['coverage'],'observed')
        self.assertFalse(result['replacementApproved'])
    def test_native_allsolid_difference_is_retained_not_counted_as_capture_failure(self):
        rows=fixture(); rows[1]['nearest']=trace(0,True); rows[1]['models'][0]['trace']=trace(0,True)
        rows[1]['anyStart']=rows[1]['anyAll']=True
        r=probe.analyze(rows)
        self.assertEqual(r['quality'],'complete'); self.assertEqual(r['worldLocalDifferences'],1)
        self.assertIn('allsolid',r['differences'][0]['fields'])
    def test_missing_auxiliary_and_empty_capture_are_not_coverage(self):
        rows=fixture(); rows=[rows[0],rows[1],rows[-1]]; rows[-1]['records']=1
        r=probe.analyze(rows); self.assertEqual(r['coverage'],'incomplete')
        rows=[rows[0],rows[-1]]; rows[-1]['records']=0
        self.assertEqual(probe.analyze(rows)['coverage'],'incomplete')
    def test_missing_result_is_not_a_miss(self):
        rows=fixture(); rows[1]['world']=None
        self.assertEqual(probe.analyze(rows)['quality'],'partial')
    def test_readonly_violation_and_resource_imbalance_are_errors(self):
        for key in ('guards','rayUnchanged','originalUnchanged'):
            rows=fixture(); rows[1][key]=False
            self.assertEqual(probe.analyze(rows)['quality'],'partial')
        rows=fixture(); rows[-1]['destroyed']=0
        self.assertEqual(probe.analyze(rows)['quality'],'partial')
    def test_missing_footer_rejected(self):
        with self.assertRaises(ValueError): probe.analyze(fixture()[:-1])
    def test_missing_native_models_and_excluded_threads_are_partial(self):
        rows=fixture(); rows[1]['models']=[]
        self.assertEqual(probe.analyze(rows)['quality'],'partial')
        for key in ('contention','wrongThread'):
            rows=fixture(); rows[-1][key]=1
            self.assertEqual(probe.analyze(rows)['quality'],'partial')
    def test_movement_cross_link_rejects_different_build(self):
        with self.assertRaises(ValueError): probe.analyze(fixture(),[dict(build='wrong',epoch=1)])
    def test_paired_protocol_is_validated_not_just_selected_words(self):
        rows,movement=paired_fixture()
        self.assertEqual(probe.analyze(rows,movement)['quality'],'complete')
        with self.assertRaises(ValueError): probe.analyze(rows,movement[:-1])
        missing_schema=copy.deepcopy(movement); missing_schema[0].pop('schema')
        with self.assertRaises(ValueError): probe.analyze(rows,missing_schema)
        for mode in ('valid','incomplete','loss','ancestry'):
            m=copy.deepcopy(movement); source=next(e for e in m[1:-1] if e['kind']==13)
            if mode=='valid': source['valid']=0
            if mode=='incomplete': source['complete']=False; source['end']=0; m[-1]['incomplete']=1
            if mode=='loss': m[-1]['dropped']=1
            if mode=='ancestry': source['player']=999
            try: result=probe.analyze(rows,m)
            except ValueError: continue
            self.assertEqual(result['quality'],'partial',mode)
    def test_zero_length_is_ray_geometry_not_caller_role(self):
        rows=fixture(); rows[1]['role']=1
        self.assertEqual(probe.analyze(rows)['zeroLengthSamples'],8)
if __name__=='__main__': unittest.main()
