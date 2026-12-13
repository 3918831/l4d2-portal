#pragma once
#include "PortalGroupPolicy.h"
#include "PortalStaticGeometry.h"
#include <cstring>
#include <cstddef>
// Frozen PE32 VPhysicsCollision007 adapter. Slot evidence: c02-official-groups §3.
// Failure during native ownership transfer poisons this instance; no guessed cleanup.
namespace PortalGroupNative
{
namespace Q=PortalQueryComparisonPolicy;
namespace G=PortalGroupGeometry;
struct alignas(16) Guarded
{
    unsigned char before[16];Q::Trace trace;unsigned char after[16];
    void Reset(){std::memset(this,0xa5,sizeof(*this));trace={};}
    bool Good()const{auto p=reinterpret_cast<const unsigned char*>(this);for(unsigned i=0;i<sizeof(*this);i++)if((i<16 || i>=100) && p[i]!=0xa5)return false;return true;}
};
static_assert(offsetof(Guarded,after)==100,"trace84 immediate guard");
enum class FailureStage { None,Precheck,CreateConvex,CompileModel,ValidateModel,ReleaseModel,CreateSoup,AddTriangle,CompileSoup,ReleaseSoup };
enum class FailureReason { None,InvalidInput,Poisoned,NullResult,Exception,UnexpectedVtable,IncompleteTriangles };
struct Failure
{
    FailureStage stage=FailureStage::None;FailureReason reason=FailureReason::None;
    unsigned piece=UINT32_MAX,convexesCreated=0,exceptionCode=0;
    std::uintptr_t result=0,expectedVtable=0,observedVtable=0;
    std::uintptr_t soup=0;
    unsigned trianglesAccepted=0;
    bool ownershipKnown=true;
};
const char* Name(FailureStage);
const char* Name(FailureReason);
struct Adapter
{
    void* api=nullptr;void* create=nullptr;void* compile=nullptr;void* destroy=nullptr;void* trace=nullptr;
    void* soupCreate=nullptr;void* soupDestroy=nullptr;void* soupAdd=nullptr;void* soupCompile=nullptr;
    std::uintptr_t modelVtable=0;
    bool poisoned=false;
    Failure failure{};
    const Failure& LastFailure()const{return failure;}
    bool Bind(void* api,std::uintptr_t moduleBase);
    bool Build(const std::vector<G::Piece>&,void*& model);
    bool BindTriangles(std::uintptr_t moduleBase);
    bool BuildTriangles(const std::vector<PortalStaticGeometry::Triangle>&,void*& model);
    bool Query(const Q::Ray&,void* model,const Q::Vec& origin,const Q::Vec& angles,Q::Trace&);
    bool Release(void*&);
};
bool Copy(const void*,void*,unsigned);
}
