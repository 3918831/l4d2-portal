#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cstdio>
#include "../src/Portal/PortalGroupNative.h"
#include "../src/Portal/PortalGroupPreparation.h"
#include "../src/Portal/PortalMovementProbeFingerprint.h"
#include "../src/Portal/PortalPhysicsProbeFingerprint.h"
namespace N=PortalGroupNative;namespace G=PortalGroupGeometry;
struct Poly {void* unused;const G::Vertex* vertices;const G::Line* lines;const G::Ref* refs;const G::Polygon* polygons;unsigned short nv,nl,nr,np;};
unsigned creates=0,compiles=0,destroys=0,failAt=0,mode=0;
std::uintptr_t model=0x12345678;
void* __fastcall Create(void*,void*,const Poly& p)
{
    ++creates;assert(p.nv>=4 && p.np>=4);
    if(creates==failAt){if(mode==2)RaiseException(0xe0424242,0,0,nullptr);return nullptr;}
    return reinterpret_cast<void*>(0x1000+creates*16);
}
void* __fastcall Compile(void*,void*,void** convexes,int count)
{++compiles;assert(count==2 && convexes[0] && convexes[1]);if(mode==3)return nullptr;if(mode==4)RaiseException(0xe0424243,0,0,nullptr);return &model;}
void __fastcall Destroy(void*,void*,void* value)
{++destroys;assert(value==&model);if(mode==6)RaiseException(0xe0424244,0,0,nullptr);}
N::Adapter Adapter()
{
    creates=compiles=destroys=failAt=mode=0;model=0x12345678;N::Adapter a;
    a.api=&a;a.create=reinterpret_cast<void*>(&Create);a.compile=reinterpret_cast<void*>(&Compile);
    a.destroy=reinterpret_cast<void*>(&Destroy);a.modelVtable=model;return a;
}
int main()
{
    auto pieces=std::vector<G::Piece>{G::Box({-1,-1,-1},{1,1,1}),G::Box({2,2,2},{3,3,3})};
    for(unsigned i=1;i<=2;i++)
    {
        auto a=Adapter();failAt=i;void* m=nullptr;assert(!a.Build(pieces,m));
        auto f=a.LastFailure();assert(f.stage==N::FailureStage::CreateConvex && f.reason==N::FailureReason::NullResult);
        assert(f.piece==i-1 && f.convexesCreated==i-1 && !f.ownershipKnown && a.poisoned);
        assert(creates==i && compiles==0 && destroys==0);
        assert(!a.Build(pieces,m) && creates==i); // poison never retries native
    }
    for(unsigned testMode=2;testMode<=5;testMode++)
    {
        auto a=Adapter();mode=testMode;if(mode==2)failAt=2;if(mode==5)model=7;
        void* m=nullptr;assert(!a.Build(pieces,m));const auto first=a.LastFailure();
        assert(a.poisoned && !first.ownershipKnown);
        if(mode==2)assert(first.stage==N::FailureStage::CreateConvex && first.exceptionCode==0xe0424242 && first.convexesCreated==1 && first.result==0);
        if(mode==3)assert(first.stage==N::FailureStage::CompileModel && first.reason==N::FailureReason::NullResult && first.convexesCreated==2);
        if(mode==4)assert(first.stage==N::FailureStage::CompileModel && first.exceptionCode==0xe0424243);
        if(mode==5)
        {
            assert(first.stage==N::FailureStage::ValidateModel && first.observedVtable==7 && first.expectedVtable==0x12345678);
            assert(!a.Release(m) && destroys==0 && m==&model);
            assert(a.LastFailure().reason==N::FailureReason::Poisoned && first.stage==N::FailureStage::ValidateModel);
        }
    }
    auto a=Adapter();void* m=nullptr;assert(a.Build(pieces,m) && creates==2 && compiles==1 && !a.poisoned);
    auto invalid=pieces;invalid[1].vertices.clear();void* other=nullptr;
    assert(!a.Build(invalid,other) && !a.poisoned && creates==2);
    const auto first=a.LastFailure();assert(first.stage==N::FailureStage::Precheck && first.piece==1 && first.ownershipKnown);
    mode=6;assert(!a.Release(m) && a.poisoned && destroys==1);
    assert(a.LastFailure().stage==N::FailureStage::ReleaseModel && a.LastFailure().exceptionCode==0xe0424244);
    assert(first.stage==N::FailureStage::Precheck);assert(!a.Release(m) && destroys==1);
    a=Adapter();m=nullptr;assert(a.Build(pieces,m));assert(a.Release(m) && m==nullptr && destroys==1);
    namespace P=PortalGroupPreparation;
    std::array<PortalGroupCapture::Model,G::Count> models{};models[0].pieces=pieces;
    unsigned made=0,failed=UINT32_MAX;N::Failure firstBuild;
    a=Adapter();unsigned writes=0;
    assert(!P::BuildAfterSnapshot(a,models,made,failed,firstBuild,[&](){++writes;return false;}));
    assert(writes==1 && creates==0 && compiles==0 && made==0 && failed==UINT32_MAX);
    assert(P::BuildAfterSnapshot(a,models,made,failed,firstBuild,[&](){++writes;return true;}));
    assert(writes==2 && creates==2 && compiles==1 && made==1);assert(a.Release(models[0].native));
    // Actual serializer + SHA readback; paths are this test's own output directory.
    const char* file="tests/obj/portal_preparation/input.jsonl";char digest[65]{};
    P::Input input{};input.build="test";input.map="test";input.attempt=7;input.generation=1;input.thread=1;
    for(unsigned i=0;i<3;++i)input.moduleSha[i]=PortalMovementProbeFingerprint::modules[i].sha;
    input.moduleSha[3]=PortalPhysicsProbeFingerprint::modules[1].sha;
    assert(P::SaveInput(file,input,models,digest) && std::strlen(digest)==64);
    char again[65]{};assert(P::HashFile(file,again) && !std::strcmp(digest,again));
    assert(!P::SaveInput("tests/obj/portal_preparation/missing/input.jsonl",input,models,digest));
    // Serialize a real first-failure + cleanup-exception pair through the same seam.
    a=Adapter();models[1].pieces=invalid;P::Receipt receipt{};
    assert(!P::BuildAfterSnapshot(a,models,receipt.created,receipt.failedGroup,receipt.firstFailure,[&](){return P::SaveInput(file,input,models,digest);}));
    assert(receipt.created==1 && receipt.failedGroup==1 && creates==2 && compiles==1);
    mode=6;auto& cleanup=receipt.cleanup[receipt.cleanupCount++];cleanup.group=0;
    cleanup.before=reinterpret_cast<std::uintptr_t>(models[0].native);cleanup.ok=a.Release(models[0].native);
    cleanup.after=reinterpret_cast<std::uintptr_t>(models[0].native);cleanup.failure=a.LastFailure();
    assert(!cleanup.ok && receipt.firstFailure.stage==N::FailureStage::Precheck);
    receipt.reason="native-build";receipt.restartRequired=a.poisoned;receipt.errors=1;
    assert(P::SaveReceipt("tests/obj/portal_preparation/receipt.json",file,digest,input,receipt,models));
    std::puts("PortalGroup preparation failure tests passed");
}
