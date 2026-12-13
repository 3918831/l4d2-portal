#include "PortalDynamicNative.h"
#include "PortalGroupNative.h"

namespace PortalDynamicNative
{
    namespace B=PortalGroupNative;namespace C=PortalStudioCache;
    bool Adapter::BindStudioCache(std::uintptr_t engine,std::uintptr_t cache)
    {
        if(!Ready()||depth_)return false;
        reason_="studio-cache-engine-binding-unavailable";studioEngine_=studioObject_=0;
        studio_.Bind(nullptr,0);
        if(!engine||engine>UINT32_MAX-0x6e0c18||calls_.clipRay!=reinterpret_cast<void*>(engine+0x179ff0))return false;
        std::uintptr_t object=0;if(!B::Copy(reinterpret_cast<void*>(engine+0x6e0c14),&object,4))return false;
        if(!studio_.Bind(reinterpret_cast<void*>(object),cache)){reason_=studio_.Reason();return false;}
        studioEngine_=engine;studioObject_=object;reason_="studio-cache-bound";return true;
    }
    bool Adapter::StudioBindingCurrent()const
    {
        std::uintptr_t current=0;
        return !studioEngine_||(calls_.clipRay==reinterpret_cast<void*>(studioEngine_+0x179ff0)
            &&B::Copy(reinterpret_cast<void*>(studioEngine_+0x6e0c14),&current,4)&&current==studioObject_);
    }
    C::Adapter* Adapter::PreparationCache(std::uintptr_t engine,std::uintptr_t cache)
    {
        if(!Ready()||depth_||!engine||!cache||studio_.Faulted())return nullptr;
        // Explicit endpoint fixtures have no bound engine module. Production
        // requires the very same cache instance used by normal outer Clip.
        if(boundModule_&&(!studioEngine_||studioEngine_!=engine||boundModule_!=engine
            ||cache>UINT32_MAX-0x3df08||studioObject_!=cache+0x3df08||!StudioBindingCurrent()))return nullptr;
        return &studio_;
    }
    bool Adapter::WithStudioModel(std::uint16_t handle,Q::Word mask,
        const std::function<C::Use(const C::Header&,D::Hit&)>& query,D::Hit& output,
        const std::function<bool()>& current)
    {
        if(!Ready()||!query)return false;
        if(!StudioBindingCurrent()){reason_="studio-cache-engine-binding-changed";return false;}
        D::Hit candidate;const char* failure=nullptr;
        const bool complete=studio_.With(handle,[&](const C::Header& header)
        {
            if(!StudioBindingCurrent()){failure="studio-cache-engine-binding-changed";return C::Use::Unavailable;}
            const auto use=query(header,candidate);
            if(fault_){failure=reason_;return C::Use::Fault;}
            if(use!=C::Use::Complete){failure=reason_;return use;}
            const auto& trace=candidate.trace;const bool hit=trace.fraction<1||trace.startsolid||trace.allsolid;
            if(hit&&(!(mask&header.contents)||trace.contents!=header.contents||trace.surfaceProps!=header.surface
                ||trace.surfaceFlags||candidate.surfaceName!="**studio**"))
            {failure="studio-model-metadata-mismatch";return C::Use::Unavailable;}
            if(!StudioBindingCurrent()){failure="studio-cache-engine-binding-changed";return C::Use::Unavailable;}
            return C::Use::Complete;
        },current);
        if(studio_.Faulted()){fault_=true;reason_=studio_.Reason();return false;}
        if(!complete){reason_=failure?failure:studio_.Reason();return false;}
        if(!StudioBindingCurrent()){reason_="studio-cache-engine-binding-changed";return false;}
        output=std::move(candidate);return true;
    }
}
