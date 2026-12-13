#pragma once
#include "PortalMemoryReader.h"
#include <cstdint>
#include <vector>

// Frozen Legacy studio contents. Values only: no header/bone pointer escapes.
// A captured value is NOT a resource generation or a lifetime/ABA guarantee.
namespace PortalStudioContents
{
    using Word=std::uint32_t;
    struct Metadata
    {
        std::int32_t length=0,boneCount=0,boneOffset=0;
        Word contents=0;std::uint16_t surface=0;
    };
    class Snapshot
    {
        bool ready_=false;Metadata header_;std::vector<Word> bones_;
        friend bool Capture(const PortalBsp::IMemoryReader&,std::uintptr_t,Snapshot&,const char*&);
        friend bool Same(const Snapshot&,const Snapshot&);
        friend bool ResolveLegacy(const Snapshot&,const std::vector<Word>&,std::vector<Word>&);
    public:
        bool Ready()const{return ready_;}
        const Metadata& Header()const{return header_;}
        const std::vector<Word>& Bones()const{return bones_;}
    };
    // Preparation budgets, not claims about the retail format's maximum.
    constexpr unsigned kMaxBones=4096,kMaxModelBytes=64*1024*1024,kMaxConvexes=1024;
    // Bounds include the declared cached model length. Double-read relevant
    // metadata/contents, then publish together. Failure preserves old output.
    bool Capture(const PortalBsp::IMemoryReader&,std::uintptr_t,Snapshot&,const char*& reason);
    bool Same(const Snapshot&,const Snapshot&);
    // Raw gameData0 -> header, positive1..boneCount -> bone[data-1]. Full32
    // contents retained, including zero. Invalid/negative-as-unsigned IDs refuse.
    bool ResolveLegacy(const Snapshot&,const std::vector<Word>&,std::vector<Word>&);
}
