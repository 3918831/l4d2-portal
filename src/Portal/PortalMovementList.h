#pragma once
#include "PortalMovementFilter.h"
#include "PortalMemoryReader.h"
#include <functional>

// Retail PE32 list view. The caller must have verified the engine build
// and must keep both list storage and all resolved identities protected.
// The two native arrays do not encode the original cross-kind interleaving.
namespace PortalMovementList
{
    namespace F=PortalMovementFilter;
    namespace O=F::O;
    using Word=F::Q::Word;
    struct Insertion
    {
        O::Key key;
        Word collideable=0;
    };
    struct Preparation
    {
        F::S::P::Domain domain=F::S::P::Domain::Client;
        std::uint64_t map=0,invocation=0,generation=0;
        Word player=UINT32_MAX,list=0,engineBase=0,owner=0;
        O::Bounds requested; // original SetupLeafAndEntityListBox arguments
        bool complete=false;
        std::vector<Insertion> inserted; // actual insertion order, including denied members
    };
    // True only for the same uninterrupted observation, from setup through
    // this query. The producer must revoke on reset, release or lost coverage.
    using Current=std::function<bool(const Preparation&)>;
    using Memory=PortalBsp::IMemoryReader;
    // Does not call the engine or dereference a member. The caller retains
    // the original preparation for subsequent comparisons, never a page lease.
    // This legacy check covers only the two entity lanes.
    bool Copy(const Memory&,const Preparation&,const Current&,F::Prepared&);

    struct BspMembers
    {
        bool nonSolid=false;
        std::vector<std::uint16_t> brushes,displacements;
    };
    // Also compare the two BSP arrays with an independent traversal.
    // For movement use PortalMovementLeaves::Copy to bind that traversal
    // to the actual map generation, engine and preparation arguments.
    bool CopyChecked(const Memory&,const Preparation&,const Current&,const BspMembers&,F::Prepared&);
}
