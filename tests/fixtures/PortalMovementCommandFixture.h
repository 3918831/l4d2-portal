#pragma once

// This fixture requires the isolated engine instance, not either game DLL.
// The command scopes and speed choices are controlled. Only the input rays,
// origin, velocity, buttons and dispatch sites come from archived commands.
namespace CommandTest
{
    namespace C=PortalMovementCommand;
    namespace P=C::P;
    using Bounds=O::Bounds;
    struct Cycle
    {
        SetupTest::Setup setup;
        Scene& s;
        P::Gate gate;
        C::Owner owner{gate};
        const P::Binding binding{{3,4},1};
        const P::Key key;
        C::Generation id=0;
        C::Access access;
        Cycle(DirectTest::Partition& tree,Domain domain,int leaves):
            setup(tree,domain,leaves),s(setup.s),key{3,0x7001,domain},
            access{setup.map,s.memory,[this](const L::Preparation& p){return setup.Current(p);}}
        {
            assert(gate.Bind(binding));
        }
        void Prepare(const P::Execution& run,const P::Ticket& ticket,const C::Motion& motion)
        {
            const auto receiver=Address(&s.engine),view=Address(s.view);
            const C::Command cmd{ticket,key,run,binding,100,200,300,base,receiver};
            const auto previous=id;
            s.live=false;
            id=owner.Begin(cmd,view);
            assert(id&&id!=previous);
            s.Reset();
            assert(owner.Ready(id,C::Storage::Reset,view));
            Bounds b;
            assert(C::ComputeBounds(motion,b));
            assert(owner.BeginBox(id,{100,200,300,key.entityHandle,receiver,view,motion,b}));
            s.preparation={s.domain,3,run.invocation,id,key.entityHandle,view,base,receiver,b,false,{}};
            auto& visits=setup.visits;
            visits.clear();visits.reserve(s.members.size());
            const auto before=s.insertions,done=setup.tree.done;
            s.visits=&visits;
            using Native=void(__thiscall*)(void*,const float*,const float*,void*);
            reinterpret_cast<Native>(s.functions[7])(&s.engine,b.mins,b.maxs,s.view);
            s.visits=nullptr;
            assert(setup.tree.Ready()&&setup.tree.done==done+1&&setup.tree.lastMask==setup.mask);
            for(const auto* m:visits)
                assert(owner.Insert(id,{m->key,Address(&m->box)}));
            assert(owner.EndBox(id,view,s.insertions-before));
            assert(owner.SetupReturned(id,100,200));
            s.live=true;
            assert(owner.Enter(id,{100,200,300,view}));
        }
        Bounds Stored()const
        {
            Bounds b{};
            std::memcpy(&b,s.view-1+0x528/4,sizeof(b));
            return b;
        }
        C::Selection Call(const P::Execution& run,const Ray& ray,T type,W site,W query,W mask)
        {
            const bool position=Q::ClassifySite(s.domain==Domain::Server?1:2,site)==Q::Site::Position;
            C::Selection select{};
            if(!position)select={Address(s.view),s.CanTrace(ray)};
            // Initialize only the query. The command observation supplies
            // the list evidence, including both arrays and their insertion order.
            s.Start(ray,type,false,mask,query);
            auto& c=s.r.call;
            c.site=site;c.command=run.commandNumber;c.pass=run.predictionPass;
            if(select.inside.value_or(false))
            {
                c.list=Address(s.view);c.generation=id;c.bounds=Stored();
                s.r.begin.list=c.list;s.r.begin.generation=id;
            }
            return select;
        }
    };
    struct Root
    {
        W file,domain,root,command,buttons,rows;
        float origin[3],velocity[3];
        Bounds expected[2];
    };
    static_assert(sizeof(Root)==96);
    template<class V>static std::vector<V> Read(FILE* stream,std::size_t n)
    {
        std::vector<V> v(n);
        assert(std::fread(v.data(),sizeof(V),n,stream)==n);
        return v;
    }
    static void Archive(DirectTest::Partition& tree,const wchar_t* file,const wchar_t* commands,const wchar_t* output)
    {
        FILE *in=nullptr,*out=nullptr;
        assert(!_wfopen_s(&in,file,L"rb")&&in);
        const auto traces=Read<Row>(in,75259);
        std::map<std::array<W,3>,W> positions;
        for(W i=0;i<traces.size();++i)
        {
            const auto& row=traces[i];
            if(row.site==8)
            {
                const std::array<W,3> key{row.file,row.domain,row.root};
                assert(positions.emplace(key,i+1).second);
            }
        }
        assert(positions.size()==309);
        assert(std::fgetc(in)==EOF&&!std::fclose(in));
        assert(!_wfopen_s(&in,commands,L"rb")&&in);
        const auto roots=Read<Root>(in,15840);
        const auto indices=Read<W>(in,74950);
        assert(std::fgetc(in)==EOF&&!std::fclose(in));
        assert(!_wfopen_s(&out,(std::wstring(output)+L".commands").c_str(),L"wb")&&out);
        SetupTest::Tables map;map.SetTerrain();
        for(auto& surface:map.surfaces)surface.name=reinterpret_cast<const char*>(base+0x3830f8);
        SetupTest::Installed installed(map);
        Cycle server(tree,Domain::Server,map.renderLeaves),client(tree,Domain::Client,map.renderLeaves);
        unsigned index=0,ambiguous=0,cmd=0,listed=0,direct=0,stationary=0;
        for(const auto& r:roots)
        {
            auto& f=r.domain==1?server:client;
            auto& s=f.s;
            assert(r.rows&&r.command&&index+r.rows<=indices.size());
            ambiguous+=std::memcmp(&r.expected[0],&r.expected[1],sizeof(Bounds))!=0;
            std::vector<W> ordered(indices.begin()+index,indices.begin()+index+r.rows);
            auto it=positions.find({r.file,r.domain,r.root});
            if(it!=positions.end())
            {
                ordered.insert(std::lower_bound(ordered.begin(),ordered.end(),it->second),it->second);
                positions.erase(it);
            }
            for(unsigned variant=0;variant<2;++variant)
            {
                const P::Execution run{++cmd,int(r.command),r.domain==1?0u:variant+1};
                P::CommandScope active(f.gate,f.key,run);
                C::Motion m;
                std::memcpy(m.origin,r.origin,sizeof(m.origin));
                std::memcpy(m.velocity,r.velocity,sizeof(m.velocity));
                m.standing={{-16,-16,0},{16,16,71}};
                m.maxSpeed=r.buttons&4?75.f:(variant?220.f:210.f);
                m.frameTime=1.f/30.f;m.stepSize=18;
                f.Prepare(run,active.Get(),m);
                const auto b=f.Stored();
                assert(!std::memcmp(&b,&r.expected[variant],sizeof(b)));
                for(const auto i:ordered)
                {
                    assert(i&&i<=traces.size());
                    const auto& t=traces[i-1];
                    assert(t.file==r.file&&t.domain==r.domain&&t.root==r.root&&t.site<=8);
                    const auto test=f.Call(run,t.Get(),T::WorldOnly,t.rva,t.seq,t.mask);
                    if(t.site==8)
                    {
                        assert(!test.inside&&!test.list&&!t.list&&t.kind==9&&!t.Get().swept);
                        ++stationary;
                    }
                    else
                    {
                        assert(test.inside&&*test.inside==bool(t.list));
                        if(*test.inside)++listed;else ++direct;
                    }
                    assert(f.owner.Start(f.id,f.access,test,s.r));
                    s.Execute();
                    O::Observed trace;
                    if(!f.owner.Finish(f.id,f.access,s.r,trace))
                    {
                        std::printf("command failed file=%u root=%u site=%u index=%u events=%s\n",
                            r.file,r.root,t.site,i,s.history.c_str());
                        assert(false);
                    }
                    assert(trace.complete&&trace.route==(t.list?O::Route::List:O::Route::Direct));
                    std::fprintf(out,"%u,%u,%u,%u,%u,%u,%u,%u\n",i,variant,r.file,r.domain,r.root,t.seq,t.site,test.inside.value_or(false)?13:9);
                }
                assert(f.owner.Leave(f.id));
            }
            index+=r.rows;
        }
        assert(!std::fclose(out));
        assert(positions.empty()&&stationary==618);
        std::puts("command position: 618 stationary direct calls without a list test");
        assert(index==indices.size()&&cmd==31680&&listed==149632&&direct==268&&ambiguous);
        std::printf("command archive: %u scopes, %u list and %u direct, %u roots with distinct bounds\n",
            cmd,listed,direct,ambiguous);
    }
    static void Controls(DirectTest::Partition& tree,Domain domain)
    {
        SetupTest::Tables map;map.SetTerrain();
        for(auto& surface:map.surfaces)surface.name=reinterpret_cast<const char*>(base+0x3830f8);
        SetupTest::Installed installed(map);
        Cycle f(tree,domain,map.renderLeaves);
        auto& s=f.s;
        auto& player=s.CreateMember(false,-34);
        auto& object=s.CreateMember(true,28);object.offPath=true;
        auto a=tree.Add(&player,f.setup.mask,{-36,-2,-2},{-32,2,2});
        auto b=tree.Add(&object,f.setup.mask,{26,-2,-2},{30,2,2});
        auto& o=f.owner;
        const P::Execution run{333,42,domain==Domain::Client?3u:0u};
        const W site=domain==Domain::Server?0xf56c4:0xff454;
        const C::Motion m{{-64,0,-36},{3620,0,0},{{-16,-16,0},{16,16,71}},320,1.f/30.f,18};
        for(int mode=0;mode<37;++mode)
        {
            P::CommandScope scope(f.gate,f.key,run);
            f.Prepare(run,scope.Get(),m);
            const auto id=f.id;
            auto test=f.Call(run,Hull(),T::Everything,site,4,1);
            assert(test.inside&&*test.inside);
            auto& c=s.r.call;
            auto access=f.access;
            unsigned reads=0;
            bool finishing=false;
            std::optional<P::PartitionChange> change;
            access.current=[&](const auto& p)
            {
                ++reads;
                if(mode==14)throw 1;
                if(mode==15)o.Cancel(id);
                if(mode==16)assert(!o.Start(id,f.access,test,s.r));
                if(mode==17&&finishing)o.Invalidate();
                if(mode==18&&finishing)return false;
                if(mode==19&&finishing)assert(!o.Leave(id));
                if(mode==31)c.player+=4096;
                if(mode==32&&finishing)c.command++;
                if(mode==33&&finishing)s.r.begin.revision++;
                if((mode==35&&!finishing)||(mode==36&&finishing))
                {
                    assert(!change);
                    change.emplace(f.gate.CaptureRevocation());
                    assert(change->Poll()==P::PartitionChange::Status::Draining);
                }
                return f.setup.Current(p);
            };
            switch(mode)
            {
            case 1:c.player+=4096;break;
            case 2:c.command++;break;
            case 3:c.pass++;break;
            case 4:c.invocation++;break;
            case 5:c.request.version.pair++;break;
            case 6:c.entry=0;break;
            case 7:c.generation++;s.r.begin.generation++;break;
            case 8:test.list+=4;break;
            case 9:test.inside.reset();break;
            case 10:test.inside=false;break;
            case 11:c.bounds.mins[1]-=1;break;
            case 12:c.list+=4;s.r.begin.list+=4;break;
            case 13:access.current={};break;
            case 29:c.site=domain==Domain::Server?0xf56e3:0xff473;break;
            case 30:
                c.list=0;c.generation=0;c.bounds={};c.site=domain==Domain::Server?0xf56e3:0xff473;
                s.r.begin.list=0;s.r.begin.generation=0;test.inside=false;break;
            }
            const bool start=o.Start(id,access,test,s.r);
            if(mode==35)
            {
                assert(!start&&!s.r.prepared&&change&&change->Poll()==P::PartitionChange::Status::Ready);
                assert(change->Complete()&&f.gate.Bind(f.binding));
                continue;
            }
            if((mode>=1&&mode<=16)||(mode>=29&&mode<=31))
            {
                if(start)std::printf("unexpected start in mode %d\n",mode);
                assert(!start&&!s.r.prepared&&!o.Leave(id));
                continue;
            }
            assert(start&&reads&&s.r.prepared&&s.r.prepared->members.size()==2);
            s.Execute();
            assert(s.out.entity==Address(&player)&&s.accept==1);
            finishing=true;
            switch(mode)
            {
            case 20:o.Cancel(id);s.Reset();break;
            case 21:s.r.prepared->members.pop_back();break;
            case 22:std::swap(s.r.prepared->members[0],s.r.prepared->members[1]);break;
            case 23:c.query++;break;
            case 24:s.r.begin.lifetime++;break;
            case 25:s.r.steps.pop_back();break;
            case 26:s.r.prepared.reset();break;
            case 27:s.Reset();break;
            case 28:assert(!o.Start(id,f.access,test,s.r));break;
            }
            O::Observed result;result.call.query=99;
            const auto before=reads;
            const bool ok=o.Finish(id,access,s.r,result);
            if(mode==0||mode==34)
            {
                assert(ok&&result.complete&&result.route==O::Route::List&&result.collected.size()==2);
                assert(result.returned&&result.returned->trace.entity==Address(&player));
                if(mode==0)assert(o.Leave(id));
                else
                {
                    auto again=f.Call(run,Hull(),T::Everything,site,4,1);
                    assert(!o.Start(id,f.access,again,s.r));
                }
            }
            else
            {
                if(ok)std::printf("unexpected finish in mode %d\n",mode);
                assert(!ok&&result.call.query==99&&!result.complete&&!o.Leave(id));
                if(mode==20)assert(reads==before);
                if(mode==36)
                {
                    assert(change&&change->Poll()==P::PartitionChange::Status::Ready);
                    assert(change->Complete()&&f.gate.Bind(f.binding));
                }
            }
        }
        tree.Remove(b);tree.Remove(a);
        std::printf("command controls %u: mixed contacts and 35 interruptions passed\n",unsigned(domain));
    }
    static void Run(DirectTest::Partition& tree,const wchar_t* file,const wchar_t* commands,const wchar_t* output)
    {
        for(auto d:{Domain::Server,Domain::Client})Controls(tree,d);
        Archive(tree,file,commands,output);
    }
}
