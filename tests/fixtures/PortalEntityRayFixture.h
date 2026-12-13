#pragma once
#include "../../src/Portal/PortalDynamicQuery.h"

// Offline comparison for finite, well-formed samples only. The caller supplies
// an independent world result. A combined static portal trace cannot be used
// as that world input. This fixture does not enumerate or call the host.
namespace HostEntityTest
{
    namespace Q=PortalDynamicQuery::Q;
    using Type=PortalDynamicQuery::S::TraceType;
    enum class Route { Ray,List,Fallback }; // Fallback has already failed the bounds check
    struct Bounds { float mins[3],maxs[3]; };
    inline Route ChooseRoute(const Q::Ray& r,const Bounds* list)
    {
        if(!list)return Route::Ray;
        for(unsigned i=0;i<3;++i)
        {
            const float end=r.start[i]+r.delta[i];
            const float half=r.isRay?0:r.extents[i];
            const float lo=(end<r.start[i]?end:r.start[i])-half;
            const float hi=(end>r.start[i]?end:r.start[i])+half;
            if(!(lo>=list->mins[i]&&hi<=list->maxs[i]))return Route::Fallback;
        }
        return Route::List;
    }
    enum class Decision { Skip,Ask,Clip };
    inline Decision Filter(Type type,bool prop)
    {
        if(type==Type::WorldOnly||(prop&&type==Type::EntitiesOnly))return Decision::Skip;
        if(prop&&type==Type::Everything)return Decision::Clip;
        return Decision::Ask;
    }
    struct Stage
    {
        Q::Ray entity;
        Q::Trace trace;
        bool visit=false;
        float worldScale=1,leftScale=1;
        // Each candidate is measured against the same post-world ray.
        bool Consider(const Q::Trace& next)
        {
            if(!visit||trace.allsolid)return false;
            if(!next.startsolid&&!next.allsolid&&next.fraction>=trace.fraction)return false;
            const auto prior=trace;
            trace=next;
            if(prior.startsolid)
            {
                trace.startsolid=1;
                if(prior.left>next.left)
                {
                    trace.left=prior.left;
                    for(unsigned i=0;i<3;++i)trace.start[i]=prior.start[i];
                }
            }
            return true;
        }
        Q::Trace Finish()const
        {
            auto result=trace;
            if(!visit)return result;
            result.fraction*=worldScale;
            result.left*=leftScale;
            if(!entity.isRay)
            {
                for(unsigned i=0;i<3;++i)result.start[i]=entity.start[i]+entity.offset[i];
                result.left=0;
            }
            return result;
        }
    };
    inline Stage Begin(Route route,Type type,const Q::Ray& input,const Q::Trace& world)
    {
        Stage s;
        s.entity=input;
        if(type==Type::EntitiesOnly)
        {
            for(unsigned i=0;i<3;++i)
            {
                s.trace.start[i]=input.start[i]+input.offset[i];
                s.trace.end[i]=s.trace.start[i]+input.delta[i];
            }
        }
        else
        {
            s.trace=world;
            if(type==Type::WorldOnly||(route==Route::List?world.fraction==0:world.startsolid!=0))return s;
        }
        s.visit=true;
        s.leftScale=s.worldScale=s.trace.fraction;
        if(s.worldScale==0)
        {
            for(unsigned i=0;i<3;++i)s.entity.delta[i]=0;
            s.leftScale=s.trace.left;
            s.trace.left=1;
        }
        else
        {
            // Frozen PC slots 5 and 8 round three separate binary32 steps.
            // Delta alone changes. The original swept flag can outlive motion.
            for(unsigned i=0;i<3;++i)
            {
                const float step=input.delta[i]*s.worldScale;
                const float end=input.start[i]+step;
                s.entity.delta[i]=end-input.start[i];
            }
            s.trace.left/=s.worldScale;
        }
        s.trace.fraction=1;
        return s;
    }
}
