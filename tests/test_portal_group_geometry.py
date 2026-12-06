import importlib.util
import math
import pathlib
import unittest

SPEC = importlib.util.spec_from_file_location('geometry', pathlib.Path(__file__).resolve().parents[1] / 'tools/portal_group_geometry.py')
g = importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(g)


class GeometryTests(unittest.TestCase):
    def setUp(self):
        self.frame = g.Frame((0, 0, 0), (0, 0, 0))

    def test_wall_cut_keeps_four_regions_and_center_empty_without_mutation(self):
        wall = g.box((-16, -100, -100), (0, 100, 100), 'wall')
        original = tuple(wall.planes)
        groups = g.build_groups((wall,), self.frame)
        self.assertEqual(set(groups), {'world', 'wall', 'tube', 'hole'})
        self.assertEqual(len(groups['world']), 0)
        self.assertEqual(len(groups['wall']), 4)
        self.assertEqual(len(groups['tube']), 4)
        self.assertEqual(wall.planes, original)
        self.assertFalse(any(g.contains(p, (-8, 0, 0)) for p in groups['wall'] + groups['tube']))
        for point in ((-8, 40, 0), (-8, -40, 0), (-8, 0, 60), (-8, 0, -60)):
            self.assertTrue(any(g.contains(p, point) for p in groups['wall']))
        self.assertTrue(all(p.brush == 'wall' for p in groups['wall']))
        self.assertTrue(any(plane.source.startswith('cut:') for p in groups['wall'] for plane in p.planes))

    def test_world_front_offset_masks_and_candidate_box(self):
        across = g.box((-2, -2, -2), (2, 2, 2), 'across', contents=0x10000)
        far = g.box((300, -1, -1), (310, 1, 1), 'far')
        groups = g.build_groups((across, far), self.frame)
        self.assertEqual(len(groups['world']), 1)
        self.assertAlmostEqual(min(p[0] for p in groups['world'][0].vertices), .1, places=6)
        self.assertEqual(groups['wall'], ())  # PLAYERCLIP included only in world collection
        self.assertTrue(g.contains(across, (-1, 0, 0)))

    def test_tube_and_hole_have_distinct_dimensions(self):
        groups = g.build_groups((), self.frame)
        top = groups['tube'][0]
        bounds = g.bounds(top)
        for actual, expected in zip(bounds[0] + bounds[1], (-1.01, -32.2, 54.1, -.01, 32.2, 54.2)):
            self.assertAlmostEqual(actual, expected, places=4)
        lo, hi = g.bounds(groups['hole'][0])
        self.assertEqual((lo[0], hi[0]), (-500, -.5))
        self.assertAlmostEqual(hi[1], 31.36, places=4)
        self.assertAlmostEqual(hi[2], 52.92, places=4)

    def test_nonintersecting_wall_fastremove_order_and_no_full_wall_mode(self):
        a = g.box((-8, 70, -5), (-1, 80, 5), 'a')
        b = g.box((-8, -80, -5), (-1, -70, 5), 'b')
        self.assertEqual([p.brush for p in g.build_groups((a, b), self.frame)['wall']], ['b', 'a'])
        groups = g.build_groups((a, b), self.frame, simulate_wall=False)
        self.assertEqual(groups['wall'], ()); self.assertEqual(len(groups['tube']), 4)

    def test_empty_clip_is_distinct_from_missing_or_unbounded_source(self):
        solid = g.box((-1, -1, -1), (1, 1, 1), 'cube')
        self.assertIsNone(g.clip(solid, (g.Plane((1, 0, 0), -2, 'cut:empty'),)))
        self.assertIsNone(g.clip(solid, (g.Plane((1, 0, 0), -1, 'cut:touch'),)))
        with self.assertRaises(g.UnavailableGeometry): g.build_groups(None, self.frame)
        with self.assertRaises(g.UnavailableGeometry): g.Convex(solid.planes[1:], 'open')
        with self.assertRaises(g.UnavailableGeometry): g.Plane((0, 0, 0), 0, 'bad')
        with self.assertRaises(g.UnavailableGeometry): g.Frame((math.nan, 0, 0), (0, 0, 0))

    def test_arbitrary_frames_and_link_use_forward_left_up_and_half_turn(self):
        entry = g.Frame((128, -64, 20), (23, 37, 11))
        for angles in ((0, 180, 0), (-90, 0, 0), (90, 0, 0), (-31, 121, 17)):
            exit_frame = g.Frame((-80, 200, 35), angles)
            rotation, translation, qangles = g.link_transform(entry, exit_frame)
            for local in ((0, 0, 0), (40, 9, 13), (-8, -12, -7)):
                actual = g.add(g.mv(rotation, exit_frame.point(local)), translation)
                expected = entry.point((-local[0], -local[1], local[2]))
                self.assertLess(max(abs(a-b) for a,b in zip(actual, expected)), 1e-5)
            reconstructed = g.rotation(qangles)
            self.assertLess(max(abs(rotation[i][j] - reconstructed[i][j]) for i in range(3) for j in range(3)), 1e-6)

    def test_clipping_rotated_source_preserves_local_opening(self):
        for angles in ((0, 45, 0), (-90, 0, 0), (90, 0, 0), (23, 37, 11)):
            f = g.Frame((80, -40, 16), angles)
            wall = g.transform(g.box((-16, -100, -100), (0, 100, 100), 'rotated'), f.matrix, f.center)
            groups = g.build_groups((wall,), f)
            self.assertEqual(len(groups['wall']), 4)
            self.assertFalse(any(g.contains(p, f.point((-8, 0, 0))) for p in groups['wall']))
            self.assertTrue(any(g.contains(p, f.point((-8, 40, 0))) for p in groups['wall']))


if __name__ == '__main__': unittest.main()
