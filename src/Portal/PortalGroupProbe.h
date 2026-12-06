#pragma once
#include "PortalMovementProbePolicy.h"
namespace PortalGroupProbe
{
bool Prepare(unsigned side,void* originalTraceRay,void* serverEngine,void* clientEngine);
void Begin(const char* movementFile,unsigned epoch);
void Observe(const PortalMovementProbePolicy::Event&,const void* ray,const void* trace,void* engine);
void Finish(const char* reason);
const char* InvalidationReason();
bool Busy();
void Report();
}
