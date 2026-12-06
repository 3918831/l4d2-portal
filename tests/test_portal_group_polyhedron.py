import importlib.util
import pathlib
import unittest
from collections import defaultdict

SPEC = importlib.util.spec_from_file_location('geometry', pathlib.Path(__file__).resolve().parents[1] / 'tools/portal_group_geometry.py')
g = importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(g)


class PolyhedronTests(unittest.TestCase):
    def test_closed_clockwise_topology_preserves_thin_rotated_faces(self):
        for angles in ((0,0,0), (-90,0,0), (90,0,0), (23,37,11)):
            convex = g.transform(g.box((-1.01,32.1,-54.1),(-.01,32.2,54.1),'tube'),g.rotation(angles),(128,-64,80))
            p = g.polyhedron(convex)
            self.assertEqual((len(p['vertices']),len(p['lines']),len(p['polygons'])),(8,12,6))
            use = defaultdict(list)
            for face in p['polygons']:
                refs = p['indices'][face['first']:face['first']+face['count']]
                self.assertEqual(len(refs),4)
                ends = [p['lines'][line][end] for line,end in refs]
                for j,(line,end) in enumerate(refs):
                    self.assertEqual(p['lines'][line][1-end],ends[j-1])
                    use[line].append(end)
                a,b,c = [p['vertices'][i] for i in ends[:3]]
                self.assertLess(g.dot(g.cross(g.add(b,g.scale(a,-1)),g.add(c,g.scale(b,-1))),face['normal']),0)
            self.assertTrue(all(sorted(v)==[0,1] for v in use.values()))
            self.assertTrue(all(max(abs(a-b) for a,b in zip(x,y)) < 2e-5 for x,y in zip(p['vertices'],convex.vertices)))

    def test_clip_adds_triangle_faces_without_dangling_edges(self):
        p = g.polyhedron(g.clip(g.box((-1,-1,-1),(1,1,1),'cube'),[g.Plane((3**-.5,)*3,1,'cut')]))
        self.assertEqual(len(p['polygons']),7)
        self.assertEqual(len(p['vertices'])-len(p['lines'])+len(p['polygons']),2)
        self.assertEqual(len(p['indices']),2*len(p['lines']))


if __name__ == '__main__': unittest.main()
