#pragma once
#include <cstdint>
namespace PortalPhysicsProbeABI
{
    // Target server.dll uses six 32-bit stack arguments and ret 0x18.
    // The last two are the results of each physics object's virtual +0x160;
    // their semantic names intentionally remain unassigned.
    using Solver = int(__thiscall*)(void*,void*,void*,void*,void*,std::uint32_t,std::uint32_t);
    inline int ForwardSolver(Solver original, void* self, void* a, void* b, void* da, void* db,
        std::uint32_t extraA, std::uint32_t extraB)
    {
        return original(self,a,b,da,db,extraA,extraB);
    }
}
