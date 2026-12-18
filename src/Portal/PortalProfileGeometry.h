#pragma once
#include "PortalApertureQuery.h"
namespace PortalProfileGeometry
{
    namespace G=PortalGroupGeometry;
    struct Settings
    {
        // Explicit Source-style separation/depth parameters, NOT dimensions.
        // The supplied outline is never rescaled to the legacy rectangle.
        double front=0,back=0,holeNear=0,holeDepth=0,tubeNear=0,tubeDepth=0,tubeWidth=0;
    };
    struct Fragment { G::Group group=G::World; G::Piece piece; };
    // Local standing-hull probe only. The observed outline remains immutable.
    inline constexpr double kStandingClearance=.1;
    PortalApertureQuery::Aperture StandingProbeOpening(const G::Frame&,
        const PortalApertureQuery::Aperture& measured);
    struct Result
    {
        bool ready=false;
        const char* reason="unavailable";
        std::vector<Fragment> brushes;
        std::vector<G::Piece> tube;
        G::Piece hole;
        G::Plane worldFront; // same source-space half-space for brushes and props
    };
    // Complete supplied brush inventory only. Does not select/collect props,
    // extrude displacement triangles, infer metadata or certify calibration.
    Result Build(const std::vector<G::Piece>&,const G::Frame&,
        const PortalApertureQuery::Aperture&,const Settings&);
}
