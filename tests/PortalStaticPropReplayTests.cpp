#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include "../src/Portal/PortalStaticNative.h"
#include "../src/Portal/PortalStaticGeometry.h"
#include "../src/Portal/PortalStaticMetadata.h"
namespace N=PortalGroupNative; namespace S=PortalStaticNative; namespace G=PortalGroupGeometry; namespace Q=PortalQueryComparisonPolicy;
template<class T,std::size_t Count> void CopyWords(std::vector<T>& out,const unsigned (&words)[Count])
{static_assert(sizeof(words)%sizeof(T)==0,"whole native elements");out.resize(sizeof(words)/sizeof(T));std::memcpy(out.data(),words,sizeof(words));}
#include "static_prop_fixture.h"
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m && GetModuleFileNameW(m,actual,2048) && !_wcsicmp(expected,actual);}
int wmain(int argc,wchar_t** argv)
{
    if(argc!=3)return 1;SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!Loaded(module,argv[1],L"vphysics.dll") || !Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll") || !Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"))return 2;
    if(GetModuleHandleW(L"engine.dll") || GetModuleHandleW(L"client.dll") || GetModuleHandleW(L"server.dll"))return 3;
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));
    const auto base=reinterpret_cast<std::uintptr_t>(module);void* api=factory?factory("VPhysicsCollision007",nullptr):nullptr;
    S::Extractor extractor;N::Adapter native;assert(extractor.Bind(api,base) && native.Bind(api,base));
    const auto pieces=LoadProp();auto transformed=pieces;
    const auto rotation=G::Rotation({kPropAngles.x,kPropAngles.y,kPropAngles.z});
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)assert(std::fabs(rotation.row[i][j]-kPropRotation.row[i][j])<1e-6);
    for(auto& p:transformed)assert(PortalStaticGeometry::TransformConvex(p,kPropRotation,kPropOrigin,p));
    G::V low{1e30,1e30,1e30},high{-1e30,-1e30,-1e30};
    for(const auto& p:transformed)for(auto point:p.points)for(unsigned i=0;i<3;++i){low[i]=std::min(low[i],point[i]);high[i]=std::max(high[i],point[i]);}
    const Q::Vec origin{float(kPropOrigin.x),float(kPropOrigin.y),float(kPropOrigin.z)};
    void* local=nullptr;void* world=nullptr;void* recopied=nullptr;
    assert(native.Build(pieces,local) && native.Build(transformed,world));
    std::vector<G::Piece> copy;assert(extractor.Copy(local,copy) && copy.size()==pieces.size());assert(native.Build(copy,recopied));
    unsigned queries=0,hits=0,misses=0,overlaps=0,mismatches=0;float maxFractionError=0,maxNormalError=0;
    namespace P=PortalStaticMetadata;
    const P::Properties properties{kMetadataKnown,kPropContents,static_cast<std::uint16_t>(kPropSurface),"capture-fixture"};
    unsigned attributed=0,attributedOverlap=0,upwardNormalHits=0;
    // Offline identity tokens are deliberately synthetic. No captured address is
    // a valid world entity, and no live entity lookup/consumer is tested here.
    const P::WorldBinding binding{P::Domain::Client,1,0x12345000};
    if(kMetadataKnown){assert(kPropContents==1 && kPropSurface==17 && kPropIndex==15);
        assert(P::CheckMask(properties,1)==P::Eligibility::Included);
        assert(P::CheckMask(properties,2)==P::Eligibility::Excluded);}
    FILE* log=nullptr;assert(!_wfopen_s(&log,argv[2],L"wb"));
    auto compare=[&](const Q::Ray& ray)
    {
        Q::Trace a,b,c;assert(native.Query(ray,local,origin,kPropAngles,a));assert(native.Query(ray,world,{}, {},b));assert(native.Query(ray,recopied,origin,kPropAngles,c));++queries;
        if(a.startsolid || a.allsolid)++overlaps;else if(a.fraction<1)++hits;else ++misses;
        if(kMetadataKnown)
        {
            auto result=P::Attribute(properties,1,{1,kPropIndex},P::Domain::Client,1,binding,a);
            const bool hit=a.fraction<1 || a.startsolid || a.allsolid;
            assert(result.status==(hit?P::Status::Attributed:P::Status::Miss));
            assert(result.trace.fraction==a.fraction && result.trace.startsolid==a.startsolid && result.trace.allsolid==a.allsolid);
            assert(!std::memcmp(result.trace.normal,a.normal,sizeof(a.normal)) && !std::memcmp(result.trace.end,a.end,sizeof(a.end)));
            if(hit){++attributed;assert(result.trace.contents==1 && result.trace.surfaceProps==17);
                assert(result.trace.entity==binding.entity && result.trace.hitbox==16 && result.trace.surface==0);
                assert(!std::strcmp(result.surfaceName,"**studio**"));
                if(a.startsolid || a.allsolid)++attributedOverlap;
                else if(a.normal[2]>.7f)++upwardNormalHits;
            }else assert(!result.trace.entity && !result.trace.contents && !result.trace.hitbox);
        }
        const float fractionError=std::fabs(a.fraction-b.fraction);maxFractionError=std::max(maxFractionError,fractionError);
        float normalError=0;if(a.fraction<1 && !a.startsolid && !a.allsolid && b.fraction<1 && !b.startsolid && !b.allsolid)
            for(unsigned i=0;i<3;++i)normalError=std::max(normalError,std::fabs(a.normal[i]-b.normal[i]));
        maxNormalError=std::max(maxNormalError,normalError);
        const bool mismatch=fractionError>1e-4 || normalError>1e-3 || a.startsolid!=b.startsolid || a.allsolid!=b.allsolid
            || std::fabs(a.fraction-c.fraction)>1e-5 || a.startsolid!=c.startsolid || a.allsolid!=c.allsolid;
        if(mismatch){++mismatches;fprintf(log,"{\"query\":%u,\"fraction\":[%.9g,%.9g,%.9g],\"normalError\":%.9g,\"startsolid\":[%u,%u,%u],\"allsolid\":[%u,%u,%u]}\n",queries,a.fraction,b.fraction,c.fraction,normalError,a.startsolid,b.startsolid,c.startsolid,a.allsolid,b.allsolid,c.allsolid);}
    };
    for(unsigned axis=0;axis<3;++axis)for(unsigned shape=0;shape<2;++shape)for(unsigned u=0;u<=10;++u)for(unsigned v=0;v<=10;++v)
    {
        const unsigned a=(axis+1)%3,b=(axis+2)%3;Q::Ray ray;
        ray.start[axis]=float(low[axis]-80);ray.delta[axis]=float(high[axis]-low[axis]+160);
        ray.start[a]=float(low[a]-40+(high[a]-low[a]+80)*u/10);ray.start[b]=float(low[b]-40+(high[b]-low[b]+80)*v/10);
        ray.extents[0]=shape?16.0f:4.0f;ray.extents[1]=shape?16.0f:6.0f;ray.extents[2]=shape?36.0f:8.0f;ray.swept=1;
        compare(ray);
    }
    // Downward sweeps exercise actual upward-facing prop hits. This is geometry
    // plus metadata evidence, not execution of the game's Ground helper.
    if(kMetadataKnown)for(unsigned u=0;u<=10;++u)for(unsigned v=0;v<=10;++v)
    {
        Q::Ray ray;ray.start[0]=float(low.x-40+(high.x-low.x+80)*u/10);
        ray.start[1]=float(low.y-40+(high.y-low.y+80)*v/10);ray.start[2]=float(high.z+80);
        ray.delta[2]=float(low.z-high.z-160);ray.extents[0]=16;ray.extents[1]=16;ray.extents[2]=36;ray.swept=1;compare(ray);
    }
    // Occupancy requests are stationary hulls, not rays. Cover each actual
    // convex interior, as well as a clear position outside the complete prop.
    for(const auto& p:transformed)
    {
        G::V center{};for(auto point:p.points)center=G::Add(center,point);center=G::Scale(center,1.0/p.points.size());
        Q::Ray ray;for(unsigned i=0;i<3;++i){ray.start[i]=float(center[i]);ray.extents[i]=2;}compare(ray);
    }
    {Q::Ray ray;for(unsigned i=0;i<3;++i){ray.start[i]=float(high[i]+100);ray.extents[i]=2;}compare(ray);}
    assert(native.Release(local) && native.Release(world) && native.Release(recopied));
    fprintf(log,"{\"inputSha\":\"%s\",\"queries\":%u,\"hits\":%u,\"misses\":%u,\"overlaps\":%u,\"mismatches\":%u,\"maxFractionError\":%.9g,\"maxNormalError\":%.9g,\"modelsCreated\":3,\"modelsReleased\":3,\"polyhedraCreated\":%u,\"polyhedraReleased\":%u,\"originalGameTraceOracle\":false,\"metadataCertified\":false,\"movementPublished\":false}\n",kInputSha,queries,hits,misses,overlaps,mismatches,maxFractionError,maxNormalError,extractor.created,extractor.released);
    if(kMetadataKnown){assert(attributed==hits+overlaps && attributedOverlap==overlaps && upwardNormalHits);
        fprintf(log,"{\"metadataObserved\":true,\"contents\":%u,\"surfaceProps\":%u,\"propIndex\":%u,\"attributedHits\":%u,\"attributedOverlaps\":%u,\"upwardNormalHits\":%u,\"worldBinding\":\"synthetic-offline-token\",\"gameConsumerExecuted\":false}\n",kPropContents,kPropSurface,kPropIndex,attributed,attributedOverlap,upwardNormalHits);}
    assert(fclose(log)==0);assert(hits && misses && overlaps && !extractor.poisoned && extractor.created==extractor.released);
    std::printf("Captured prop: %u hull/position queries, %u hits/%u misses/%u overlaps, %u mismatches; 3/3 models, %u/%u polyhedra.\n",queries,hits,misses,overlaps,mismatches,extractor.created,extractor.released);
    return mismatches?4:0;
}
