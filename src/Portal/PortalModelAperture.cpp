#include "PortalModelAperture.h"
#include <cmath>
namespace PortalModelAperture
{
    namespace
    {
        // Unit-space tolerances cover captured float matrices, not an enlarged
        // aperture. Outline points are never padded or resampled to pass a check.
        constexpr double kRigidTolerance=1e-4, kPlaneTolerance=.001, kPositionTolerance=.001;
        bool Finite(double v) { return std::isfinite(v) && std::fabs(v)<1e6; }
        bool Finite(G::V v) { return Finite(v.x)&&Finite(v.y)&&Finite(v.z); }
        bool Valid(const G::Frame& f) { return Finite(f.center)&&Finite(f.angles); }
        bool Digest(const std::string& s)
        {
            if(s.size()!=64)return false;
            for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
            return true;
        }
        bool Valid(const Asset& a) { return !a.modelName.empty()&&Digest(a.mdlSha256)&&Digest(a.vvdSha256)&&a.revision; }
        bool Same(const Asset& a,const Asset& b)
        { return a.modelName==b.modelName&&a.mdlSha256==b.mdlSha256&&a.vvdSha256==b.vvdSha256&&a.revision==b.revision; }
        bool Valid(const Context& c) { return c.map&&c.pair&&c.side<2&&Valid(c.renderFrame); }
        bool Rigid(const Matrix& m)
        {
            for(float x:m)if(!Finite(x))return false;
            const G::V r[3]={{m[0],m[1],m[2]},{m[4],m[5],m[6]},{m[8],m[9],m[10]}};
            for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)
                if(std::fabs(G::Dot(r[i],r[j])-(i==j?1:0))>kRigidTolerance)return false;
            return std::fabs(G::Dot(G::Cross(r[0],r[1]),r[2])-1)<=kRigidTolerance;
        }
        bool SameFrame(const G::Frame& a,const G::Frame& b)
        {
            auto ar=G::Rotation(a.angles),br=G::Rotation(b.angles);
            for(unsigned i=0;i<3;++i){if(std::fabs(a.center[i]-b.center[i])>kPositionTolerance)return false;
                for(unsigned j=0;j<3;++j)if(std::fabs(ar.row[i][j]-br.row[i][j])>1e-5)return false;}
            return true;
        }
        bool Matches(const Matrix& m,const G::Frame& frame)
        {
            auto r=G::Rotation(frame.angles);
            for(unsigned i=0;i<3;++i){if(std::fabs(m[4*i+3]-frame.center[i])>kPositionTolerance)return false;
                for(unsigned j=0;j<3;++j)if(std::fabs(m[4*i+j]-r.row[i][j])>1e-5)return false;}
            return true;
        }
        G::V Point(const Matrix& m,G::V p)
        {
            G::V out;
            for(unsigned i=0;i<3;++i)out[i]=m[4*i]*p.x+m[4*i+1]*p.y+m[4*i+2]*p.z+m[4*i+3];
            return out;
        }
    }
    Result Map(const Measurement& measurement,const Sample& sample,const Context& current)
    {
        Result result;
        if(measurement.format!=Measurement::Format::SingleBonePoseSpace || !Valid(measurement.asset)
            || !Valid(sample.asset) || !sample.pose.complete)return result;
        result.status=Status::Invalid;result.reason="invalid-input";
        if(!Valid(current)||!Valid(sample.context)||sample.pose.boneCount!=1||!Same(measurement.asset,sample.asset)
            ||measurement.count<3||measurement.count>measurement.vertices.size())return result;
        if(current.map!=sample.context.map||current.pair!=sample.context.pair||current.side!=sample.context.side
            ||!SameFrame(current.renderFrame,sample.context.renderFrame))
        {result.status=Status::Stale;result.reason="stale-context";return result;}
        if(!Rigid(sample.pose.modelToWorld)||!Rigid(sample.pose.boneToWorld)||!Rigid(measurement.poseToBone)
            ||!Matches(sample.pose.modelToWorld,current.renderFrame))return result;

        PortalApertureQuery::Aperture outline;outline.count=measurement.count;
        const auto r=G::Rotation(current.renderFrame.angles);
        // Transpose of the rigid frame's rotation is its inverse.
        const G::V axes[3]={{r.row[0].x,r.row[1].x,r.row[2].x},
            {r.row[0].y,r.row[1].y,r.row[2].y},{r.row[0].z,r.row[1].z,r.row[2].z}};
        for(unsigned i=0;i<measurement.count;++i)
        {
            if(!Finite(measurement.vertices[i]))return result;
            const auto bone=Point(measurement.poseToBone,measurement.vertices[i]);
            const auto world=Point(sample.pose.boneToWorld,bone);
            const auto relative=G::Add(world,G::Scale(current.renderFrame.center,-1));
            if(!Finite(bone)||!Finite(world)||!Finite(relative))return result;
            result.maximumPlaneError=std::fmax(result.maximumPlaneError,std::fabs(G::Dot(axes[0],relative)));
            if(result.maximumPlaneError>kPlaneTolerance){result.reason="non-planar-face";return result;}
            outline.vertices[i]={G::Dot(axes[1],relative),G::Dot(axes[2],relative)};
        }
        // Reuse the full-hull kernel's strict convex/CCW validation. A face may
        // be off-center; this zero-size query need not fit, but must be available.
        if(PortalApertureQuery::Evaluate({},outline,{}).state==PortalApertureQuery::State::Unavailable)
        {result.reason="invalid-contour";return result;}
        result.observation={C::Evidence::ApertureOutline,
            measurement.asset.modelName+":"+measurement.asset.mdlSha256+":"+measurement.asset.vvdSha256,
            measurement.asset.revision,outline};
        result.status=Status::Mapped;result.reason="mapped";
        return result;
    }
}
