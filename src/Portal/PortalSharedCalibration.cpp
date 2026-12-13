#include "PortalSharedCalibration.h"
namespace PortalSharedCalibration
{
    PortalGeometryCalibration::Result Place(const PortalGeometryCalibration::Observation& observation,
        PortalGroupGeometry::Frame surface,const PortalGeometryCalibration::Floor& floor,double renderNormalOffset)
    {return PortalGeometryCalibration::Resolve({observation,surface,renderNormalOffset,floor});}
    std::shared_ptr<const Pair> Build(const Input& input)
    {
        if(!input.version.map||!input.version.pair||input.mapName.empty())return {};
        Pair pair;pair.version=input.version;pair.mapName=input.mapName;
        for(unsigned side=0;side<2;++side)
        {
            const auto& sample=input.observed[side];
            if(!input.mountedIdentity[side]||sample.context.side!=side||sample.context.map!=input.version.map
                ||sample.context.pair!=input.version.pair)return {};
            const auto mapped=PortalModelAperture::Map(input.measured[side],sample,sample.context);
            if(mapped.status!=PortalModelAperture::Status::Mapped)return {};
            auto surface=sample.context.renderFrame;
            surface.center=PortalGroupGeometry::Add(surface.center,PortalGroupGeometry::Scale(
                PortalGroupGeometry::Apply(PortalGroupGeometry::Rotation(surface.angles),{1,0,0}),-input.renderNormalOffset));
            pair.sides[side]=Place(mapped.observation,surface,input.floors[side],input.renderNormalOffset);
            if(pair.sides[side].status!=PortalGeometryCalibration::Status::Ready)return {};
        }
        return std::make_shared<const Pair>(std::move(pair));
    }
}
