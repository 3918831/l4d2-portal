#pragma once
#include "PortalApertureQuery.h"
#include <string>

namespace PortalGeometryCalibration
{
    namespace G = PortalGroupGeometry;
    namespace A = PortalApertureQuery;
    enum class Evidence { Unknown, ModelBounds, ExpandedRenderProxy, ApertureOutline };
    struct Observation
    {
        Evidence evidence = Evidence::Unknown;
        std::string identity;
        std::uint64_t revision = 0;
        A::Aperture outline;
    };
    struct Floor
    {
        bool hit = false;
        G::V point{}, normal{};
        double maximumDistance = 0;
    };
    struct Input
    {
        Observation observation;
        G::Frame surface;
        double renderNormalOffset = 0;
        Floor floor;
    };
    enum class Status { Unmeasured, Invalid, Ready };
    struct Result
    {
        Status status = Status::Unmeasured;
        Observation observation;
        G::Frame collision{}, render{};
        bool floorEligible = false, snapped = false;
        G::V translation{};
        double gapBefore = 0, gapAfter = 0;
    };
    // A validated outline is producer evidence. Model bounds or a deliberately
    // expanded visual proxy never certify the traversable aperture.
    // The floor point defines its plane; it need not lie on the portal plane.
    Result Resolve(const Input&);
}
