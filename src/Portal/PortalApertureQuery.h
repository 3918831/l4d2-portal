#pragma once

#include "PortalGroupGeometry.h"
#include <array>

namespace PortalApertureQuery
{
    // Includes the measured model's 24-edge face without resampling it.
    constexpr unsigned kMaxApertureVertices = 32;
    struct Point { double left = 0, up = 0; };
    struct Aperture
    {
        // Strictly convex, counterclockwise in portal-local left/up coordinates.
        // Supplied by the calibrated geometry owner; no implicit model dimensions.
        std::array<Point, kMaxApertureVertices> vertices{};
        unsigned count = 0;
    };
    struct Sweep
    {
        PortalGroupGeometry::V start, end;
        // World-axis hull bounds relative to the entity origin, not its center.
        PortalGroupGeometry::V mins, maxs;
    };
    enum class State { Unavailable, NoIntersection, Fits, Blocked };
    struct Result
    {
        State state = State::Unavailable;
        // Times in [0,1] while the swept hull touches the portal plane.
        // These are not a collision trace fraction or a teleport commit decision.
        double enter = 0, leave = 0;
        // Signed distance outside the most restrictive aperture edge (world units).
        double maxOutside = 0;
    };

    Aperture Rectangle(double halfWidth, double halfHeight);
    // Tests the entire plane section swept by a translating hull, including
    // stationary overlap and tangent contact. Fits is aperture geometry ONLY:
    // static/dynamic obstacles, trace metadata, ownership and commit remain separate.
    Result Evaluate(const PortalGroupGeometry::Frame&, const Aperture&, const Sweep&);
}
