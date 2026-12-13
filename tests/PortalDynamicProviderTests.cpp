#include "fixtures/PortalProductionEnvironmentFixture.h"
#include "fixtures/PortalCollisionBoxFixture.h"
#include "fixtures/PortalCollisionPhysicsFixture.h"
#include "fixtures/PortalCollisionStudioFixture.h"
#include "fixtures/PortalCollisionBrushFixture.h"
#include "fixtures/PortalCollisionBspFixture.h"
#include "fixtures/PortalLocalSubmissionFixture.h"
#include "../src/Portal/PortalDynamicProvider.h"
#include "../src/Portal/PortalNativeEntityIdentity.h"
#include "../src/Portal/PortalStaticNative.h"
#include "../src/Portal/PortalServerSnapshot.h"
#include "../src/Portal/PortalLocalRoute.h"
#include <map>
#include <cstring>
#include <cmath>
namespace DP=PortalDynamicProvider;namespace D=PortalDynamicQuery;namespace DN=PortalDynamicNative;
namespace HP=PortalHostPrediction;
using Word=S::Q::Word;
struct Memory:PortalBsp::IMemoryReader
{
    std::function<void(std::uintptr_t)> beforeRead;
    const BrushTest::Map* brush=nullptr;
    const BspTest::Map* bsp=nullptr;
    std::map<std::uintptr_t,unsigned char> bytes;
    bool NativeRange(std::uintptr_t p,std::size_t n)const
    {
        if(!brush)return false;
        const std::pair<std::uintptr_t,std::size_t> ranges[]{
            {brush->base+0x6883b0,0x280},{reinterpret_cast<std::uintptr_t>(brush->models.data()),brush->models.size()},
            {reinterpret_cast<std::uintptr_t>(brush->modern.data()),brush->modern.size()},
            {reinterpret_cast<std::uintptr_t>(brush->brushes.data()),sizeof(brush->brushes)},
            {reinterpret_cast<std::uintptr_t>(brush->solids.data()),sizeof(brush->solids)}};
        for(auto r:ranges)if(p>=r.first&&n<=r.second&&p-r.first<=r.second-n)return true;
        if(bsp)
        {
            const std::pair<std::uintptr_t,std::size_t> extra[]{
                {reinterpret_cast<std::uintptr_t>(bsp->planes.data()),sizeof(bsp->planes)},
                {reinterpret_cast<std::uintptr_t>(bsp->sides.data()),sizeof(bsp->sides)},
                {reinterpret_cast<std::uintptr_t>(bsp->bspBrushes.data()),sizeof(bsp->bspBrushes)},
                {reinterpret_cast<std::uintptr_t>(bsp->leaves.data()),sizeof(bsp->leaves)},
                {reinterpret_cast<std::uintptr_t>(bsp->nodes.data()),sizeof(bsp->nodes)},
                {reinterpret_cast<std::uintptr_t>(bsp->leafBrushes.data()),sizeof(bsp->leafBrushes)},
                {reinterpret_cast<std::uintptr_t>(bsp->box.data()),sizeof(bsp->box)},
                {reinterpret_cast<std::uintptr_t>(bsp->surfaces.data()),sizeof(bsp->surfaces)}};
            for(auto r:extra)if(p>=r.first&&n<=r.second&&p-r.first<=r.second-n)return true;
            for(const auto& s:bsp->surfaces){const auto a=reinterpret_cast<std::uintptr_t>(s.name),size=std::strlen(s.name)+1;
                if(p>=a&&n<=size&&p-a<=size-n)return true;}
        }
        return false;
    }
    template<class T>void Put(std::uintptr_t p,const T& v)
    {const auto* data=reinterpret_cast<const unsigned char*>(&v);for(unsigned i=0;i<sizeof(v);++i)bytes[p+i]=data[i];}
    bool SparseRange(std::uintptr_t p,std::size_t n)const
    {for(std::size_t i=0;i<n;++i)if(!bytes.count(p+i))return false;return true;}
    bool IsReadableRange(std::uintptr_t p,std::size_t n)const override
    {return SparseRange(p,n)||(NativeRange(p,n)&&brush->memory.IsReadableRange(p,n));}
    bool Read(std::uintptr_t p,void* out,std::size_t n)const override
    {if(beforeRead)beforeRead(p);
        if(SparseRange(p,n)){for(std::size_t i=0;i<n;++i)static_cast<unsigned char*>(out)[i]=bytes.at(p+i);return true;}
        return NativeRange(p,n)&&brush->memory.Read(p,out,n);}
};
struct Enum {virtual bool EnumEntity(void*)=0;};
struct Engine
{
    std::function<void(S::Q::Trace&)> contact;
    std::function<void()> beforeEnum,onReturn;
    bool walking=false;
    unsigned visits=0;
    unsigned enums=0,clips=0;Word mask=0,entity=0;S::Q::Ray ray;
    std::vector<Word> entities[2];unsigned offset=0;bool damage=false;
    std::function<void()> during;Word attribution=0;int remoteSolid=0;StudioTest::Cache* studio=nullptr;bool modelled=false;
    S::Q::Vec low{},high{};std::function<void()> afterEnum;bool fault=false,repeat=false,recheck=false;
    bool brush=false,physicalFault=false,value=false;unsigned physical=0,bsp=0;
};
static void __fastcall Enumerate(void* self,void*,const S::Q::Vec& low,const S::Q::Vec& high,Enum* visitor)
{
    auto& e=*static_cast<Engine*>(self);const auto scan=e.enums++;const auto side=e.recheck&&scan==2?1:scan;assert(side<2);e.low=low;e.high=high;
    if(e.fault)RaiseException(0xe0424241,0,0,nullptr);
    if(e.beforeEnum)e.beforeEnum();
    assert(!e.walking);e.walking=true;
    for(auto entity:e.entities[e.repeat?0:side]){++e.visits;if(!visitor->EnumEntity(reinterpret_cast<void*>(entity)))break;}
    if(e.afterEnum)e.afterEnum();
    e.walking=false;
    if(e.onReturn)e.onReturn();
}
static void __fastcall Clip(void* self,void*,const S::Q::Ray& ray,Word mask,void* object,S::Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(self);++e.clips;e.mask=mask;e.ray=ray;e.entity=reinterpret_cast<Word>(object)-e.offset;
    if(e.enums==2){auto* box=static_cast<BoxTest::Collider*>(object);e.entity=reinterpret_cast<Word>(box->Handle());e.remoteSolid=box->Solid();
        e.modelled=box->Model()!=nullptr;
        if(e.brush)box->TestCollision(ray,mask,*out);
        else if(e.remoteSolid==6){if(!e.modelled){auto* physics=box->Physics();auto** slots=*static_cast<void***>(physics);
            assert(reinterpret_cast<void*(__thiscall*)(void*)>(slots[74])(physics));}box->Angles();box->Origin();}
        else if(e.modelled||e.value)box->TestCollision(ray,mask,*out);}
    if(e.during)e.during();
    if(e.value){if(out->fraction<1||out->startsolid||out->allsolid){out->entity=e.attribution?e.attribution:e.entity;if(!out->surface)out->surface=reinterpret_cast<Word>("root-box");}return;}
    *out={};out->fraction=.25f;out->normal[0]=1;out->entity=e.attribution?e.attribution:e.entity;
    out->contents=1;out->surface=reinterpret_cast<Word>("dynamic-material");
    if(e.modelled&&!e.brush){assert(e.studio);std::memcpy(&out->contents,e.studio->bytes.data()+0x14c,4);
        std::memcpy(&out->surfaceProps,e.studio->bytes.data()+0x18c,2);out->surface=reinterpret_cast<Word>("**studio**");}
    for(unsigned i=0;i<3;++i){out->start[i]=ray.start[i]+ray.offset[i];out->end[i]=out->start[i]+ray.delta[i]*.25f;}
    if(e.contact)e.contact(*out);
    if(e.damage)reinterpret_cast<unsigned char*>(out)[84]=0;
}
static bool __fastcall BrushPhysical(void* self,void*,const S::Q::Ray&,Word,BoxTest::Collider* c,void* header,S::Q::Trace*)
{auto& e=*static_cast<Engine*>(self);++e.physical;assert(!header&&c->Model()&&c->ModelIndex()==2);
    if(e.physicalFault)RaiseException(0xe0424256,0,0,nullptr);c->Angles();c->Origin();return true;}
static bool __fastcall BrushBsp(void* self,void*,const S::Q::Ray&,Word,BoxTest::Collider* c,S::Q::Trace*)
{auto& e=*static_cast<Engine*>(self);++e.bsp;assert(c->ModelIndex()==2);
    if(e.physicalFault)RaiseException(0xe0424259,0,0,nullptr);c->Angles();c->Origin();return true;}
struct Filter
{
    int type=0;bool allow=true;unsigned types=0,hits=0;Word mask=0,entity=0;
    std::function<void()> during;bool fault=false;
    virtual bool ShouldHit(void* e,Word m)
    {++hits;entity=reinterpret_cast<Word>(e);mask=m;if(fault)RaiseException(0xe0424249,0,0,nullptr);if(during)during();return allow;}
    virtual int Type(){++types;return type;}
};
struct Test
{
    Fixture f;Memory memory;Engine engine;Filter filter;StudioTest::Cache cache;
    DN::Adapter adapter{{&engine,reinterpret_cast<void*>(&Enumerate),reinterpret_cast<void*>(&Clip),reinterpret_cast<void*>(&BrushPhysical),
        reinterpret_cast<void*>(&BrushBsp),DN::Partition::Client},cache.Calls()};
    DP::Borrow borrow;R::Call call;bool live=true;unsigned faults=0;
    static constexpr Word world=0x01000000,player=0x01001000,entity=0x01002000;
    static constexpr Word engineBase=0x30000000,list=0x2074a574,propBase=0x01800000;
    Word module=0,handle=0xabcd0002;A::Domain domain;
    explicit Test(A::Domain d=A::Domain::Server):domain(d)
    {
        engine.studio=&cache;
        module=d==A::Domain::Client?0x20000000:0x10000000;engine.offset=d==A::Domain::Client?0x21c:0x180;
        if(d==A::Domain::Client){memory.Put(list,Word(0x01500000));memory.Put(0x01500008,Word(module+0xbb4c0));}
        else {memory.Put(module+0x75e9b8,Word(module+0x7e0760));memory.Put(module+0x7e0760,Word(module+0x5f3a78));}
        if(d==A::Domain::Client)
        {
            for(Word i=0;i<24;i+=4)memory.Put(list+0x8044+i,0u);
            memory.Put(list-0x10014,0x01500040u);
            memory.Put(0x01500040,module+0xbb8c0);memory.Put(0x01500044,module+0xbb9e0);
        }
        Add(world,0);Add(player,f.player.entityHandle);Add(entity,handle);
        f.player.domain=d;f.Select();call=f.Call();call.request.world.entity=world;call.request.mask=0x8000400b;
        borrow.scope=DP::Scope::EngineRay;borrow.filter=&filter;borrow.engineModule=engineBase;
        borrow.filterUse=DP::FilterUse::Independent;
        borrow.participant=player;
        borrow.entityModule=module;borrow.clientList=d==A::Domain::Client?list:0;
        borrow.current=[&]{return live;};borrow.nativeFailure=[&]{++faults;f.store.Poison();};
        engine.entities[0]={entity};
    }
    std::uintptr_t Info(Word h)const
    {return (domain==A::Domain::Client?list-0x10010:module+0x7e0764)+std::uintptr_t(h&0xfff)*16;}
    void Add(Word address,Word h)
    {
        const Word table=0x01200000+(h&0xfff)*0x100;
        memory.Put(address,table);memory.Put(table+8,Word(module+(domain==A::Domain::Client?0x42110:0x2c070)));
        memory.Put(table+12,Word(module+(domain==A::Domain::Client?0x194d0:0x2bff0)));
        memory.Put(address+(domain==A::Domain::Client?0x178:0x3a0),h);
        if(domain==A::Domain::Client){memory.Put(table+28,module+0x19510);memory.Put(address+0xd8,0u);}
        memory.Put(address+engine.offset,Word(0x01600000));
        memory.Put(Info(h),address);memory.Put(Info(h)+4,Word(h>>12));
    }
    void Prop(unsigned index)
    {
        memory.Put(engineBase+0x4333bc,Word(engineBase+0x396f4c));
        memory.Put(engineBase+0x4333d8,propBase);memory.Put(engineBase+0x4333e4,int(2));
        const auto object=propBase+index*0xd8+8;
        memory.Put(object,Word(engineBase+0x396b44));memory.Put(object+0x31,std::uint8_t(6));
        memory.Put(object+0x20,Word(0x01900000));float low[3]{-1,-1,-1},high[3]{1,1,1};
        float pose[12]{1,0,0,0,0,1,0,0,0,0,1,0};
        memory.Put(object+0x98,low);memory.Put(object+0xa4,high);memory.Put(object+0x64,pose);
    }
    void Remote()
    {f.native.result=[&](S::Q::Trace& t){if(f.native.queries==1){t.fraction=.5f;t.normal[0]=1;}};}
    Word RemoteBox(BoxTest::Collider& box)
    {
        // Sparse identity/list reads plus a real controlled collideable for the
        // native getter boundary. This is never a synthetic game allocation.
        const Word token=reinterpret_cast<Word>(&box)-engine.offset;
        Add(token,handle);memory.Put(token+engine.offset,*reinterpret_cast<Word*>(&box));
        box.handle=reinterpret_cast<void*>(token);engine.entities[0].clear();engine.entities[1]={token};Remote();return token;
    }
    DP::Result Run()
    {
        HP::Session host;
        const auto cycle=host.Begin(HP::Mode::Serial,call.player.map);
        assert(cycle.BeginNormal(borrow.exit.frame));
        HP::CommandScope scope(cycle,f.gate,call.player,call.execution);
        auto input=borrow;
        input.exit.prediction=scope.Exit();
        return DP::Query(f.environment,f.gate,scope.Get(),call,input,f.Live(),memory,adapter);
    }
    void BspPoint(BspTest::Map& map)
    {borrow.engineModule=map.base;memory.brush=&map;memory.bsp=&map;engine.brush=true;
        for(unsigned i=0;i<3;++i)call.request.ray.extents[i]=0;call.request.ray.isRay=1;}
};
namespace CI=PortalClientInventory;
// Server geometry is deliberately absent. The only legal use of the
// independent enumeration is proving the required set of client members.
struct Paired
{
    static constexpr Word sm=0x10000000,sw=0x11000000,sp=0x11001000,se=0x11002000;
    static constexpr Word sh=0xabcde002,ch=0xde002,actor=0x518b001,client=0x18b001;
    Test t{A::Domain::Client};
    CI::Stream stream;
    BoxTest::Collider box;
    Engine server;
    DN::Adapter witness{{&server,reinterpret_cast<void*>(&Enumerate),reinterpret_cast<void*>(&Clip),
        nullptr,nullptr,DN::Partition::Server}};
    Word token=0;
    static Word Slot(Word handle){return sm+0x7e0764+(handle&0xfff)*16;}
    void Server(Word address,Word handle)
    {
        const Word table=0x12000000+(handle&0xfff)*256;
        auto& m=t.memory;
        m.Put(address,table);m.Put(table+8,Word(sm+0x2c070));m.Put(address+0x3a0,handle);
        m.Put(Slot(handle),address);m.Put(Slot(handle)+4,Word(handle>>12));
    }
    void Publish(unsigned id,bool include=true)
    {
        std::vector<CI::Sent> sent{{0,0,0},{actor,395,17}};
        std::vector<CI::Received> clientSet{{0,0,CI::State::Active,1},{client,17,CI::State::Active,1}};
        if(include){sent.push_back({sh,222,31});clientSet.push_back({ch,31,CI::State::Active,1});}
        assert(stream.Start(8,id,actor,sent));
        t.borrow.exit={stream.Finish(8,id,client,clientSet),&witness,sm};
        assert(t.borrow.exit.frame);
    }
    Paired()
    {
        server.repeat=true;t.engine.recheck=true;
        t.handle=ch;t.call.player.entityHandle=t.f.player.entityHandle=client;
        t.Add(Test::player,client);token=t.RemoteBox(box);
        auto& m=t.memory;
        m.Put(sm+0x75e9b8,Word(sm+0x7e0760));m.Put(sm+0x7e0760,Word(sm+0x5f3a78));
        Server(sw,0);Server(sp,actor);Server(se,sh);server.entities[0]={se};
        Publish(1);
    }
};
namespace PC=PortalClientPopulation;
// Same client list, objects and handles as the downstream exit query. Only
// the completed delivery is copied. The publication owns none of this data.
struct ClientScan final:PC::Access,PC::Witness
{
    static constexpr Word frame=0x40100000,classes=frame+0x1000;
    Word owners[3];
    explicit ClientScan(Paired& p):owners{Test::world,Test::player,p.token}
    {
        auto& m=p.t.memory;
        auto fill=[&](Word a,Word bytes){for(Word i=0;i<bytes;++i)m.bytes.emplace(a+i,static_cast<unsigned char>(0));};
        fill(frame+8,260);fill(Test::list-0x10010,2048*16);fill(Test::list+36,4+2048*8);
        constexpr Word methods=0x01500000;
        m.Put(Test::list-0x10014,methods+64);
        m.Put(methods+64,p.t.module+0xbb8c0);m.Put(methods+68,p.t.module+0xbb9e0);
        fill(methods,40);
        m.Put(methods,p.t.module+0xb8d20);m.Put(methods+24,p.t.module+0xb8db0);
        m.Put(methods+36,p.t.module+0xb8d40);
        m.Put(frame+8,151u);m.Put(frame+12,7u);m.Put(Test::list+36,2u);
        const Word ids[]={0,17,31};
        for(unsigned i=0;i<3;++i)
        {
            m.Put(Test::list+40+i*8,owners[i]+8);
            m.Put(0x01200000+i*256+4,p.t.module+0x420f0);
            m.Put(0x01200000+i*256+28,p.t.module+0x19510);
            m.Put(owners[i]+0xd8,0u);
            m.Put(0x01200000+i*256+16,p.t.module+0x194e0);
            m.Put(classes+32*i+20,ids[i]);
        }
    }
    bool Current(const PC::Borrow&)const override{return true;}
    bool Current(const PC::Event&)const override{return true;}
    bool Describe(Word net,PC::Links& out)const override
    {
        for(unsigned i=0;i<3;++i)if(net==owners[i]+8){out={owners[i],classes+32*i};return true;}
        return false;
    }
};
namespace LD=PortalLocalDelivery;
namespace SS=PortalServerSnapshot;
static void CurrentServerFrame(Paired& p,const SS::Borrow& b)
{
    // Same server handles and guest list used by the real provider test.
    auto& m=p.t.memory;
    constexpr Word clients=0x41100000,edicts=clients+0x1000,entries=clients+0x2000;
    constexpr Word indices=clients+0x3000,types=clients+0x4000;
    const Word sv=Word(b.engine)+0x645558;
    m.Put(sv+12,151u);m.Put(sv+0x114,clients);m.Put(sv+0x120,1u);
    m.Put(sv+0x214,3u);m.Put(sv+0x21c,edicts);m.Put(clients,b.recipient);
    m.Put(b.recipient+0x30,0u);m.Put(b.recipient+0x34,1u);
    m.Put(b.recipient+0x1d770,b.frame);m.Put(b.recipient+0x1d774,edicts+16);
    m.Put(b.recipient+0x1f77c,b.frame+12);m.Put(b.recipient+0x1f780,0u);
    m.Put(b.recipient+0x1f8ac,0u);
    m.Put(b.frame+8,151u);m.Put(b.frame+12,7u);
    for(unsigned i=1;i<64;++i)m.Put(b.frame+12+4*i,0u);
    m.Put(b.frame+0x110,0u);m.Put(b.frame+0x118,b.snapshot);
    m.Put(b.snapshot+4,151u);m.Put(b.snapshot+8,entries);m.Put(b.snapshot+12,3u);
    m.Put(b.snapshot+16,indices);m.Put(b.snapshot+20,3u);
    const Word objects[]={p.sw,p.sp,p.se},ids[]={0,17,31},wire[]={0,395,222};
    for(unsigned i=0;i<3;++i)
    {
        m.Put(0x12000000+i*256+4,p.sm+0x57540);
        m.Put(objects[i]+0x28,edicts+i*16);
        m.Put(edicts+i*16,0u);m.Put(edicts+i*16+4,wire[i]);
        m.Put(edicts+i*16+8,objects[i]+24);m.Put(edicts+i*16+12,objects[i]);
        m.Put(entries+i*12,types+i*32);m.Put(entries+i*12+4,wire[i]);
        m.Put(entries+i*12+8,i+1);m.Put(types+i*32+12,ids[i]);
        m.Put(indices+i*2,static_cast<std::uint16_t>(i));
    }
}
static unsigned TraversalTests()
{
    unsigned cases=0;
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})for(bool server:{false,true})
    for(bool deny:{false,true})
    {
        Paired p;Test direct;auto& t=server?direct:p.t;
        t.borrow.scope=scope;
        const Word first=Test::entity+0x4000,second=Test::entity+0x5000;
        t.Add(first,0x60001806);t.Add(second,0x70001807);
        t.engine.entities[0]={first,Test::world,first,second};
        std::vector<Word> filtered,clipped;
        unsigned sources=0,borrows=0,filters=0,clips=0,reads=0;
        auto walking=[&]{return t.engine.walking||p.server.walking;};
        t.memory.beforeRead=[&](auto){reads+=unsigned(walking());};
        t.borrow.current=[&]{borrows+=unsigned(walking());return t.live;};
        t.filter.during=[&]{filters+=unsigned(walking());filtered.push_back(t.filter.entity);t.filter.allow=!deny;};
        t.engine.during=[&]{clips+=unsigned(walking());clipped.push_back(t.engine.entity);};
        auto live=t.f.Live();
        HP::Session host;
        const auto cycle=host.Begin(HP::Mode::Serial,t.call.player.map);
        assert(cycle.BeginNormal(t.borrow.exit.frame));
        HP::CommandScope command(cycle,t.f.gate,t.call.player,t.call.execution);
        t.borrow.exit.prediction=command.Exit();
        const auto result=DP::Query(t.f.environment,t.f.gate,command.Get(),t.call,t.borrow,
            [&](const L::Lease& lease){sources+=unsigned(walking());return live(lease);},t.memory,t.adapter);
        std::printf("Walk server=%d list=%d deny=%d reads=%u source=%u borrow=%u filter=%u clip=%u\n",
            server,scope==DP::Scope::ListRay,deny,reads,sources,borrows,filters,clips);
        std::fflush(stdout);
        assert(result.query.status==D::Status::CompleteValue&&result.inventory.complete==!server);
        assert(!walking()&&reads&&!sources&&!borrows&&!filters&&!clips);
        std::vector<Word> expected{first,second};
        if(!server)expected.push_back(p.token);
        assert(filtered==expected&&(deny?clipped.empty():clipped==expected));
        assert(result.query.candidates==unsigned(server?3:4)&&!p.server.clips);
        if(!server)assert(p.server.enums==2&&t.engine.enums==3);
        ++cases;
    }
    // The host can change or release a member in its post-query callback.
    // Never use a saved address as a new source after its slot disappeared.
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})for(auto domain:{A::Domain::Client,A::Domain::Server})
    for(unsigned change=0;change<11;++change)
    {
        Test t(domain);t.borrow.scope=scope;
        const bool client=domain==A::Domain::Client;
        bool released=false;unsigned staleReads=0;
        t.memory.beforeRead=[&](std::uintptr_t a){
            if(released&&a>=Test::entity&&a<Test::entity+0x400)++staleReads;
        };
        if(change==8)t.engine.entities[0].resize(1024,Test::entity);
        if(change==9)t.engine.entities[0].resize(1025,Test::entity);
        t.engine.afterEnum=[&]{
            if(change==1){t.memory.Put(t.Info(t.handle),0u);released=true;}
            if(change==2){t.Add(Test::entity+0x4000,t.handle);released=true;}
            if(change==3)t.Add(Test::entity,t.handle^(1u<<22));
            if(change>=4&&change<=6)
            {
                const Word table=0x01500100;
                t.memory.Put(table+8,t.module+(client?0x42110:0x2c070));
                t.memory.Put(table+12,t.module+(client?0x194d0:0x2bff0));
                t.memory.Put(table+28,t.module+0x19510);
                t.memory.Put(change==4?Test::entity:change==5?Test::world:Test::player,table);
            }
            if(change==7)t.f.gate.Revoke();
            if(change==10)t.f.store.Revoke();
        };
        const auto result=t.Run();
        const bool ok=change==0||change==8;
        if(ok!=(result.query.status==D::Status::CompleteValue)||t.filter.hits!=unsigned(ok))
            std::fprintf(stderr,"post-query change=%u client=%d filters=%u result=%s\n",change,client,t.filter.hits,result.detail);
        assert((result.query.status==D::Status::CompleteValue)==ok&&!result.restartRequired);
        assert(!staleReads&&t.filter.hits==unsigned(ok)&&t.engine.clips==unsigned(ok));
        if(change==8)assert(result.query.candidates==1024);
        if(!ok)assert(!result.query.trace.entity);
        ++cases;
    }
    // Preserve encounter order. The first filter can invalidate a later
    // candidate that was live when both were collected.
    for(auto domain:{A::Domain::Client,A::Domain::Server})for(unsigned change=0;change<3;++change)
    {
        Test t(domain);const Word next=Test::entity+0x6000,h=0x60001806;
        t.Add(next,h);t.engine.entities[0].push_back(next);t.filter.allow=false;
        bool removed=false;unsigned stale=0;
        t.memory.beforeRead=[&](auto address){if(removed&&address>=next&&address<next+0x400)++stale;};
        t.filter.during=[&]{
            assert(t.engine.visits==2&&!t.engine.walking);
            if(t.filter.hits!=1)return;
            if(change==0){t.memory.Put(t.Info(h),0u);removed=true;}
            if(change==1)t.Add(next,h^(1u<<22));
        };
        const auto result=t.Run();
        assert((result.query.status==D::Status::CompleteValue)==(change==2));
        assert(!stale&&!t.engine.clips&&t.filter.hits==(change==2?2u:1u));
        ++cases;
    }
    // A transient invalidation is visible during this scan but restored by
    // the host before returning. Preserve checks on actors and world too.
    for(auto domain:{A::Domain::Client,A::Domain::Server})for(unsigned target=0;target<3;++target)
    {
        Test t(domain);const bool client=domain==A::Domain::Client;
        const Word h=target==0?t.call.player.entityHandle:target==1?0:t.handle;
        const Word token=target==0?Test::player:target==1?Test::world:Test::entity;
        const auto location=client?token+0xd8:t.Info(h)+4;
        bool changed=false;
        t.memory.beforeRead=[&](auto addr){
            if(!changed&&t.engine.walking&&addr==Test::entity)
            {changed=true;t.memory.Put(location,client?1u:(h>>12)^(1u<<16));}
        };
        t.engine.afterEnum=[&]{t.memory.Put(location,client?0u:h>>12);};
        const auto result=t.Run();
        if(result.query.status==D::Status::CompleteValue)
            std::fprintf(stderr,"transient client=%d target=%u accepted\n",client,target);
        assert(changed&&result.query.status!=D::Status::CompleteValue&&!t.filter.hits&&!t.engine.clips);
        ++cases;
    }
    for(auto domain:{A::Domain::Client,A::Domain::Server})
    {
        Test t(domain);unsigned reads=0;
        t.memory.Put(t.Info(t.call.player.entityHandle),0u);
        t.memory.beforeRead=[&](auto a){if(a==Test::player)++reads;};
        const auto r=t.Run();
        assert(!reads&&!t.engine.enums&&!t.filter.types&&r.query.status!=D::Status::CompleteValue);
        ++cases;
    }
    for(unsigned change=0;change<8;++change)
    {
        Paired p;auto& t=p.t;
        const Word replacement=0x01500100;
        auto swap=[&](Word token,bool server){
            t.memory.Put(replacement+8,server?p.sm+0x2c070:t.module+0x42110);
            t.memory.Put(replacement+12,server?p.sm+0x2bff0:t.module+0x194d0);
            t.memory.Put(replacement+28,t.module+0x19510);
            t.memory.Put(token,replacement);
        };
        p.server.afterEnum=[&]{
            if(p.server.enums==1&&change<3)swap(change==0?p.se:change==1?p.sw:p.sp,true);
            if(p.server.enums==2&&change==6)swap(p.se,true);
        };
        t.engine.afterEnum=[&]{
            if(t.engine.enums==2&&change==3)swap(p.token,false);
            if(t.engine.enums==2&&change==4)swap(p.se,true);
            if(t.engine.enums==3&&change==7)swap(p.token,false);
        };
        if(change==5)t.filter.during=[&]{swap(p.token,false);};
        const auto r=t.Run();
        assert(!r.inventory.complete&&!r.query.trace.entity&&r.query.status!=D::Status::CompleteValue);
        assert(t.filter.hits==unsigned(change>=5)&&t.engine.clips==unsigned(change>=6)&&!r.restartRequired);
        ++cases;
    }
    for(auto domain:{A::Domain::Client,A::Domain::Server})
    {
        Test t(domain);t.engine.entities[0].clear();bool rebound=false;
        t.borrow.current=[&]{
            if(!rebound&&t.engine.enums==1&&!t.engine.walking)
            {
                rebound=true;
                assert(!t.adapter.Bind(nullptr,Test::engineBase,domain));
            }
            return true;
        };
        const auto r=t.Run();
        assert(rebound&&r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&!t.filter.hits);
        ++cases;
    }
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    {
        Paired p;auto& t=p.t;t.borrow.scope=scope;
        t.engine.value=true;p.box.origin={400,0,0};p.box.low={-50,-50,-50};p.box.high={50,50,50};
        const Word other=Test::entity+0x6000;
        t.Add(other,0x65001807);t.engine.entities[1].push_back(other);
        const auto result=t.Run();
        assert(result.inventory.complete&&result.inventory.localOnly==1&&result.inventory.matched==1);
        assert(result.query.trace.allsolid&&t.engine.clips==1&&t.filter.hits==1);
        assert(t.engine.visits==4&&t.engine.enums==3&&p.server.enums==2);
        ++cases;
    }
    for(unsigned stage=0;stage<5;++stage)
    {
        Paired p;Test nested;
        bool attempted=false;
        auto query=[&]{
            attempted=true;
            const auto inner=nested.Run();
            assert(inner.query.status==D::Status::Unavailable&&!inner.query.trace.entity);
            assert(!nested.engine.enums&&!nested.filter.types&&!nested.f.native.queries);
        };
        p.t.engine.afterEnum=[&]{if(stage+1==p.t.engine.enums)query();};
        p.server.afterEnum=[&]{if(stage==2+p.server.enums)query();};
        const auto result=p.t.Run();
        assert(attempted&&result.inventory.complete&&result.query.status==D::Status::CompleteValue);
        assert(nested.Run().query.status==D::Status::CompleteValue);
        ++cases;
    }
    return cases;
}
static unsigned ClientCoverageTests()
{
    unsigned groups=0;
    for(auto scope:{DP::Scope::ListRay,DP::Scope::EngineRay})
    {
        Paired p;auto& t=p.t;
        t.borrow.scope=scope;
        p.server.entities[0]={p.sw,p.se,p.se};t.engine.entities[1]={Test::world,p.token,p.token};
        const auto r=t.Run();
        if(r.query.status!=D::Status::CompleteValue)std::fprintf(stderr,"Client exit failed: %s\n",r.detail);
        assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1);
        assert(r.query.entity.domain==A::Domain::Client&&r.query.entity.handle==p.ch&&r.query.trace.entity==p.token);
        assert(r.inventory.update==1&&r.inventory.required==1&&r.inventory.matched==1&&r.inventory.complete);
        assert(p.server.enums==2&&p.server.clips==0&&t.engine.enums==3&&t.engine.clips==1);
        assert(!std::memcmp(&p.server.low,&t.engine.low,sizeof(p.server.low))&&!std::memcmp(&p.server.high,&t.engine.high,sizeof(p.server.high)));
        assert(t.filter.hits==1&&t.filter.entity==p.token&&t.filter.mask==t.call.request.mask);
        assert(!std::memcmp(&t.engine.ray,&t.call.request.ray,sizeof(t.engine.ray)));
        ++groups;
    }
    {Paired p;p.server.entities[0].clear();p.t.engine.entities[1].clear();p.Publish(2,false);
        const auto r=p.t.Run();assert(r.query.status==D::Status::CompleteValue&&r.inventory.complete
            &&!r.inventory.required&&!r.inventory.matched&&r.inventory.update==2&&!p.t.filter.hits&&!p.t.engine.clips);}++groups;
    {Paired p;p.t.filter.allow=false;auto r=p.t.Run();assert(r.query.status==D::Status::CompleteValue
        &&r.inventory.complete&&r.inventory.matched==1&&p.t.filter.hits==1&&!p.t.engine.clips);}++groups;
    {Paired p;p.t.engine.value=true;p.box.origin={400,0,0};p.box.low={-1,-1,-1};p.box.high={1,1,1};
        const auto r=p.t.Run();assert(r.query.status==D::Status::CompleteValue&&r.inventory.complete
            &&r.query.trace.entity==p.token&&r.query.source==D::Source::Dynamic&&r.query.trace.fraction<.5f);}++groups;
    {Paired p;p.t.engine.value=true;p.box.origin={400,80,80};auto r=p.t.Run();
        assert(r.query.status==D::Status::CompleteValue&&r.inventory.complete&&p.t.engine.clips==1
            &&r.query.source!=D::Source::Dynamic);}++groups;
    {Paired p;p.t.filter.type=1;auto r=p.t.Run();assert(r.query.status==D::Status::CompleteValue
        &&!p.server.enums&&!p.t.engine.enums&&!r.inventory.update);}++groups;
    {Paired p;p.t.f.native.result={};auto r=p.t.Run();assert(r.query.status==D::Status::CompleteValue
        &&!p.server.enums&&p.t.engine.enums==1&&!r.inventory.update);}++groups;
    for(unsigned mode=0;mode<18;++mode)
    {
        Paired p;auto& t=p.t;
        switch(mode)
        {
        case 0:p.Publish(2,false);break; // required by server but absent from delivered set
        case 1:t.engine.entities[1].clear();break; // active client entity missing in partition
        case 2:p.server.entities[0].clear();break;
        case 3:p.Server(p.se,p.sh^(1u<<22));break; // same network serial, different full handle
        case 4:t.Add(p.token,p.ch+4096);break;
        case 5:p.stream.Invalidate();break;
        case 6:t.borrow.exit.server=&t.adapter;break;
        case 7:t.borrow.exit.serverModule=0;break;
        case 8:t.borrow.exit.server=nullptr;break;
        case 9:p.Server(p.se,p.sh|2048);break;
        case 10:t.memory.Put(p.Slot(p.actor),Word(0));break;
        case 11:t.memory.Put(p.Slot(0),Word(0));break;
        case 12:p.server.afterEnum=[&]{p.stream.Invalidate();};break;
        case 13:t.filter.during=[&]{p.stream.Invalidate();};break;
        case 14:t.engine.during=[&]{p.stream.Invalidate();};break;
        case 15:t.engine.afterEnum=[&]{if(t.engine.enums==2)p.stream.Invalidate();};break;
        case 16:p.server.entities[0].resize(1025,p.se);break;
        default:t.engine.entities[1].resize(1025,p.token);
        }
        auto r=t.Run();
        if(r.query.status==D::Status::CompleteValue)std::fprintf(stderr,"Unexpected coverage mode=%u\n",mode);
        assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&!r.inventory.complete);
        assert(!r.query.trace.entity&&r.query.source==D::Source::None&&!p.server.clips);
        if(mode!=14)assert(!t.engine.clips);
        ++groups;
    }
    for(unsigned mode=0;mode<5;++mode)
    {
        Paired p;auto& t=p.t;t.filter.allow=false;
        t.engine.afterEnum=[&]{if(t.engine.enums==2)switch(mode)
        {
            case 0:t.memory.Put(t.Info(p.ch),Word(0));break;
            case 1:p.Server(p.se,p.sh^(1u<<22));break;
            case 2:p.Server(p.sp+8192,p.actor);break;
            case 3:p.Publish(2);break;
            default:t.memory.Put(p.Slot(0),Word(0));
        }};
        auto r=t.Run();assert(!t.filter.hits&&r.query.status!=D::Status::CompleteValue
            &&!r.inventory.complete&&!r.restartRequired&&!t.engine.clips);++groups;
    }
    {Paired p;auto& t=p.t;
        p.server.fault=true;auto r=t.Run();assert(r.restartRequired&&t.faults==1&&p.witness.Faulted()
            &&!r.inventory.complete&&t.f.environment.RestartRequired()&&!t.engine.clips);}++groups;
    // A client's predicted local entity cannot stand in for a missing networked member.
    for(bool missing:{false,true})
    {
        Paired p;auto& t=p.t;const Word local=Test::entity+0x5000;t.Add(local,0xada00803);
        t.engine.entities[1]={local};if(!missing)t.engine.entities[1].push_back(p.token);
        t.filter.allow=false;auto r=t.Run();
        assert((r.query.status==D::Status::CompleteValue)==!missing&&r.inventory.localOnly==1
            &&r.inventory.complete==!missing&&t.filter.hits==(missing?0u:2u)&&!t.engine.clips);++groups;
    }
    {Paired p;auto& t=p.t;
        // Initially empty on both sides. A previously absent server object
        // enters the same box before the original enumeration returns.
        p.server.entities[0].clear();t.engine.entities[1].clear();
        t.engine.afterEnum=[&]{if(t.engine.enums==2){p.server.entities[0]={p.se};p.server.entities[1]={p.se};}};
        auto r=t.Run();
        std::fprintf(stderr,"Gained server member: %s, server scans %u\n",r.detail,p.server.enums);
        assert(r.query.status!=D::Status::CompleteValue&&!r.inventory.complete&&!r.restartRequired);}++groups;
    {Paired p;auto& t=p.t;
        t.engine.afterEnum=[&]{if(t.engine.enums==2)p.server.entities[0].clear();};
        auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&!r.inventory.complete&&!r.restartRequired);}++groups;
    {Paired p;auto& t=p.t;
        t.engine.afterEnum=[&]{if(t.engine.enums==2)p.server.fault=true;};
        auto r=t.Run();assert(r.restartRequired&&t.faults==1&&!r.inventory.complete&&!r.query.trace.entity);}++groups;
    {Paired p;auto& t=p.t;
        t.engine.afterEnum=[&]{if(t.engine.enums==2)p.server.entities[0].resize(1025,p.se);};
        auto r=t.Run();assert(!r.restartRequired&&!r.inventory.complete&&r.query.status!=D::Status::CompleteValue);}++groups;
    {Paired p;auto& t=p.t;t.engine.value=true;p.box.origin={400,0,0};p.box.low={-50,-50,-50};p.box.high={50,50,50};
        t.engine.entities[1].push_back(0xfeed1234); // invalid tail detected before any clip
        auto r=t.Run();assert(!r.restartRequired&&!r.inventory.complete&&r.query.status!=D::Status::CompleteValue
            &&!t.filter.hits&&!t.engine.clips&&!r.query.trace.entity);}++groups;
    {Paired p;auto& t=p.t;t.engine.value=true;p.box.origin={400,0,0};p.box.low={-50,-50,-50};p.box.high={50,50,50};
        auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&r.inventory.complete
            &&r.query.trace.allsolid&&t.engine.clips==1&&p.server.enums==2);}++groups;
    for(unsigned mode=0;mode<3;++mode)
    {
        Paired p;auto& t=p.t;
        t.engine.afterEnum=[&]{if(t.engine.enums==2)switch(mode)
        {
            case 0:t.engine.entities[1].clear();break; // still resolves, no longer collidable
            case 1:t.engine.entities[1].push_back(0xfeed3456);break;
            default:t.engine.fault=true;
        }};
        auto r=t.Run();assert(!r.inventory.complete&&r.query.status!=D::Status::CompleteValue
            &&!r.query.trace.entity&&r.restartRequired==(mode==2)&&t.filter.hits==1&&t.engine.clips==1);
        ++groups;
    }
    for(unsigned mode=0;mode<3;++mode)
    {
        Paired p;auto& t=p.t;
        t.engine.afterEnum=[&]{if(t.engine.enums==3)switch(mode)
        {
            case 0:p.stream.Invalidate();break;
            case 1:p.Publish(2);break;
            default:assert(!p.witness.Bind(nullptr,Test::engineBase,A::Domain::Server));
        }};
        auto r=t.Run();assert(!r.inventory.complete&&r.query.status!=D::Status::CompleteValue
            &&!r.query.trace.entity&&!r.restartRequired&&p.server.enums==2&&t.engine.clips==1);
        ++groups;
    }
    // Pass the actual Receiver output across the existing local borrow.
    // Prediction during the next packet must never see the previous frame.
    for(unsigned mode=0;mode<10;++mode)
    {
        namespace L=PortalClientDelivery;
        Paired p;auto& t=p.t;
        L::Receiver receiver;
        L::Pack pack;
        pack.key={8,10,151,0};pack.source=L::Source::CurrentPack;pack.recipient=p.actor;
        pack.snapshot={{0,0,0},{p.actor,395,17},{p.sh,222,31}};
        for(unsigned i=0;i<3;++i)pack.transmit.set(i);
        L::Population observed;
        observed.key=pack.key;observed.player=p.client;observed.transmit=pack.transmit;
        observed.cells.resize(2048,{L::Presence::Empty});
        observed.cells[0]={L::Presence::Active,0,0};
        observed.cells[1]={L::Presence::Active,p.client,17};
        observed.cells[2]={L::Presence::Active,p.ch,31};
        assert(receiver.Begin(pack,{pack.key,L::Packet::Full}));
        assert(receiver.Returned(pack.key,L::Stage::NetworkStart));
        assert(receiver.Created(pack.key,0,0)&&receiver.Created(pack.key,p.client,17)&&receiver.Created(pack.key,p.ch,31));
        assert(receiver.Returned(pack.key,L::Stage::PostStart)&&receiver.Returned(pack.key,L::Stage::PostEnd));
        assert(receiver.Returned(pack.key,L::Stage::NetworkEnd));
        if(mode<4)t.borrow.exit.frame=receiver.Accept(observed);
        else
        {
            ClientScan scan(p);
            if(mode==6)t.memory.Put(scan.frame+12,3u);
            if(mode==7)t.memory.Put(scan.classes+64+20,17u);
            if(mode==8)t.memory.Put(Test::list+40+16+4,0x10000u);
            if(mode==9)t.memory.Put(Test::list+40+8*2047,p.token+8);
            t.borrow.exit.frame=PC::Capture(receiver,t.memory,
                {pack.key,p.client,t.module,t.borrow.clientList,scan.frame},scan);
            if(mode>=6)
            {
                assert(!t.borrow.exit.frame);
                auto rejected=t.Run();
                assert(rejected.query.status!=D::Status::CompleteValue&&!rejected.inventory.complete
                    &&!rejected.query.trace.entity&&!t.engine.clips&&!p.server.clips&&!rejected.restartRequired);
                ++groups;continue;
            }
        }
        assert(t.borrow.exit.frame.Update()==10);
        auto next=[&]{pack.key.update=11;pack.key.tick=152;assert(receiver.Begin(pack,{pack.key,L::Packet::Delta}));};
        if(mode==1)next();
        if(mode==2||mode==5)t.filter.during=next;
        if(mode==3)t.engine.afterEnum=[&]{if(t.engine.enums==3)receiver.Invalidate();};
        auto r=t.Run();
        const bool success=mode==0||mode==4;
        assert((r.query.status==D::Status::CompleteValue)==success&&r.inventory.complete==success);
        assert(!r.restartRequired&&!p.server.clips&&t.engine.clips==((success||mode==3)?1u:0u));
        if(success)assert(r.inventory.update==10&&r.inventory.required==1&&r.inventory.matched==1&&r.query.side==1);
        else assert(!r.query.trace.entity);
        ++groups;
    }
    // A single protected route from actual server-table reads through
    // the independent client scan into the same exit query.
    for(unsigned mode=0;mode<7;++mode)
    {
        Paired p;auto& t=p.t;
        t.borrow.exit.frame={}; // never fall back to the direct fixture
        const LD::Endpoint route{8,16,0,LD::Path::LocalPrimary};
        LD::Ledger ledger(route);
        SS::Borrow b{route,p.actor,t.borrow.engineModule,p.sm,0x42000000,0x43000000,0x44000000};
        CurrentServerFrame(p,b);
        ClientScan scan(p);
        LD::Image img;
        img.tick=151;img.from=-1;img.maximum=3;img.updated=3;img.bits=5;img.bytes={0x15};
        if(mode==1)t.memory.Put(p.sp+0x28,0u);
        const bool committed=SS::Commit(ledger,t.memory,b,LD::Outcome::Committed,img,[]{return true;});
        assert(committed==(mode!=1));
        img.first=2;img.bytes={0xd7}; // same entity bits, different adjacent data
        if(mode==2)img.bytes[0]^=8;
        auto local=route;
        if(mode==3)++local.generation;
        auto key=ledger.Begin(local,img);
        if(mode>=1&&mode<=3)assert(!key.update);
        else
        {
            assert(key.update==1&&ledger.Returned(key,LD::D::Stage::NetworkStart));
            const Word handles[]={0,p.client,p.ch};
            for(unsigned i=0;i<3;++i)
            {
                t.memory.Put(Test::list+44+i*8,0x10000u);
                assert(ledger.Registration(t.memory,{key,PC::Boundary::Added,t.module,
                    t.borrow.clientList,scan.owners[i],handles[i]},scan));
                t.memory.Put(Test::list+44+i*8,0u);
            }
            assert(ledger.Returned(key,LD::D::Stage::PostStart)&&ledger.Returned(key,LD::D::Stage::PostEnd));
            assert(ledger.Returned(key,LD::D::Stage::NetworkEnd));
            if(mode==5)t.memory.Put(scan.classes+64+20,17u);
            t.borrow.exit.frame=ledger.Finish(t.memory,{key,p.client,t.module,t.borrow.clientList,scan.frame},scan);
            assert(bool(t.borrow.exit.frame)==(mode!=5));
        }
        if(mode==4)t.filter.during=[&]{ledger.Invalidate();};
        if(mode==6)t.borrow.scope=DP::Scope::ListRay;
        const bool success=mode==0||mode==6;
        auto r=t.Run();
        assert((r.query.status==D::Status::CompleteValue)==success&&r.inventory.complete==success);
        assert(!r.restartRequired&&!p.server.clips&&t.engine.clips==(success?1u:0u));
        if(success)assert(r.inventory.update==1&&r.inventory.matched==1&&r.query.trace.entity==p.token);
        else assert(!r.query.trace.entity);
        ++groups;
    }
    // Repeat a full, identical local delivery with the same world, slot,
    // player and tick. No stale owner may serve the next exit query.
    namespace Route=PortalLocalRoute;
    namespace Sub=PortalLocalSubmission;
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})for(unsigned mode=0;mode<24;++mode)
    {
        Paired p;auto& t=p.t;auto& m=t.memory;
        t.borrow.scope=scope;t.borrow.exit.frame={};
        Route::Owner owner;
        ClientScan scan(p);
        constexpr Word base=Test::engineBase,state=0x46000008;
        const Route::Client client{8,LD::Path::LocalPrimary,base,state};
        const Route::Delivery input{client,state+8};
        SS::Borrow b{{},p.actor,base,p.sm,0x42000000,0x43000000,0x44000000};
        const auto live=[](){return true;};
        auto deliver=[&](const std::shared_ptr<Route::Link>& link,bool again){
            CurrentServerFrame(p,b);
            m.Put(base+0x4268ec,state-8);m.Put(base+0x6afb68,0u);
            m.Put(state,base+0x36a8a4);m.Put(state+8,base+0x36a814);
            m.Put(base+0x36a8a4+0x3c,base+0x93140);m.Put(base+0x36a814+0x5c,base+0x1ebcb0);
            m.Put(state+0x68,5u);m.Put(state+0x78,33u);m.Put(state+0xd8,0u);
            m.Put(state+0xdc,0u);m.Put(state+0x158,18u);
            m.Put(state+0xc4,151u);m.Put(state+0xcc,UINT32_MAX);
            m.Put(base+0x645558+0x104,18u);m.Put(base+0x645558+0x108,33u);
            m.Put(b.recipient+0xec,5u);
            assert(link->Bind(m,client,live));b.endpoint=link->Endpoint();
            m.Put(b.recipient+0xec,again&&mode==5?2u:6u);
            const auto outcome=Sub::Observer::Send(link,m,b,live,[&](Sub::Observation& o,const Route::Current&){
                auto w=TestSubmission::Write(false,151,3,3);
                if(again&&mode==8)w.copied=false;
                if(again&&mode==11)w.transmitted=false;
                if(again&&mode==12)link->Invalidate();
                o={true,w};return true;
            });
            if(outcome!=Sub::Result::Pending)
            {assert(again&&(mode==5||mode==8||mode==11||mode==12));return LD::I::Frame{};}
            if(again&&mode==6)m.Put(base+0x4268ec,state);
            const auto packet=link->PacketStart();
            const auto key=Sub::Observer::Receive(link,packet,m,input,live,[&](Sub::Receipt& v,const Route::Current&){
                v=TestSubmission::Read(false,3,3);
                if(again&&mode==9)v.entity.bytes[0]^=0x08;
                if(again&&mode==10)v.cursor--;
                if(again&&mode==13)link->Invalidate();
                return true;
            });
            if(!key.update){assert(again&&(mode==6||mode==9||mode==10||mode==13));return LD::I::Frame{};}
            assert(key.update==1&&link->Returned(key,LD::D::Stage::NetworkStart));
            const Word handles[]={0,p.client,p.ch};
            for(unsigned i=0;i<3;++i)
            {
                m.Put(Test::list+44+i*8,0x10000u);
                assert(link->Registration(m,{key,PC::Boundary::Added,t.module,
                    t.borrow.clientList,scan.owners[i],handles[i]},scan));
                m.Put(Test::list+44+i*8,0u);
            }
            assert(link->Returned(key,LD::D::Stage::PostStart)&&link->Returned(key,LD::D::Stage::PostEnd));
            assert(link->Returned(key,LD::D::Stage::NetworkEnd));
            m.Put(state+0x68,6u);m.Put(state+0xcc,again&&mode==4?150u:151u);
            if(!link->Processed(packet,m,input,key,live))
            {assert(again&&mode==4);return LD::I::Frame{};}
            if(again&&mode==14)assert(link->Abort(packet));
            if(again&&mode==15)m.Put(state+0xcc,150u);
            if(again&&mode==16)m.Put(p.token+0xd8,1u);
            if(again&&mode==17)assert(!link->BeforeRelease(m,{key,PC::Boundary::Removing,
                t.module,t.borrow.clientList,p.token,p.ch},scan));
            return link->PacketEnd(packet,m,input,{key,p.client,t.module,t.borrow.clientList,scan.frame},scan,live);
        };
        auto prior=owner.Start();auto before=deliver(prior,false);
        const auto generation=b.endpoint.generation;
        assert(before&&generation);
        auto current=owner.Start();assert(!before);
        auto fresh=deliver(current,true);
        assert(b.endpoint.generation!=generation&&bool(fresh)==(mode<4||mode==7||mode>=18));
        if(mode==1)prior->Close();
        t.borrow.exit.frame=mode==2?before:fresh;
        if(mode==3)t.filter.during=[&]{owner.Stop();};
        if(mode==7)owner.Stop();
        bool released=false;unsigned after=0;
        auto release=[&]{
            assert(!released&&fresh);
            assert(!current->BeforeRelease(m,{{},PC::Boundary::Removing,t.module,
                t.borrow.clientList,p.token,p.ch},scan));
            assert(!fresh);released=true;
        };
        if(mode==18)t.filter.during=release;
        if(mode==19)t.engine.during=release;
        if(mode>=18)t.memory.beforeRead=[&](auto a){
            if(released){++after;return;}
            if((mode==20&&a==p.token)||(mode==21&&p.server.walking&&a==Test::player)
                ||(mode==22&&a==Test::player)||(mode==23&&t.engine.enums==3&&a==Test::world))release();
        };
        auto result=t.Run();
        if(mode>=18)
        {
            std::printf("Direct release: list=%d mode=%u signaled=%d subsequent=%u\n",
                scope==DP::Scope::ListRay,mode,released,after);std::fflush(stdout);
            assert(released&&!after&&!result.query.trace.entity&&!result.restartRequired);
        }
        const bool ok=mode<2;
        assert((result.query.status==D::Status::CompleteValue)==ok&&result.inventory.complete==ok);
        assert(!result.restartRequired&&!p.server.clips&&t.engine.clips==((ok||mode==19||mode==23)?1u:0u));
        if(ok)assert(result.inventory.matched==1&&result.query.trace.entity==p.token);
        else assert(!result.query.trace.entity);
        ++groups;
    }
    // Queue bookkeeping can outlive the mark, and the published inventory
    // can outlive its last successful scan. Test both query entry points.
    constexpr Word queue=Test::list+0x8044,addresses=0x41000000;
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})for(unsigned mode=0;mode<21;++mode)
    {
        Paired p;auto& t=p.t;auto& mem=t.memory;t.borrow.scope=scope;
        auto frame=t.borrow.exit.frame;
        auto mark=[&]{mem.Put(p.token+0xd8,0x80000001u);};
        auto queued=[&](Word entity,Word depth){
            mem.Put(queue,addresses);mem.Put(queue+4,1u);mem.Put(queue+12,1u);
            mem.Put(queue+16,addresses);mem.Put(queue+20,depth);mem.Put(addresses,entity);
        };
        switch(mode)
        {
        case 0:mark();break;
        case 1:t.filter.during=mark;break;
        case 2:t.engine.during=mark;break;
        case 3:t.engine.afterEnum=[&]{if(t.engine.enums==2)mark();};break;
        case 4:t.engine.afterEnum=[&]{if(t.engine.enums==3)mark();};break;
        case 5:mem.Put(Test::player+0xd8,1u);break;
        case 6:mem.Put(Test::world+0xd8,1u);break;
        case 7:queued(p.token,0);break; // flag already cleared, handle still present
        case 8:queued(p.token,2);break; // queue insertion before flag update
        case 9:mem.Put(queue+20,3u);break; // nested empty scope
        case 10:queued(0xbad0000,2);break; // unrelated pending object
        case 11:mem.Put(p.token+0xd8,0xfffffffeu);break;
        case 12:queued(0xbad0000,1);t.engine.during=[&]{mem.Put(addresses,p.token);};break;
        case 13:t.filter.during=[&]{queued(p.token,1);};break;
        case 14:t.engine.afterEnum=[&]{if(t.engine.enums==3)queued(p.token,0);};break;
        case 15:mem.Put(0x01200200+28,0u);break;
        case 16:mem.bytes.erase(p.token+0xd8);break;
        case 17:queued(0xbad0000,1);mem.Put(queue+12,2u);break;
        case 18:mem.Put(queue+20,UINT32_MAX);break;
        case 19:queued(0xbad0000,1);mem.bytes.erase(addresses);break;
        case 20:queued(0xbad0000,2);t.filter.during=[&]{mem.Put(queue+20,1u);};break;
        }
        const auto result=t.Run();
        const bool ok=mode>=9&&mode<=11;
        if((result.query.status==D::Status::CompleteValue)!=ok||result.inventory.complete!=ok)
            std::fprintf(stderr,"removal mode=%u result=%s\n",mode,result.detail);
        assert((result.query.status==D::Status::CompleteValue)==ok&&result.inventory.complete==ok);
        assert(!result.restartRequired&&!t.faults&&!p.server.clips);
        if(ok)assert(frame&&result.query.trace.entity==p.token&&t.engine.clips==1);
        else
        {
            assert(!result.query.trace.entity);
            if(mode<=8||mode==12||mode==13||mode==14)
            {
                mem.Put(p.token+0xd8,0u);mem.Put(Test::world+0xd8,0u);mem.Put(Test::player+0xd8,0u);
                mem.Put(queue+12,0u);mem.Put(queue+20,0u);
                Word untouched=17;assert(!frame&&!frame.ClientFor(p.sh,untouched)&&untouched==17);
            }
            if(mode==0||mode==1||mode==5||mode==6||mode==7||mode==8||mode==13)
                assert(!t.engine.clips);
        }
        ++groups;
    }
    // A denied entrance entity is still an input to this decision. It may
    // start disappearing on a later callback and never become the winner.
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})for(unsigned mode=0;mode<8;++mode)
    {
        Paired p;auto& t=p.t;t.borrow.scope=scope;
        const Word local=Test::entity+0x5000,nearby=Test::entity+0x6000;
        t.Add(local,0xada00803);t.Add(nearby,0x37003);
        t.engine.entities[0]={nearby};t.filter.allow=false;
        auto f=t.borrow.exit.frame;
        if(mode==0)t.engine.afterEnum=[&]{if(t.engine.enums==1)t.memory.Put(nearby+0xd8,1u);};
        if(mode==1)t.engine.afterEnum=[&]{if(t.engine.enums==3)t.memory.Put(nearby+0xd8,1u);};
        if(mode==2)t.filter.during=[&]{if(t.filter.hits==2)t.memory.Put(nearby+0xd8,1u);};
        if(mode==3)t.filter.during=[&]{if(t.filter.hits==2){f.Revoke();t.memory.Put(nearby+0xd8,0u);}};
        if(mode==4)t.engine.entities[0]={local};
        if(mode==5)t.engine.entities[1].push_back(local);
        if(mode==4||mode==5)t.memory.Put(local+0xd8,1u);
        if(mode==6)t.engine.afterEnum=[&]{if(t.engine.enums==3)t.memory.Put(Test::player+0xd8,1u);};
        auto r=t.Run();
        const bool ok=mode==7;
        if((r.query.status==D::Status::CompleteValue)!=ok)
            std::fprintf(stderr,"late removal mode=%u result=%s\n",mode,r.detail);
        assert((r.query.status==D::Status::CompleteValue)==ok&&r.inventory.complete==ok);
        assert(!r.restartRequired&&!t.engine.clips&&!p.server.clips&&!r.query.trace.entity);
        assert(bool(f)==(mode==4||mode==5||ok));
        ++groups;
    }
    // Each callback can revoke a different part of the borrow. Denials and
    // the last client enumeration must be checked too.
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    for(unsigned stage=0;stage<4;++stage)for(unsigned cause=0;cause<4;++cause)
    {
        Paired p;auto& t=p.t;auto frame=t.borrow.exit.frame;
        t.borrow.scope=scope;t.filter.allow=stage!=1;
        unsigned fired=0;
        auto invalidate=[&]{
            ++fired;
            if(cause==0)t.live=false;
            if(cause==1)t.f.gate.Revoke();
            if(cause==2)t.f.store.Revoke();
            if(cause==3){std::thread worker([&]{assert(frame.Revoke());});worker.join();}
        };
        if(stage<2)t.filter.during=invalidate;
        if(stage==2)t.engine.during=invalidate;
        if(stage==3)t.engine.afterEnum=[&]{if(t.engine.enums==2)invalidate();};
        const auto result=t.Run();
        assert(fired==1&&t.filter.hits==unsigned(stage!=3)&&t.engine.clips==unsigned(stage==2));
        assert(!result.inventory.complete&&!result.query.trace.entity&&!result.restartRequired);
        assert(result.query.status!=D::Status::CompleteValue&&!t.faults&&!p.server.clips);
        assert(t.engine.enums==2&&p.server.enums==1);
        if(stage==3)assert(result.query.status==D::Status::Stale
            &&!std::strcmp(result.query.reason,"invalidated-after-enumeration"));
        ++groups;
    }
    // A second, individually valid table must not make a torn read valid.
    // Exercise visitor entry, allow, deny and clip separately, including
    // replacement of an earlier member while sampling the last one.
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    for(unsigned when=0;when<4;++when)for(unsigned change=0;change<6;++change)
    {
        Paired p;auto& t=p.t;auto& m=t.memory;auto frame=t.borrow.exit.frame;
        t.borrow.scope=scope;t.filter.allow=when!=2;
        bool touched=false;
        m.beforeRead=[&](std::uintptr_t address){
            if(touched||address!=p.token+0xd8||t.engine.enums!=2
                ||t.filter.hits!=unsigned(when!=0)||t.engine.clips!=unsigned(when==3))return;
            touched=true;
            const Word replacement=0x01500100;
            if(change<3)
            {
                m.Put(replacement+8,t.module+0x42110);
                m.Put(replacement+12,t.module+0x194d0);
                m.Put(replacement+28,t.module+0x19510);
                m.Put(change==0?p.token:change==1?Test::player:Test::world,replacement);
            }
            if(change==3){m.Put(replacement+8,t.module+0xbb4c0);m.Put(Test::list,replacement);}
            if(change==4)frame.Revoke();
            // change 5 leaves all fields unchanged.
        };
        const auto result=t.Run();const bool ok=change==5;
        if(!touched||(result.query.status==D::Status::CompleteValue)!=ok)
            std::fprintf(stderr,"mixed read when=%u change=%u touched=%d result=%s\n",when,change,touched,result.detail);
        assert(touched&&(result.query.status==D::Status::CompleteValue)==ok&&result.inventory.complete==ok);
        assert(!t.faults&&!result.restartRequired&&!p.server.clips);
        assert(t.filter.hits==unsigned(ok||when!=0)&&t.engine.clips==unsigned(ok?when!=2:when==3));
        if(!ok)assert(!result.query.trace.entity);
        ++groups;
    }
    return groups;
}
static bool WitnessAddress(std::uintptr_t a)
{
    // Only the fixture's independent list, actors and primary tables.
    return a==Paired::sm+0x75e9b8||(a>=Paired::sm+0x7e0760&&a<Paired::sm+0x7f0764)
        ||(a>=Paired::sw&&a<Paired::se+0x400)||(a>=0x12000000&&a<0x12000300);
}
static unsigned PredictionTests()
{
    using E=HP::Event;
    unsigned cases=0;
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    {
        // Pass the exact frame, command and invocation values even in the
        // negative cases. None should be enough to enable server reads.
        for(unsigned i=0;i<10;++i)
        {
            Paired p,other;auto& t=p.t;t.borrow.scope=scope;
            HP::Session host;const auto c=host.Begin(HP::Mode::Threaded,8);
            if(i==1)assert(c.Observe(E::PacketBegin)&&c.Observe(E::ArrivalBegin));
            else if(i!=0)assert(c.BeginNormal(t.borrow.exit.frame));
            HP::CommandScope cmd(c,t.f.gate,t.call.player,t.call.execution);
            t.borrow.exit.prediction=cmd.Exit();
            switch(i)
            {
            case 0:assert(c.BeginNormal(t.borrow.exit.frame));break; // cannot upgrade earlier command
            case 2:t.borrow.exit.frame=other.t.borrow.exit.frame;break;
            case 3:c.Cancel();break;
            case 4:assert(c.Observe(E::NormalEnd));break;
            case 5:assert(c.Observe(E::NormalEnd)&&c.Observe(E::BeforeDispatch));break;
            case 6:assert(c.Observe(E::NormalEnd)&&c.Observe(E::BeforeDispatch)&&c.Observe(E::AfterJoin));break;
            case 7:assert(!c.Observe(E::BeforeDispatch));break;
            case 8:assert(!host.Begin(HP::Mode::Serial,8));break;
            }
            unsigned reads=0;t.memory.beforeRead=[&](auto a){reads+=unsigned(WitnessAddress(a));};
            auto query=[&](A::Ticket ticket){
                return DP::Query(t.f.environment,t.f.gate,ticket,t.call,t.borrow,t.f.Live(),t.memory,t.adapter);};
            DP::Result r;
            if(i==9)
            {
                HP::CommandScope replay(c,t.f.gate,t.call.player,t.call.execution);
                r=query(replay.Get()); // permit is still the outer scope's
            }
            else r=query(cmd.Get());
            assert(!reads&&!p.server.enums&&!t.engine.clips&&!t.filter.hits&&!r.inventory.complete);
            assert(!r.restartRequired&&!r.query.trace.entity&&r.query.status!=D::Status::CompleteValue);
            assert(!std::strcmp(r.detail,"remote-client-prediction-unavailable"));++cases;
        }
        unsigned observed=0;
        for(unsigned stop=0;stop<=observed;++stop)
        {
            Paired p;auto& t=p.t;t.borrow.scope=scope;t.call.execution.predictionPass=1;
            HP::Session host;const auto c=host.Begin(HP::Mode::Threaded,8);
            assert(c.Observe(E::PacketBegin)&&c.Observe(E::ArrivalBegin)&&c.Observe(E::ArrivalEnd));
            assert(c.Observe(E::PacketEnd)&&c.BeginNormal(t.borrow.exit.frame));
            HP::CommandScope cmd(c,t.f.gate,t.call.player,t.call.execution);
            t.borrow.exit.prediction=cmd.Exit();
            unsigned reads=0;
            t.memory.beforeRead=[&](auto a){
                if(WitnessAddress(a)&&++reads==stop)std::thread([c]{c.Cancel();}).join();
            };
            const auto r=DP::Query(t.f.environment,t.f.gate,cmd.Get(),t.call,t.borrow,t.f.Live(),t.memory,t.adapter);
            assert(!r.restartRequired&&!t.faults&&!p.server.clips&&t.borrow.exit.frame);
            if(!stop)
            {
                assert(r.query.status==D::Status::CompleteValue&&r.inventory.complete);
                assert(reads&&p.server.enums==2&&t.engine.clips==1&&r.query.trace.entity==p.token);
                observed=reads;assert(observed<1024);
            }
            else
            {
                assert(reads==stop&&!c);
                assert(!r.inventory.complete&&r.query.status!=D::Status::CompleteValue);
                assert(r.query.source==D::Source::None&&!r.query.trace.entity);
            }
            ++cases;
        }
        std::printf("Witness cancellation: list=%d stopped at each of %u reads.\n",scope==DP::Scope::ListRay,observed);
        for(unsigned i=0;i<10;++i)
        {
            Paired p;auto& t=p.t;t.borrow.scope=scope;
            HP::Session host;const auto c=host.Begin(HP::Mode::Serial,8);
            assert(c.Observe(E::InlineServerBegin)&&c.Observe(E::InlineServerEnd)&&c.BeginNormal(t.borrow.exit.frame));
            HP::CommandScope cmd(c,t.f.gate,t.call.player,t.call.execution);
            t.borrow.exit.prediction=cmd.Exit();
            bool stopped=false;unsigned after=0;
            auto stop=[&]{
                assert(!stopped);stopped=true;
                if(i==9)assert(c.Observe(E::NormalEnd));
                else std::thread([c]{c.Cancel();}).join();
            };
            p.server.afterEnum=[&]{if((i==0&&p.server.enums==1)||(i==1&&p.server.enums==2))stop();};
            t.engine.afterEnum=[&]{if(i>=2&&i<=4&&t.engine.enums==i-1)stop();};
            t.filter.during=[&]{if(i==5||i==9)stop();};
            t.engine.during=[&]{if(i==6)stop();};
            t.borrow.current=[&]{
                if(!stopped&&((i==7&&p.server.enums==1)||(i==8&&t.engine.enums==3)))stop();
                return true;
            };
            t.memory.beforeRead=[&](auto a){if(stopped&&WitnessAddress(a))++after;};
            const auto r=DP::Query(t.f.environment,t.f.gate,cmd.Get(),t.call,t.borrow,t.f.Live(),t.memory,t.adapter);
            assert(stopped&&!after&&!r.restartRequired&&!t.faults&&!p.server.clips&&t.borrow.exit.frame);
            assert(!r.inventory.complete&&!r.query.trace.entity&&r.query.source==D::Source::None);
            assert(r.query.status!=D::Status::CompleteValue);
            if(i==0||i==2||i==3||i==5||i==7||i==9)assert(!t.engine.clips);
            ++cases;
        }
    }
    return cases;
}
static unsigned CommandStops()
{
    unsigned cases=0;
    for(auto domain:{A::Domain::Server,A::Domain::Client})
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    {
        unsigned total=0,leaked=0,worst=0,afterClip=0;
        for(unsigned stop=0;stop<=total;++stop)
        {
            Test t(domain);t.borrow.scope=scope;
            unsigned reads=0;
            t.memory.beforeRead=[&](auto){
                if(++reads==stop)t.f.gate.Revoke();
            };
            const auto result=t.Run();
            assert(!result.restartRequired&&!t.faults);
            if(!stop)
            {
                assert(result.query.status==D::Status::CompleteValue&&result.query.trace.entity==Test::entity);
                total=reads;assert(total>1&&total<4096);
                continue;
            }
            assert(reads>=stop&&!result.inventory.complete&&result.query.status!=D::Status::CompleteValue);
            assert(!result.query.trace.entity&&result.query.source==D::Source::None);
            if(reads>stop)++leaked;
            if(reads-stop>worst)worst=reads-stop;
            if(t.engine.clips)++afterClip;
        }
        std::printf("Command stop: server=%d list=%d positions=%u continued=%u max=%u clipped=%u\n",
            domain==A::Domain::Server,scope==DP::Scope::ListRay,total,leaked,worst,afterClip);
        std::fflush(stdout);
        assert(!leaked&&afterClip);
        ++cases;
    }
    return cases;
}
static unsigned WriterStops()
{
    unsigned groups=0;
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    {
        // Even the very last word of a lookup must be rejected if a writer
        // cancels in flight. Counting subsequent reads alone cannot tell
        // whether the provider accepted this world and blamed the player.
        for(auto domain:{A::Domain::Server,A::Domain::Client})
        {
            Test t(domain);t.borrow.scope=scope;
            unsigned total=0,reads=0;
            t.memory.beforeRead=[&](auto){++total;};
            assert(PortalNativeEntityIdentity::Read(t.memory,Test::world,t.module,domain).complete&&total);
            const auto signal=t.f.gate.CaptureRevocation();
            t.memory.beforeRead=[&](auto){if(++reads==total)assert(signal.Revoke());};
            const auto r=t.Run();
            assert(reads==total&&!signal&&!t.filter.types&&!t.engine.enums&&!r.restartRequired);
            assert(r.query.status!=D::Status::CompleteValue&&!std::strcmp(r.detail,"world-identity-unavailable"));
            ++groups;
        }
        // The control is cancelled from a foreign thread. Keep all handles,
        // addresses, flags and slots intact: the signal may precede every
        // observable change to the object.
        for(unsigned phase=0;phase<9;++phase)
        {
            Test t;t.borrow.scope=scope;
            const auto signal=t.f.gate.CaptureRevocation();assert(signal);
            bool stopped=false;unsigned after=0;
            auto cancel=[&]{
                assert(!stopped);stopped=true;
                std::thread([signal]{assert(signal.Revoke());}).join();
            };
            if(phase==0)cancel();
            if(phase==1)t.borrow.current=[&]{if(!stopped)cancel();return true;};
            if(phase==4)t.engine.afterEnum=cancel;
            if(phase==5||phase==6){t.filter.allow=phase==5;t.filter.during=cancel;}
            if(phase==7)t.engine.during=cancel;
            t.memory.beforeRead=[&](auto){
                if(stopped){++after;return;}
                if(phase==2||(phase==3&&t.engine.walking)||(phase==8&&t.engine.clips))cancel();
            };
            const auto r=t.Run();
            assert(stopped&&!after&&!signal&&!t.f.gate.CaptureRevocation());
            assert(!r.inventory.complete&&r.query.status!=D::Status::CompleteValue&&!r.query.trace.entity);
            assert(!r.restartRequired&&!t.faults&&t.engine.clips==unsigned(phase>=7));
            assert(t.filter.hits==unsigned(phase>=5));
            ++groups;
        }
        // Losing the command is independent of losing network registration.
        // Include cancellations before the client lifetime check has opened
        // and after it starts borrowing the server's supporting evidence.
        for(unsigned phase=0;phase<6;++phase)
        {
            Paired p;auto& t=p.t;t.borrow.scope=scope;
            const auto publication=t.borrow.exit.frame;
            const auto signal=t.f.gate.CaptureRevocation();assert(signal);
            unsigned after=0;bool stopped=false;
            t.memory.beforeRead=[&](auto address){
                if(stopped){++after;return;}
                if(phase==0||(phase==1&&address==Test::list+0x8044)
                    ||(phase==2&&t.engine.walking)||(phase==3&&WitnessAddress(address))
                    ||(phase==4&&p.server.walking)||(phase==5&&t.engine.clips))
                {
                    std::thread([signal]{assert(signal.Revoke());}).join();
                    stopped=true;
                }
            };
            const auto r=t.Run();
            if(!stopped||after||!publication)
                std::fprintf(stderr,"Command only: phase=%u signaled=%d after=%u frame=%d\n",phase,stopped,after,bool(publication));
            assert(stopped&&!after&&publication&&!r.inventory.complete&&!r.restartRequired&&!t.faults);
            assert(!r.query.trace.entity&&r.query.status!=D::Status::CompleteValue&&!p.server.clips);
            ++groups;
        }
        {
            Test t;t.borrow.scope=scope;auto old=t.f.gate.CaptureRevocation();
            assert(old&&t.f.gate.Bind(t.f.environment.Bound().query));
            auto current=t.f.gate.CaptureRevocation();
            t.filter.during=[old]{std::thread([old]{assert(!old.Revoke());}).join();};
            const auto r=t.Run();
            assert(current&&r.query.status==D::Status::CompleteValue&&r.query.trace.entity==Test::entity);
            ++groups;
        }
    }
    return groups;
}
static unsigned ReentryTests()
{
    unsigned cases=0;
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    {
        for(unsigned phase=0;phase<6;++phase)
        {
            Test outer;outer.borrow.scope=scope;
            Test nested(A::Domain::Client);
            unsigned attempts=0,reads=0;
            nested.memory.beforeRead=[&](auto){++reads;};
            auto tryNested=[&]{
                if(attempts++)return;
                const auto inner=nested.Run();
                if(inner.query.status==D::Status::CompleteValue||reads)
                    std::fprintf(stderr,"Reentry phase=%u complete=%d reads=%u filters=%u clips=%u\n",
                        phase,inner.query.status==D::Status::CompleteValue,reads,nested.filter.hits,nested.engine.clips);
                assert(inner.query.status==D::Status::Unavailable&&!inner.query.trace.entity&&!inner.restartRequired);
                assert(!reads&&!nested.filter.types&&!nested.engine.enums&&!nested.f.native.queries);
            };
            switch(phase)
            {
            case 0:outer.filter.during=tryNested;break;
            case 1:outer.engine.during=tryNested;break;
            case 2:outer.borrow.current=[&]{tryNested();return true;};break;
            case 3:outer.memory.beforeRead=[&](auto){tryNested();};break;
            case 4:outer.engine.afterEnum=tryNested;break;
            case 5:outer.filter.fault=true;outer.borrow.nativeFailure=tryNested;break;
            }
            const auto result=outer.Run();
            assert(attempts&&result.restartRequired==(phase==5));
            assert((result.query.status==D::Status::CompleteValue)==(phase!=5));
            assert(nested.Run().query.status==D::Status::CompleteValue);
            ++cases;
        }
        {
            Test t;t.borrow.scope=scope;
            const auto binding=t.f.environment.Bound().query;
            bool entered=false,rebound=false;
            t.filter.during=[&]{
                entered=true;t.f.gate.Revoke();rebound=t.f.gate.Bind(binding);
            };
            const auto r=t.Run();
            if(rebound)std::fprintf(stderr,"Binding replaced inside filter: %d\n",rebound);
            assert(entered&&!rebound&&r.query.status!=D::Status::CompleteValue&&!t.engine.clips&&!r.restartRequired);
            assert(t.f.gate.Bind(binding));
            ++cases;
        }
        {
            Test t;t.borrow.scope=scope;
            PortalStaticNative::Extractor extractor;
            const auto prepare=[&]{
                return DP::PrepareStudio(t.f.environment,t.f.environment.Bound().query,t.f.Live(),{},
                    t.memory,t.adapter,extractor,{});
            };
            t.filter.during=[&]{assert(prepare().status==PortalStudioGeometry::Status::Busy);};
            assert(t.Run().query.status==D::Status::CompleteValue&&t.filter.hits==1);
            assert(prepare().status==PortalStudioGeometry::Status::Idle);
            ++cases;
        }
    }
    return cases;
}
static unsigned PartitionChanges()
{
    using Change=A::PartitionChange;
    using State=Change::Status;
    unsigned groups=0;
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    {
        // A captured host object may be released with the backend's last
        // callback copy, after the last normal validity check has returned.
        {
            struct Cleanup
            {
                std::function<void()> end;
                bool operator()()const{return true;}
                ~Cleanup(){end();}
            };
            std::unique_ptr<Change> pending;
            Paired p;auto& t=p.t;t.borrow.scope=scope;
            const auto signal=t.f.gate.CaptureRevocation();
            bool armed=false;
            t.borrow.current=Cleanup{[&]{
                if(armed&&!pending)
                {
                    pending=std::make_unique<Change>(signal);
                    assert(pending->Poll()==State::Draining);
                }
            }};
            t.engine.onReturn=[&]{if(t.engine.enums==3)armed=true;};
            const auto result=t.Run();armed=false;t.borrow.current={};
            assert(pending&&pending->Poll()==State::Ready&&pending->Complete());
            assert(result.query.status==D::Status::Stale&&!result.query.trace.entity&&!result.inventory.complete);
            assert(!result.restartRequired&&t.engine.clips==1&&t.borrow.exit.frame);
            ++groups;
        }
        for(unsigned phase=0;phase<16;++phase)
        {
            Paired p;auto& t=p.t;t.borrow.scope=scope;
            const auto signal=t.f.gate.CaptureRevocation();assert(signal);
            const auto binding=t.f.environment.Bound().query;
            const auto frame=t.borrow.exit.frame;
            std::unique_ptr<Change> pending;
            unsigned late=0,notifications=0;
            auto writer=[&]{
                if(pending)return;
                auto request=[&]{
                    pending=std::make_unique<Change>(signal);++notifications;
                    assert(pending->Poll()==State::Draining&&!pending->Complete());
                };
                if(phase%2)std::thread(request).join();
                else request();
                assert(!signal&&pending->Poll()==State::Draining);
            };
            // Arrival before the iterator's first callback, and the return
            // edge after all callbacks, on both independent partitions.
            t.engine.beforeEnum=[&]{if(phase<3&&t.engine.enums==phase+1)writer();};
            p.server.beforeEnum=[&]{if(phase>=3&&phase<5&&p.server.enums==phase-2)writer();};
            t.engine.onReturn=[&]{if(phase>=5&&phase<8&&t.engine.enums==phase-4)writer();};
            p.server.onReturn=[&]{if(phase>=8&&phase<10&&p.server.enums==phase-7)writer();};
            if(phase==10||phase==11){t.filter.during=writer;t.filter.allow=phase==10;}
            if(phase==12)t.engine.during=writer;
            if(phase==13)t.borrow.current=[&]{writer();return true;};
            t.memory.beforeRead=[&](auto){
                if(pending){++late;return;}
                if((phase==14&&t.engine.walking)||(phase==15&&p.server.walking))writer();
            };
            const auto r=t.Run();
            assert(notifications==1&&pending&&pending->Poll()==State::Ready);
            assert(frame&&!late&&!r.inventory.complete&&!r.restartRequired&&!t.faults);
            assert(r.query.status!=D::Status::CompleteValue&&!r.query.trace.entity&&!p.server.clips);
            assert(!t.f.gate.Bind(binding)&&pending->Poll()==State::Ready);
            // Waiting, even after all reads have returned, does not grant
            // another binding until the writer has completed its work.
            t.engine.beforeEnum={};p.server.beforeEnum={};t.engine.onReturn={};p.server.onReturn={};
            t.engine.during={};t.filter.during={};t.borrow.current=[] {return true;};
            const auto blocked=t.Run();
            assert(blocked.query.status!=D::Status::CompleteValue&&!late&&!blocked.restartRequired);
            t.memory.beforeRead={};t.filter.allow=true;
            p.server.entities[0].clear();t.engine.entities[1].clear();
            t.engine.enums=t.engine.clips=p.server.enums=t.filter.hits=t.f.native.queries=0;
            assert(pending->Complete()&&!pending->Complete()&&t.f.gate.Bind(binding));
            const auto moved=t.Run();
            assert(moved.query.status==D::Status::CompleteValue&&moved.inventory.complete);
            assert(!moved.inventory.required&&!moved.inventory.matched&&!t.filter.hits&&!t.engine.clips);
            assert(p.server.enums==2&&t.engine.enums==3);
            ++groups;
        }
        for(auto domain:{A::Domain::Server,A::Domain::Client})
        for(unsigned phase=0;phase<5;++phase)
        {
            Test t(domain);t.borrow.scope=scope;
            const auto binding=t.f.environment.Bound().query;
            const auto signal=t.f.gate.CaptureRevocation();assert(signal);
            std::unique_ptr<Change> pending;
            auto change=[&]{
                pending=std::make_unique<Change>(signal);
                assert(pending->Poll()==State::Draining);
            };
            switch(phase)
            {
            case 0:t.engine.beforeEnum=change;break;
            case 1:t.engine.onReturn=change;break;
            case 2:t.filter.during=change;break;
            case 3:t.engine.during=change;break;
            case 4:t.borrow.current=[&]()->bool{change();throw 1;};break;
            }
            const auto r=t.Run();
            assert(pending&&pending->Poll()==State::Ready&&!r.restartRequired&&!r.query.trace.entity);
            assert(r.query.status!=D::Status::CompleteValue&&!t.f.gate.Bind(binding));
            assert(pending->Complete()&&t.f.gate.Bind(binding));
            ++groups;
        }
        // Earlier capture of both bindings. A writer must check both,
        // including a reader still using the other partition as a witness.
        {
            Test server;Paired p;auto& t=p.t;t.borrow.scope=scope;
            const auto local=t.f.gate.CaptureRevocation(),other=server.f.gate.CaptureRevocation();
            std::unique_ptr<Change> a,b;
            p.server.beforeEnum=[&]{
                a=std::make_unique<Change>(other);b=std::make_unique<Change>(local);
                assert(a->Poll()==State::Ready&&b->Poll()==State::Draining);
            };
            const auto r=t.Run();
            assert(a&&b&&a->Poll()==State::Ready&&b->Poll()==State::Ready&&!r.inventory.complete);
            assert(!t.engine.clips&&!p.server.clips);
            assert(a->Complete()&&b->Complete());
            ++groups;
        }
    }
    return groups;
}
// Keep the real provider, static owner, ticket, filter and selected domain
// together. The native scene and the contacts are controlled inputs.
static unsigned MovementConsumers()
{
    namespace I=PortalNativeEntityIdentity;
    unsigned groups=0;
    const C::Sweep sweep{{4,0,0},{-4,0,-2},{-1,-1,-1},{1,1,1}};
    for(auto route:{DP::Scope::EngineRay,DP::Scope::ListRay})
    {
        for(auto domain:{A::Domain::Server,A::Domain::Client})
        for(unsigned mode=0;mode<6;++mode)
        {
            Test t(domain);t.call.kind=R::Kind::Ground;t.borrow.scope=route;
            t.Prop(0);t.filter.type=3;
            A::CommandScope command(t.f.gate,t.call.player,t.call.execution);
            C::DynamicContext c;
            c.world=t.call.request.world;c.worldHandle=0;c.pair=t.call.request.version.pair;
            c.current=[&]{return t.live&&t.f.gate.Current(command.Get(),t.call.player,t.call.execution,t.f.environment.Bound().query);};
            unsigned resolves=0;
            c.resolve=[&](Word token,Word& handle){
                ++resolves;
                const auto hit=I::Read(t.memory,token,t.module,t.domain);
                handle=hit.handle;return hit.complete;
            };
            // The fixture includes one local prop. Arm its value only when
            // its actual filter has been called, never by model ordinal.
            bool prop=false;
            std::vector<Word> order;
            t.filter.during=[&]{
                assert(!prop&&t.filter.mask==t.call.request.mask);
                prop=t.filter.entity==Test::propBase;
                order.push_back(t.filter.entity);
            };
            t.f.native.result=[&](S::Q::Trace& hit){
                if(!prop)return;
                prop=false;
                hit.normal[2]=1;
                hit.fraction=mode==4?.5f:mode==5?0.f:.25f;
                hit.startsolid=mode==4||mode==5;hit.allsolid=mode==5;
                for(unsigned i=0;i<3;++i)hit.end[i]=hit.start[i]+hit.fraction*t.call.request.ray.delta[i];
            };
            t.engine.contact=[&](S::Q::Trace& hit){
                if(mode==1)hit.fraction=std::nextafter(.25f,0.f);
                if(mode==2||mode==3)hit.startsolid=1;
                if(mode==3){hit.allsolid=1;hit.fraction=0;}
                for(unsigned i=0;i<3;++i)hit.end[i]=hit.start[i]+hit.fraction*t.engine.ray.delta[i];
            };
            c.query=[&](const S::Q::Ray& ray,Word mask){
                assert(mask==t.call.request.mask);
                t.engine.enums=0;t.call.request.ray=ray;
                const auto r=DP::Query(t.f.environment,t.f.gate,command.Get(),t.call,t.borrow,t.f.Live(),t.memory,t.adapter);
                assert(!prop&&!r.restartRequired&&r.query.status==D::Status::CompleteValue);
                assert(r.staticQuery.trace.hitbox==1&&r.propFilters==1);
                if(mode!=5)assert(!std::memcmp(&ray,&t.engine.ray,sizeof(ray)));
                return C::DynamicSample{t.call.request,r.query};
            };
            C::GroundInput in;in.mask=t.call.request.mask;in.sweep=sweep;in.restore=1;
            in.initial.fraction=.75f;in.initial.end[2]=-1.5f;
            const auto ground=C::DynamicGround(in,c);
            const bool floor=mode==0||mode==5;
            assert(ground.status==C::Status::CompleteValue&&resolves==1);
            assert(ground.calls==(floor?1u:4u));
            assert(ground.trace.fraction==.75f&&ground.trace.end[2]==-1.5f);
            assert(ground.trace.entity==(floor?Test::world:Test::entity));
            assert(ground.trace.normal[2]==(floor?1.f:0.f));
            assert(ground.trace.startsolid==(mode>=2)&&ground.trace.allsolid==(mode==3||mode==5));
            assert(ground.query.source==(floor?D::Source::Static:D::Source::Dynamic));
            assert(ground.trace.hitbox==(floor?1u:0u)&&ground.query.surfaceName==(floor?"**studio**":"dynamic-material"));
            if(!floor)assert(ground.query.entity.handle==t.handle&&ground.query.entity.domain==domain);
            if(mode==1)assert(ground.query.trace.fraction==std::nextafter(.25f,0.f));
            assert(order.size()==ground.calls*(mode==5?1u:2u));
            for(unsigned i=0;i<order.size();++i)assert(order[i]==(i%2?Test::entity:Test::propBase));
            assert(t.engine.clips==(mode==5?0u:ground.calls));
            ++groups;
        }
        // The client resolves the remote winner after the second mask.
        // The filter expires with the inner provider, before that mask.
        for(unsigned mode=0;mode<6;++mode)
        {
            Paired p;auto& t=p.t;t.call.kind=R::Kind::Position;t.borrow.scope=route;
            HP::Session host;auto cycle=host.Begin(HP::Mode::Serial,t.call.player.map);
            assert(cycle.BeginNormal(t.borrow.exit.frame));
            HP::CommandScope command(cycle,t.f.gate,t.call.player,t.call.execution);
            t.borrow.exit.prediction=command.Exit();
            C::DynamicContext c;
            c.world=t.call.request.world;c.worldHandle=0;c.pair=t.call.request.version.pair;
            c.current=[&]{return t.borrow.exit.prediction.Current(t.f.gate,t.call.player,t.call.execution,
                t.f.environment.Bound().query,t.borrow.exit.frame,0);};
            t.engine.contact=[&](S::Q::Trace& hit){
                if(mode==1)return;
                hit.fraction=0;hit.startsolid=hit.allsolid=1;
            };
            unsigned masks=0,resolves=0;
            bool inside=false;
            t.borrow.current=[&]{return inside;};
            c.query=[&](const S::Q::Ray& ray,Word mask){
                assert(!inside&&!ray.swept&&masks==1&&mask==t.call.request.mask);
                t.call.request.ray=ray;inside=true;
                auto r=DP::Query(t.f.environment,t.f.gate,command.Get(),t.call,t.borrow,t.f.Live(),t.memory,t.adapter);
                inside=false;
                assert(!r.restartRequired&&r.inventory.complete&&r.query.status==D::Status::CompleteValue);
                assert(r.query.side==1&&r.query.entity.handle==p.ch&&r.query.trace.entity==p.token);
                return C::DynamicSample{t.call.request,r.query};
            };
            c.resolve=[&](Word entity,Word& handle){
                assert(!inside&&masks==2&&entity==p.token);++resolves;
                const auto hit=I::Read(t.memory,entity,t.module,t.domain);
                handle=hit.handle;return hit.complete;
            };
            auto stationary=sweep;stationary.end=stationary.start;
            auto position=C::DynamicPosition(stationary,c,[&](Word& mask){
                assert(!inside);mask=t.call.request.mask;
                if(++masks==2)
                {
                    if(mode==2)mask=2;
                    if(mode==3)t.Add(p.token,p.ch^(1u<<16));
                    if(mode==4)cycle.Cancel();
                    if(mode==5)t.f.gate.Revoke();
                }
                return true;
            });
            assert(masks==2&&position.calls==1&&p.server.enums==2&&!p.server.clips&&t.engine.clips==1);
            assert(resolves==(mode==0||mode==1||mode==3?1u:0u));
            assert((position.status==C::Status::CompleteValue)==(mode<3));
            assert(position.handle==(mode<2?p.ch:UINT32_MAX));
            if(mode<3)assert(position.trace.entity==p.token&&position.trace.startsolid==(mode!=1));
            else assert(!position.trace.entity&&!position.query.trace.entity);
            ++groups;
        }
    }
    return groups;
}
static unsigned ReturnedFilters()
{
    unsigned count=0;
    for(auto domain:{A::Domain::Server,A::Domain::Client})
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    for(int type:{0,1,2,3})
    {
        Test t(domain);t.filter.type=type;
        t.borrow.filterUse=DP::Borrow{}.filterUse;
        t.borrow.scope=scope;
        // Simulate a completed original query. No callback is safe to repeat,
        // even if the filter still occupies the very same storage.
        assert(t.filter.Type()==type);
        assert(t.filter.ShouldHit(reinterpret_cast<void*>(t.entity),t.call.request.mask));
        const auto result=t.Run();
        if(t.filter.types!=1||t.filter.hits!=1)
            std::fprintf(stderr,"after return: type calls=%u decisions=%u enumerations=%u clips=%u\n",
                t.filter.types,t.filter.hits,t.engine.enums,t.engine.clips);
        assert(t.filter.types==1&&t.filter.hits==1);
        assert(!t.engine.enums&&!t.engine.clips&&!t.f.native.queries&&!t.faults&&!result.restartRequired);
        assert(!result.filterKnown&&!result.staticKnown&&!result.query.trace.entity);
        assert(result.query.status==D::Status::Unavailable&&!std::strcmp(result.detail,"original-filter-decisions-unavailable"));
        ++count;
    }
    for(auto domain:{A::Domain::Server,A::Domain::Client})
    for(auto scope:{DP::Scope::EngineRay,DP::Scope::ListRay})
    for(unsigned mode=0;mode<3;++mode)
    {
        Test t(domain);t.borrow.scope=scope;
        t.borrow.filterUse=mode==2?static_cast<DP::FilterUse>(99):DP::FilterUse::Returned;
        if(mode==0)t.borrow.filter=nullptr;
        if(mode==1)t.filter.fault=true;
        const auto result=t.Run();
        assert(!t.filter.types&&!t.filter.hits&&!t.faults&&!result.restartRequired);
        if(!mode)assert(result.query.status==D::Status::CompleteValue&&result.filterKnown&&
            result.type==S::TraceType::Everything&&result.query.trace.entity==t.entity);
        else assert(!result.filterKnown&&!t.engine.enums&&!t.engine.clips&&!t.f.native.queries);
        ++count;
    }
    return count;
}
int main()
{
    std::printf("Returned filters: %u post-call cases passed.\n",ReturnedFilters());
    const auto movement=MovementConsumers();
    std::printf("Movement consumers: %u groups passed.\n",movement);
    const auto changes=PartitionChanges();
    std::printf("Partition changes: %u groups passed.\n",changes);
    const auto reentry=ReentryTests();
    std::printf("Provider reentry: %u groups passed.\n",reentry);
    const auto writers=WriterStops();
    std::printf("Writer signals: %u groups passed.\n",writers);
    const auto commandStops=CommandStops();
    {
        Paired p;auto& t=p.t;
        A::CommandScope command(t.f.gate,t.call.player,t.call.execution);
        const auto r=DP::Query(t.f.environment,t.f.gate,command.Get(),t.call,t.borrow,t.f.Live(),t.memory,t.adapter);
        std::printf("Without prediction evidence: complete=%d inventory=%d server=%u clips=%u\n",
            r.query.status==D::Status::CompleteValue,r.inventory.complete,p.server.enums,t.engine.clips);
        std::fflush(stdout);
        assert(r.query.status!=D::Status::CompleteValue&&!r.inventory.complete&&!p.server.enums&&!t.engine.clips);
    }
    const unsigned prediction=PredictionTests()+1;
    std::printf("Prediction coverage: %u groups passed.\n",prediction);
    const unsigned traversal=TraversalTests();
    std::printf("Partition boundaries: %u groups passed.\n",traversal);
    unsigned groups=ClientCoverageTests();
    std::printf("Client exit coverage: %u groups passed.\n",groups);
    groups+=traversal+prediction+commandStops+writers+reentry+changes+movement;
    {BrushTest::Map map;Memory m;m.brush=&map;const Word expected=0x89abcdef;Word actual=0;
        m.Put(map.base+0x6883b0,expected);assert(m.Read(map.base+0x6883b0,&actual,4)&&actual==expected);}++groups;
    for(auto domain:{A::Domain::Server,A::Domain::Client})
    {Test t(domain);const auto original=t.call.request.ray;auto r=t.Run();
     assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.filterKnown);
     assert(r.query.entity.handle==t.handle&&r.query.entity.domain==domain&&r.query.trace.entity==Test::entity);
     assert(r.query.surfaceName=="dynamic-material"&&r.query.trace.surface==0&&t.filter.hits==1);
     assert(t.filter.entity==Test::entity&&t.engine.mask==0x8000400b&&t.filter.mask==t.engine.mask);
     assert(!std::memcmp(&original,&t.engine.ray,sizeof(original))&&!std::memcmp(&original,&t.call.request.ray,sizeof(original)));}++groups;
    {Test t;t.filter.allow=false;auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&t.engine.clips==0&&r.query.trace.fraction==1);}++groups;
    {Test t;t.filter.type=1;auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&r.type==S::TraceType::WorldOnly&&t.engine.enums==0&&t.filter.hits==0);}++groups;
    {Test t;t.filter.type=2;auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&r.type==S::TraceType::EntitiesOnly
        &&r.staticQuery.queries==1&&t.engine.clips==1&&r.propFilters==0);}++groups;
    {Test t;t.borrow.filter=nullptr;auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&t.filter.hits==0&&t.engine.clips==1);}++groups;
    {Test t;t.filter.type=9;auto r=t.Run();assert(!r.filterKnown&&r.query.status!=D::Status::CompleteValue&&t.f.native.queries==0&&t.engine.enums==0&&!r.restartRequired);}++groups;
    {Test t;t.borrow.scope=DP::Scope::Unsupported;assert(t.Run().query.status!=D::Status::CompleteValue&&t.filter.types==0&&t.f.native.queries==0);}++groups;
    {Test t;t.live=false;assert(t.Run().query.status!=D::Status::CompleteValue&&t.filter.types==0&&t.engine.enums==0);}++groups;
    {Test t;t.filter.during=[&]{t.f.gate.Revoke();};assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.clips==0);}++groups;
    {Test t;t.filter.during=[&]{t.f.store.Revoke();};assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.clips==0&&!t.f.environment.RestartRequired());}++groups;
    {Test t;t.filter.allow=false;t.filter.during=[&]{t.memory.Put(t.Info(t.handle),Word(0));};assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.clips==0);}++groups;
    {Test t;t.filter.during=[&]{t.Add(Test::entity,t.handle+0x1000);};assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.clips==0);}++groups;
    {Test t;t.engine.during=[&]{t.memory.Put(t.Info(t.handle)+4,Word(0));};assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.clips==1);}++groups;
    {Test t;t.engine.attribution=Test::world;assert(t.Run().query.status!=D::Status::CompleteValue);}++groups;
    {Test t;t.engine.entities[0]={Test::entity,Test::entity};auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&r.query.candidates==2&&t.filter.hits==1&&t.engine.clips==1);}++groups;
    {Test t;t.engine.entities[0].push_back(0x1999000);assert(t.Run().query.status!=D::Status::CompleteValue);}++groups;
    {Test t;t.filter.type=3;t.Prop(0);t.Prop(1);auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&r.propFilters==1&&t.filter.hits==2);}++groups;
    {Test t;t.filter.type=3;t.Prop(0);t.Prop(1);t.filter.during=[&]{if(t.filter.entity==Test::propBase)t.memory.Put(Test::propBase+8+0x20,Word(0x01900100));};
     assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.enums==0);}++groups;
    {Test t;t.filter.type=3;assert(t.Run().query.status!=D::Status::CompleteValue&&t.filter.hits==0&&t.engine.enums==0);}++groups;
    {Test t;t.filter.fault=true;auto r=t.Run();assert(r.restartRequired&&t.faults==1&&t.f.environment.RestartRequired()&&t.engine.clips==0);
     assert(t.f.environment.Select(t.f.input,0,t.f.Live(),t.f.Save())==E::Status::NativeFailed&&t.f.native.built==t.f.native.destroyed);}++groups;
    {Test t;t.engine.damage=true;auto r=t.Run();assert(r.restartRequired&&t.faults==1&&r.query.status!=D::Status::CompleteValue);}++groups;
    {Test t;t.Remote();auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&r.query.remoteRelevant&&t.engine.enums==2);}++groups;
    {Test t(A::Domain::Client);t.Remote();auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&t.engine.enums==1&&std::strstr(r.detail,"remote-client"));}++groups;
    {
        // The transformed solid getter reads the actual object and slot.
        // A sparse test address need not be unmapped in the process.
        Test t;t.Remote();
        Word storage[0x3a4/4]{},slots[12]{};
        const auto token=reinterpret_cast<Word>(storage);
        storage[t.engine.offset/4]=reinterpret_cast<Word>(slots);
        t.Add(token,t.handle);t.memory.Put(token+t.engine.offset,storage[t.engine.offset/4]);
        t.engine.entities[0]={token};t.engine.entities[1]={token};
        auto r=t.Run();
        assert(r.query.status!=D::Status::CompleteValue&&!std::strcmp(r.detail,"remote-solid-unavailable"));
        assert(!r.restartRequired&&t.engine.enums==2&&t.engine.clips==1);
    }++groups;
    {Test t;t.call.entrySide=1;assert(t.Run().query.status!=D::Status::CompleteValue&&t.filter.types==0);}++groups;
    {Test t;t.Add(Test::player+0x5000,t.f.player.entityHandle);assert(t.Run().query.status!=D::Status::CompleteValue&&t.filter.types==0);}++groups;
    {Test t;t.engine.entities[0].push_back(Test::world);auto r=t.Run();assert(r.query.status==D::Status::CompleteValue&&t.engine.clips==1&&r.query.candidates==1);}++groups;
    {Test t;t.Add(Test::entity+0x1000,0x43210003);t.engine.entities[0].push_back(Test::entity+0x1000);
     t.filter.during=[&]{if(t.filter.entity!=Test::entity){t.memory.Put(t.Info(t.handle),Word(0));t.filter.allow=false;}};
     assert(t.Run().query.status!=D::Status::CompleteValue);}++groups;
    {Test t;t.filter.type=3;t.Prop(0);t.Prop(1);t.filter.during=[&]{if(t.filter.entity==Test::propBase)
         t.memory.Put(Test::engineBase+0x4333d8,Word(Test::propBase+0x1000));};
     assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.enums==0);}++groups;
    {Test t;t.memory.Put(0x0120020c,Word(t.module+0x194d0)); // server cannot use the client getter
     assert(t.Run().query.status!=D::Status::CompleteValue&&t.engine.clips==0);}++groups;
    {Test t;t.filter.fault=true;assert(t.Run().restartRequired&&t.faults==1);
     assert(t.Run().restartRequired&&t.faults==1);DP::Result r;std::thread other([&]{r=t.Run();});other.join();assert(t.faults==1);}++groups;
    {Test t;t.f.native.fail=true;auto r=t.Run();assert(r.restartRequired&&t.faults==1&&t.filter.hits==0&&t.engine.enums==0);}++groups;
    {Test t;t.call.kind=R::Kind::Position; // Only nested EngineTrace borrow is admitted, never the outer Position filter.
     assert(t.Run().query.status==D::Status::CompleteValue);}++groups;
    {Test t;DP::Result r;std::thread other([&]{r=t.Run();});other.join();assert(r.query.status!=D::Status::CompleteValue&&t.filter.types==0);}++groups;
    {Test t;BoxTest::Collider box;const auto token=t.RemoteBox(box);const auto original=t.call.request.ray;auto r=t.Run();
     assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1&&r.query.remoteRelevant);
     assert(r.query.entity.handle==t.handle&&r.query.entity.domain==A::Domain::Server&&r.query.trace.entity==token);
     assert(t.engine.remoteSolid==3&&t.engine.clips==1&&t.engine.mask==t.call.request.mask&&box.angleReads==0);
     assert(!std::memcmp(&original,&t.engine.ray,sizeof(original))&&!std::memcmp(&original,&t.call.request.ray,sizeof(original)));
     assert(r.query.surfaceName=="dynamic-material"&&t.f.saves==1&&!r.restartRequired);}++groups;
    {Test t;BoxTest::Collider box;t.RemoteBox(box);t.engine.during=[&]{box.origin.x+=1;};auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&std::strstr(r.detail,"state-changed")&&!r.restartRequired);}++groups;
    {Test t;BoxTest::Collider box;t.RemoteBox(box);box.exception=true;auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.engine.clips==0);
     assert(t.f.environment.RestartRequired()&&t.f.native.built==t.f.native.destroyed);}++groups;
    {Test t;BoxTest::Collider box;t.RemoteBox(box);box.solid=6;auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&std::strstr(r.detail,"object-unavailable")&&t.engine.clips==0&&!r.restartRequired);}++groups;
    {Test t;BoxTest::Collider box;t.RemoteBox(box);t.engine.during=[&]{t.memory.Put(t.Info(t.handle)+4,Word(0));};
     auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&t.engine.clips==1&&!r.restartRequired);}++groups;
    {Test t;BoxTest::Collider box;t.RemoteBox(box);t.filter.during=[&]{t.f.store.Revoke();};
     auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&t.engine.clips==0&&!r.restartRequired);}++groups;
    {Test t(A::Domain::Client);BoxTest::Collider box;t.RemoteBox(box);auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&std::strstr(r.detail,"remote-client")&&box.getters==0&&t.engine.clips==0);}++groups;
    {Test t;BoxTest::Collider box;box.solid=3;const auto token=t.RemoteBox(box);auto r=t.Run();
     assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1);
     assert(r.query.trace.entity==token&&r.query.entity.handle==t.handle&&box.angleReads==2&&t.engine.clips==1&&!r.restartRequired);}++groups;
    {Test t;BoxTest::Collider box;box.solid=3;t.RemoteBox(box);t.engine.during=[&]{box.angles.z+=1;};auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&std::strstr(r.detail,"state-changed")&&!r.restartRequired);}++groups;
    {Test t;BoxTest::Collider box;box.solid=3;box.angleException=true;t.RemoteBox(box);auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.engine.clips==0);
     assert(t.f.environment.RestartRequired()&&t.f.native.built==t.f.native.destroyed);}++groups;
    {for(int flags:{0,0x100}){Test t;PhysicsTest::Collider physical;physical.flags=flags;const auto token=t.RemoteBox(physical);auto r=t.Run();
     assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1);
     assert(r.query.trace.entity==token&&r.query.entity.handle==t.handle&&t.engine.remoteSolid==6);
     assert(t.engine.clips==1&&physical.body.reads==2&&!r.restartRequired);}}++groups;
    {for(int flags:{0,0x100})for(unsigned rayFlag:{0u,1u}){Test t;PhysicsTest::Collider physical;physical.flags=flags;t.RemoteBox(physical);
        t.call.request.ray.isRay=static_cast<unsigned char>(rayFlag);for(unsigned i=0;i<3;++i)t.call.request.ray.extents[i]=float(i+1)*.0002f;
        const auto original=t.call.request.ray;auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&!t.engine.clips);
        // Consistent tiny input now fails the SAME Owner's static hole query
        // before dynamic enumeration. The direct adapter gate has its own test.
        assert(rayFlag?(r.query.status==D::Status::Unavailable&&!std::strcmp(r.detail,"incomplete-static")
            &&r.staticKnown&&!std::strcmp(r.staticQuery.reason,"hole-query")&&!t.f.native.queries)
            :(r.query.status==D::Status::Invalid&&!std::strcmp(r.detail,"invalid-request")));
        assert(!t.f.environment.RestartRequired()&&!t.faults);
        assert(!std::memcmp(&original,&t.call.request.ray,sizeof(original)));}}++groups;
    {Test t;PhysicsTest::Collider physical;t.RemoteBox(physical);t.engine.during=[&]{physical.body.shape=reinterpret_cast<void*>(0x87654321);};auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&std::strstr(r.detail,"state-changed")&&!r.restartRequired);}++groups;
    {Test t;PhysicsTest::Collider physical;physical.body.exception=true;t.RemoteBox(physical);auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.engine.clips==0);
     assert(t.f.environment.RestartRequired()&&t.f.native.built==t.f.native.destroyed);}++groups;
    {for(int flags:{0,0x100}){Test t;StudioTest::Collider studio;studio.flags=flags;const auto token=t.RemoteBox(studio);auto r=t.Run();
     assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1);
     assert(r.query.trace.entity==token&&r.query.entity.handle==t.handle&&r.query.surfaceName=="**studio**");
     assert(r.query.trace.contents==0x80000009&&r.query.trace.surfaceProps==0xffff&&t.cache.refs==3&&!t.cache.locks&&!r.restartRequired);}}++groups;
    {for(int flags:{0,0x100})for(unsigned rayFlag:{0u,1u}){Test t;StudioTest::Collider studio;studio.flags=flags;t.RemoteBox(studio);
        t.call.request.ray.isRay=static_cast<unsigned char>(rayFlag);for(unsigned i=0;i<3;++i)t.call.request.ray.extents[i]=float(i+1)*.0002f;
        auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&!t.engine.clips&&t.cache.calls.empty());
        assert(rayFlag?(r.query.status==D::Status::Unavailable&&!std::strcmp(r.detail,"incomplete-static")
            &&r.staticKnown&&!std::strcmp(r.staticQuery.reason,"hole-query")&&!t.f.native.queries)
            :(r.query.status==D::Status::Invalid&&!std::strcmp(r.detail,"invalid-request")));
        assert(t.cache.refs==3&&!t.cache.locks&&!t.f.environment.RestartRequired());}}++groups;
    {Test t;StudioTest::Collider studio;t.RemoteBox(studio);t.engine.during=[&]{studio.Set(3,18);};auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&t.cache.refs==3&&!t.cache.locks);}++groups;
    {Test t;StudioTest::Collider studio;t.RemoteBox(studio);t.cache.fail='b';auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.engine.clips==0);
     assert(r.studioReferenceHeld&&!r.studioLockHeld&&r.studioOwnershipUncertain);
     assert(t.f.environment.RestartRequired()&&t.f.native.built==t.f.native.destroyed);}++groups;
    {for(int solid:{2,3}){Test t;StudioTest::Collider box;box.solid=solid;const auto token=t.RemoteBox(box);auto r=t.Run();
        assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1);
        assert(r.query.trace.entity==token&&r.query.entity.handle==t.handle&&r.query.surfaceName=="**studio**");
        assert(r.query.trace.contents==0x80000009&&r.query.trace.surfaceProps==0xffff&&t.cache.refs==3&&!t.cache.locks&&!r.restartRequired);
        assert(!r.studioReferenceHeld&&!r.studioLockHeld&&!r.studioOwnershipUncertain);}}++groups;
    {Test t;StudioTest::Collider box;box.solid=2;t.RemoteBox(box);t.engine.during=[&]{t.memory.Put(t.Info(t.handle)+4,Word(0));};auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&t.cache.refs==3&&!t.cache.locks);}++groups;
    {Test t;StudioTest::Collider box;box.solid=3;t.RemoteBox(box);t.cache.fail='e';auto r=t.Run();
     assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.engine.clips==1);
     assert(r.studioReferenceHeld&&r.studioLockHeld&&r.studioOwnershipUncertain);
     assert(t.f.environment.RestartRequired()&&t.f.native.built==t.f.native.destroyed);}++groups;
    {Test t;BrushTest::Map map;BrushTest::Collider brush;const auto token=t.RemoteBox(brush);
        void* slots[37]{};slots[36]=reinterpret_cast<void*>(&Enumerate);void** object=slots;
        BrushTest::Map::Put(map.base+0x6886b4,&object);t.borrow.engineModule=map.base;t.memory.brush=&map;t.engine.brush=true;
        auto r=t.Run();if(r.query.status!=D::Status::CompleteValue)std::fprintf(stderr,"Brush provider refusal: %s / %s, clips=%u physical=%u\n",r.detail,t.adapter.Reason(),t.engine.clips,t.engine.physical);
        assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1);
        assert(r.query.trace.entity==token&&r.query.entity.handle==t.handle&&r.query.surfaceName=="dynamic-material");
        assert(t.engine.physical==1&&!r.restartRequired&&!r.studioReferenceHeld&&!r.studioLockHeld);}++groups;
    {Test t;BrushTest::Map map;BrushTest::Collider brush;t.RemoteBox(brush);
        void* slots[37]{};slots[36]=reinterpret_cast<void*>(&Enumerate);void** object=slots;
        BrushTest::Map::Put(map.base+0x6886b4,&object);t.borrow.engineModule=map.base;t.memory.brush=&map;t.engine.brush=true;
        t.engine.during=[&]{t.memory.Put(t.Info(t.handle)+4,Word(0));};auto r=t.Run();
        assert(r.query.status!=D::Status::CompleteValue&&t.engine.physical==1&&!r.restartRequired);}++groups;
    {Test t;BrushTest::Map map;BrushTest::Collider brush;t.RemoteBox(brush);
        void* slots[37]{};slots[36]=reinterpret_cast<void*>(&Enumerate);void** object=slots;
        BrushTest::Map::Put(map.base+0x6886b4,&object);t.borrow.engineModule=map.base;t.memory.brush=&map;t.engine.brush=true;t.engine.physicalFault=true;
        auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.engine.physical==1);
        assert(t.f.environment.RestartRequired()&&t.f.native.built==t.f.native.destroyed);}++groups;
    {Test t;BrushTest::Map map;BrushTest::Collider brush;t.RemoteBox(brush);
        void* slots[37]{};slots[36]=reinterpret_cast<void*>(&Enumerate);void** object=slots;
        BrushTest::Map::Put(map.base+0x6886b4,&object);BrushTest::Map::Put(map.Model(1)+0x28,std::uint16_t(0));
        t.borrow.engineModule=map.base;t.memory.brush=&map;t.engine.brush=true;auto r=t.Run();
        assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&!t.engine.physical&&!t.engine.clips);}++groups;
    {for(int solid:{1,6})for(int flags:{0,0x100}){Test t;BspTest::Map map;BrushTest::Collider brush;brush.solid=solid;brush.flags=flags;
        const auto token=t.RemoteBox(brush);t.BspPoint(map);const auto original=t.call.request.ray;auto r=t.Run();
        if(r.query.status!=D::Status::CompleteValue)std::fprintf(stderr,"BSP provider refusal: %s / %s\n",r.detail,t.adapter.Reason());
        assert(r.query.status==D::Status::CompleteValue&&r.query.source==D::Source::Dynamic&&r.query.side==1);
        assert(r.query.trace.entity==token&&r.query.entity.handle==t.handle&&t.engine.remoteSolid==solid&&t.engine.bsp==1&&!t.engine.physical);
        assert(!std::memcmp(&original,&t.engine.ray,sizeof(original))&&!r.restartRequired&&!r.studioReferenceHeld&&!r.studioLockHeld);}}++groups;
    {Test t;BspTest::Map map;BrushTest::Collider brush;brush.solid=1;t.RemoteBox(brush);t.BspPoint(map);
        t.engine.during=[&]{t.memory.Put(t.Info(t.handle)+4,Word(0));};auto r=t.Run();
        assert(r.query.status!=D::Status::CompleteValue&&t.engine.bsp==1&&!r.restartRequired);}++groups;
    {Test t;BspTest::Map map;BrushTest::Collider brush;brush.solid=1;t.RemoteBox(brush);t.BspPoint(map);t.engine.physicalFault=true;
        auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.engine.bsp==1);
        assert(t.f.environment.RestartRequired()&&t.f.native.built==t.f.native.destroyed);}++groups;
    {Test t;BspTest::Map map;BrushTest::Collider brush;brush.solid=1;t.RemoteBox(brush);t.BspPoint(map);
        BrushTest::Map::Put(map.Model(1)+0x24,1);auto r=t.Run();
        assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&!t.engine.bsp&&!t.engine.clips);}++groups;
    {Test t;BspTest::Map map;BrushTest::Collider brush;brush.solid=1;t.RemoteBox(brush);t.BspPoint(map);
        t.call.request.ray.isRay=0;for(unsigned i=0;i<3;++i)t.call.request.ray.extents[i]=1;auto r=t.Run();
        assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired&&!t.engine.bsp&&t.engine.clips==1);}++groups;
    {for(int flags:{0,0x100})for(bool tiny:{false,true}){Test t;BspTest::Map map;BrushTest::Collider brush;brush.solid=1;brush.flags=flags;brush.origin={400,0,0};brush.angles={};
        const auto token=t.RemoteBox(brush);t.BspPoint(map);t.engine.value=true;t.call.request.ray.isRay=tiny?1:0;
        for(unsigned i=0;i<3;++i)t.call.request.ray.extents[i]=tiny?.0002f:1.f;
        auto r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired);
        if(tiny){assert(r.staticKnown&&!std::strcmp(r.detail,"incomplete-static")
            &&!std::strcmp(r.staticQuery.reason,"hole-query")&&!t.f.native.queries&&!t.engine.clips&&!t.engine.bsp);continue;}
        const auto prepared=t.f.environment.PrepareBrush(t.f.environment.Bound().query,t.f.Live(),t.memory);
        if(prepared.status!=PortalBrushModelCache::Status::Ready)std::fprintf(stderr,"Provider prepare: %s\n",prepared.reason);
        assert(prepared.status==PortalBrushModelCache::Status::Ready);
        t.engine.enums=0;t.f.native.queries=0;r=t.Run();
        if(r.query.status!=D::Status::CompleteValue)std::fprintf(stderr,"Cached provider: %s/%s\n",r.detail,t.adapter.Reason());
        assert(r.query.status==D::Status::CompleteValue&&r.query.bsp.adapted&&r.query.trace.entity==token&&r.query.entity.handle==t.handle);
        assert(!t.engine.bsp&&!t.engine.physical&&!r.restartRequired);
        t.engine.enums=0;t.f.native.queries=0;t.engine.during=[&]{t.memory.Put(t.Info(t.handle)+4,Word(0));};
        r=t.Run();assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired);
    }}++groups;
    {struct RootBox:BoxTest::Collider{BoxTest::Matrix root{};bool rootFault=false;
        RootBox(){flags=0x100;for(unsigned i=0;i<3;++i)root.rows[i][i]=1;}
        const BoxTest::Matrix* Root()const override{if(rootFault)RaiseException(0xe0424263,0,0,nullptr);return &root;}};
     for(unsigned mode=0;mode<3;++mode){Test t;RootBox c;c.origin={400,0,0};c.low={-50,-50,-50};c.high={50,50,50};
        const auto token=t.RemoteBox(c);t.engine.value=true;
        if(mode==1)t.engine.during=[&]{t.memory.Put(t.Info(t.handle)+4,Word(0));};if(mode==2)c.rootFault=true;
        auto r=t.Run();if(mode==0)assert(r.query.status==D::Status::CompleteValue&&r.query.rootBox&&r.query.trace.entity==token);
        else if(mode==1)assert(r.query.status!=D::Status::CompleteValue&&!r.restartRequired);
        else assert(r.query.status!=D::Status::CompleteValue&&r.restartRequired&&t.faults==1&&t.f.environment.RestartRequired());}++groups;}
    std::printf("PortalDynamicProvider: %u behavior groups passed.\n",groups);
}
