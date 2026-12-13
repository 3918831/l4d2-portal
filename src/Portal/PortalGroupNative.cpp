#include "PortalGroupNative.h"
#include <Windows.h>
#include <cmath>
namespace PortalGroupNative
{
const char* Name(FailureStage s)
{
    switch(s){case FailureStage::Precheck:return "precheck";case FailureStage::CreateConvex:return "create-convex";
    case FailureStage::CompileModel:return "compile-model";case FailureStage::ValidateModel:return "validate-model";
    case FailureStage::ReleaseModel:return "release-model";case FailureStage::CreateSoup:return "create-soup";
    case FailureStage::AddTriangle:return "add-triangle";case FailureStage::CompileSoup:return "compile-soup";
    case FailureStage::ReleaseSoup:return "release-soup";default:return "none";}
}
const char* Name(FailureReason r)
{
    switch(r){case FailureReason::InvalidInput:return "invalid-input";case FailureReason::Poisoned:return "poisoned";
    case FailureReason::NullResult:return "null-result";case FailureReason::Exception:return "exception";
    case FailureReason::UnexpectedVtable:return "unexpected-vtable";case FailureReason::IncompleteTriangles:return "incomplete-triangles";default:return "none";}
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
bool Adapter::BindTriangles(std::uintptr_t base)
{
    if(poisoned||!api||!base||modelVtable!=base+0x15eee0)return false;
    void** table=nullptr;void* entries[4]{};
    if(!Copy(api,&table,4))return false;
    const unsigned rvas[]={0x83a00,0x843d0,0x827c0,0x83a20};
    for(unsigned i=0;i<4;++i)if(!Copy(table+10+i,entries+i,4)||reinterpret_cast<std::uintptr_t>(entries[i])!=base+rvas[i])return false;
    soupCreate=entries[0];soupDestroy=entries[1];soupAdd=entries[2];soupCompile=entries[3];return true;
}
using SoupCreate=void*(__thiscall*)(void*);
using SoupAdd=void(__thiscall*)(void*,void*,const Q::Vec&,const Q::Vec&,const Q::Vec&,int);
using SoupCompile=void*(__thiscall*)(void*,void*,bool);
static bool BuildSoup(Adapter& a,const std::vector<PortalStaticGeometry::Triangle>& triangles,void*& model)
{
    __try
    {
        a.failure.stage=FailureStage::CreateSoup;a.failure.ownershipKnown=false;
        void* soup=reinterpret_cast<SoupCreate>(a.soupCreate)(a.api);
        a.failure.soup=reinterpret_cast<std::uintptr_t>(soup);
        if(!soup){a.failure.reason=FailureReason::NullResult;return false;}
        // Frozen native insert_ledge increments uint16 count at +0x1a.
        // Void AddTriangle silently rejects degeneracy; check acceptance, not calls.
        if(*reinterpret_cast<unsigned short*>(static_cast<char*>(soup)+0x1a)!=0)
        {a.failure.reason=FailureReason::IncompleteTriangles;return false;}
        for(unsigned i=0;i<triangles.size();++i)
        {
            a.failure.stage=FailureStage::AddTriangle;a.failure.piece=i;
            const auto& p=triangles[i].points;
            const Q::Vec v0{float(p[0].x),float(p[0].y),float(p[0].z)},v1{float(p[1].x),float(p[1].y),float(p[1].z)},v2{float(p[2].x),float(p[2].y),float(p[2].z)};
            reinterpret_cast<SoupAdd>(a.soupAdd)(a.api,soup,v0,v1,v2,0);
            a.failure.trianglesAccepted=*reinterpret_cast<unsigned short*>(static_cast<char*>(soup)+0x1a);
            if(a.failure.trianglesAccepted!=i+1){a.failure.reason=FailureReason::IncompleteTriangles;return false;}
        }
        a.failure.stage=FailureStage::CompileSoup;
        model=reinterpret_cast<SoupCompile>(a.soupCompile)(a.api,soup,false);
        a.failure.result=reinterpret_cast<std::uintptr_t>(model);
        if(!model){a.failure.reason=FailureReason::NullResult;return false;}
        a.failure.stage=FailureStage::ValidateModel;a.failure.expectedVtable=a.modelVtable;
        a.failure.observedVtable=*reinterpret_cast<std::uintptr_t*>(model);
        if(a.failure.observedVtable!=a.modelVtable){a.failure.reason=FailureReason::UnexpectedVtable;return false;}
        a.failure.stage=FailureStage::ReleaseSoup;
        reinterpret_cast<Destroy>(a.soupDestroy)(a.api,soup);
        a.failure={};return true;
    }
    __except((a.failure.exceptionCode=GetExceptionCode(),EXCEPTION_EXECUTE_HANDLER))
    {a.failure.reason=FailureReason::Exception;return false;}
}
bool Adapter::BuildTriangles(const std::vector<PortalStaticGeometry::Triangle>& triangles,void*& model)
{
    failure={};failure.stage=FailureStage::Precheck;failure.reason=FailureReason::InvalidInput;
    if(poisoned){failure.reason=FailureReason::Poisoned;failure.ownershipKnown=false;return false;}
    if(!api||!soupCreate||!soupAdd||!soupCompile||!soupDestroy||model||triangles.empty()||triangles.size()>65535)return false;
    for(const auto& t:triangles)
    {
        G::V p[3];
        for(unsigned i=0;i<3;++i)for(unsigned axis=0;axis<3;++axis)
        {p[i][axis]=float(t.points[i][axis]);if(!std::isfinite(p[i][axis])||std::fabs(p[i][axis])>=1e6)return false;}
        const auto n=G::Cross(G::Add(p[1],G::Scale(p[0],-1)),G::Add(p[2],G::Scale(p[0],-1)));
        if(G::Dot(n,n)<1e-20)return false;
    }
    failure={};if(!BuildSoup(*this,triangles,model)){poisoned=true;return false;}return true;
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
