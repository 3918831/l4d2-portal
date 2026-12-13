#pragma once
#include "PortalMemoryReader.h"
#include <array>

// Frozen engine map resources, not MDLCache models. Use only on the map-owner
// thread inside a current Source/command borrow. These checks do not lock map
// teardown, and returned addresses must never outlive that synchronous call.
namespace PortalBrushResource
{
    enum class Backend {Legacy,Physics2,Bsp};
    struct Snapshot
    {
        bool complete=false;const char* reason="not-read";Backend backend=Backend::Legacy;
        std::uint32_t engine=0,index=0,root=0,model=0,resource=0,firstSolid=0,brushes=0,brushCount=0;
        std::array<std::uint32_t,3> modelTable{},brushTable{},physics2Table{};
        std::array<unsigned char,0x38> modelBytes{};
        std::array<unsigned char,0x44> physics2Bytes{};
        // BSP ray resources do not require a VCollide. These table identities
        // do not certify every tree element or protect concurrent map unload.
        std::int32_t headnode=0;
        std::array<std::array<std::uint32_t,3>,7> bspTables{};
        std::array<std::uint32_t,4> surfaceTable{};
    };
    Snapshot Capture(const PortalBsp::IMemoryReader&,std::uintptr_t engine,int modelIndex,Backend);
    bool Same(const Snapshot&,const Snapshot&);
}
