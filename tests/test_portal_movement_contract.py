"""Consumer rules, not a replacement implementation or game evidence."""
import pathlib
import sys
import unittest
from dataclasses import replace

sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
import portal_movement_contract as m

T=m.c.Trace

class MovementContractTests(unittest.TestCase):
    def test_scope_seeds_from_handle_not_readiness_and_clears(self):
        scope=m.MovementScope(True)
        real,portal=T(fraction=.2),T(fraction=.8)
        with scope:
            self.assertEqual((scope.force,scope.allow_force),(True,True))
            self.assertEqual(scope.trace(real,portal,ready=False),real)
            self.assertTrue(scope.force)  # lost/unready current handle does not reset movement seed
            self.assertEqual(scope.trace(real,portal,ready=True).fraction,.8)
        self.assertEqual((scope.force,scope.allow_force),(False,False))
        with self.assertRaises(RuntimeError):scope.trace(real,portal,ready=True)

    def test_late_owner_does_not_reseed_or_latch_force(self):
        with m.MovementScope(False) as scope:
            real,portal=T(fraction=.2),T(fraction=.8)
            self.assertEqual(scope.trace(real,portal,ready=True).fraction,.8)
            self.assertFalse(scope.force)
            # A later tighter environment query still takes the real branch.
            self.assertEqual(scope.trace(T(fraction=1),T(fraction=.1),ready=True).fraction,1)
            self.assertFalse(scope.allow_force)

    def test_unknown_owner_and_reentrant_scope_rejected(self):
        with self.assertRaises(ValueError):m.MovementScope(None)
        scope=m.MovementScope(True)
        with scope:
            with self.assertRaises(RuntimeError):scope.__enter__()

    def test_harness_exception_cleanup_is_local_not_cpp_evidence(self):
        scope=m.MovementScope(True)
        with self.assertRaisesRegex(RuntimeError,'harness'):
            with scope:raise RuntimeError('harness')
        self.assertFalse(scope.force)

    def test_ground_routes_inner_and_client_unready_is_not_safe_fallback(self):
        for server in (True,False):
            self.assertEqual(m.ground_route(False,False,server=server),'original')
            self.assertEqual(m.ground_route(True,True,server=server),'inner')
        self.assertEqual(m.ground_route(True,False,server=True),'original')
        self.assertEqual(m.ground_route(True,False,server=False),'unready-precondition')

    def test_bbox_clear_needs_separate_entity_query(self):
        clear=T(contents=1,entity='entry')
        result=m.bbox_followup(clear,None,touched=True,enabled=True)
        self.assertFalse(result.complete)
        self.assertEqual(result.reason,'trace-entity-unobserved')
        hit=T(fraction=.25,entity='exit-npc',surface=('npc',2,3))
        result=m.bbox_followup(clear,hit,touched=True,enabled=True)
        self.assertTrue(result.complete);self.assertEqual(result.trace,hit)

    def test_bbox_no_gate_does_not_require_followup(self):
        initial=T(fraction=.4)
        self.assertEqual(m.bbox_followup(initial,None,touched=None,enabled=None).trace,initial)
        self.assertTrue(m.bbox_followup(initial,None,touched=None,enabled=None).complete)
        self.assertTrue(m.bbox_followup(T(),None,touched=False,enabled=None).complete)
        self.assertTrue(m.bbox_followup(T(),None,touched=None,enabled=False).complete)
        self.assertFalse(m.bbox_followup(T(),None,touched=None,enabled=True).complete)

    def test_bbox_followup_overlap_miss_and_tie_cannot_replace(self):
        clear=T(entity='entry')
        for next_trace in (T(),T(fraction=0,startsolid=True),T(fraction=0,allsolid=True)):
            self.assertEqual(m.bbox_followup(clear,next_trace,touched=True,enabled=True).trace,clear)

    def test_position_portal_needs_all_three_predicates(self):
        hit=T(startsolid=True,contents=1,entity='wall')
        self.assertEqual(m.position(hit,0x200400b,server=False).blocked_entity,'wall')
        for t in (replace(hit,startsolid=False),replace(hit,entity=None),replace(hit,contents=0),
                  T(allsolid=True,contents=1,entity='wall')):
            r=m.position(t,0x200400b,server=False)
            self.assertIsNone(r.blocked_entity);self.assertFalse(r.mark_portal_stuck)

    def test_l4d2_position_does_not_require_startsolid(self):
        clear=T(fraction=1,startsolid=False,contents=1,entity='entry-world')
        self.assertEqual(m.position_l4d2(clear,1).blocked_entity,'entry-world')
        self.assertIsNone(m.position(clear,1,server=True).blocked_entity)
        self.assertIsNone(m.position_l4d2(replace(clear,contents=2),1).blocked_entity)
        self.assertIsNone(m.position_l4d2(replace(clear,entity=None),1).blocked_entity)

    def test_position_normal_branch_precedes_server_proxy_side_effect(self):
        t=T(startsolid=True,entity='simulator',contents=1)
        r=m.position(t,1,server=True,simulator_entity=True)
        self.assertEqual(r.blocked_entity,'simulator');self.assertFalse(r.mark_portal_stuck)
        r=m.position(replace(t,contents=0),1,server=True,simulator_entity=True)
        self.assertIsNone(r.blocked_entity);self.assertTrue(r.mark_portal_stuck)
        self.assertFalse(m.position(replace(t,contents=0),1,server=False,simulator_entity=True).mark_portal_stuck)

    def test_ground_preserves_solid_flags_and_only_full_fraction_end(self):
        full=T(fraction=.8,end=(1,2,3),contents=9)
        support=T(fraction=.1,normal=(0,0,1),entity='floor',contents=2,startsolid=True,allsolid=True)
        result,accepted,index=m.c.ground(full,[T(),support,T(),T()])
        self.assertTrue(accepted);self.assertEqual(index,1)
        self.assertEqual(result,replace(support,fraction=.8,end=(1,2,3)))

if __name__=='__main__':unittest.main()
