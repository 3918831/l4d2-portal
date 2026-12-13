#pragma once
#include "PortalCollisionBspFixture.h"
#include <fstream>
#include <utility>

// Only included by the isolated PE32 engine test after it defines Scene.
namespace SetupTest
{
    namespace H=PortalMovementLeaves;
    namespace B=BspTest;
    using Bounds=O::Bounds;
    using Id=std::uint16_t;
    unsigned allocated=0;
    struct alignas(16) Terrain
    {
        float lo[4]{},hi[4]{};
        W counter=0,contents=1,pad[2]{};
    };
    static_assert(sizeof(Terrain)==48);
    struct Bound
    {
        unsigned char* at;
        std::vector<unsigned char> before;
        Bound(W address,const void* source,std::size_t bytes):at(reinterpret_cast<unsigned char*>(address)),before(bytes)
        {
            assert(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
            std::memcpy(before.data(),at,bytes);
            std::memcpy(at,source,bytes);
        }
        Bound(const Bound&)=delete;
        ~Bound()
        {
            std::memcpy(at,before.data(),before.size());
            assert(!std::memcmp(before.data(),at,before.size()));
        }
    };
    struct Tables:B::Map
    {
        std::vector<B::Plane> normals;
        std::vector<B::Node> splits;
        std::vector<B::Leaf> cells;
        std::vector<Id> refs,links;
        std::vector<B::Brush> stub;
        std::vector<Terrain> bounds;
        int renderLeaves=3;
        W dispCount=0;
        Terrain* terrain=nullptr;
        void SetTerrain()
        {
            dispCount=unsigned(bounds.size());
            terrain=bounds.empty()?nullptr:bounds.data();
            Table(0xcc,0,links.empty()?nullptr:links.data(),unsigned(links.size()));
        }
        void Load(std::ifstream& in)
        {
            unsigned pn,nn,ln,rn,bn,dn,cn;
            in>>pn>>nn>>ln>>rn>>bn>>dn>>cn;
            assert(in&&pn&&nn&&ln&&rn&&bn&&dn&&cn&&std::max({pn,nn,ln,rn,bn,dn,cn})<65536);
            normals.resize(pn);splits.resize(nn+6);cells.resize(ln+1);
            refs.resize(rn);stub.resize(bn);bounds.resize(dn);links.resize(cn);
            for(auto& q:normals)in>>q.normal[0]>>q.normal[1]>>q.normal[2]>>q.distance;
            for(unsigned i=0;i<nn;++i)
            {
                auto& v=splits[i];
                unsigned plane;
                in>>plane>>v.children[0]>>v.children[1];
                assert(in&&plane<pn);
                v.plane=&normals[plane];
                for(int id:v.children)assert(id>=-int(ln)&&id<int(nn));
            }
            for(unsigned i=0;i<ln;++i)
            {
                auto& l=cells[i];
                in>>l.contents>>l.first>>l.count>>l.dispFirst>>l.dispCount;
                assert(in&&unsigned(l.first+l.count)<=rn&&unsigned(l.dispFirst+l.dispCount)<=cn);
            }
            for(unsigned i=0;i<dn;++i)
            {
                auto& t=bounds[i];
                for(int j=0;j<3;++j)in>>t.lo[j];
                for(int j=0;j<3;++j)in>>t.hi[j];
                t.counter=i;
            }
            for(auto& id:refs){in>>id;assert(in&&id<bn);}
            for(auto& id:links){in>>id;assert(in&&id<dn);}
            renderLeaves=int(ln);
            // Setup only. No trace is ever dispatched against the stub
            // brushes or the reconstructed terrain of a decoded map.
            Table(0x7c,pn,normals.data(),pn);Table(0x88,nn,splits.data(),nn+6);
            Table(0x94,ln+1,cells.data(),ln+1);Table(0xa8,rn,refs.data(),rn);
            Table(0xc0,bn,stub.data(),bn);Put(this->base+0x6883b0,splits.data());
            Put(this->base+0x688450,ln);
            SetTerrain();
        }
    };
    struct Installed
    {
        Bound map,count,bounds;
        explicit Installed(Tables& t):
            map(base+0x6883b0,t.image.data()+0x6883b0,0x280),
            count(base+0x688768,&t.dispCount,4),bounds(base+0x688770,&t.terrain,4){}
    };
    struct Setup
    {
        Scene s;
        DirectTest::Partition& tree;
        H::Map map;
        std::vector<Member*> visits;
        int mask;
        explicit Setup(DirectTest::Partition& p,Domain domain,int leaves):s(domain),tree(p),mask(domain==Domain::Server?1:4)
        {
            assert(p.Ready()&&p.phase==DirectTest::Partition::Idle);
            ++allocated;
            assert(s.functions[7]==base+0x177da0&&s.functions[27]==base+(mask==1?0x177580:0x177570));
            s.slots[27]=reinterpret_cast<void*>(s.functions[27]);
            assert(map.Capture(s.memory,{base,3,leaves},[&](const auto& b){return p.Ready()&&b.engine==base&&b.map==3;}));
            s.map=&map;
        }
        ~Setup(){s.live=false;s.map=nullptr;}
        bool Current(const L::Preparation& v)const
        {
            return s.live&&tree.Ready()&&!s.visits&&v.generation==s.preparation.generation&&
                v.invocation==s.preparation.invocation&&v.list==Address(s.view)&&v.player==s.preparation.player;
        }
        H::Receipt Prepare(const Bounds& b)
        {
            const auto generation=s.preparation.generation+1;
            s.live=false;
            s.preparation={s.domain,3,700+generation,generation,0x7001,Address(s.view),base,Address(&s.engine),b,false,{}};
            visits.clear();visits.reserve(s.members.size());
            const auto before=tree.done,previous=s.insertions;
            s.visits=&visits;
            using Native=void(__thiscall*)(void*,const float*,const float*,void*);
            reinterpret_cast<Native>(s.functions[7])(&s.engine,b.mins,b.maxs,s.view);
            s.visits=nullptr;
            assert(tree.done==before+1&&tree.lastMask==mask&&tree.Ready()&&tree.phase==DirectTest::Partition::Idle);
            assert(s.insertions==previous+visits.size());
            for(auto m:visits)s.preparation.inserted.push_back({m->key,Address(&m->box)});
            s.preparation.complete=true;s.live=true;
            H::Receipt receipt;
            assert(map.Copy(s.memory,s.preparation,[&](const auto& current){return Current(current);},receipt));
            assert(receipt.list.complete&&receipt.list.members.size()==visits.size()&&!receipt.leaves.empty());
            return receipt;
        }
        void Reject(const L::Preparation& prep)
        {
            H::Receipt old;old.list.map=999;old.world.nonSolid=true;
            assert(!map.Copy(s.memory,prep,[&](const auto& p){return Current(p);},old));
            assert(old.list.map==999&&old.world.nonSolid&&old.leaves.empty());
        }
    };
    static void Basic(DirectTest::Partition& tree)
    {
        Tables t;
        t.SetTerrain();
        Installed own(t);
        for(auto domain:{Domain::Server,Domain::Client})
        {
            Setup setup(tree,domain,t.renderLeaves);
            auto& s=setup.s;
            std::array<DirectTest::Handle,5> handles{};
            for(unsigned i=0;i<5;++i)
            {
                auto& m=s.CreateMember(i%2==0,i==3?512.f:12.f,i!=1);
                const float x=m.box.origin.x;
                handles[i]=tree.Add(&m,i==4?5-setup.mask:setup.mask,{x-2,-2,-2},{x+2,2,2});
            }
            const Bounds split{{11,-3,-4},{12,3,4}};
            auto both=setup.Prepare(split);
            assert(both.list.members.size()==3&&both.world.nonSolid&&both.world.displacements.empty());
            assert(both.leaves==std::vector<W>({2,1})&&both.world.brushes==std::vector<Id>({2,3,0,1}));
            auto old=s.preparation;
            auto front=setup.Prepare({{13,-3,-4},{18,3,4}});
            assert(front.leaves==std::vector<W>({1})&&front.world.brushes==std::vector<Id>({0,1}));
            setup.Reject(old);
            auto back=setup.Prepare({{-3,-3,-4},{-1,3,4}});
            assert(back.list.members.empty()&&back.world.brushes==std::vector<Id>({2,3}));
            // With no actor in this list a stale map cannot be caught by
            // the actor check. Identical re-preparation also needs the
            // original generation independently of byte equality.
            auto stale=s.preparation;stale.map=4;setup.Reject(stale);
            auto empty=s.preparation;
            assert(setup.Prepare(empty.requested).leaves==back.leaves);
            setup.Reject(empty);
            auto tangent=setup.Prepare({{8,-3,-4},{11,3,4}});
            assert(tangent.world.brushes==both.world.brushes);
            s.Reset();setup.Reject(s.preparation);
            s.live=false;
            for(auto h:handles)tree.Remove(h);
        }
        std::puts("setup: real slot 7, two domains, asymmetric touches and reset passed");
    }
    static void WorldTrace(DirectTest::Partition& tree,const wchar_t* csv)
    {
        FILE* log=nullptr;
        assert(!_wfopen_s(&log,(std::wstring(csv)+L".world").c_str(),L"wb")&&log);
        Tables t;t.SetTerrain();
        for(auto& surface:t.surfaces)surface.name=reinterpret_cast<const char*>(base+0x3830f8);
        Installed own(t);
        for(auto domain:{Domain::Server,Domain::Client})
        {
            Setup setup(tree,domain,t.renderLeaves);
            auto& s=setup.s;
            // Standalone full hull. The real world should shorten the
            // entity segment before the distant prop could be considered.
            auto& m=s.CreateMember(false,-34);
            auto& miss=s.CreateMember(false,-30);
            miss.box.origin.y=26;miss.box.paddingY=48;
            auto& distant=s.CreateMember(true,28);distant.offPath=true;
            auto a=tree.Add(&m,setup.mask,{-36,-2,-2},{-32,2,2});
            auto b=tree.Add(&miss,setup.mask,{-32,-24,-2},{-28,76,2});
            auto c=tree.Add(&distant,setup.mask,{26,-2,-2},{30,2,2});
            const auto r=setup.Prepare({{-84,-24,-50},{84,24,50}});
            assert(r.list.members.size()==3&&r.world.brushes.size()==4);
            const auto prepared=tree.done;
            for(bool allow:{false,true})
            {
                m.allow=allow;
                s.Start(Hull(),T::Everything,true,1,allow?402:401);
                s.Execute();Check(s,log);
                O::Observed v;
                assert(s.Read(v)&&v.world&&v.entityRay&&v.world->trace.fraction==42.96875f/128.f);
                assert(v.entityRay->delta[0]==42.96875f&&v.world->trace.normal[0]==-1.f);
                assert(v.world->trace.entity==Address(&s.engine)&&v.world->trace.surfaceProps==17);
                assert(s.accept+s.deny==2&&s.skip==1&&s.clips==(allow?2u:1u));
                assert(s.out.entity==(allow?Address(&m):Address(&s.engine)));
                if(allow)
                {
                    // A full-length ratio is one float step away from this
                    // shortened native clip followed by the world rescale.
                    const auto& clip=std::get<F::Clip>(s.r.steps[s.r.steps.size()-2].action);
                    assert(O::Detail::SameMember(clip.key,m.key));
                    const float expected=11.96875f*(1.f/42.96875f);
                    assert(clip.result.trace.fraction==expected);
                    assert(s.out.fraction==expected*v.world->trace.fraction&&s.out.fraction!=11.96875f/128.f);
                }
                else assert(s.out.fraction==v.world->trace.fraction);
            }
            assert(tree.done==prepared);
            s.live=false;
            tree.Remove(c);tree.Remove(b);tree.Remove(a);
        }
        // A stationary query whose mask excludes every brush still has to
        // respect the prepared non-solid flag. Two separate map generations.
        for(bool solid:{false,true})
        {
            t.leaves[2].contents=solid?1:0;
            for(auto domain:{Domain::Server,Domain::Client})
            {
                Setup setup(tree,domain,t.renderLeaves);
                auto& s=setup.s;
                const auto r=setup.Prepare({{-68,-4,-4},{-60,4,4}});
                assert(r.world.nonSolid!=solid);
                Ray ray;ray.start[0]=-64;ray.extents[0]=ray.extents[1]=ray.extents[2]=1;
                s.Start(ray,T::WorldOnly,true,0x10000,solid?404:403);
                s.Execute();Check(s,log);
                assert(bool(s.out.startsolid)==solid&&bool(s.out.allsolid)==solid&&s.out.fraction==(solid?0.f:1.f));
            }
        }
        assert(!std::fclose(log));
        std::puts("setup: world-shortened hull, denied actor, cull and stationary leaf flag passed");
    }
    static void Expanded(DirectTest::Partition& tree)
    {
        Tables t;
        t.stub.resize(96);
        for(unsigned i=0;i<t.stub.size();++i)t.refs.push_back(Id((17*i)%96));
        t.refs.push_back(17);t.refs.push_back(0);
        t.Table(0xc0,96,t.stub.data(),96);t.Table(0xa8,98,t.refs.data(),98);
        t.leaves[2].first=0;t.leaves[2].count=98;
        t.bounds.resize(43);
        for(unsigned i=0;i<t.bounds.size();++i)
        {
            auto& b=t.bounds[i];b.counter=42-i;
            b.lo[0]=i==41?3.01f:3.f;b.hi[0]=4;
            t.links.push_back(Id(i));
        }
        t.links.push_back(3);
        t.leaves[2].dispCount=44;
        t.SetTerrain();
        Installed own(t);
        for(auto domain:{Domain::Server,Domain::Client})
        {
            Setup setup(tree,domain,t.renderLeaves);
            auto r=setup.Prepare({{-2,-2,-2},{2,2,2}});
            assert(r.world.brushes==std::vector<Id>(t.refs.begin(),t.refs.begin()+96));
            assert(r.world.displacements.size()==42&&r.world.displacements[41]==42);
            for(unsigned i=0;i<41;++i)assert(r.world.displacements[i]==i);
            const auto old=setup.s.preparation;
            auto smallResult=setup.Prepare({{21,21,21},{22,22,22}});
            assert(smallResult.world.displacements.empty()&&smallResult.world.brushes==std::vector<Id>({0,17}));
            setup.Reject(old);
            assert(setup.Prepare({{-2,-2,-2},{2,2,2}}).world.displacements==r.world.displacements);
        }
        std::puts("setup: 96 brushes, 42 displacements, repeated ids and retained allocations passed");
    }
    template<class T>static void Log(FILE* out,const std::vector<T>& values)
    {
        std::fprintf(out,",%u",unsigned(values.size()));
        for(auto value:values)std::fprintf(out,",%u",unsigned(value));
    }
    static void Decoded(DirectTest::Partition& tree,const wchar_t* path,const wchar_t* csv)
    {
        std::ifstream input(path),boxes((std::wstring(path)+L".boxes").c_str());
        FILE* output=nullptr;
        assert(input&&boxes&&!_wfopen_s(&output,(std::wstring(csv)+L".leaves").c_str(),L"wb")&&output);
        for(unsigned index=0;index<2;++index)
        {
            Tables t;t.Load(input);
            Installed own(t);
            Setup server(tree,Domain::Server,t.renderLeaves);
            Setup client(tree,Domain::Client,t.renderLeaves);
            unsigned total=0;boxes>>total;
            assert(total==(index?529u:1095u));
            for(unsigned n=0;n<total;++n)
            {
                unsigned key=0;
                Bounds b{};
                boxes>>key;
                for(float& v:b.mins)boxes>>v;
                for(float& v:b.maxs)boxes>>v;
                assert(boxes&&key);
                for(auto s:{&server,&client})
                {
                    auto r=s->Prepare(b);
                    assert(r.list.members.empty()&&r.list.generation==n+1);
                    std::fprintf(output,"%u,%u,%u,%d",index,key,unsigned(s->s.domain),int(r.world.nonSolid));
                    Log(output,r.leaves);Log(output,r.world.brushes);Log(output,r.world.displacements);
                    std::fputc('\n',output);
                }
            }
            std::fflush(output);
            std::printf("setup map %u: %u boxes x 2 domains\n",index,total);
        }
        assert((input>>std::ws).eof()&&(boxes>>std::ws).eof());
        assert(!std::fclose(output));
    }
    // All interruptions and malformed views are injected into our reader.
    // The engine never sees a changed pointer, count or node index.
    struct WatchMemory final:TestMemory
    {
        mutable unsigned calls=0;
        unsigned stop=0;
        std::function<bool()> interrupt;
        bool Seen()const
        {
            ++calls;
            return calls!=stop||interrupt();
        }
        bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
        {
            return TestMemory::IsReadableRange(a,n)&&Seen();
        }
        bool Read(std::uintptr_t a,void* to,std::size_t n)const override
        {
            if(!TestMemory::IsReadableRange(a,n))return false;
            std::memcpy(to,reinterpret_cast<const void*>(a),n);
            return Seen();
        }
    };
    static void Interrupted(DirectTest::Partition& tree)
    {
        Tables t;
        t.bounds.resize(1);t.links={0};t.leaves[1].dispCount=1;t.SetTerrain();
        Installed own(t);
        Setup setup(tree,Domain::Client,t.renderLeaves);
        auto& s=setup.s;
        auto& map=setup.map;
        auto& p=s.preparation;
        auto& m=s.CreateMember(false,12,false);
        const auto h=tree.Add(&m,setup.mask,{10,-2,-2},{14,2,2});
        setup.Prepare({{-1,-1,-1},{16,1,1}});
        const auto prior=tree.done;
        bool live=true;
        const auto current=[&](const auto& q){return live&&setup.Current(q);};
        const auto owner=[&](const auto& b){return live&&b.engine==base&&b.map==p.map;};
        const H::Binding source{base,3,t.renderLeaves};
        for(bool loading:{true,false})
        {
            WatchMemory measure;
            H::Receipt sample;
            const auto invoke=[&](const L::Memory& mem,H::Receipt& out){
                return loading?map.Capture(mem,source,owner):map.Copy(mem,p,current,out);
            };
            assert(invoke(measure,sample)&&measure.calls>10);
            for(unsigned i=1;i<=measure.calls;++i)for(unsigned mode=0;mode<5;++mode)
            {
                WatchMemory mem;mem.stop=i;
                H::Receipt old;old.list.map=4321;old.leaves={27};
                mem.interrupt=[&](){
                    if(!mode)return false;
                    if(mode==1)throw 7;
                    if(mode==2)live=false;
                    if(mode==3)setup.Reject(p);
                    if(mode==4)map.Clear();
                    return true;
                };
                assert(!invoke(mem,old)&&mem.calls==i);
                assert(old.list.map==4321&&old.leaves==std::vector<W>({27}));
                live=true;
                if(loading||mode==4)setup.Reject(p);
                assert(map.Capture(s.memory,source,owner));
                assert(map.Copy(s.memory,p,current,sample));
            }
            std::printf("protected %s: %u observations x 5 interruptions, recovery passed\n",
                loading?"map":"setup",measure.calls);
        }
        // Change a single observed directory word at entry or after the
        // final list read. Neither the map nor its live pointers are edited.
        struct Changed final:TestMemory
        {
            W target=0,word=0,occurrence=0;
            mutable unsigned count=0;
            bool Read(std::uintptr_t a,void* to,std::size_t n)const override
            {
                if(!TestMemory::Read(a,to,n))return false;
                if(a==target&&++count==occurrence)
                {
                    assert(word*4<n);
                    static_cast<unsigned char*>(to)[word*4]^=16;
                }
                return true;
            }
        };
        for(auto [offset,field]:std::array<std::pair<W,W>,6>{{
            {0x6883b0,0},{0x688414,13},{0x68847c,1},{0x68847c,2},{0x688768,0},{0x688768,2}}})
        {
            for(unsigned occurrence:{1u,2u})
            {
                Changed mem;mem.target=base+offset;mem.word=field;mem.occurrence=occurrence;
                H::Receipt unchanged;unchanged.list.map=404;
                assert(!map.Copy(mem,p,current,unchanged)&&mem.count==occurrence&&unchanged.list.map==404);
            }
        }
        // The list uses inline storage here. Damage the observed sequence
        // on either pass; the underlying engine allocation stays intact.
        const W list=Address(s.view)-4;
        for(auto offset:{0x18u,0xb0u,0x108u})for(unsigned occurrence:{1u,2u})
        {
            Changed mem;mem.target=list+offset;mem.occurrence=occurrence;
            H::Receipt out;out.list.map=75;
            assert(!map.Copy(mem,p,current,out)&&mem.count==occurrence&&out.list.map==75);
        }
        // A missed replacement cannot leave a previously loaded map usable.
        assert(!map.Capture(s.memory,{base,3,t.renderLeaves+1},owner));
        setup.Reject(p);
        assert(map.Capture(s.memory,source,owner));
        std::puts("setup: 12 directory and 6 member changes, failed recapture passed");
        assert(tree.done==prior);
        auto wrong=p;wrong.map=4;setup.Reject(wrong);
        wrong=p;wrong.engineBase+=4;setup.Reject(wrong);
        wrong=p;wrong.complete=false;setup.Reject(wrong);
        s.live=false;setup.Reject(p);
        tree.Remove(h);
        map.Clear();s.live=true;setup.Reject(p);
        s.live=false;
    }
    static void Release(DirectTest::Partition& tree)
    {
        Tables t;t.SetTerrain();
        Installed own(t);
        WatchMemory memory;
        H::Map map;
        assert(map.Capture(memory,{base,3,t.renderLeaves},[](const auto&){return true;}));
        L::Preparation old;
        H::Receipt value;
        bool live=true;
        const auto guard=[&](const auto&){return live;};
        const auto count=freed;
        {
            Setup setup(tree,Domain::Server,t.renderLeaves);
            setup.Prepare({{-2,-2,-2},{2,2,2}});
            old=setup.s.preparation;
            assert(map.Copy(memory,old,guard,value));
            live=false;
        }
        const auto before=memory.calls;
        assert(freed==count+1&&!map.Copy(memory,old,guard,value)&&memory.calls==before);
        assert(value.list.complete&&value.list.generation==old.generation);
        std::puts("setup: empty map mismatch, identical reset and revoked release with zero reads passed");
    }
    static void Branches(DirectTest::Partition& tree)
    {
        Tables t;
        t.SetTerrain();
        // The root and its back child both split. Visiting the most recently delayed
        // branch first would reverse the first two non-empty brush groups.
        t.nodes[0].children[1]=1;
        t.nodes[1]={t.planes.data(),{-3,-1}};
        std::vector<B::Node> nodes(8);
        std::copy_n(t.nodes.begin(),2,nodes.begin());
        t.Table(0x88,2,nodes.data(),8);
        t.Put(t.base+0x6883b0,nodes.data());
        Installed own(t);
        Setup setup(tree,Domain::Server,t.renderLeaves);
        const auto value=setup.Prepare({{4,-2,-2},{14,2,2}});
        assert(value.leaves==std::vector<W>({0,1,2})&&value.world.brushes==std::vector<Id>({0,1,2,3}));
        // Prepare only a read-side view of each invalid map. Reject before
        // touching the list, even when the caller supplies a matching owner.
        struct Alternate final:TestMemory
        {
            std::vector<B::Node> data;
            W list=0;
            mutable bool accessed=false;
            bool Read(std::uintptr_t at,void* to,std::size_t n)const override
            {
                if(at>=list&&at<list+0x548)accessed=true;
                if(!TestMemory::Read(at,to,n))return false;
                const W start=base+0x6883b0;
                auto patch=[&](W pos,W v){
                    if(at<=pos&&at+n>=pos+4)std::memcpy(static_cast<unsigned char*>(to)+(pos-at),&v,4);
                };
                const auto count=W(data.size())-6;
                patch(start,Address(data.data()));patch(start+0x88,count);
                patch(start+0x8c,Address(data.data()));patch(start+0x90,count+6);
                return true;
            }
        };
        for(unsigned mode=0;mode<4;++mode)
        {
            Alternate alt;alt.list=Address(setup.s.view)-4;
            const unsigned count=mode?1:1024;
            alt.data.resize(count+6);
            for(unsigned i=0;i<count;++i)
                alt.data[i]={t.planes.data(),{-2,i+1<count?int(i+1):-3}};
            if(mode==1)alt.data[0].children[1]=0;
            if(mode==2)alt.data[0].children[1]=2;
            if(mode==3)alt.data[0].children[1]=INT32_MIN;
            H::Map alternate;
            assert(alternate.Capture(alt,{base,3,t.renderLeaves},[](const auto&){return true;}));
            H::Receipt old;old.list.map=55;
            assert(!alternate.Copy(alt,setup.s.preparation,[](const auto&){return true;},old));
            assert(!alt.accessed&&old.list.map==55);
        }
        std::puts("setup: FIFO split, queue overflow, cycle and both invalid children passed");
    }
    static void Run(DirectTest::Partition& tree,const wchar_t* path,const wchar_t* csv)
    {
        const auto before=owned;
        Basic(tree);
        WorldTrace(tree,csv);
        Expanded(tree);
        Decoded(tree,path,csv);
        Interrupted(tree);
        Branches(tree);
        Release(tree);
        assert(owned==before+allocated&&freed==owned);
    }
}
