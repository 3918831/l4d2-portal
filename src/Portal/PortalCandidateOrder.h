#pragma once
#include "PortalDynamicQuery.h"
#include <optional>
#include <variant>

// Offline comparison of two *independently* supplied, immutable value records.
// No producer, filter callback, native borrow or authority to replace movement.
namespace PortalCandidateOrder
{
    namespace D=PortalDynamicQuery;namespace S=D::S;namespace Q=D::Q;
    enum class Route { Unknown,Direct,List,Fallback };
    struct Bounds { float mins[3]{},maxs[3]{}; }; // stored, already expanded
    struct Call
    {
        // query distinguishes repeated traces within one invocation. Both
        // producers must bind the same protected call before copying values.
        std::uint64_t invocation=0,query=0,generation=0;
        Q::Word player=UINT32_MAX,pass=0,site=0,filter=0,list=0;
        std::int32_t command=0;
        unsigned entry=UINT32_MAX;
        S::Request request;
        Bounds bounds;
    };
    // Opaque equality stamps for the duration of this sample only. A dynamic
    // object carries the full handle, token and primary table in its own domain.
    struct Prop { unsigned index=UINT32_MAX;Q::Word token=0,model=0; };
    // The client obtains a separate IClientEntity for the trace. Require both
    // views to have been independently resolved to the same full identity.
    struct Actor { D::Entity partition,trace; };
    using Key=std::variant<Actor,Prop>;
    // Check both identity views and all slots at preparation. Replay
    // additionally rejects the active world token when the query is bound.
    bool ValidMembers(D::P::Domain,std::uint64_t map,const std::vector<Key>&);
    enum class Decision { Unknown,Unfiltered,Allow,Deny };
    struct Event
    {
        Key key;
        Q::Word mask=0;
        Decision decision=Decision::Unknown;
        bool boundsMiss=false; // only after approval in an in-bounds list
        std::optional<D::Hit> clip; // measured on the actual entity ray
    };
    struct NestedRay { std::uint64_t parent=0;Call call; };
    struct Observed
    {
        Call call;
        Route route=Route::Unknown;
        std::optional<NestedRay> fallback; // required only for list -> direct
        bool complete=false;
        std::optional<D::Hit> world,returned; // no world read for EntitiesOnly
        std::optional<Q::Ray> entityRay;
        // Direct/fallback: actual ray collection. List: original box order
        // before the stable split. Never substitute a later box enumeration.
        std::vector<Key> collected;
        std::vector<Event> events; // actual visitation prefix, including denials
        // Independently observed CM_ClearTrace surface before the entity
        // loop. Synthetic zero-initialized controls can omit this value.
        bool emptySurface=false;
    };
    struct Member
    {
        Key key;
        std::optional<D::Hit> full; // already attributed, on the original ray
        // Required for supplied contacts when the host rescaled its ray.
        // Includes misses. The owner reads scene props on the request itself.
        std::optional<Q::Ray> clipRay;
    };
    enum class Collection { Unknown,PreparedList,AlongRay };
    struct FullPath
    {
        // Actual collecting call, including the original, unscaled request.
        // Fallback uses the direct child here and binds the outer query below.
        Call call;
        std::uint64_t parent=0;
        Collection source=Collection::Unknown;
        bool complete=false;
        // Mixed full-ray order, or the same generation of the pre-split
        // movement list. A new box enumeration cannot stand in for either.
        std::vector<Key> collected;
    };
    struct Local
    {
        Call call;
        bool complete=false,remoteRelevant=false;
        std::optional<D::Hit> base; // portal world and guides, BEFORE any props
        std::vector<Member> members; // independent inventory, order immaterial
        std::optional<FullPath> path; // required for a changed entity stage
    };
    enum class Status { Invalid,OriginalOnly,Compared };
    struct Result
    {
        Status status=Status::Invalid;
        const char* reason="invalid";
        D::Hit original,local;
        unsigned visits=0,clips=0,prop=UINT32_MAX,staticQueries=0,staticValueQueries=0;
        unsigned added=0,dropped=0; // raw collection differences before type filtering
        // Physical door index of the selected hit, including world geometry.
        unsigned selectedEntry=UINT32_MAX,exitClips=0;
        D::Identity entity;
    };
    // OriginalOnly has verified the observed return but cannot establish the
    // complete local order. Only Compared carries a local comparison result.
    Result Replay(const Observed&,const Local&);
    // The owner supplies the base and approved props on demand, never from
    // Local. Members still attest independent identities and actor contacts.
    using SceneQuery=std::function<S::Result(const S::Parts&)>;
    Result ReplayScene(const Observed&,const Local&,const SceneQuery&);
}
