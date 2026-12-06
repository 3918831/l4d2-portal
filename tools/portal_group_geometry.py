"""Bounded halfspace fixture kernel and PortalSimulation's official group rules.

Planes point outward: n.dot(point) <= dist. This double-precision vertex kernel
is NOT a port of Valve CPolyhedron's float clipping/epsilon topology algorithm.
It generates explicit bounded research inputs for the verified native API.
Frame coordinates are Source forward/LEFT/up; Source's right vector is -left.
"""
import itertools
import math
import struct
from dataclasses import dataclass, field

EPS = 1e-7  # fixture feasibility/duplicate threshold, not an engine trace tolerance
W, H = 32.1, 54.1
SOLID_BRUSH_MASK = 0x400b
WORLD_MASK = SOLID_BRUSH_MASK | 0x10000 | 0x20000


class UnavailableGeometry(ValueError): pass


def f32(v): return struct.unpack('<f', struct.pack('<f', v))[0]
def add(a, b): return tuple(x+y for x, y in zip(a, b))
def scale(a, s): return tuple(x*s for x in a)
def dot(a, b): return sum(x*y for x, y in zip(a, b))
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def mv(m, v): return tuple(dot(row, v) for row in m)
def transpose(m): return tuple(zip(*m))
def mm(a, b): return tuple(tuple(dot(row, col) for col in transpose(b)) for row in a)


def finite3(v):
    if len(v) != 3 or not all(isinstance(x, (int, float)) and math.isfinite(x) and abs(x) < 1e6 for x in v):
        raise UnavailableGeometry('finite bounded three-vector required')
    return tuple(v)


def rotation(angles):
    p, y, r = map(math.radians, finite3(angles))
    sp, cp, sy, cy, sr, cr = math.sin(p), math.cos(p), math.sin(y), math.cos(y), math.sin(r), math.cos(r)
    return ((cp*cy, sr*sp*cy-cr*sy, cr*sp*cy+sr*sy),
            (cp*sy, sr*sp*sy+cr*cy, cr*sp*sy-sr*cy), (-sp, sr*cp, cr*cp))


def matrix_angles(m):
    xy = math.hypot(m[0][0], m[1][0])
    pitch = math.atan2(-m[2][0], xy)
    yaw = math.atan2(m[1][0], m[0][0]) if xy > 1e-6 else math.atan2(-m[0][1], m[1][1])
    roll = math.atan2(m[2][1], m[2][2]) if xy > 1e-6 else 0
    return tuple(math.degrees(x) for x in (pitch, yaw, roll))


@dataclass(frozen=True)
class Frame:
    center: tuple
    angles: tuple

    def __post_init__(self):
        object.__setattr__(self, 'center', finite3(self.center))
        object.__setattr__(self, 'angles', finite3(self.angles))

    @property
    def matrix(self): return rotation(self.angles)
    def point(self, v): return add(mv(self.matrix, finite3(v)), self.center)


@dataclass(frozen=True)
class Plane:
    normal: tuple
    dist: float
    source: str

    def __post_init__(self):
        n = finite3(self.normal)
        if abs(dot(n, n)-1) > 1e-4 or not math.isfinite(self.dist) or abs(self.dist) >= 1e6 or not self.source:
            raise UnavailableGeometry('unit plane with provenance required')
        object.__setattr__(self, 'normal', tuple(f32(x) for x in n))
        object.__setattr__(self, 'dist', f32(self.dist))


def _bounded(planes):
    normals = [p.normal for p in planes]
    axes = [(1, 0, 0), (0, 1, 0), (0, 0, 1)]
    directions = axes + normals + [cross(a, b) for a, b in itertools.combinations(normals + axes, 2)]
    for d in directions:
        length = math.sqrt(dot(d, d))
        if length < 1e-10: continue
        for sign in (-1, 1):
            unit = scale(d, sign/length)
            if all(dot(n, unit) <= 1e-10 for n in normals):
                return False
    return True


def _vertices(planes):
    if len(planes) < 4 or len(planes) > 64 or not _bounded(planes):
        raise UnavailableGeometry('unbounded or unsupported plane set')
    vertices = []
    for a, b, c in itertools.combinations(planes, 3):
        bc = cross(b.normal, c.normal); det = dot(a.normal, bc)
        if abs(det) < 1e-12: continue
        x = scale(add(add(scale(bc, a.dist), scale(cross(c.normal, a.normal), b.dist)),
                      scale(cross(a.normal, b.normal), c.dist)), 1/det)
        if all(dot(p.normal, x) - p.dist <= EPS for p in planes) and not any(max(abs(i-j) for i,j in zip(x,v)) <= EPS for v in vertices):
            vertices.append(x)
    if len(vertices) < 4: return ()
    deltas = [add(v, scale(vertices[0], -1)) for v in vertices[1:]]
    determinant = max(abs(dot(a, cross(b, c))) for a,b,c in itertools.combinations(deltas, 3))
    if determinant <= 1e-18: return ()
    if determinant < 1e-8: raise UnavailableGeometry('numerically degenerate research convex')
    return tuple(vertices)


@dataclass(frozen=True)
class Convex:
    planes: tuple
    brush: str
    contents: int = 1
    vertices: tuple = field(init=False, repr=False)

    def __post_init__(self):
        if not self.brush or type(self.contents) is not int or not 0 < self.contents <= 0xffffffff:
            raise UnavailableGeometry('source identity/contents required')
        object.__setattr__(self, 'planes', tuple(self.planes))
        vertices = _vertices(self.planes)
        if not vertices: raise UnavailableGeometry('empty source convex')
        object.__setattr__(self, 'vertices', vertices)


def contains(convex, point): return all(dot(p.normal, point) <= p.dist + EPS for p in convex.planes)
def bounds(convex): return tuple(tuple(fn(v[i] for v in convex.vertices) for i in range(3)) for fn in (min, max))


def polyhedron(convex):
    """Build explicit clockwise polygon topology for CPolyhedron's value layout."""
    points = convex.vertices
    result = dict(vertices=[tuple(map(f32,v)) for v in points], lines=[], indices=[], polygons=[])
    edges, usage = {}, {}
    for plane in convex.planes:
        face = [i for i,v in enumerate(points) if abs(dot(plane.normal,v)-plane.dist) <= EPS]
        if len(face) < 3: continue  # redundant halfspace
        center = scale(tuple(sum(points[i][j] for i in face) for j in range(3)),1/len(face))
        u = add(points[face[0]],scale(center,-1)); u = scale(u,1/math.sqrt(dot(u,u)))
        v = cross(plane.normal,u)
        # Source stores clockwise faces viewed from outside. A reference names
        # the END of an edge; the next edge starts there (polyhedron.cpp:223).
        face.sort(key=lambda i: math.atan2(dot(add(points[i],scale(center,-1)),v),dot(add(points[i],scale(center,-1)),u)), reverse=True)
        first = len(result['indices'])
        for a,b in zip(face,face[1:]+face[:1]):
            key = tuple(sorted((a,b)))
            if key not in edges:
                edges[key] = len(result['lines']); result['lines'].append(key); usage[key] = []
            end = key.index(b); usage[key].append(end)
            result['indices'].append((edges[key],end))
        result['polygons'].append(dict(first=first,count=len(face),normal=plane.normal))
    if (any(sorted(x)!=[0,1] for x in usage.values()) or
        len(points)-len(edges)+len(result['polygons']) != 2 or
        any(not 0 < len(result[k]) < 65536 for k in result)):
        raise UnavailableGeometry('polyhedron must be a closed consistently wound manifold')
    return result


def clip(convex, planes):
    all_planes = convex.planes + tuple(planes)
    vertices = _vertices(all_planes)
    if not vertices: return None
    # Only remove constraints that do not contribute a polygon; keep the first
    # of duplicate supporting planes, preserving source face provenance.
    active = []
    for p in all_planes:
        face = [v for v in vertices if abs(dot(p.normal, v)-p.dist) <= EPS]
        if len(face) < 3: continue
        if any(max(abs(x-y) for x,y in zip(p.normal, old.normal)) < 1e-8 and abs(p.dist-old.dist) < EPS for old in active): continue
        active.append(p)
    return Convex(tuple(active), convex.brush, convex.contents)


def box(lo, hi, brush, contents=1):
    lo, hi = finite3(lo), finite3(hi)
    if any(a >= b for a,b in zip(lo, hi)): raise UnavailableGeometry('positive box dimensions required')
    planes = []
    for axis in range(3):
        n = tuple(int(i == axis) for i in range(3))
        planes += [Plane(n, hi[axis], f'{brush}:face{axis}+'), Plane(scale(n, -1), -lo[axis], f'{brush}:face{axis}-')]
    return Convex(tuple(planes), brush, contents)


def transform(convex, matrix, translation):
    finite3(translation)
    if len(matrix) != 3: raise UnavailableGeometry('rigid matrix required')
    rows = tuple(finite3(r) for r in matrix)
    if max(abs(dot(a,b)-int(i==j)) for i,a in enumerate(rows) for j,b in enumerate(rows)) > 1e-5 or dot(rows[0], cross(rows[1],rows[2])) < .99999:
        raise UnavailableGeometry('proper rigid rotation required')
    return Convex(tuple(Plane(mv(rows, p.normal), p.dist + dot(mv(rows, p.normal), translation), p.source)
                        for p in convex.planes), convex.brush, convex.contents)


def link_transform(entry, exit_frame):
    """Map EXIT world geometry to ENTRY world; matches matLinkedToThis."""
    flip = ((-1, 0, 0), (0, -1, 0), (0, 0, 1))
    matrix = mm(mm(entry.matrix, flip), transpose(exit_frame.matrix))
    translation = add(entry.center, scale(mv(matrix, exit_frame.center), -1))
    return matrix, translation, matrix_angles(matrix)


def _planes(frame, lo, hi, label):
    return transform(box(lo, hi, 'cut:' + label), frame.matrix, frame.center).planes


def _candidate(convex, frame, lo, hi):
    points = [frame.point(p) for p in itertools.product(*zip(lo, hi))]
    low = tuple(min(p[i] for p in points) for i in range(3))
    high = tuple(max(p[i] for p in points) for i in range(3))
    a, b = bounds(convex)
    return all(a[i] <= high[i] + EPS and b[i] >= low[i] - EPS for i in range(3))


def build_groups(brushes, frame, simulate_wall=True):
    if brushes is None: raise UnavailableGeometry('missing world candidate inventory')
    brushes = tuple(brushes)
    if any(not isinstance(b, Convex) for b in brushes): raise UnavailableGeometry('invalid brush inventory')
    f = tuple(row[0] for row in frame.matrix); d = dot(f, frame.center)
    world_cut = (Plane(scale(f, -1), -d-.1, 'cut:world-front'),)
    wall_cut = (Plane(f, d-.01, 'cut:wall-back'),)
    world, wall, to_cut = [], [], []
    for b in brushes:
        if b.contents & WORLD_MASK and _candidate(b, frame, (0, -100, -126), (200, 100, 126)):
            part = clip(b, world_cut)
            if part: world.append(part)
        if simulate_wall and b.contents & SOLID_BRUSH_MASK and _candidate(b, frame, (-100, -200, -200), (0, 200, 200)):
            part = clip(b, wall_cut)
            if part: to_cut.append(part)
    # Hole tests use only side planes. The artificial +/-2000 forward planes
    # from _planes are omitted, so the original wall depth is retained.
    sides = _planes(frame, (-2000, -W, -H), (2000, W, H), 'hole-sides')[2:]
    for i in range(len(to_cut)-1, -1, -1):
        if clip(to_cut[i], sides) is None:
            wall.append(to_cut[i]); to_cut[i] = to_cut[-1]; to_cut.pop()
    regions = [((-2000, -2000, H+.1), (2000, 2000, 2000)),
               ((-2000, -2000, -2000), (2000, 2000, -H-.1)),
               ((-2000, W+.1, -H-.1), (2000, 2000, H+.1)),
               ((-2000, -2000, -H-.1), (2000, -W-.1, H+.1))]
    for label, (lo, hi) in zip(('upper', 'lower', 'left', 'right'), regions):
        cuts = _planes(frame, lo, hi, label)[2:]
        for b in to_cut:
            part = clip(b, cuts)
            if part: wall.append(part)
    tube_regions = [((-1.01, -W-.1, H), (-.01, W+.1, H+.1)),
                    ((-1.01, -W-.1, -H-.1), (-.01, W+.1, -H)),
                    ((-1.01, W, -H), (-.01, W+.1, H)),
                    ((-1.01, -W-.1, -H), (-.01, -W, H))]
    tube = tuple(transform(box(lo, hi, 'tube:' + label), frame.matrix, frame.center)
                 for label, (lo, hi) in zip(('upper', 'lower', 'left', 'right'), tube_regions))
    hole = transform(box((-500, -32*.98, -54*.98), (-.5, 32*.98, 54*.98), 'hole-detector'), frame.matrix, frame.center)
    return dict(world=tuple(world), wall=tuple(wall), tube=tube, hole=(hole,))
