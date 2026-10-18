#pragma once
// Independent analytic fixture: continuous SAT for a translating world AABB
// against an oriented box. No engine calls, model pointers or native tolerances.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace C02Oracle
{
    struct Vec { double x=0,y=0,z=0; };
    inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
    inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
    inline Vec operator*(Vec a,double k){return {a.x*k,a.y*k,a.z*k};}
    inline double Dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    inline Vec Cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
    inline std::array<Vec,3> Axes(Vec angles)
    {
        constexpr double rad=3.14159265358979323846/180.0;
        const double p=angles.x*rad,y=angles.y*rad,r=angles.z*rad;
        const double sp=std::sin(p),cp=std::cos(p),sy=std::sin(y),cy=std::cos(y),sr=std::sin(r),cr=std::cos(r);
        return {{{cp*cy,cp*sy,-sp},{sp*sr*cy-cr*sy,sp*sr*sy+cr*cy,sr*cp},
                 {sp*cr*cy+sr*sy,sp*cr*sy-sr*cy,cr*cp}}};
    }
    struct Box { Vec center,half; };
    struct Result { double fraction=1; bool hit=false,startsolid=false,allsolid=false; Vec normal; };
    inline Result Sweep(Vec start,Vec end,Vec mins,Vec maxs,Vec origin,Vec angles,Box box)
    {
        const auto model=Axes(angles);
        const std::array<Vec,3> world={{{1,0,0},{0,1,0},{0,0,1}}};
        const Vec center=origin+model[0]*box.center.x+model[1]*box.center.y+model[2]*box.center.z;
        const Vec relative=start+(mins+maxs)*0.5-center,extent=(maxs-mins)*0.5,delta=end-start;
        std::array<Vec,15> axes{};
        for(unsigned i=0;i<3;++i){axes[i]=world[i];axes[i+3]=model[i];}
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)axes[6+i*3+j]=Cross(world[i],model[j]);
        double enter=-std::numeric_limits<double>::infinity(),leave=std::numeric_limits<double>::infinity();
        bool inside=true;Vec normal;
        for(Vec axis:axes)
        {
            const double length=std::sqrt(Dot(axis,axis));if(length<1e-10)continue;
            axis=axis*(1/length);
            const double radius=std::abs(axis.x)*extent.x+std::abs(axis.y)*extent.y+std::abs(axis.z)*extent.z
                +std::abs(Dot(axis,model[0]))*box.half.x+std::abs(Dot(axis,model[1]))*box.half.y+std::abs(Dot(axis,model[2]))*box.half.z;
            const double position=Dot(relative,axis),speed=Dot(delta,axis);
            inside=inside&&std::abs(position)<radius;
            if(std::abs(speed)<1e-12){if(std::abs(position)>radius)return {};continue;}
            const double t0=(-radius-position)/speed,t1=(radius-position)/speed;
            const double low=std::min(t0,t1),high=std::max(t0,t1);
            if(low>enter){enter=low;normal=axis*(speed>0?-1:1);}
            leave=std::min(leave,high);
            if(enter>leave)return {};
        }
        if(leave<0||enter>1)return {};
        return {inside?0:std::max(0.0,enter),true,inside,inside&&leave>=1,normal};
    }
}
