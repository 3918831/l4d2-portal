#include "PortalModelPoseCapture.h"
#include <cmath>
namespace PortalModelPoseCapture
{
    namespace
    {
        template<class T>bool Copy(const PortalBsp::IMemoryReader& memory,std::uintptr_t at,T& value)
        {return at && at<=UINT32_MAX-(sizeof(T)-1) && memory.IsReadableRange(at,sizeof(T)) && memory.Read(at,&value,sizeof(T));}
    }
    Observation Read(const PortalBsp::IMemoryReader& memory,std::uintptr_t header,std::uintptr_t model,std::uintptr_t bone)
    {
        Observation result;auto fail=[&](const char* reason){Observation value;value.reason=reason;return value;};
        // Frozen engine DrawModelSetup RVA da040 reads numbones +9c, allocates
        // count*0x30, and supplies this array to DrawModelExecute RVA e0600.
        if(!header || header>UINT32_MAX-0x9f || !Copy(memory,header+0x9c,result.boneCount))return fail("studio-bone-count");
        if(result.boneCount!=1)return fail("unsupported-bone-count");
        if(!Copy(memory,model,result.modelToWorld) || !Copy(memory,bone,result.boneToWorld))return fail("pose-read");
        int afterCount=0;std::array<float,12> afterModel{},afterBone{};
        if(!Copy(memory,header+0x9c,afterCount) || !Copy(memory,model,afterModel) || !Copy(memory,bone,afterBone))return fail("pose-reread");
        for(unsigned i=0;i<12;++i)
            if(!std::isfinite(result.modelToWorld[i]) || !std::isfinite(result.boneToWorld[i])
                || std::fabs(result.modelToWorld[i])>=1e6 || std::fabs(result.boneToWorld[i])>=1e6)return fail("invalid-pose-values");
        if(afterCount!=result.boneCount || afterModel!=result.modelToWorld || afterBone!=result.boneToWorld)return fail("pose-changed");
        result.complete=true;result.reason="observed-not-calibrated";return result;
    }
}
