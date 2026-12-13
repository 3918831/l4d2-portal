#pragma once
#include "../../src/Portal/PortalApertureQuery.h"

// Measured from Crowbar 0.68's text export of the user-supplied portal.mdl:
// the 24-edge filled face at SMD y=0, in SMD x/z coordinates, ordered CCW.
// This fixture tests arbitrary measured contours. It does not certify the
// mounted model's runtime frame, material, animation, or traversable aperture.
// Provenance: docs/research/portal-official-rebuild/task4-model-assets.zh-CN.md.
inline PortalApertureQuery::Aperture PortalModelOutlineFixture()
{
    constexpr PortalApertureQuery::Point points[] = {
        {-31.661100, 0.000000}, {-30.582300, -13.962900},
        {-27.419399, -26.974199}, {-22.388000, -38.147301},
        {-15.830900, -46.720600}, {-8.195000, -52.110100},
        {-0.000700, -53.948399}, {8.193500, -52.110100},
        {15.829400, -46.720699}, {22.386499, -38.147301},
        {27.417900, -26.974199}, {30.580799, -13.962900},
        {31.659599, 0.000000}, {30.580799, 13.962900},
        {27.417900, 26.974199}, {22.386499, 38.147301},
        {15.829400, 46.720699}, {8.193500, 52.110100},
        {-0.000700, 53.948399}, {-8.195000, 52.110100},
        {-15.830900, 46.720699}, {-22.388000, 38.147301},
        {-27.419399, 26.974199}, {-30.582300, 13.962900},
    };
    PortalApertureQuery::Aperture aperture;
    aperture.count = sizeof(points) / sizeof(points[0]);
    for (unsigned i = 0; i < aperture.count && i < aperture.vertices.size(); ++i)
        aperture.vertices[i] = points[i];
    return aperture;
}
