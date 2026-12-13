#include "PortalProfileGeometry.h"
#include "PortalStaticGeometry.h"
#include <cmath>
namespace PortalProfileGeometry
{
    namespace
    {
        using Planes=std::vector<G::Plane>;
        bool Finite(double v){return std::isfinite(v)&&std::fabs(v)<1e6;}
        Planes Sides(const PortalApertureQuery::Aperture& aperture,G::Cut cut)
        {
            Planes planes;
            for(unsigned i=0;i<aperture.count;++i)
            {
                const auto a=aperture.vertices[i],b=aperture.vertices[(i+1)%aperture.count];
                const double dy=b.left-a.left,dz=b.up-a.up,length=std::hypot(dy,dz);
                const G::V normal{0,dz/length,-dy/length};
                planes.push_back({normal,normal.y*a.left+normal.z*a.up,{-1,-1,int(i),-1,cut}});
            }
            return planes;
        }
        G::Plane World(G::Plane plane,const G::Frame& frame)
        {plane.normal=G::Apply(G::Rotation(frame.angles),plane.normal);plane.distance+=G::Dot(plane.normal,frame.center);return plane;}
        G::Result Prism(const Planes& sides,double near,double depth,double expand,G::Cut cut,G::Piece& out)
        {
            out={};out.planes=sides;
            for(auto& plane:out.planes){plane.distance+=expand;plane.source.cut=cut;}
            out.planes.push_back({{1,0,0},near,{-1,-1,-1,-1,cut}});
            out.planes.push_back({{-1,0,0},depth,{-1,-1,-1,-1,cut}});
            return G::Make(out);
        }
        // Disjoint convex partition of P \ aperture prism. Clip the remainder
        // after each edge, preserving every original and generated face tag.
        bool Outside(G::Piece remaining,const Planes& sides,std::vector<G::Piece>& output)
        {
            for(const auto& edge:sides)
            {
                auto outside=edge;outside.normal=G::Scale(edge.normal,-1);outside.distance=-edge.distance;
                G::Piece part;auto status=G::Clip(remaining,{outside},part);
                if(status==G::Result::Unavailable)return false;
                if(status==G::Result::Ok){output.push_back(std::move(part));if(output.size()>2048)return false;}
                status=G::Clip(remaining,{edge},part);
                if(status==G::Result::Unavailable)return false;
                if(status==G::Result::Empty)return true;
                remaining=std::move(part);
            }
            return true;
        }
    }
    PortalApertureQuery::Aperture StandingProbeOpening(const G::Frame& frame,
        const PortalApertureQuery::Aperture& measured)
    {
        namespace A=PortalApertureQuery;
        if(std::fabs(frame.angles.x)>.001||std::fabs(frame.angles.z)>.001
            ||std::fabs(std::remainder(frame.angles.y,90.))>.001
            ||A::Evaluate(frame,measured,{frame.center,frame.center,{},{}}).state!=A::State::Fits)
            return {};
        // A floor-level box caught the lower edges of both Tube and Wall on
        // c2m1_highway. Test the four cut planes with independent half extents
        // and the 0.1 unit wall clearance used in both reference simulators.
        double w=0,h=0;
        for(unsigned i=0;i<measured.count;++i)
        {
            w=std::fmax(w,std::fabs(measured.vertices[i].left));
            h=std::fmax(h,std::fabs(measured.vertices[i].up));
        }
        constexpr double clearance=.1;
        return A::Rectangle(w+clearance,h+clearance);
    }
    Result Build(const std::vector<G::Piece>& input,const G::Frame& frame,
        const PortalApertureQuery::Aperture& aperture,const Settings& settings)
    {
        Result result;
        auto fail=[&](const char* reason){result.reason=reason;return result;};
        if(input.size()>2048||PortalApertureQuery::Evaluate(frame,aperture,{frame.center,frame.center,{},{}}).state
            ==PortalApertureQuery::State::Unavailable)return fail("invalid-outline-or-frame");
        for(double value:{settings.front,settings.back,settings.holeNear,settings.holeDepth,
            settings.tubeNear,settings.tubeDepth,settings.tubeWidth})if(!Finite(value))return fail("invalid-settings");
        if(settings.front<0||settings.back>0||settings.holeNear>=0||settings.holeDepth<=-settings.holeNear
            ||settings.tubeNear>0||settings.tubeDepth<=-settings.tubeNear||settings.tubeWidth<=0)
            return fail("invalid-settings");
        try
        {
            auto sides=Sides(aperture,G::Cut::HoleSides);
            G::Piece hole;
            if(Prism(sides,settings.holeNear,settings.holeDepth,0,G::Cut::Hole,hole)!=G::Result::Ok)
                return fail("hole-planes-to-topology");
            if(!PortalStaticGeometry::TransformConvex(hole,G::Rotation(frame.angles),frame.center,result.hole))
                return fail("hole-rigid-transform");
            auto tubeSides=Sides(aperture,G::Cut::Tube);G::Piece outer;
            if(Prism(tubeSides,settings.tubeNear,settings.tubeDepth,settings.tubeWidth,G::Cut::Tube,outer)!=G::Result::Ok
                ||!Outside(outer,tubeSides,result.tube))return fail("tube-topology");
            for(auto& piece:result.tube)
                if(!PortalStaticGeometry::TransformConvex(piece,G::Rotation(frame.angles),frame.center,piece))return fail("tube-transform");
            for(auto& plane:sides)plane=World(plane,frame);
            const auto front=World({{-1,0,0},-settings.front,{-1,-1,-1,-1,G::Cut::WorldFront}},frame);
            result.worldFront=front;
            const auto back=World({{1,0,0},settings.back,{-1,-1,-1,-1,G::Cut::WallBack}},frame);
            for(const auto& source:input)
            {
                if(source.points.empty()||source.vertices.empty()||!source.contents)return fail("invalid-brush");
                G::Piece clipped;auto status=G::Clip(source,{front},clipped);
                if(status==G::Result::Unavailable)return fail("front-clip");
                if(status==G::Result::Ok)result.brushes.push_back({G::World,std::move(clipped)});
                status=G::Clip(source,{back},clipped);
                if(status==G::Result::Unavailable)return fail("wall-clip");
                if(status==G::Result::Ok)
                {
                    std::vector<G::Piece> parts;
                    if(!Outside(clipped,sides,parts))return fail("outline-wall-clip");
                    for(auto& part:parts)result.brushes.push_back({G::Wall,std::move(part)});
                }
                if(result.brushes.size()+result.tube.size()+1>2048)return fail("piece-budget");
            }
            result.ready=true;result.reason="ready";return result;
        }
        catch(...){return fail("allocation-failed");}
    }
}
