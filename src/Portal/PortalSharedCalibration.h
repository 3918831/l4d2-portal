#pragma once
#include "PortalModelAperture.h"
#include "PortalStaticQuery.h"
#include <memory>
namespace PortalSharedCalibration
{
    struct Input
    {
        PortalStaticQuery::Version version;
        std::string mapName;
        std::array<PortalModelAperture::Measurement,2> measured;
        std::array<PortalModelAperture::Sample,2> observed;
        std::array<bool,2> mountedIdentity{};
        std::array<PortalGeometryCalibration::Floor,2> floors;
        double renderNormalOffset=.5;
    };
    struct Pair
    {
        PortalStaticQuery::Version version;
        std::string mapName;
        std::array<PortalGeometryCalibration::Result,2> sides;
    };
    // Producer for renderer, placement and collision; publishing this immutable
    // value does not move a player, entity, or native physics proxy.
    std::shared_ptr<const Pair> Build(const Input&);
    // Reuse the certified local outline for a NEW placement frame; never flatten
    // pitch/roll or use render-proxy bounds as the floor support outline.
    PortalGeometryCalibration::Result Place(const PortalGeometryCalibration::Observation&,
        PortalGroupGeometry::Frame surface,const PortalGeometryCalibration::Floor&,double renderNormalOffset);
}
