#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <io.h>
#include "../src/Portal/PortalProductionEnvironment.h"
#include "../src/Portal/PortalProductionSnapshotLog.h"
#include "../src/Portal/PortalOrderedScene.h"

namespace V=PortalProductionEnvironment;
namespace N=PortalGroupNative;
namespace G=PortalGroupGeometry;
namespace Q=PortalQueryComparisonPolicy;
namespace O=PortalCandidateOrder;
namespace D=PortalDynamicQuery;
namespace S=D::S;
namespace P=PortalProductionSnapshot;
namespace L=PortalProductionInput;
namespace A=PortalParticipant;
namespace R=PortalParticipantQuery;
namespace E=PortalLocalEnvironment;

template<class T,std::size_t Count> void CopyWords(std::vector<T>& out,const unsigned (&words)[Count])
{static_assert(sizeof(words)%sizeof(T)==0);out.resize(sizeof(words)/sizeof(T));std::memcpy(out.data(),words,sizeof(words));}
#include "static_prop_fixture.h"

static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{
    wchar_t expected[2048],actual[2048];
    swprintf_s(expected,L"%s\\%s",bin,name);
    return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);
}
static bool Isolated()
{
    return !GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll");
}
static D::Hit Clear(const Q::Ray& ray)
{
    D::Hit out;
    for(unsigned k=0;k<3;++k)
    {
        out.trace.start[k]=ray.start[k]+ray.offset[k];
        out.trace.end[k]=out.trace.start[k]+ray.delta[k];
    }
    return out;
}
static void Write(FILE* f,const Q::Trace& t)
{
    unsigned words[21];static_assert(sizeof(words)==sizeof(t));std::memcpy(words,&t,sizeof(t));
    for(auto w:words)std::fprintf(f,",%u",w);
}
// Keep the previous vertical sweep as a control. In this second sweep the
// synthetic world ends at z=304, strictly above even the unclipped prop.
// Check the actual short and full models before comparing five candidate
// sequences. The rectangular collection here is controlled, not a live
// spatial partition or filter observation.
static void Wall(FILE* log,V::Environment& owner,A::Gate& gate,const A::Ticket& ticket,
                 const V::CurrentSource& current,R::Call call,O::Call id,const O::Prop& prop,
                 const S::PropRecord& record,unsigned mode,int x,int y,unsigned& count)
{
    auto& q=call.request;
    auto& ray=q.ray;
    ray.start[2]=420;ray.delta[2]=-640;
    assert(ray.offset[2]==-36&&ray.extents[2]==36&&record.bounds.maxs.z<303);
    auto shortened=call;shortened.request.ray.delta[2]=-80;
    auto shortResult=owner.Static(gate,ticket,shortened,{},current);
    auto control=owner.Static(gate,ticket,call,{},current);
    assert(shortResult.status==S::Status::CompleteStatic&&!shortResult.remoteRelevant&&
           shortResult.trace.fraction==1&&!shortResult.trace.entity);
    assert(control.status==S::Status::CompleteStatic&&!control.remoteRelevant&&control.trace.fraction>.125f);
    D::Composition::Finish(ray,control.trace);
    bool member=true;
    for(unsigned axis=0;axis<2;++axis)
        if(ray.start[axis]+ray.extents[axis]<record.bounds.mins[axis]||
           ray.start[axis]-ray.extents[axis]>record.bounds.maxs[axis])member=false;
    if(!member)assert(!control.trace.entity);
    const auto miss=Clear(ray);
    for(unsigned branch=0;branch<5;++branch)
    {
        const bool list=branch==1||branch==4,fallback=branch==2,deny=branch==4;
        const bool filtered=list||branch==3;
        const bool missing=branch==3&&member;
        const bool readProp=(list||member)&&!missing&&!deny;
        O::Observed o;O::Local l;
        o.call=id;auto& c=o.call;c.request=q;c.query=100000+2*++count;
        if(filtered)c.request.type=S::TraceType::FilterProps;
        o.route=list?O::Route::List:fallback?O::Route::Fallback:O::Route::Direct;
        if(list||fallback)
        {
            c.list=71;c.generation=8;
            c.bounds={{-2500,-2500,-1500},{1000,1000,1500}};
            if(fallback)c.bounds.mins[2]=256;
        }
        o.complete=true;o.entityRay=shortened.request.ray;
        o.world=Clear(shortened.request.ray);
        auto& t=o.world->trace;t.entity=q.world.entity;t.contents=1;t.fraction=.125f;t.normal[2]=1;
        o.world->surfaceName="controlled world";o.returned=o.world;
        l.call=c;l.complete=true;
        auto& path=l.path.emplace();path.call=c;path.complete=true;
        path.source=list?O::Collection::PreparedList:O::Collection::AlongRay;
        if(fallback)
        {
            path.parent=c.query;++path.call.query;++path.call.site;path.call.list=0;path.call.generation=0;
            o.fallback=O::NestedRay{path.parent,path.call};
        }
        if(list)
        {
            o.collected={prop};
            o.events={{prop,1,deny?O::Decision::Deny:O::Decision::Allow,!deny,{}}};
        }
        if(list||member){path.collected={prop};l.members={{prop,{}}};}
        const auto result=owner.Ordered(gate,ticket,call.kind,o,l,current);
        if(result.status!=(missing?O::Status::OriginalOnly:O::Status::Compared))
            std::fprintf(stderr,"wall branch=%u member=%u reason=%s\n",branch,unsigned(member),result.reason);
        assert(!std::memcmp(&result.original.trace,&t,sizeof(t))&&result.original.surfaceName==o.world->surfaceName);
        assert(result.added==unsigned(member&&!list)&&result.visits==unsigned(list));
        assert(result.clips==unsigned(readProp)&&result.staticQueries==(readProp&&mode!=2?3u:2u));
        if(missing)
            assert(result.status==O::Status::OriginalOnly&&!std::strcmp(result.reason,"missing-filter")&&
                   !result.local.trace.entity&&result.prop==UINT32_MAX);
        else
        {
            const auto& expected=deny?miss.trace:control.trace;
            assert(result.status==O::Status::Compared&&!std::memcmp(&result.local.trace,&expected,sizeof(expected)));
            if(expected.entity)
                assert(result.prop==15&&result.local.surfaceName==control.surfaceName&&result.local.trace.hitbox==16);
        }
        std::fprintf(log,"%u,%u,%d,%d,%u,%u,%u,%u,%u,%u,%u,%s",id.entry,mode,x,y,unsigned(member),branch,
            unsigned(result.status),result.visits,result.clips,result.added,result.staticQueries,result.reason);
        Write(log,shortResult.trace);Write(log,control.trace);Write(log,result.original.trace);
        Write(log,result.local.trace);std::fputc('\n',log);
    }
}
// The full entrance order can be identical while the independent exit
// changes the static result. Do not use that static result to authorize
// an ordered comparison without the linked inventory.
static void Linked(N::Adapter& native,const std::vector<G::Piece>& pieces,FILE* saved,FILE* rows,FILE* paired,FILE* mixed)
{
    unsigned created=0,destroyed=0,queries=0,hits[2]{};
    for(unsigned entry=0;entry<2;++entry)for(unsigned floor=0;floor<2;++floor)
    for(unsigned occupied=0;occupied<2;++occupied)
    {
        const auto generation=50+entry*4+floor*2+occupied;
        L::Context context;context.version={18,generation};context.thread=GetCurrentThreadId();
        context.mapName="linked-prop-15";
        P::Input input;input.version=context.version;input.mapName=context.mapName;
        input.settings={.1,-.01,-.5,500,-.01,1.01,.1};
        auto& entrance=context.render[entry];entrance.center={0,0,0};entrance.angles={floor?-90.:0.,0,0};
        auto& exit=context.render[entry^1];
        exit.center={kPropOrigin.x+144,kPropOrigin.y,8};exit.angles={0,180,0};
        for(unsigned side=0;side<2;++side)
        {
            auto& s=input.sides[side];
            s.coverage={S::All,{{-2500,-2500,-1500},{1000,1000,1500}}};
            s.calibration.status=PortalGeometryCalibration::Status::Ready;
            s.calibration.render=s.calibration.collision=context.render[side];
            s.calibration.observation.evidence=PortalGeometryCalibration::Evidence::ApertureOutline;
            s.calibration.observation.outline=PortalApertureQuery::Rectangle(32,54);
            s.generated={true,"guide",3,0,0};
            if(side!=entry&&occupied)s.props.push_back({15,{true,1,17,"fixture"},pieces});
        }
        L::Store store;assert(store.Publish(store.Begin(context),input));V::Environment owner(native);
        const V::CurrentSource current=[&](const L::Lease& lease){return store.Current(lease,context);};
        unsigned propItem=UINT32_MAX;
        const auto ready=owner.Select(store.Acquire(),entry,current,[&](const V::Binding&,const E::Snapshot& m,const S::Scene& scene){
            assert(scene.props[0].empty()&&scene.props[1].size()==occupied);
            if(occupied)
            {
                const auto& record=scene.props[1].front();propItem=record.item;
                assert(record.sourceIndex==15&&record.outputPieces==12&&record.bounds.maxs.x<exit.center.x-36);
                const auto& item=scene.items.at(propItem);
                assert(item.group==G::Remote&&item.kind==S::Kind::Prop&&item.querySpace);
            }
            return PortalProductionSnapshotLog::Write(saved,m,scene,entry)&&!std::fflush(saved)&&!_commit(_fileno(saved));
        });
        assert(ready==E::Status::Ok);
        const auto binding=owner.Bound().query;
        A::Gate gate;assert(gate.Bind(binding));
        for(unsigned side=0;side<2;++side)
        {
            const auto domain=side?A::Domain::Server:A::Domain::Client;
            const A::Key player{18,0x35001,domain};const A::Execution execution{generation*2+side,41,0};
            namespace H=PortalHostPrediction;
            namespace I=PortalClientInventory;
            I::Stream stream;I::Frame frame;
            H::Session host;H::Cycle cycle;
            if(!side)
            {
                assert(stream.Start(18,1,0x35001,{{0x2000,2,1},{0x35001,0x35,3},{0x806002,6,4}}));
                frame=stream.Finish(18,1,0x35001,{{0x2000,1,I::State::Active,1},{0x35001,3,I::State::Active,1},{0x6002,4,I::State::Active,1}});
                assert(frame.Current(18,0x35001,0x2000));
                cycle=host.Begin(H::Mode::Serial,18);assert(cycle.BeginNormal(frame));
            }
            H::CommandScope scope(cycle,gate,player,execution);
            const auto lease=store.Acquire();
            for(int y=-12;y<=12;y+=6)for(int z=-16;z<=16;z+=8)
            {
                R::Call call;call.kind=R::Kind::PlayerBBox;call.player=player;call.execution=execution;call.entrySide=entry;
                auto& q=call.request;q.domain=domain;q.version={18,binding.version.pair};q.world={domain,18,1234};q.mask=1;
                PortalQueryConsumers::Sweep sweep;
                if(floor){sweep.start={float(-z),float(y),60};sweep.end={float(-z),float(y),-260};}
                else {sweep.start={96,float(y),float(z-36)};sweep.end={-224,float(y),float(z-36)};}
                sweep.mins={-16,-16,0};sweep.maxs={16,16,72};
                assert(PortalQueryConsumers::MakeRay(sweep,q.ray));
                auto shortCall=call;shortCall.request.ray.delta[floor?2:0]=-40;
                const auto shortTrace=owner.Static(gate,scope.Get(),shortCall,{},current);
                const auto full=owner.Static(gate,scope.Get(),call,{},current);
                assert(shortTrace.status==S::Status::CompleteStatic&&!shortTrace.remoteRelevant&&!shortTrace.trace.entity);
                assert(full.status==S::Status::CompleteStatic&&full.remoteRelevant);
                if(full.trace.entity)
                {
                    assert(occupied&&full.selected==propItem&&full.trace.entity==1234&&full.trace.hitbox==16&&
                           full.trace.contents==1&&full.trace.surfaceProps==17&&full.trace.fraction>.125f);
                    ++hits[floor];
                }
                O::Observed o;O::Local l;auto& c=o.call;
                c.player=player.entityHandle;c.invocation=execution.invocation;c.command=41;c.query=++queries;
                c.filter=34;c.site=75;c.entry=entry;c.request=q;o.route=O::Route::Direct;
                o.complete=true;o.entityRay=shortCall.request.ray;o.world=Clear(*o.entityRay);
                auto& t=o.world->trace;t.entity=1234;t.contents=1;t.fraction=.125f;t.normal[floor?2:0]=1;
                o.world->surfaceName="controlled world";o.returned=o.world;
                l.complete=true;l.call=c;
                l.path=O::FullPath{c,0,O::Collection::AlongRay,true,{}};
                const auto r=owner.Ordered(gate,scope.Get(),call.kind,o,l,current);
                assert(r.status==O::Status::OriginalOnly&&!std::strcmp(r.reason,"ordered-exit-unavailable")&&
                       !r.local.trace.entity&&!r.clips&&r.staticQueries==1&&!std::memcmp(&t,&r.original.trace,sizeof(t)));
                std::fprintf(rows,"%u,%u,%u,%u,%d,%d,%u,%u,%s",entry,floor,occupied,side,y,z,shortTrace.queries,full.queries,r.reason);
                Write(rows,shortTrace.trace);Write(rows,full.trace);Write(rows,r.original.trace);
                std::fputc('\n',rows);
                if(paired)
                {
                    O::ExitRead proof;
                    auto& path=proof.path;
                    path.call=c;path.side=entry^1;path.collision={entrance,exit};
                    path.complete=true;
                    assert(D::SweepBounds(q.ray,G::Link(exit,entrance),path.bounds));
                    const O::Prop prop{15,115,215};
                    if(occupied)
                    {
                        path.collected={prop};
                        path.members={{prop,{},{},{}}};
                    }
                    if(!side)proof.client=O::ClientExit{frame,scope.Exit(),0x2000};
                    unsigned scans=0;
                    proof.current=[&]{return store.Current(lease,context);};
                    proof.scan=[&](const O::Box& box,O::ExitScan& out){
                        ++scans;
                        for(unsigned k=0;k<3;++k)
                            assert(box.mins[k]==path.bounds.mins[k]&&box.maxs[k]==path.bounds.maxs[k]);
                        if(occupied)out.members.push_back(prop);
                        return true;
                    };
                    l.remoteRelevant=true;
                    const auto result=owner.Ordered(gate,scope.Get(),call.kind,o,l,current,&proof);
                    if(result.status!=O::Status::Compared)std::fprintf(stderr,"linked %u: %s\n",queries,result.reason);
                    assert(result.status==O::Status::Compared&&scans==2&&result.clips==occupied&&
                        result.exitClips==occupied&&result.staticQueries==full.queries&&
                        result.selectedEntry==(full.trace.entity?(entry^1):UINT32_MAX)&&
                        result.prop==(full.trace.entity?15u:UINT32_MAX)&&full.surfaceName==result.local.surfaceName&&
                        !std::memcmp(&t,&result.original.trace,sizeof(t))&&
                        !std::memcmp(&full.trace,&result.local.trace,sizeof(t)));
                    std::fprintf(paired,"%u,%u,%u,%u,%d,%d,%u,%u,%u,%u,%u",entry,floor,occupied,side,y,z,scans,
                        result.staticQueries,result.exitClips,result.selectedEntry,result.prop);
                    Write(paired,result.original.trace);Write(paired,result.local.trace);std::fputc('\n',paired);
                    if(!mixed||!occupied)continue;
                    // A controlled obstacle catches the outside of the player,
                    // never the center line. Only the prop uses native geometry.
                    const auto transform=G::Link(entrance,exit);
                    O::Actor actor;
                    actor.partition={{18,side?0x806002u:0x6002u,domain},55,66};
                    actor.trace=actor.partition;
                    if(!side){actor.trace.token=56;actor.trace.primary=67;}
                    for(unsigned mode=0;mode<3;++mode)
                    {
                        const double x=mode==1?-168.:-40.;
                        const G::V lo=G::Add(exit.center,{x-4,y+12.,z-4.});
                        const G::V hi=G::Add(exit.center,{x,y+14.,z+4.});
                        const D::Box box{{lo,hi},transform};
                        Q::Ray center=q.ray;center.isRay=1;
                        for(unsigned k=0;k<3;++k)
                        {
                            center.extents[k]=center.offset[k]=0;
                            assert(path.bounds.mins[k]<=lo[k]&&path.bounds.maxs[k]>=hi[k]);
                        }
                        D::Hit contact;Q::Trace point,shortBox;
                        assert(D::TraceBoxGeometry(box,center,point)&&point.fraction==1);
                        assert(D::TraceBoxGeometry(box,shortCall.request.ray,shortBox)&&shortBox.fraction==1);
                        assert(D::TraceBoxGeometry(box,q.ray,contact.trace));
                        const float expected=float((96.-x-(floor?36:16)-.03125)/320.);
                        assert(contact.trace.fraction==expected&&!contact.trace.startsolid);
                        contact.trace.entity=unsigned(actor.trace.token);contact.surfaceName="controlled box";
                        auto withActor=proof;
                        auto& both=withActor.path;
                        both.collected={actor,prop};
                        O::ExitMember member{actor,{},{},{}};
                        if(mode!=2){member.full=contact;member.clipRay=q.ray;member.modelToQuery=transform;}
                        both.members.push_back(member);
                        both.decisions={{actor,1,mode==2?O::Decision::Deny:O::Decision::Allow}};
                        scans=0;
                        withActor.scan=[&](const O::Box&,O::ExitScan& out){
                            ++scans;out.members={prop,actor};
                            if(!side)out.server={{{18,0x806002, A::Domain::Server},90,91}};
                            return true;
                        };
                        const auto combined=owner.Ordered(gate,scope.Get(),call.kind,o,l,current,&withActor);
                        assert(combined.status==O::Status::Compared&&combined.exitClips==(mode==2?1u:2u)&&scans==2);
                        assert(combined.selectedEntry==(entry^1)&&combined.staticQueries==3&&
                            !std::memcmp(&combined.original.trace,&t,sizeof(t)));
                        const auto& wanted=mode?full.trace:contact.trace;
                        assert(!std::memcmp(&combined.local.trace,&wanted,sizeof(wanted)));
                        assert(mode?combined.prop==15:combined.entity.handle==actor.partition.identity.handle);
                        std::fprintf(mixed,"%u,%u,%u,%u,%d,%d,%u,%u,%u,%u",entry,floor,side,mode,y,z,scans,
                            combined.staticQueries,combined.exitClips,combined.selectedEntry);
                        Write(mixed,point);Write(mixed,shortBox);Write(mixed,contact.trace);
                        Write(mixed,combined.original.trace);Write(mixed,combined.local.trace);std::fputc('\n',mixed);
                    }
                }
            }
        }
        assert(!std::fflush(rows)&&owner.Retire()==E::Status::Ok);
        created+=owner.LastReport().created;destroyed+=owner.LastReport().destroyed;
    }
    std::printf("Linked control: %u calls, wall=%u floor=%u models=%u/%u\n",queries,hits[0],hits[1],created,destroyed);
    assert(queries==400&&hits[0]&&hits[1]&&created==destroyed&&created);
}
int wmain(int argc,wchar_t** argv)
{
    if(argc!=4&&argc!=5&&argc!=7&&argc!=8&&argc!=9)return 1;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);
    auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    assert(Loaded(module,argv[1],L"vphysics.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")
        &&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll")&&Isolated());
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));
    N::Adapter native;assert(factory&&native.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(module)));
    FILE* saved=nullptr;FILE* rows=nullptr;
    FILE* walls=nullptr;unsigned wallCount=0;
    if(argc>=5)assert(!_wfopen_s(&walls,argv[4],L"wbx"));
    assert(!_wfopen_s(&saved,argv[2],L"wb")&&!_wfopen_s(&rows,argv[3],L"wb"));
    auto pieces=LoadProp();
    assert(kMetadataKnown&&kPropContents==1&&kPropSurface==17&&kPropIndex==15&&pieces.size()==12);
    for(auto& p:pieces)assert(PortalStaticGeometry::TransformConvex(p,kPropRotation,kPropOrigin,p));
    unsigned queries=0,created=0,destroyed=0,hits[3]{},removed=0;
    // Use controlled frames outside the aperture, first retaining all of
    // the measured prop, then cutting through it, then removing it entirely.
    for(unsigned entry:{0u,1u})
    {
        std::vector<D::Hit> baseline;
        for(unsigned mode=0;mode<3;++mode)
        {
            L::Context context;context.version={17,24+mode};context.thread=GetCurrentThreadId();
            context.mapName="prop-15-ordered";
            P::Input input;input.version=context.version;input.mapName=context.mapName;
            input.settings={.1,-.01,-.5,500,-.01,1.01,.1};
            for(unsigned side=0;side<2;++side)
            {
                auto& s=input.sides[side];
                auto& frame=context.render[side];
                const double sign=side?-1.:1.;
                frame.center={kPropOrigin.x+sign*(double(mode)-1)*160,kPropOrigin.y+sign*256,kPropOrigin.z};
                frame.angles={0,side?180.:0.,0};
                s.coverage={S::All,{{-2500,-2500,-1500},{1000,1000,1500}}};
                s.calibration.status=PortalGeometryCalibration::Status::Ready;
                s.calibration.render=s.calibration.collision=frame;
                s.calibration.observation.evidence=PortalGeometryCalibration::Evidence::ApertureOutline;
                s.calibration.observation.outline=PortalApertureQuery::Rectangle(32,54);
                s.generated={true,"guide",3,0,0};
                s.props.push_back({15,{true,1,17,"fixture"},pieces});
            }
            L::Store store;assert(store.Publish(store.Begin(context),input));
            V::Environment owner(native);
            S::PropRecord source;
            const V::CurrentSource current=[&](const L::Lease& lease){return store.Current(lease,context);};
            const auto ready=owner.Select(store.Acquire(),entry,current,[&](const V::Binding&,const E::Snapshot& m,const S::Scene& scene){
                const auto& record=scene.props[0].at(0);
                source=record;
                std::printf("input entry=%u mode=%u pieces=%u/%u models=%zu\n",entry,mode,record.outputPieces,record.inputPieces,m.models.size());
                std::fflush(stdout);
                return PortalProductionSnapshotLog::Write(saved,m,scene,entry)&&!std::fflush(saved)&&!_commit(_fileno(saved));
            });
            if(ready!=E::Status::Ok)std::fprintf(stderr,"select failed entry=%u mode=%u code=%u\n",entry,mode,unsigned(ready));
            assert(ready==E::Status::Ok);
            const auto binding=owner.Bound().query;
            A::Gate gate;assert(gate.Bind(binding));
            const auto domain=entry?A::Domain::Server:A::Domain::Client;
            const A::Key player{17,0x35001,domain};const A::Execution execution{mode+1,25,0};
            A::CommandScope scope(gate,player,execution);
            R::Call call;call.kind=R::Kind::PlayerBBox;call.player=player;call.execution=execution;call.entrySide=entry;
            auto& q=call.request;q.domain=domain;q.version={17,binding.version.pair};q.world={domain,17,1234};q.mask=1;
            for(int x=-72;x<=72;x+=8)for(int y=-72;y<=72;y+=8)
            {
                PortalQueryConsumers::Sweep sweep;
                sweep.start={float(kPropOrigin.x+x),float(kPropOrigin.y+y),64};
                sweep.end=sweep.start;sweep.end.z=-256;sweep.mins={-16,-16,0};sweep.maxs={16,16,72};
                assert(PortalQueryConsumers::MakeRay(sweep,q.ray));
                q.type=S::TraceType::Everything;
                auto single=owner.Static(gate,scope.Get(),call,{},current);
                assert(single.status==S::Status::CompleteStatic&&!single.remoteRelevant);
                const unsigned index=((x+72)/8)*19+(y+72)/8;
                D::Hit control;control.trace=single.trace;control.surfaceName=single.surfaceName;
                D::Composition::Finish(q.ray,control.trace);
                if(!mode)baseline.push_back(control);
                O::Observed o;O::Local l;auto& id=o.call;
                id.invocation=execution.invocation;id.query=++queries;id.command=execution.commandNumber;
                id.site=7;id.filter=49;id.entry=entry;id.player=player.entityHandle;id.request=q;
                id.request.type=S::TraceType::FilterProps;
                const O::Prop prop{15,325,765};
                o.route=O::Route::Direct;o.complete=true;o.entityRay=q.ray;o.world=Clear(q.ray);
                o.collected={prop};o.events={{prop,1,O::Decision::Allow,false,baseline[index]}};
                o.returned=baseline[index].trace.entity?baseline[index]:*o.world;
                l.complete=true;l.call=id;l.members={{prop,{}}};
                const auto r=owner.Ordered(gate,scope.Get(),call.kind,o,l,current);
                if(r.status!=O::Status::Compared)std::fprintf(stderr,"compare failed: %s index=%u\n",r.reason,index);
                assert(r.status==O::Status::Compared&&r.staticQueries==(mode==2?2u:3u));
                assert(!std::memcmp(&control.trace,&r.local.trace,sizeof(Q::Trace))&&r.local.surfaceName==control.surfaceName);
                if(r.local.trace.entity)
                {
                    assert(r.prop==15&&r.local.trace.hitbox==16&&r.local.trace.contents==1&&
                        r.local.trace.entity==1234&&r.local.trace.surfaceProps==17&&r.local.surfaceName=="**studio**");
                    ++hits[mode];
                }
                if(mode==1&&baseline[index].trace.entity&&!r.local.trace.entity)++removed;
                std::fprintf(rows,"%u,%u,%d,%d,%u",entry,mode,x,y,r.staticQueries);
                Write(rows,r.original.trace);Write(rows,r.local.trace);std::fputc('\n',rows);
                if(walls)Wall(walls,owner,gate,scope.Get(),current,call,id,prop,source,mode,x,y,wallCount);
            }
            assert(!std::fflush(rows)&&owner.Retire()==E::Status::Ok);
            created+=owner.LastReport().created;destroyed+=owner.LastReport().destroyed;
        }
    }
    std::fclose(saved);std::fclose(rows);
    if(walls)
    {
        assert(!std::fclose(walls)&&wallCount==5*queries);
        std::printf("Full-ray ordered wall comparisons: %u\n",wallCount);
    }
    if(argc>=7)
    {
        FILE* models=nullptr;FILE* linked=nullptr;
        assert(!_wfopen_s(&models,argv[5],L"wbx")&&!_wfopen_s(&linked,argv[6],L"wbx"));
        FILE* paired=nullptr;
        if(argc>=8)assert(!_wfopen_s(&paired,argv[7],L"wbx"));
        FILE* mixed=nullptr;
        if(argc==9)assert(!_wfopen_s(&mixed,argv[8],L"wbx"));
        Linked(native,pieces,models,linked,paired,mixed);
        if(mixed)assert(!std::fclose(mixed));
        if(paired)assert(!std::fclose(paired));
        assert(!std::fclose(models)&&!std::fclose(linked));
    }
    assert(Isolated()&&created&&created==destroyed&&queries==2166&&hits[0]>hits[1]&&hits[1]&&removed&&!hits[2]);
    std::printf("Native ordered prop: %u calls, hits=%u/%u/%u removed=%u models=%u/%u input=%s\n",
        queries,hits[0],hits[1],hits[2],removed,created,destroyed,kInputSha);
}
