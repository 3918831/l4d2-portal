#pragma once
#include "PortalBspQuery.h"
#include <cstdint>
#include <vector>
namespace PortalQueryComparisonPolicy
{
using Word=std::uint32_t;
using Vec=PortalBspQuery::Vector3;
enum class Preparation { Ready,ModifiedWorld,InvalidPosition,InitializationFailed,IncompleteSnapshot };
// Initialize through the map-aware provider before inspecting cache flags.
// The initializer owns current-map validation; an old ready flag is insufficient.
template<class Initialize,class Inspect>
Preparation PrepareSnapshot(bool modifiedWorld,bool finitePosition,Initialize initialize,Inspect inspect)
{
    if(modifiedWorld) return Preparation::ModifiedWorld;
    if(!finitePosition) return Preparation::InvalidPosition;
    if(!initialize()) return Preparation::InitializationFailed;
    return inspect()?Preparation::Ready:Preparation::IncompleteSnapshot;
}
struct Region { Vec center,half; };
struct GeometrySnapshot
{
    Word brush=0,contents=0,firstSide=0;
    bool box=false;
    std::vector<PortalBspQuery::Plane> planes;
    std::vector<float> nativePlanes;
    std::vector<int> planeIndices,sideIndices;
};
bool CaptureGeometry(const PortalBspQuery::BrushGeometryView&,unsigned,const Vec&,GeometrySnapshot&);
struct alignas(16) Ray
{
    float start[4]{},delta[4]{},offset[4]{},extents[4]{};
    Word axis=0;
    std::uint8_t isRay=0,swept=0,pad[10]{};
};
struct Trace
{
    float start[3]{},end[3]{},normal[3]{},distance=0;
    Word planeMeta=0;
    float fraction=1;
    Word contents=0;
    std::uint16_t disp=0;
    std::uint8_t allsolid=0,startsolid=0;
    float left=0;
    Word surface=0;
    std::uint16_t surfaceProps=0,surfaceFlags=0;
    Word hitgroup=0,physicsBone=0,entity=0,hitbox=0;
};
static_assert(sizeof(Ray)==80 && sizeof(Trace)==84,"Frozen PE32 query ABI");
struct Candidates { bool ok=false; const char* reason="invalid-tree"; std::vector<unsigned> brushes; };
bool Planes(const PortalBspQuery::BrushGeometryView&,unsigned,std::vector<PortalBspQuery::Plane>&);
Candidates Collect(const PortalBspQuery::BspView&,const Region&,unsigned limit);
bool Inside(const Ray&,const Region&);
enum class Eligibility:Word { Inside,Outside,Unsupported,Invalid };
struct RegionCheck { Eligibility eligibility=Eligibility::Invalid; Vec margin{}; bool validMargin=false; };
RegionCheck InspectRegion(const Ray&,const Region&);
enum class Role:Word { BBox,Hull,Ground,Position,Other,Count };
Role Classify(Word domain,Word callerRva);
enum class Site:Word { BBoxList,BBoxDirect,HullList,HullDirect,Ground0,Ground1,Ground2,Ground3,Position,UtilityHull,ServerLoop,Other,Count };
constexpr unsigned kSites=static_cast<unsigned>(Site::Count);
Site ClassifySite(Word domain,Word callerRva);
Role RoleForSite(Site);
const char* SiteName(Site);
unsigned SiteLimit(Site);
enum class Selection { Sample,Stride,Limit,Invalid,Outside,Unsupported };
constexpr unsigned kRoles=static_cast<unsigned>(Role::Count),kPerRoleLimit=128;
struct Counters { Word seen=0,inside=0,sampled=0,outside=0,unsupported=0,invalid=0,stride=0,limit=0; };
struct Sampler
{
    Word seen[2][kRoles]{},sampled[2][kRoles]{};
    Counters sites[2][kSites]{};
    Selection Take(Word domain,Site site,Eligibility eligibility=Eligibility::Inside);
};
inline bool ActiveFault(bool active,bool fault) { return active && fault; }
struct QueryState
{
    unsigned depth=0;
    bool shadow=false;
    bool ShouldCompare() const { return depth==1 && !shadow; }
};
class QueryGuard
{
    QueryState& state_;
public:
    explicit QueryGuard(QueryState& s):state_(s) { ++state_.depth; }
    ~QueryGuard() { --state_.depth; }
    QueryGuard(const QueryGuard&)=delete;
    QueryGuard& operator=(const QueryGuard&)=delete;
};
class ShadowGuard
{
    QueryState& state_; bool previous_;
public:
    explicit ShadowGuard(QueryState& s):state_(s),previous_(s.shadow) { state_.shadow=true; }
    ~ShadowGuard() { state_.shadow=previous_; }
    ShadowGuard(const ShadowGuard&)=delete;
    ShadowGuard& operator=(const ShadowGuard&)=delete;
};
// Diagnostic union summary only. It is not a Source movement trace combiner.
struct Reduction
{
    Trace nearest{};
    int selected=-1;
    bool anyStart=false,anyAll=false;
    void Add(const Trace& trace,unsigned brush);
};
}
