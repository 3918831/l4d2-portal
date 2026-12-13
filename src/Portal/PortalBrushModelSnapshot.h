#pragma once
#include "PortalBrushMetadata.h"

// Complete model-local VALUES for one inline BSP model. No map pointer, native
// ownership, callback or asynchronous lifetime permission escapes Capture.
namespace PortalBrushModelSnapshot
{
    namespace G=PortalGroupGeometry;namespace F=PortalBrushMetadata;
    struct Limits
    {
        unsigned nodes=4096,leaves=4096,brushes=2048,faces=32768,references=65536;
        std::size_t bytes=4u<<20;
    };
    struct Node {unsigned index=0;G::Plane plane;std::int32_t children[2]{};};
    struct Leaf {unsigned index=0;std::uint32_t contents=0;std::vector<unsigned> brushes;};
    struct Brush
    {
        F::Brush metadata; // every original plane, including old-axis bevels
        // Non-bevel face topology; no compiled shrink. Plane order/count can
        // differ from metadata: match source labels, never zip by ordinal.
        G::Piece piece;
        bool empty=false; // native numsides==0: explicitly non-colliding
    };
    struct Snapshot
    {
        bool complete=false;const char* reason="not-read";
        std::uint64_t map=0;unsigned modelIndex=0;std::int32_t headnode=0;
        std::vector<Node> nodes;std::vector<Leaf> leaves;std::vector<Brush> brushes;
        std::size_t observedBytes=0;
    };
    // Caller must cover frozen module, SAME Source/Owner, map generation and
    // synchronous map-owner thread. current must be a read-only identity check;
    // rereads do not lock concurrent unload or grant arbitrary callback safety.
    // Canonical tree indices and per-leaf brush order are retained. A refusal
    // returns no partially usable collection. All masks/contents are preserved.
    Snapshot Capture(const PortalBsp::IMemoryReader&,std::uintptr_t engine,int modelIndex,
        std::uint64_t map,const std::function<bool()>& current,Limits = {});
}
