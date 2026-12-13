#pragma once
#include "PortalGroupNative.h"
namespace PortalStaticNative
{
    struct ConvexInput
    {
        PortalGroupGeometry::Piece geometry;
        // Raw native user word, not resolved engine contents or a bone index.
        std::uint32_t gameData=0;
    };
    // Host collide/convex pointers remain borrowed. Only a false-temp polyhedron
    // is owned during Copy; copied values survive Release. Frozen PE32 only.
    struct Extractor
    {
        void* api=nullptr;std::uintptr_t base=0;
        bool poisoned=false;const char* reason="unbound";
        unsigned created=0,released=0;
        // Whole-capture limit, including allocations made by failed Copy calls.
        unsigned creationLimit=2048;
        void* retained=nullptr;
        bool Bind(void*,std::uintptr_t);
        bool Copy(void* collide,std::vector<PortalGroupGeometry::Piece>&,unsigned maxPieces=1024);
        // Synchronous borrowed input only. No native pointer escapes. Observed
        // identity/data changes refuse publication; this is NOT a lifetime lock
        // or a resource generation for use across calls/frames.
        bool CopyInputs(void* collide,std::vector<ConvexInput>&,unsigned maxPieces=1024);
    };
}
