#define NOMINMAX
#include <Windows.h>
#include "../src/Portal/PortalLocalEnvironment.h"
#include "../src/Portal/PortalStaticQueryOwner.h"
#include "../src/Portal/PortalBrushMetadata.h"
#include <cassert>
#include <cstdio>
#include <deque>
#include <stdexcept>
#include <thread>

namespace E = PortalLocalEnvironment;
namespace G = PortalGroupGeometry;
namespace N = PortalGroupNative;
namespace Q = PortalQueryComparisonPolicy;
struct FakeModel { std::uintptr_t table = 0x12345678; bool alive = true; };
struct FakeNative
{
    unsigned creates = 0, compiles = 0, destroys = 0, queries = 0;
    unsigned failCreate = 0;
    bool failRelease = false, failQuery = false;
    std::deque<FakeModel> models;
    std::function<void()> onQuery;
    Q::Vec origin{}, angles{};
    bool customTrace=false;
    Q::Trace trace;
};
struct Poly
{
    void* unused; const G::Vertex* vertices; const G::Line* lines;
    const G::Ref* refs; const G::Polygon* polygons;
    unsigned short nv, nl, nr, np;
};
void* __fastcall Create(void* self, void*, const Poly& poly)
{
    auto& f = *static_cast<FakeNative*>(self);
    assert(poly.nv == 8 && poly.np == 6);
    ++f.creates;
    return f.creates == f.failCreate ? nullptr : self;
}
void* __fastcall Compile(void* self, void*, void** convexes, int count)
{
    auto& f = *static_cast<FakeNative*>(self);
    assert(count == 1 && convexes[0] == self);
    ++f.compiles; f.models.emplace_back();
    return &f.models.back();
}
void __fastcall Destroy(void* self, void*, void* model)
{
    auto& f = *static_cast<FakeNative*>(self);
    auto& m = *static_cast<FakeModel*>(model);
    assert(m.alive); ++f.destroys;
    if (f.failRelease) RaiseException(0xe0424244, 0, 0, nullptr);
    m.alive = false;
}
void __fastcall Trace(void* self, void*, const Q::Ray&, void* model,
    const Q::Vec& origin, const Q::Vec& angles, void* out)
{
    auto& f = *static_cast<FakeNative*>(self);
    auto& m = *static_cast<FakeModel*>(model);
    assert(m.alive); ++f.queries;
    f.origin=origin; f.angles=angles;
    if (f.failQuery) RaiseException(0xe0424245, 0, 0, nullptr);
    if (f.onQuery) f.onQuery();
    assert(m.alive && "retirement must wait until the native query returns");
    auto& trace = *static_cast<Q::Trace*>(out);
    trace.fraction = .25f; trace.contents = 1; trace.normal[2]=1;
    if(f.customTrace)trace=f.trace;
}
N::Adapter Adapter(FakeNative& f)
{
    N::Adapter a; a.api = &f; a.modelVtable = 0x12345678;
    a.create = reinterpret_cast<void*>(&Create); a.compile = reinterpret_cast<void*>(&Compile);
    a.destroy = reinterpret_cast<void*>(&Destroy); a.trace = reinterpret_cast<void*>(&Trace);
    return a;
}
E::Snapshot Fixture(unsigned pair = 1)
{
    E::Snapshot s; s.version = {1, pair}; s.mapName = "synthetic-empty-world";
    s.calibrated = true; s.completeKinds = {E::AllStatic, E::AllStatic};
    s.aperture = {PortalApertureQuery::Rectangle(2, 3), PortalApertureQuery::Rectangle(2, 3)};
    s.render[1].center = s.collision[1].center = {100, 0, 0};
    s.models[G::World].pieces.push_back(G::Box({-1, -1, -1}, {1, 1, 1}));
    return s;
}
Q::Ray Ray()
{
    Q::Ray ray{}; ray.start[0] = 4; ray.delta[0] = -8;
    ray.swept = 1; ray.isRay = 1; return ray;
}
static bool Save(const E::Snapshot&) { return true; }

int main()
{
    {
        FakeNative f;E::Environment env(Adapter(f));auto input=Fixture();input.models.resize(8);
        for(unsigned i:{1u,2u,3u,4u,7u})input.models[i]=input.models[0];
        assert(env.Prepare(input,Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
        for(unsigned model:{0u,1u,2u,3u,4u,7u})for(unsigned flag:{0u,1u}){
            auto ray=Ray();ray.extents[0]=.0002f;ray.extents[1]=.0004f;ray.extents[2]=.0006f;ray.isRay=static_cast<unsigned char>(flag);
            const auto original=ray;Q::Trace out;out.fraction=.9f;
            const auto status=env.QueryModelAt({1,1},model,ray,{},{},out);
            if(status!=(flag?E::Status::VolumeUnavailable:E::Status::InvalidQuery)||f.queries||out.fraction!=.9f||std::memcmp(&original,&ray,sizeof(ray)))
                {std::puts("FAIL: nonzero tiny static/generated model reached native point query");return 1;}
        }
        assert(env.CurrentPhase()==E::Phase::Ready&&!env.LastReport().queryFailed);
        Q::Trace out;assert(env.QueryModel({1,1},0,Ray(),out)==E::Status::Ok);
        auto hull=Ray();hull.isRay=0;hull.extents[0]=1;
        assert(env.QueryModel({1,1},0,hull,out)==E::Status::Ok&&f.queries==2);
        assert(env.Retire()==E::Status::Ok&&f.destroys==6);
    }
    {
        FakeNative f; E::Environment env(Adapter(f)); auto input = Fixture();
        bool saved = false;
        assert(env.Prepare(input, [&](const E::Snapshot& copy) {
            assert(f.creates == 0 && copy.version.pair == 1);
            saved = true; input.models[G::World].pieces.clear(); return true;
        }) == E::Status::Ok);
        assert(saved && env.CurrentPhase() == E::Phase::Prepared && f.creates == 1);
        auto description = env.Describe({1, 1});
        assert(description && description->models[G::World].pieces.size() == 1);
        Q::Trace out{}; out.fraction = .9f;
        assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::Inactive && out.fraction == .9f);
        assert(env.Publish({1, 1}) == E::Status::Ok);
        assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::Ok && out.fraction == .25f);
        assert(env.Retire() == E::Status::Ok && f.destroys == 1);
        assert(description->models[G::World].pieces.size() == 1); // immutable values survive; models do not
        assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::Inactive && f.queries == 1);
    }
    {
        FakeNative f; E::Environment env(Adapter(f));
        assert(env.Prepare(Fixture(), [](const E::Snapshot&) { return false; }) == E::Status::SnapshotFailed);
        assert(f.creates == 0 && env.CurrentPhase() == E::Phase::Empty);
        assert(env.Prepare(Fixture(), Save) == E::Status::Ok);
        assert(env.Publish({1, 2}) == E::Status::StaleVersion);
        assert(env.Publish({1, 1}) == E::Status::Ok);
        Q::Trace out{}; out.fraction = .9f;
        assert(env.QueryModel({1, 2}, G::World, Ray(), out) == E::Status::StaleVersion && out.fraction == .9f);
        assert(env.Retire() == E::Status::Ok);
        assert(env.Prepare(Fixture(), Save) == E::Status::StaleVersion); // published generation cannot be reused
        assert(env.Prepare(Fixture(2), Save) == E::Status::Ok);
        assert(env.Publish({1, 2}) == E::Status::Ok);
        assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::StaleVersion);
    }
    {
        FakeNative f; E::Environment env(Adapter(f)); auto input = Fixture();
        input.calibrated = false;
        assert(env.Prepare(input, Save) == E::Status::Ok);
        assert(env.Publish({1, 1}) == E::Status::Uncalibrated && f.queries == 0);
        assert(env.Retire() == E::Status::Ok);
        input.calibrated = true; input.completeKinds[1] = E::Brushes;
        assert(env.Prepare(input, Save) == E::Status::Ok);
        assert(env.Publish({1, 1}) == E::Status::MissingGeometry);
        assert(env.Retire() == E::Status::Ok && f.destroys == 2);
    }
    {
        FakeNative f; E::Environment env(Adapter(f));
        assert(env.Prepare(Fixture(), Save) == E::Status::Ok && env.Publish({1, 1}) == E::Status::Ok);
        f.onQuery = [&] { assert(env.Retire() == E::Status::Pending && f.destroys == 0); };
        Q::Trace out{}; out.fraction = .9f;
        assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::Inactive);
        assert(out.fraction == .9f && f.destroys == 1 && env.CurrentPhase() == E::Phase::Empty);
    }
    {
        FakeNative f; E::Environment env(Adapter(f));
        assert(env.Prepare(Fixture(), [&](const E::Snapshot&) {
            assert(env.Retire() == E::Status::Pending); return true;
        }) == E::Status::Inactive);
        assert(f.creates == 0 && env.CurrentPhase() == E::Phase::Empty);
    }
    {
        FakeNative f; f.failCreate = 2; E::Environment env(Adapter(f)); auto input = Fixture();
        input.models[G::Wall] = input.models[G::World];
        assert(env.Prepare(input, Save) == E::Status::NativeFailed);
        assert(env.CurrentPhase() == E::Phase::Poisoned && f.destroys == 0);
        const auto first = env.LastReport().firstFailure;
        assert(first.stage == N::FailureStage::CreateConvex && env.LastReport().failedGroup == G::Wall);
        assert(env.LastReport().created == 1 && env.LastReport().retained[G::World] != 0);
        assert(env.Prepare(Fixture(2), Save) == E::Status::NativeFailed && f.creates == 2);
        assert(env.Retire() == E::Status::NativeFailed && f.destroys == 0);
        assert(env.LastReport().firstFailure.stage == first.stage);
    }
    {
        FakeNative f; E::Environment env(Adapter(f));
        assert(env.Prepare(Fixture(), Save) == E::Status::Ok);
        f.failRelease = true;
        assert(env.Retire() == E::Status::NativeFailed);
        assert(env.CurrentPhase() == E::Phase::Poisoned && env.LastReport().destroyed == 0);
        assert(env.LastReport().releaseFailures[G::World].stage == N::FailureStage::ReleaseModel);
        assert(env.Retire() == E::Status::NativeFailed && f.destroys == 1);
    }
    {
        FakeNative f; E::Environment env(Adapter(f)); auto input = Fixture();
        input.version.map = 0;
        assert(env.Prepare(input, Save) == E::Status::InvalidInput && f.creates == 0);
        input = Fixture(); input.aperture[0] = {};
        assert(env.Prepare(input, Save) == E::Status::InvalidInput && f.creates == 0);
        assert(env.Prepare(Fixture(), Save) == E::Status::Ok && env.Publish({1, 1}) == E::Status::Ok);
        Q::Trace out{}; out.fraction = .9f;
        auto invalid = Ray(); invalid.axis = 1;
        assert(env.QueryModel({1, 1}, G::World, invalid, out) == E::Status::InvalidQuery);
        assert(env.QueryModel({1, 1}, G::Count, Ray(), out) == E::Status::InvalidQuery);
        assert(env.QueryModel({1, 1}, G::Remote, Ray(), out) == E::Status::EmptyModel);
        assert(out.fraction == .9f && f.queries == 0);
        std::thread other([&] {
            assert(env.Retire() == E::Status::WrongThread);
            assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::WrongThread);
        }); other.join();
        assert(env.CurrentPhase() == E::Phase::Ready && f.destroys == 0);
    }
    {
        FakeNative f; E::Environment env(Adapter(f));
        assert(env.Prepare(Fixture(), [](const E::Snapshot&) -> bool {
            throw std::runtime_error("snapshot write failed");
        }) == E::Status::SnapshotFailed);
        assert(f.creates == 0 && env.CurrentPhase() == E::Phase::Empty);
        assert(env.Prepare(Fixture(), Save) == E::Status::Ok && env.Publish({1, 1}) == E::Status::Ok);
        f.failQuery = true;
        Q::Trace out{}; out.fraction = .9f;
        assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::NativeFailed);
        assert(out.fraction == .9f && env.CurrentPhase() == E::Phase::Poisoned);
        assert(env.LastReport().queryFailed && env.LastReport().retained[G::World] != 0 && f.destroys == 0);
        assert(env.QueryModel({1, 1}, G::World, Ray(), out) == E::Status::NativeFailed && f.queries == 1);
    }
    {
        // A failed Release is still a retained resource when the adapter did
        // not itself set poisoned (e.g. a missing destruction capability).
        FakeNative f; auto native = Adapter(f); native.destroy = nullptr;
        E::Environment env(native);
        assert(env.Prepare(Fixture(), Save) == E::Status::Ok);
        assert(env.Retire() == E::Status::NativeFailed);
        assert(env.CurrentPhase() == E::Phase::Poisoned && env.LastReport().retained[G::World] != 0);
        assert(env.Prepare(Fixture(2), Save) == E::Status::NativeFailed && f.creates == 1);
    }
    {
        FakeNative f;
        {
            E::Environment env(Adapter(f));
            assert(env.Prepare(Fixture(), Save) == E::Status::Ok);
            assert(env.LastReport().retained[G::World] != 0);
        }
        assert(f.destroys == 1 && !f.models.front().alive);
    }
    {
        FakeNative f; E::Environment env(Adapter(f)); auto input=Fixture();
        input.models.resize(8); input.models[7]=input.models[G::World];
        assert(env.Prepare(input,Save)==E::Status::Ok && f.compiles==2);
        assert(env.LastReport().retained.size()==8 && env.LastReport().retained[7]);
        assert(env.Publish({1,1})==E::Status::Ok); Q::Trace out;
        assert(env.QueryModelAt({1,1},7,Ray(),{12,34,56},{37,63,51},out)==E::Status::Ok);
        assert(out.fraction==.25f && f.origin.z==56 && f.angles.y==63);
        f.onQuery=[&]{assert(env.Retire()==E::Status::Pending && !f.destroys);};
        assert(env.QueryModelAt({1,1},7,Ray(),{},{},out)==E::Status::Inactive);
        assert(f.destroys==2 && env.LastReport().destroyed==2);
    }
    {
        FakeNative f; f.failCreate=2; E::Environment env(Adapter(f)); auto input=Fixture();
        input.models.resize(8); input.models[7]=input.models[G::World];
        assert(env.Prepare(input,Save)==E::Status::NativeFailed);
        assert(env.CurrentPhase()==E::Phase::Poisoned && env.LastReport().failedGroup==7);
        assert(env.LastReport().retained.size()==8 && env.LastReport().retained[G::World]);
        assert(env.Retire()==E::Status::NativeFailed && f.destroys==0);
    }
    {
        FakeNative f; E::Environment env(Adapter(f)); auto input=Fixture(); input.models.resize(2049);
        assert(env.Prepare(input,Save)==E::Status::InvalidInput && !f.creates);
    }
    {
        namespace O=PortalStaticQueryOwner; namespace S=PortalStaticQuery;
        auto input=Fixture(); input.models.resize(8); input.models[7]=input.models[G::World];
        S::Scene scene; scene.version={1,1}; scene.calibrated=true;
        scene.collision=input.collision; scene.aperture=input.aperture;
        for(auto& coverage:scene.coverage)coverage={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
        S::Item hole; hole.model=G::World; hole.group=G::Hole; hole.kind=S::Kind::Guide;
        S::Item prop; prop.model=7; prop.group=G::Remote; prop.kind=S::Kind::Prop;
        prop.sourceIndex=15; prop.contentsKnown=true; prop.contents=1; prop.surfaces={{true,"studio",17,0,0}};
        scene.items={hole,prop};
        FakeNative f; O::Owner owner(Adapter(f));
        assert(owner.Prepare(input,scene,[&](const E::Snapshot& copy,const S::Scene& saved){
            assert(!f.creates && copy.models.size()==8 && saved.items[1].surfaces[0].props==17);
            assert(saved.items[1].querySpace&&copy.models[7].pieces[0].vertices[0].x>=99);
            assert(!scene.items[1].querySpace&&input.models[7].pieces[0].vertices[0].x<=1);
            scene.items[1].surfaces[0].props=99; return true;
        })==E::Status::Ok);
        assert(owner.Publish({1,1})==E::Status::Ok);
        S::Request request; request.version={1,1};request.mask=1;request.world={S::P::Domain::Client,1,1234};request.ray=Ray();
        std::thread foreign([&]{assert(owner.Query(request).status==S::Status::Unavailable);
            assert(owner.Prepare(input,scene,{})==E::Status::WrongThread);});foreign.join();assert(!f.queries);
        auto result=owner.Query(request);assert(result.status==S::Status::CompleteStatic && result.trace.surfaceProps==17);
        assert(result.trace.hitbox==16 && result.trace.entity==1234 && f.origin.x==0 && f.angles.y==0);
        const auto queries=f.queries;auto tiny=request;tiny.ray.extents[0]=.0004f;
        assert(owner.Query(tiny).status==S::Status::Unavailable&&f.queries==queries&&!owner.LastReport().queryFailed);
        assert(owner.Query(request).status==S::Status::CompleteStatic); // ordinary point stays available
        request.type=S::TraceType::FilterProps; O::Callbacks callbacks;
        callbacks.prop=[&](const S::Item&,Q::Word){assert(owner.Retire()==E::Status::Ok);return S::Filter::Allow;};
        result=owner.Query(request,callbacks);
        assert(result.status==S::Status::Stale && f.destroys==2 && owner.LastReport().destroyed==2);
        scene.items[1].surfaces[0].props=17;scene.version.pair=2;
        assert(owner.Prepare(input,scene,[](const E::Snapshot&,const S::Scene&){return true;})==E::Status::InvalidInput);
        scene.version.pair=1;input.models[7].origin.x=1;
        assert(owner.Prepare(input,scene,[](const E::Snapshot&,const S::Scene&){return true;})==E::Status::InvalidInput);
    }
    {
        namespace O=PortalStaticQueryOwner;namespace S=PortalStaticQuery;namespace B=PortalBrushMetadata;
        auto input=Fixture();input.models.resize(8);input.models[7].pieces={G::Box({-1,-1,-1},{1,1,1},0)};
        B::Brush brush;brush.complete=true;brush.map=1;brush.index=0;brush.contents=1;
        for(unsigned i=0;i<6;++i)brush.faces.push_back({input.models[7].pieces[0].planes[i],std::uint16_t(i),false,{true,"fixture",std::uint16_t(10+i),0,0}});
        S::Scene scene;scene.version={1,1};scene.calibrated=true;scene.collision=input.collision;scene.aperture=input.aperture;
        for(auto& c:scene.coverage)c={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
        S::Item hole;hole.model=G::World;hole.group=G::Hole;hole.kind=S::Kind::Guide;
        S::Item wall;wall.model=7;assert(B::Bind(brush,input.models[7].pieces,nullptr,wall));scene.items={hole,wall};
        FakeNative f;O::Owner owner(Adapter(f));
        auto bad=scene;bad.items[1].surfaceMap=2;
        auto save=[](const E::Snapshot&,const S::Scene&){return true;};
        assert(owner.Prepare(input,bad,save)==E::Status::InvalidInput&&!f.creates);
        bad=scene;bad.items[1].faces[0].pop_back();assert(owner.Prepare(input,bad,save)==E::Status::InvalidInput&&!f.creates);
        assert(owner.Prepare(input,scene,[&](const E::Snapshot&,const S::Scene& saved){
            assert(saved.items[1].faces.size()==1&&!f.creates);scene.items[1].faces[0][4].surface=0;return true;
        })==E::Status::Ok&&owner.Publish({1,1})==E::Status::Ok);
        S::Request r;r.version={1,1};r.world={S::P::Domain::Client,1,1234};r.mask=1;
        r.ray.start[2]=4;r.ray.delta[2]=-12;r.ray.isRay=1;r.ray.swept=1;
        O::Callbacks callback;callback.surface=[](const S::Item&,const Q::Trace&){return 0;};
        const auto hit=owner.Query(r,callback);assert(hit.status==S::Status::CompleteStatic&&hit.trace.surfaceProps==14);
        f.customTrace=true;f.trace.startsolid=1;f.trace.fraction=0;
        assert(owner.Query(r,callback).status==S::Status::Unavailable); // cannot override unresolved native overlap
        f.trace={}; // Native miss contradicts a source-backed segment through this box.
        assert(owner.Query(r,callback).status==S::Status::Unavailable);
        auto clear=r;clear.ray.start[0]=100;assert(owner.Query(clear,callback).status==S::Status::CompleteStatic);
        auto hull=r;hull.ray.isRay=0;hull.ray.extents[0]=1;hull.ray.extents[1]=2;hull.ray.extents[2]=3;
        assert(owner.Query(hull,callback).status==S::Status::Unavailable);
        assert(owner.Retire()==E::Status::Ok&&f.destroys==2);
        assert(owner.Query(r).status==S::Status::Unavailable);
        input.version.pair=scene.version.pair=r.version.pair=2;
        for(auto& face:brush.faces)face.surface={true,"uniform-fixture",17,0,0};
        assert(B::Bind(brush,input.models[7].pieces,nullptr,scene.items[1]));
        assert(scene.items[1].surfaces.size()==1);
        f.trace.startsolid=1;f.trace.fraction=0;
        assert(owner.Prepare(input,scene,save)==E::Status::Ok&&owner.Publish({1,2})==E::Status::Ok);
        assert(owner.Query(r,callback).status==S::Status::Unavailable);
        assert(owner.Retire()==E::Status::Ok&&f.destroys==4);
    }
    std::puts("PortalLocalEnvironment: 17 ownership/publication/query integration groups passed");
}
