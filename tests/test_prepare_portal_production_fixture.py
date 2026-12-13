import copy
import unittest
from prepare_portal_production_fixture import split_snapshots, query_pairs
from test_analyze_portal_production_capture import capture


def fixture():
    rows=capture(True,1)
    for row in rows:
        if row.get('type')=='model-input':
            row.update(group=0,kind=2,source=3,contentsKnown=True,contents=1,querySpace=False,
                origin=[0]*3,angles=[0]*3,pieces=[],triangles=[{'source':3}],faces=[],surfaces=[{'complete':True}])
    for i in range(len(rows)-1,-1,-1):
        if rows[i].get('type')=='snapshot':
            rows[i+1:i+1]=[{'type':'calibration','side':0},{'type':'calibration','side':1}]
    return rows


class ProductionFixtureTests(unittest.TestCase):
    def test_terrain_pairing_preserves_exact_requests_and_rejects_missing_or_duplicate(self):
        q={'type':'terrain-oracle-input','sequence':0,'direction':1,'kind':4,'ray':list(range(20))}
        r={'type':'terrain-oracle-result','sequence':0,'original':list(range(21))}
        self.assertEqual(query_pairs([q,r],'terrain-oracle-'),[(q,r)])
        self.assertEqual(query_pairs([],'terrain-oracle-'),[])
        for rows in ([q],[r],[q,r,r],[q,q,r],[r,q]):
            with self.assertRaises(ValueError):query_pairs(rows,'terrain-oracle-')

    def test_preserves_two_snapshot_boundaries_and_query_pairs(self):
        values=split_snapshots(fixture(),'test')
        self.assertEqual([len(v['shots']) for v in values],[24,24])
        self.assertEqual(values[1]['shots'][0]['input']['sequence'],24)

    def test_incomplete_execution_cannot_feed_native_replay(self):
        rows=fixture();rows[-1]['destroyed']=0
        with self.assertRaises(ValueError):split_snapshots(rows,'test')

    def test_model_index_and_remote_space_must_be_explicit(self):
        for mode in ('index','remote'):
            rows=fixture();model=next(r for r in rows if r.get('type')=='model-input')
            model['model' if mode=='index' else 'group']=4
            with self.assertRaises(ValueError):split_snapshots(rows,'test')

    def test_partial_word_payload_and_face_binding_are_rejected(self):
        for mode in ('words','faces'):
            rows=fixture();model=next(r for r in rows if r.get('type')=='model-input')
            if mode=='words':model['pieces']=[{'vertices':[0],'lines':[0],'refs':[0],'polygons':[0]}]
            else:model['faces']=[[[1,False]]]
            with self.assertRaises(ValueError):split_snapshots(rows,'test')

    def test_calibration_reordering_is_not_silently_reinterpreted(self):
        rows=fixture();next(r for r in rows if r.get('type')=='calibration')['side']=1
        with self.assertRaises(ValueError):split_snapshots(rows,'test')


if __name__=='__main__':unittest.main()
