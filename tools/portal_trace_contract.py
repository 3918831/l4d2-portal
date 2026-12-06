"""Research-only value contract transcribed from local Portal SDK source.

portal_util_shared.cpp:606-781 (environment), 356-424 (outer selection),
portal_gamemovement.cpp:396-490 (ground quadrants). No collision execution,
geometry clipping/transform, entity enumeration, force-flag lifetime, or hooks.
Candidates are already traced and transformed into the queried coordinate space.
Entity/surface-name values are symbolic identities, never borrowed game pointers.
"""
from dataclasses import dataclass, replace


@dataclass(frozen=True)
class Trace:
    start: tuple = (0, 0, 0)
    end: tuple = (0, 0, 0)
    normal: tuple = (0, 0, 0)
    distance: float = 0
    plane_meta: int = 0
    fraction: float = 1
    contents: int = 0
    disp_flags: int = 0
    allsolid: bool = False
    startsolid: bool = False
    left: float = 0
    surface: tuple = ('', 0, 0)  # symbolic name, surfaceProps, flags
    hitgroup: int = 0
    physics_bone: int = 0
    world_surface_index: int = 0
    entity: object = None
    hitbox: int = 0


@dataclass(frozen=True)
class Metadata:
    contents: int
    surface: tuple
    entity: object

    def fields(self):
        return dict(contents=self.contents, surface=self.surface, entity=self.entity)


@dataclass(frozen=True)
class Candidate:
    trace: Trace
    accepted: bool = True  # observed ShouldHitEntity decision, not a filter implementation
    metadata: object = None


def environment(*, metadata, local_world=None, tube=None, local_wall=None, remote_world=None,
                entities=(), local_props=(), remote_props=(), trace_type='everything',
                world_enabled=True, holy_wall=True, linked_ready=True, in_hole=True,
                static_props_enabled=True, local_prop_collision_exists=True,
                ray_start=(0, 0, 0), ray_offset=(0, 0, 0), ray_delta=(0, 0, 0)):
    """Model official result selection only; no per-brush diagnostic reduction here."""
    if trace_type not in ('everything', 'world-only', 'entities-only', 'everything-filter-props'):
        raise ValueError('unknown trace type')
    trace = Trace(fraction=2, startsolid=True, allsolid=True)
    transformed = linked_ready and holy_wall and in_hole
    brush_selected = False
    if trace_type != 'entities-only':
        if local_world is not None and world_enabled:
            trace = local_world; brush_selected = True
        if holy_wall:
            if tube is not None and not tube.startsolid and tube.fraction < trace.fraction:
                trace = tube; brush_selected = True
            if local_wall is not None and local_wall.fraction < trace.fraction:
                trace = local_wall; brush_selected = True
            # Official remote world condition does not reuse world_enabled.
            if transformed and remote_world is not None and remote_world.fraction < trace.fraction:
                trace = remote_world; brush_selected = True
        if brush_selected:
            trace = replace(trace, **metadata.fields())
    if trace_type != 'world-only':
        for candidate in entities:
            if candidate.accepted and candidate.trace.fraction < trace.fraction:
                trace = candidate.trace
        if static_props_enabled:
            props = list(local_props) if local_prop_collision_exists else []
            if transformed:
                props += list(remote_props)
            for candidate in props:
                if trace_type == 'everything-filter-props' and not candidate.accepted:
                    continue
                if candidate.trace.fraction < trace.fraction:
                    if not isinstance(candidate.metadata, Metadata):
                        raise ValueError('selected clipped prop requires its own metadata')
                    trace = replace(candidate.trace, **candidate.metadata.fields())
    if trace.fraction > 1:
        # Keep the source's unusual minus sign. This is not Ray_t::Init's usual
        # origin reconstruction, and must not be silently "fixed" by this model.
        start = tuple(a - b for a, b in zip(ray_start, ray_offset))
        trace = Trace(start=start, end=tuple(a + b for a, b in zip(start, ray_delta)))
    elif trace.fraction < 0:
        trace = replace(trace, **metadata.fields())
    return trace


def with_environment(real, portal, *, ready=True, force=False, allow_force=True,
                     is_swept=True, is_ray=False, direction_dot=0,
                     linked=None, touched_portal=False):
    """Return (trace, force flag after call); caller owns the flag's scope/lifetime."""
    if not ready or (not force and not real.startsolid and portal.fraction <= real.fraction):
        return real, force
    if allow_force:
        force = True
    trace = portal
    toward = direction_dot < 0 if is_swept else True
    if toward and is_ray and linked is not None and linked.fraction < trace.fraction and touched_portal:
        trace = linked
    if trace.fraction < 1:
        # Entity/normal/dist/flags remain the winning portal result. Only these
        # two fields are overwritten by the original real trace at this layer.
        trace = replace(trace, contents=real.contents, surface=real.surface)
    return trace, force


def ground(full_hull, quadrants):
    """Input order is --, ++, -+, +-. Return trace, support condition, chosen index.

    This helper's actual predicate is entity && normal.z >= .7; it adds no
    fraction/solid checks. Even all-miss retains last quadrant fields except
    the original full-hull fraction/end, as in the supplied source.
    """
    if len(quadrants) != 4:
        raise ValueError('four quadrant results required')
    for index, trace in enumerate(quadrants):
        accepted = bool(trace.entity and trace.normal[2] >= .7)
        if accepted:
            break
    return replace(trace, fraction=full_hull.fraction, end=full_hull.end), accepted, index
