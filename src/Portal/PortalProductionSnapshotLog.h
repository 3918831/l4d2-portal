#pragma once
#include "PortalLocalEnvironment.h"
#include "PortalStaticQuery.h"
#include <cstdio>
namespace PortalProductionSnapshotLog
{
    // Exact post-bake values. Caller flushes durably before native Prepare proceeds.
    bool Write(FILE*,const PortalLocalEnvironment::Snapshot&,const PortalStaticQuery::Scene&,unsigned direction);
}
