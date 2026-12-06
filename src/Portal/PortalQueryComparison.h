#pragma once
#include "PortalQueryComparisonPolicy.h"
#include "PortalMovementProbePolicy.h"
namespace PortalQueryComparison
{
bool Prepare(const PortalQueryComparisonPolicy::Vec& center,void* originalTraceRay);
void Begin(const char* movementFile,unsigned epoch);
void Observe(const PortalMovementProbePolicy::Event& source,const void* originalRay,const void* originalTrace,void* engineTrace);
void Finish(const char* reason);
bool Busy();
bool Faulted();
void Report();
}
