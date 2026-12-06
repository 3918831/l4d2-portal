"""Executable examples of the local Portal source's selection/field contract."""
import importlib.util
import pathlib
import unittest
from dataclasses import replace

SPEC = importlib.util.spec_from_file_location('contract', pathlib.Path(__file__).resolve().parents[1] / 'tools/portal_trace_contract.py')
contract = importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(contract)
T, M, C = contract.Trace, contract.Metadata, contract.Candidate
BACK = M(contents=7, surface=('back', 12, 34), entity='back-wall')


class ContractTests(unittest.TestCase):
    def test_brush_order_strict_ties_and_tube_overlap_exclusion(self):
        world = T(fraction=.5, normal=(0, 0, 1), distance=5, allsolid=True)
        result = contract.environment(local_world=world, tube=T(fraction=.1, startsolid=True),
            local_wall=T(fraction=.5, normal=(1, 0, 0)), remote_world=T(fraction=.5, normal=(0, 1, 0)), metadata=BACK)
        self.assertEqual(result, replace(world, **BACK.fields()))
        self.assertTrue(result.allsolid)  # never sanitize raw native flags
        for keyword in ('tube', 'local_wall', 'remote_world'):
            with self.subTest(candidate=keyword):
                winning = T(fraction=.25, normal=(1, 0, 0))
                self.assertEqual(contract.environment(local_world=world, metadata=BACK, **{keyword: winning}),
                                 replace(winning, **BACK.fields()))

    def test_world_and_hole_gates(self):
        local, remote = T(fraction=.6), T(fraction=.2)
        for gate in ('holy_wall', 'linked_ready', 'in_hole'):
            with self.subTest(gate=gate):
                self.assertEqual(contract.environment(local_world=local, remote_world=remote, metadata=BACK,
                                 **{gate: False}).fraction, .6)
        result = contract.environment(local_world=local, entities=(C(T(fraction=.1, entity='npc')),),
                                      trace_type='world-only', metadata=BACK)
        self.assertEqual(result.entity, 'back-wall')
        result = contract.environment(local_world=local, trace_type='entities-only', metadata=BACK,
                                      entities=(C(T(fraction=.3, entity='npc')),))
        self.assertEqual(result.entity, 'npc')

    def test_entity_prop_order_and_individual_metadata(self):
        prop = M(9, ('prop', 4, 5), 'static')
        entity = T(fraction=.3, entity='npc', contents=99)
        result = contract.environment(local_world=T(fraction=.6), metadata=BACK,
            entities=(C(entity, accepted=False), C(entity)), local_props=(C(T(fraction=.3), metadata=prop),))
        self.assertEqual(result, entity)  # prop equal fraction loses
        result = contract.environment(local_world=T(fraction=.6), metadata=BACK,
            local_props=(C(T(fraction=.2), accepted=False, metadata=prop),))
        self.assertEqual(result, replace(T(fraction=.2), **prop.fields()))  # ordinary type doesn't filter props
        result = contract.environment(local_world=T(fraction=.6), metadata=BACK, trace_type='everything-filter-props',
            local_props=(C(T(fraction=.2), accepted=False, metadata=prop),))
        self.assertEqual(result.fraction, .6)
        self.assertEqual(contract.environment(metadata=BACK, local_prop_collision_exists=False,
            local_props=(C(T(fraction=.2), metadata=prop),), remote_props=(C(T(fraction=.1), metadata=prop),)).fraction, .1)

    def test_empty_fallback_preserves_source_offset_sign_and_negative_metadata(self):
        result = contract.environment(metadata=BACK, ray_start=(1, 2, 3), ray_offset=(0, 0, -4), ray_delta=(2, 0, -1))
        self.assertEqual((result.start, result.end, result.fraction, result.startsolid), ((1, 2, 7), (3, 2, 6), 1, False))
        result = contract.environment(metadata=BACK, entities=(C(T(fraction=-.1, entity='npc')),))
        self.assertEqual(result.entity, 'back-wall')

    def test_outer_realtrace_gate_force_and_metadata(self):
        real = T(fraction=.5, contents=3, surface=('real', 2, 8), entity='world')
        portal = T(fraction=.25, entity='remote', normal=(1, 0, 0), distance=8, allsolid=True)
        self.assertEqual(contract.with_environment(real, portal), (real, False))
        self.assertEqual(contract.with_environment(real, replace(portal, fraction=.5)), (real, False))
        result, force = contract.with_environment(real, portal, force=True)
        self.assertTrue(force)
        self.assertEqual(result, replace(portal, contents=real.contents, surface=real.surface))
        self.assertTrue(result.allsolid)
        result, force = contract.with_environment(replace(real, startsolid=True), portal, allow_force=False)
        self.assertFalse(force); self.assertEqual(result.entity, 'remote')
        self.assertEqual(contract.with_environment(real, portal, ready=False), (real, False))

    def test_outer_linked_point_gates_and_no_metadata_copy_on_miss(self):
        real, portal, linked = T(fraction=.1, contents=3), T(fraction=1, entity='portal'), T(fraction=.2, entity='linked')
        result, force = contract.with_environment(real, portal)
        self.assertTrue(force); self.assertEqual(result, portal)
        args = dict(is_ray=True, direction_dot=-.5, linked=linked, touched_portal=True)
        self.assertEqual(contract.with_environment(real, portal, **args)[0].entity, 'linked')
        for change in (dict(is_ray=False), dict(direction_dot=0), dict(touched_portal=False)):
            self.assertEqual(contract.with_environment(real, portal, **(args | change))[0], portal)

    def test_ground_each_quadrant_success_preserves_full_fraction_and_end(self):
        full = T(fraction=.8, end=(1, 2, 3), entity='full', normal=(1, 0, 0))
        success = T(fraction=.1, end=(4, 5, 6), normal=(0, 0, .7), entity='support', surface=('floor', 7, 8))
        for i in range(4):
            quadrants = [T(normal=(0, 0, 1)), T(normal=(0, 0, .69), entity='steep'), T(), T()]
            quadrants[i] = success
            result, accepted, index = contract.ground(full, quadrants)
            self.assertTrue(accepted); self.assertEqual(index, i)
            self.assertEqual(result, replace(success, fraction=full.fraction, end=full.end))

    def test_ground_all_miss_and_steep_retains_last_fields(self):
        full = T(fraction=.9, end=(1, 2, 3))
        last = T(fraction=.2, normal=(1, 0, .69), entity='steep', startsolid=True, allsolid=True)
        result, accepted, index = contract.ground(full, [T(), T(), T(), last])
        self.assertFalse(accepted); self.assertEqual(index, 3)
        self.assertEqual(result, replace(last, fraction=full.fraction, end=full.end))
        result, accepted, _ = contract.ground(full, [T()] * 4)
        self.assertFalse(accepted); self.assertIsNone(result.entity)

    def test_unknown_trace_type_and_partial_quadrants_refused(self):
        with self.assertRaises(ValueError): contract.environment(metadata=BACK, trace_type='unknown')
        with self.assertRaises(ValueError): contract.ground(T(), [T()])


if __name__ == '__main__': unittest.main()
