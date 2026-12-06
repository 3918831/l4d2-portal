#include "PortalGroupNative.h"
#include <Windows.h>
namespace PortalGroupNative
{
const char* Name(FailureStage s)
{
    switch(s){case FailureStage::Precheck:return "precheck";case FailureStage::CreateConvex:return "create-convex";
    case FailureStage::CompileModel:return "compile-model";case FailureStage::ValidateModel:return "validate-model";
    case FailureStage::ReleaseModel:return "release-model";default:return "none";}
}
const char* Name(FailureReason r)
{
    switch(r){case FailureReason::InvalidInput:return "invalid-input";case FailureReason::Poisoned:return "poisoned";
    case FailureReason::NullResult:return "null-result";case FailureReason::Exception:return "exception";
    case FailureReason::UnexpectedVtable:return "unexpected-vtable";default:return "none";}
}
struct Poly
{
    void* unused;const G::Vertex* vertices;const G::Line* lines;const G::Ref* refs;const G::Polygon* polygons;
    std::uint16_t nv,nl,nr,np;
};
static_assert(sizeof(Poly)==28 && offsetof(Poly,nv)==20 && sizeof(G::Vertex)==12 && sizeof(G::Line)==4 && sizeof(G::Ref)==4 && sizeof(G::Polygon)==16,"frozen polyhedron input");
using Create=void*(__thiscall*)(void*,const Poly&);
using Compile=void*(__thiscall*)(void*,void**,int);
using Destroy=void(__thiscall*)(void*,void*);
using Trace=void(__thiscall*)(void*,const Q::Ray&,void*,const Q::Vec&,const Q::Vec&,void*);
bool Copy(const void* p,void* out,unsigned n)
{if(!p || !out)return false;__try{std::memcpy(out,p,n);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
bool Adapter::Bind(void* value,std::uintptr_t base)
{
    if(poisoned || !base)return false;void** table=nullptr;
    if(!Copy(value,&table,4))return false;
    const unsigned slots[]={8,14,16,37},rvas[]={0x81be0,0x82780,0x83df0,0x81400};void* entries[4]{};
    for(unsigned i=0;i<4;i++)if(!Copy(table+slots[i],entries+i,4) || reinterpret_cast<std::uintptr_t>(entries[i])!=base+rvas[i])return false;
    api=value;create=entries[0];compile=entries[1];destroy=entries[2];trace=entries[3];modelVtable=base+0x15eee0;return true;
}
static bool BuildNative(Adapter& a,const std::vector<G::Piece>& pieces,void*& model)
{
    // Input buffers are owned values. Verified native slot8 copies them synchronously.
    void* convexes[512]{};
    __try
    {
        for(unsigned i=0;i<pieces.size();i++)
        {
            a.failure.stage=FailureStage::CreateConvex;a.failure.piece=i;a.failure.result=0;a.failure.ownershipKnown=false;
            const auto& p=pieces[i];Poly poly{nullptr,p.vertices.data(),p.lines.data(),p.refs.data(),p.polygons.data(),
                static_cast<std::uint16_t>(p.vertices.size()),static_cast<std::uint16_t>(p.lines.size()),static_cast<std::uint16_t>(p.refs.size()),static_cast<std::uint16_t>(p.polygons.size())};
            convexes[i]=reinterpret_cast<Create>(a.create)(a.api,poly);a.failure.result=reinterpret_cast<std::uintptr_t>(convexes[i]);
            if(!convexes[i]){a.failure.reason=FailureReason::NullResult;return false;}
            ++a.failure.convexesCreated;
        }
        a.failure.stage=FailureStage::CompileModel;a.failure.piece=UINT32_MAX;a.failure.result=0;
        model=reinterpret_cast<Compile>(a.compile)(a.api,convexes,static_cast<int>(pieces.size()));
        a.failure.result=reinterpret_cast<std::uintptr_t>(model);
        if(!model){a.failure.reason=FailureReason::NullResult;return false;}
        a.failure.stage=FailureStage::ValidateModel;a.failure.expectedVtable=a.modelVtable;
        a.failure.observedVtable=*reinterpret_cast<std::uintptr_t*>(model);
        if(a.failure.observedVtable!=a.modelVtable){a.failure.reason=FailureReason::UnexpectedVtable;return false;}
        a.failure={};return true;
    }
    __except((a.failure.exceptionCode=GetExceptionCode(),EXCEPTION_EXECUTE_HANDLER))
    {a.failure.reason=FailureReason::Exception;return false;}
}
bool Adapter::Build(const std::vector<G::Piece>& pieces,void*& model)
{
    failure={};failure.stage=FailureStage::Precheck;failure.reason=FailureReason::InvalidInput;
    if(poisoned){failure.reason=FailureReason::Poisoned;failure.ownershipKnown=false;return false;}
    if(!api || !create || !compile || model || pieces.size()>512)return false;
    if(pieces.empty()){failure={};return true;}
    for(unsigned i=0;i<pieces.size();++i)
    {
        const auto& p=pieces[i];failure.piece=i;
        if(p.vertices.size()<4 || p.vertices.size()>256 || p.lines.empty() || p.lines.size()>65535 || p.refs.size()>65535 || p.polygons.size()<4 || p.polygons.size()>64)return false;
    }
    failure={};
    if(!BuildNative(*this,pieces,model)){poisoned=true;return false;}return true;
}
static bool QueryNative(Adapter& a,const Q::Ray& ray,void* model,const Q::Vec& origin,const Q::Vec& angles,void* out)
{__try{reinterpret_cast<Trace>(a.trace)(a.api,ray,model,origin,angles,out);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
bool Adapter::Query(const Q::Ray& ray,void* model,const Q::Vec& origin,const Q::Vec& angles,Q::Trace& out)
{
    if(poisoned || !model || !api)return false;
    Q::Ray copy=ray;Guarded result;result.Reset();
    const bool ok=QueryNative(*this,copy,model,origin,angles,&result.trace) && result.Good() && !std::memcmp(&copy,&ray,80);
    out=result.trace;if(!ok)poisoned=true;return ok;
}
static bool FreeNative(Adapter& a,void* model)
{__try{reinterpret_cast<Destroy>(a.destroy)(a.api,model);return true;}
__except((a.failure.exceptionCode=GetExceptionCode(),EXCEPTION_EXECUTE_HANDLER)){a.failure.reason=FailureReason::Exception;return false;}}
bool Adapter::Release(void*& model)
{
    failure={};if(!model)return true;
    failure.stage=FailureStage::ReleaseModel;failure.result=reinterpret_cast<std::uintptr_t>(model);failure.ownershipKnown=false;
    if(poisoned){failure.reason=FailureReason::Poisoned;return false;}
    if(!api || !destroy){failure.reason=FailureReason::InvalidInput;return false;}
    if(!FreeNative(*this,model)){poisoned=true;return false;}
    model=nullptr;failure={};return true;
}
}
