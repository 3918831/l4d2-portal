#pragma once
#include "PortalBrushMetadata.h"
#include "PortalDisplacement.h"
#include "PortalLocalEnvironment.h"
#include "PortalProfileGeometry.h"
#include "PortalGeometryCalibration.h"
namespace PortalProductionSnapshot
{
    namespace G=PortalGroupGeometry;
    namespace S=PortalStaticQuery;
    struct Brush { G::Piece shape;PortalBrushMetadata::Brush metadata; };
    struct Prop { unsigned index=UINT32_MAX;PortalStaticMetadata::Properties metadata;std::vector<G::Piece> world; };
    struct Side
    {
        S::Coverage coverage;
        std::vector<Brush> brushes;
        std::vector<Prop> props;
        std::vector<PortalStaticGeometry::Triangle> triangles;
        PortalGeometryCalibration::Result calibration;
        S::Surface generated; // explicit carrying-face attribution for new cuts
    };
    struct Input
    {
        S::Version version;
        std::string mapName;
        std::array<Side,2> sides;
        PortalProfileGeometry::Settings settings;
    };
    struct Result
    {
        bool ready=false;const char* reason="incomplete-production-input";
        PortalLocalEnvironment::Snapshot models;
        S::Scene scene;
    };
    // Values already copied by current-map readers. Builds one entry direction;
    // preserves all three static kinds and per-face metadata, no native calls.
    enum class Opening { Measured, StandingProbe };
    Result Build(const Input&,unsigned entry,Opening opening=Opening::Measured);
}
