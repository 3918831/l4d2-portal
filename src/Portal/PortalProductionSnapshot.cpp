#include "PortalProductionSnapshot.h"
#include <algorithm>
#include <set>
namespace PortalProductionSnapshot
{
    Result Build(const Input& input,unsigned entry,Opening opening)
    {
        Result out;auto fail=[&](const char* reason){Result r;r.reason=reason;return r;};
        if(entry>1||!input.version.map||!input.version.pair||input.mapName.empty())return out;
        out.models.models.clear();out.models.version={input.version.map,input.version.pair};out.models.mapName=input.mapName;
        out.scene.version=input.version;
        auto append=[&](S::Item item,std::vector<G::Piece> pieces,std::vector<PortalStaticGeometry::Triangle> triangles={})
        {
            if(out.models.models.size()>=2048||pieces.size()>512)return false;
            item.model=unsigned(out.models.models.size());PortalLocalEnvironment::Model m;m.pieces=std::move(pieces);m.triangles=std::move(triangles);
            out.models.models.push_back(std::move(m));out.scene.items.push_back(std::move(item));return true;
        };
        for(unsigned side=0;side<2;++side)
        {
            const auto& source=input.sides[side^entry];const auto& calibration=source.calibration;
            if(source.coverage.completeKinds!=S::All||calibration.status!=PortalGeometryCalibration::Status::Ready
                ||calibration.observation.evidence!=PortalGeometryCalibration::Evidence::ApertureOutline
                ||!source.generated.complete||source.generated.name.empty())return out;
            out.models.render[side]=calibration.render;out.models.collision[side]=out.scene.collision[side]=calibration.collision;
            const auto& measured=calibration.observation.outline;
            const auto shape=opening==Opening::StandingProbe
                ?PortalProfileGeometry::StandingProbeOpening(calibration.collision,measured):measured;
            if(!shape.count)return fail("invalid-opening");
            out.models.aperture[side]=out.scene.aperture[side]=shape;
            out.models.completeKinds[side]=source.coverage.completeKinds;out.scene.coverage[side]=source.coverage;
            std::vector<G::Piece> brushes;std::set<unsigned> ids;
            for(const auto& brush:source.brushes)
            {
                if(!brush.metadata.complete||brush.metadata.map!=input.version.map||brush.shape.brush<0
                    ||unsigned(brush.shape.brush)!=brush.metadata.index||brush.shape.contents!=brush.metadata.contents
                    ||!ids.insert(brush.metadata.index).second)return fail("brush-identity-or-metadata");
                if(brush.shape.contents)brushes.push_back(brush.shape);
            }
            const auto profile=PortalProfileGeometry::Build(brushes,calibration.collision,shape,input.settings);
            if(!profile.ready)return fail(profile.reason);
            // Remote environment contributes the exit's front-world geometry.
            // Its own wall/tube is not an additional barrier across the opening.
            for(const auto& fragment:profile.brushes)
            {
                if(side&&fragment.group!=G::World)continue;
                const Brush* original=nullptr;for(const auto& b:source.brushes)if(b.shape.brush==fragment.piece.brush){original=&b;break;}
                if(!original)return fail("missing-brush-origin");
                S::Item item;item.group=side?G::Remote:fragment.group;item.kind=S::Kind::Brush;
                const std::vector<G::Piece> pieces{fragment.piece};
                if(!PortalBrushMetadata::Bind(original->metadata,pieces,&source.generated,item)||!append(item,pieces))return fail("brush-binding-or-budget");
            }
            if(!side)
            {
                S::Item guide;guide.kind=S::Kind::Guide;guide.contentsKnown=true;guide.contents=1;guide.surfaces={source.generated};
                guide.group=G::Hole;if(!append(guide,{profile.hole}))return fail("hole-budget");
                guide.group=G::Tube;if(!append(guide,profile.tube))return fail("tube-budget");
            }
            ids.clear();
            for(const auto& prop:source.props)
            {
                if(prop.index>0xfff||!ids.insert(prop.index).second||!prop.metadata.complete||prop.world.empty())return fail("prop-identity-or-metadata");
                if(prop.world.size()>512)return fail("prop-budget");
                S::PropRecord record;record.sourceIndex=prop.index;record.inputPieces=unsigned(prop.world.size());
                record.bounds.mins={1e6,1e6,1e6};record.bounds.maxs={-1e6,-1e6,-1e6};
                std::vector<G::Piece> kept;
                for(const auto& piece:prop.world)
                {
                    G::Piece part;
                    const auto status=PortalStaticGeometry::ClipProp(piece,profile.worldFront,part);
                    if(status==G::Result::Unavailable)return fail("prop-front-clip");
                    if(status==G::Result::Ok)kept.push_back(std::move(part));
                    for(const auto& v:piece.vertices)
                    {
                        const G::V point{v.x,v.y,v.z};
                        for(unsigned i=0;i<3;++i)
                        {
                            record.bounds.mins[i]=std::min(record.bounds.mins[i],point[i]);
                            record.bounds.maxs[i]=std::max(record.bounds.maxs[i],point[i]);
                        }
                    }
                }
                record.outputPieces=unsigned(kept.size());
                if(!kept.empty())record.item=unsigned(out.scene.items.size());
                out.scene.props[side].push_back(record);
                if(kept.empty())continue;
                S::Item item;item.group=side?G::Remote:G::World;item.kind=S::Kind::Prop;item.sourceIndex=prop.index;
                item.contentsKnown=true;item.contents=prop.metadata.contents;item.surfaces={{true,"**studio**",prop.metadata.surfaceProps,0,0}};
                if(!append(item,std::move(kept)))return fail("prop-budget");
            }
            const auto terrain=PortalDisplacement::Build(source.triangles,true,side?G::Remote:G::World);
            if(!terrain.ready)return fail(terrain.reason);
            for(const auto& batch:terrain.batches)if(!append(batch.item,{},batch.triangles))return fail("displacement-budget");
        }
        out.models.calibrated=out.scene.calibrated=true;
        if(!S::ValidScene(out.scene))return fail("invalid-composed-scene");
        out.ready=true;out.reason="complete-production-values";return out;
    }
}
