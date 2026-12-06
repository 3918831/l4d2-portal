import copy
import pathlib
import sys
import unittest

sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
import analyze_portal_group_consumers as a
import test_portal_group_probe_log as fixture_source
import test_portal_query_comparison_log as old


def record(site=0):
    real=old.trace(.2);candidate=old.trace(1)
    real[12]=2;real[15]=11;real[16]=7;real[19]=22
    candidate[12]=1;candidate[15]=33;candidate[16]=8;candidate[19]=22
    return dict(seq=1,cmd=7,tick=8,domain=1,site=site,mask=1,ray=[0]*20,
                original=real,candidate=candidate,synthetic=False,diagnostic=0)


class GroupConsumerTests(unittest.TestCase):
    def test_capture_requires_valid_pair_and_never_approves_replacement(self):
        rows,movement=fixture_source.fixture()
        report=a.analyze(rows,movement)
        self.assertEqual(len(report['records']),2)
        self.assertEqual(len(report['diagnostics']),22)
        self.assertFalse(report['replacementApproved'])
        self.assertFalse(report['ownershipObserved'])
        bad=copy.deepcopy(rows);bad[-2]['originalUnchanged']=False
        with self.assertRaises(ValueError):a.analyze(bad,movement)

    def test_missing_movement_and_pair_invalidation_remain_partial(self):
        rows,movement=fixture_source.fixture()
        self.assertEqual(a.analyze(rows,None)['quality'],'partial')
        rows[0]['reason']=movement[0]['reason']='portal-pair-changed'
        self.assertEqual(a.analyze(rows,movement)['quality'],'partial')

    def test_force_scenarios_are_independent_not_inferred_from_previous_sample(self):
        e=record();a.consume_query(e)
        e['original']=old.trace(1);e['candidate']=old.trace(.2)
        result=a.consume_query(e)
        self.assertEqual(result['scenarios']['bound-unforced']['trace']['fraction'],1)
        self.assertAlmostEqual(result['scenarios']['bound-forced']['trace']['fraction'],.2)
        self.assertFalse(result['scenarios']['bound-unforced']['forceAfter'])

    def test_ground_uses_inner_material_even_when_outer_would_copy_original(self):
        e=record(site=4);e['candidate'][11]=old.bits([.4])[0]
        result=a.consume_query(e)
        self.assertEqual(result['consumer'],'ground-inner')
        self.assertEqual(result['scenarios']['bound-forced']['trace']['contents'],1)
        self.assertIn('full-hull-result-unobserved',result['unresolved'])

    def test_bbox_clear_never_claims_complete_final_consumer_without_followup(self):
        result=a.consume_query(record())
        self.assertFalse(result['scenarios']['bound-forced']['complete'])
        self.assertEqual(result['scenarios']['bound-forced']['reason'],'touch-or-cvar-unobserved')

    def test_other_sites_are_not_silently_promoted_to_bbox(self):
        for site in (2,3,9,10,11):
            result=a.consume_query(record(site))
            self.assertEqual(result['consumer'],'unmapped-auxiliary')
            self.assertIn('consumer-route-unmapped',result['unresolved'])

    def test_point_linked_query_is_explicitly_missing(self):
        e=record();e['ray'][17]=1
        result=a.consume_query(e)
        self.assertIn('linked-point-query-unobserved',result['unresolved'])
        self.assertFalse(result['scenarios']['bound-forced']['complete'])

    def test_position_clear_metadata_is_a_l4d2_consumer_hazard(self):
        result=a.consume_query(record(site=8))
        self.assertTrue(result['positionPredicateMismatch'])
        branch=result['scenarios']['bound-forced']
        self.assertTrue(branch['l4d2BlockedBeforeFollowup'])
        self.assertFalse(branch['portalBlockedBeforeFollowup'])
        self.assertFalse(branch['complete'])

if __name__=='__main__':unittest.main()
