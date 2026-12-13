#pragma once
#include "PortalMovementList.h"
#include <memory>

// The engine's leaf list stores first-seen brush and displacement IDs.
// The original entity insertion order must still come from setup callbacks.
namespace PortalMovementLeaves
{
    namespace L=PortalMovementList;
    struct Binding
    {
        L::Word engine=0;
        std::uint64_t map=0;
        int renderLeaves=-1;
    };
    struct Tables;
    struct Receipt
    {
        L::F::Prepared list;
        L::BspMembers world;
        std::vector<L::Word> leaves;
    };
    class Map
    {
        std::shared_ptr<const Tables> data;
    public:
        // Load once under the map owner's protection, after checking the
        // engine fingerprint. A failed replacement invalidates this Map.
        bool Capture(const L::Memory&,Binding,const std::function<bool(const Binding&)>& current);
        void Clear();
        // Current must retain this same map, list generation, both writer
        // exclusions and the entity inventory. Revoke before any reset,
        // teardown, or loss of event coverage. No original callbacks here.
        bool Copy(const L::Memory&,const L::Preparation&,const L::Current&,Receipt&)const;
    };
}
