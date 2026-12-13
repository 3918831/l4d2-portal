#pragma once
#include "PortalQueryComparisonPolicy.h"
#include <cstring>

namespace PortalPhysicalVolume
{
    // Source Ray_t uses squared extents <1e-6 for point dispatch. Frozen
    // Legacy/Physics2 backends discard those extents; forcing a tiny hull also
    // fails independent geometry controls. Call after ordinary input validation.
    // Shared by dynamic and owned static/generated native-model consumers.
    inline bool NeedsValues(const PortalQueryComparisonPolicy::Ray& ray)
    {
        bool nonzero=false;double squared=0;
        for(unsigned i=0;i<3;++i)
        {
            std::uint32_t bits;std::memcpy(&bits,&ray.extents[i],sizeof(bits));
            nonzero=nonzero||bool(bits&0x7fffffffu); // also when caller enables DAZ
            squared+=double(ray.extents[i])*ray.extents[i];
        }
        return nonzero&&(ray.isRay||squared<1e-6);
    }
}
