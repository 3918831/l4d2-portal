#pragma once
#include "PortalGroupGeometry.h"
#include "PortalQueryComparisonPolicy.h"

// Read-only, same-room comparison for a standing survivor at two upright walls.
// The exit lane is a diagnostic question, never a replacement movement trace.
namespace PortalExitProbe
{
    namespace G=PortalGroupGeometry;
    namespace Q=PortalQueryComparisonPolicy;
    using Word=Q::Word;
    constexpr float kReach=64.f;
    enum class Site { Other, Control, Entrance };
    struct Sample
    {
        Q::Ray exitStep;     // exact transformed current displacement
        Q::Ray localLane;    // repeatable, gate-centred independent sweep
        Q::Ray exitLane;
    };
    bool Supported(const G::Frame& entry,const G::Frame& exit);
    // The read-only control stays level. Live approaches may include the
    // feet-anchored crouch hull or an airborne player sweep.
    Site Select(const G::Frame& entry,const G::Frame& exit,const Q::Ray&,Sample&,
        bool allowCrouch=false,double sideLimit=12.,bool airborne=false,double maxDepth=32.);
    struct Control
    {
        Word handle=UINT32_MAX,mask=0;
        float halfHeight=0;
        bool Matches(Word id,Word bits,const Q::Ray& ray)const
        {
            return handle!=UINT32_MAX&&handle==id&&mask==bits&&halfHeight==ray.extents[2];
        }
    };
    // A normal encounter provides a reference only, never filter permission
    // for this query or evidence of what the other domain received.
    enum class Observation { Unavailable, Overlap, StaticFirst, NoHit, Unmatched, Matched };
    Observation Compare(bool ready,const Q::Trace& geometry,const Q::Trace& entities,bool sameControl);
    const char* Name(Observation);
}
