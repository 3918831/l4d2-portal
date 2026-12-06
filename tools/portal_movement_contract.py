"""Offline Portal consumer contracts. No hooks, ownership inference or native calls.

Source: local portal_gamemovement.cpp:141-152, 397-488, 682-745.
TraceEntity is a distinct query contract; callers must supply its actual result.
The context manager's exception cleanup protects this Python harness only;
the supplied C++ source has ordinary terminal writes, not exception-safe RAII.
"""
from dataclasses import dataclass
import portal_trace_contract as c


class MovementScope:
    """Explicit movement-entry ownership snapshot plus per-query current readiness.

    This represents supplied state, never reconstructs an observed command from
    sparse samples. Portal source seeds globals once and does not recompute them
    when a handle changes during the movement call. CheckStuck does not write them.
    """
    def __init__(self, handle_present):
        if type(handle_present) is not bool:
            raise ValueError('authoritative or explicitly hypothetical handle state required')
        self.handle_present=handle_present
        self.active=self.force=self.allow_force=False

    def __enter__(self):
        if self.active: raise RuntimeError('nested use of one movement scope')
        self.active=True
        self.force=self.allow_force=self.handle_present
        return self

    def __exit__(self,*unused):
        self.active=self.force=self.allow_force=False

    def trace(self,real,portal,*,ready,**ray):
        if not self.active: raise RuntimeError('trace outside movement scope')
        if type(ready) is not bool: raise ValueError('current portal readiness required')
        trace,self.force=c.with_environment(real,portal,ready=ready,force=self.force,
                                           allow_force=self.allow_force,**ray)
        return trace


def ground_route(handle_present,ready,*,server):
    if any(type(v) is not bool for v in (handle_present,ready,server)):
        raise ValueError('explicit ground domain/handle/readiness required')
    if not handle_present or (server and not ready): return 'original'
    # Client source has no readiness fallback. Inner trace asserts readiness.
    return 'inner' if ready else 'unready-precondition'


@dataclass(frozen=True)
class BBoxResult:
    trace: c.Trace
    complete: bool
    reason: str


def bbox_followup(trace,followup,*,touched,enabled):
    """Apply the post-_With TraceEntity check without substituting five-group data."""
    if any(v is not None and type(v) is not bool for v in (touched,enabled)):
        raise ValueError('invalid touch/cvar evidence')
    if trace.fraction!=1 or touched is False or enabled is False:
        return BBoxResult(trace,True,'followup-not-required')
    if touched is None or enabled is None:
        return BBoxResult(trace,False,'touch-or-cvar-unobserved')
    if followup is None:
        return BBoxResult(trace,False,'trace-entity-unobserved')
    if followup.fraction<trace.fraction and not followup.startsolid and not followup.allsolid:
        return BBoxResult(followup,True,'trace-entity-selected')
    return BBoxResult(trace,True,'trace-entity-rejected')


@dataclass(frozen=True)
class PositionResult:
    blocked_entity: object = None  # Symbolic identity, not a reconstructed CBaseHandle.
    mark_portal_stuck: bool = False


def position(trace,mask,*,server,simulator_entity=False):
    """Official Portal predicate and server-side special proxy effect, in order."""
    if trace.startsolid and trace.entity and trace.contents & mask:
        return PositionResult(trace.entity)
    if server and trace.startsolid and trace.entity and simulator_entity:
        return PositionResult(mark_portal_stuck=True)
    return PositionResult()


def position_l4d2(trace,mask):
    """Frozen L4D2 post-query contents/entity predicate, NOT Portal's predicate.

    Server RVA f587f/f5884 tested through both return paths with REA. The mask
    is an explicit input; this does not execute its virtual provider, resolve
    the entity handle, or emulate debug drawing and other surrounding calls.
    """
    return PositionResult(trace.entity) if trace.contents & mask and trace.entity else PositionResult()
