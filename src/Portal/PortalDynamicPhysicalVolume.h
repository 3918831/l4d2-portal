#pragma once
#include "PortalPhysicalVolume.h"

namespace PortalDynamicNative
{
    inline bool PhysicalVolumeNeedsValues(const PortalQueryComparisonPolicy::Ray& ray)
    {return PortalPhysicalVolume::NeedsValues(ray);}
}
