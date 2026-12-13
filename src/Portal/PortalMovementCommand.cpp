#include "PortalMovementCommand.h"
#include "PortalOrderedScene.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <utility>

namespace PortalMovementCommand
{
    namespace
    {
        // An identical handle, move pointer and list can all recur on replay.
        std::atomic<Generation> next{1};
        Generation NewGeneration() noexcept
        {
            auto value=next.load(std::memory_order_relaxed);
            while(value)
                if(next.compare_exchange_weak(value,value+1,std::memory_order_relaxed))return value;
            return 0;
        }
        bool ValidList(Word v) noexcept
        {
            return v>4&&!(v&3)&&v-4<=UINT32_MAX-0x547;
        }
        bool SameStamp(const F::Stamp& x,const F::Stamp& y) noexcept
        {
            return x.domain==y.domain&&x.invocation==y.invocation&&x.query==y.query&&
                x.lifetime==y.lifetime&&x.revision==y.revision&&x.generation==y.generation&&
                x.filter==y.filter&&x.list==y.list;
        }
    }

    bool ComputeBounds(const Motion& m,O::Bounds& result) noexcept
    {
        if(!std::isfinite(m.frameTime)||!std::isfinite(m.maxSpeed)||!std::isfinite(m.stepSize)||
            m.frameTime<0||m.maxSpeed<0||m.stepSize<0)return false;
        const auto& v=m.velocity;
        const float speed=std::sqrt((v[0]*v[0]+v[1]*v[1])+v[2]*v[2]);
        const float radius=(m.maxSpeed+speed)*m.frameTime+1.f;
        if(!std::isfinite(radius))return false;
        O::Bounds b{};
        for(unsigned i=0;i<3;++i)
        {
            if(m.standing.mins[i]>m.standing.maxs[i])return false;
            const float extent=i==2?m.stepSize+radius:radius;
            const float high=(m.origin[i]+m.standing.maxs[i])+extent;
            const float low=(m.origin[i]+m.standing.mins[i])-extent;
            if(!std::isfinite(low)||!std::isfinite(high)||low>high)return false;
            // ClearBounds then AddPointToBounds(max) and AddPointToBounds(min).
            b.mins[i]=low<99999.f?low:99999.f;
            b.maxs[i]=high>-99999.f?high:-99999.f;
        }
        result=b;
        return true;
    }

    void Owner::Invalidate() noexcept
    {
        if(!gate_.OnThread())return;
        phase_=Phase::Idle;
        // A currentness callback can revoke while Map::Copy borrows this vector.
        if(!reading_){prepared_={};command_={};call_={};stamp_={};}
    }
    void Owner::Cancel(Generation id) noexcept
    {
        if(gate_.OnThread()&&id&&id==prepared_.generation)Invalidate();
    }
    bool Owner::Reject(Generation id) noexcept
    {
        Cancel(id);
        return false;
    }
    bool Owner::Current(Generation id,Phase phase) const noexcept
    {
        return gate_.OnThread()&&id&&id==prepared_.generation&&phase_==phase&&
            gate_.Current(command_.ticket,command_.key,command_.run,command_.binding);
    }
    Generation Owner::Begin(const Command& c,Word before) noexcept
    {
        if(!gate_.OnThread())return 0;
        if(reading_||phase_!=Phase::Idle){Invalidate();return 0;}
        if(!gate_.Current(c.ticket,c.key,c.run,c.binding)||!c.movement||!c.move||
            !c.player||!c.trace||!c.engineBase||(before&&!ValidList(before)))return 0;
        const auto id=NewGeneration();
        if(!id)return 0;
        command_=c;
        prepared_={c.key.domain,c.key.map,c.run.invocation,id,c.key.entityHandle,before,c.engineBase,c.trace,{},false,{}};
        phase_=Phase::Setup;
        return id;
    }
    bool Owner::Ready(Generation id,Storage event,Word list) noexcept
    {
        if(!Current(id,Phase::Setup)||!ValidList(list)||
            (prepared_.list?(event!=Storage::Reset||list!=prepared_.list):event!=Storage::Allocated))return Reject(id);
        prepared_.list=list;
        phase_=Phase::StorageReady;
        return true;
    }
    bool Owner::BeginBox(Generation id,const Box& box) noexcept
    {
        O::Bounds expected;
        if(!Current(id,Phase::StorageReady)||box.movement!=command_.movement||box.move!=command_.move||
            box.player!=command_.player||box.handle!=prepared_.player||box.trace!=prepared_.owner||
            box.list!=prepared_.list||!ComputeBounds(box.motion,expected)||
            std::memcmp(&box.requested,&expected,sizeof(expected)))return Reject(id);
        prepared_.requested=box.requested;
        phase_=Phase::Box;
        return true;
    }
    bool Owner::Insert(Generation id,const L::Insertion& entry) noexcept
    {
        if(!Current(id,Phase::Box)||!entry.collideable||prepared_.inserted.size()>=4096)return Reject(id);
        try{prepared_.inserted.push_back(entry);}
        catch(...){return Reject(id);}
        return true;
    }
    bool Owner::EndBox(Generation id,Word list,std::size_t observed) noexcept
    {
        if(!Current(id,Phase::Box)||list!=prepared_.list||observed!=prepared_.inserted.size())return Reject(id);
        phase_=Phase::BoxReturned;
        return true;
    }
    bool Owner::SetupReturned(Generation id,Word movement,Word move) noexcept
    {
        if(!Current(id,Phase::BoxReturned)||movement!=command_.movement||move!=command_.move)return Reject(id);
        prepared_.complete=true;
        phase_=Phase::Prepared;
        return true;
    }
    bool Owner::Enter(Generation id,const Process& p) noexcept
    {
        if(!Current(id,Phase::Prepared)||p.movement!=command_.movement||p.move!=command_.move||
            p.player!=command_.player||p.list!=prepared_.list)return Reject(id);
        phase_=Phase::Moving;
        return true;
    }
    bool Owner::Leave(Generation id) noexcept
    {
        const bool ok=Current(id,Phase::Moving)&&!reading_;
        Cancel(id);
        return ok;
    }

    bool Owner::Copy(Generation id,Phase phase,const Access& a,H::Receipt& value) noexcept
    {
        if(!Current(id,phase)||reading_||!a.current)return Reject(id);
        reading_=true;
        bool ok=false;
        try
        {
            ok=a.map.Copy(a.memory,prepared_,[&](const L::Preparation& p)
            {
                return Current(id,phase)&&a.current(p)&&Current(id,phase);
            },value);
        }
        catch(...){ok=false;}
        reading_=false;
        return (ok&&Current(id,phase))||Reject(id);
    }
    bool Owner::Start(Generation id,const Access& a,const Selection& test,F::Recording& r) noexcept
    {
        if(!Current(id,Phase::Moving)||reading_||r.prepared||!r.steps.empty())return Reject(id);
        const auto c=r.call;
        const auto stamp=r.begin;
        const auto selection=test;
        const auto& k=command_.key;
        const auto& b=command_.binding;
        const auto& run=command_.run;
        if(c.invocation!=run.invocation||c.command!=run.commandNumber||c.pass!=run.predictionPass||
            c.request.domain!=k.domain||c.player!=k.entityHandle||c.request.version.map!=k.map||
            c.request.version.pair!=b.version.pair||c.entry!=b.entrySide||c.query<=call_.query||
            !r.begin.lifetime||!r.begin.revision||
            !SameStamp(r.begin,{k.domain,c.invocation,c.query,r.begin.lifetime,r.begin.revision,
                                  c.generation,c.filter,c.list}))return Reject(id);
        const auto site=F::Q::ClassifySite(k.domain==P::Domain::Server?1u:2u,c.site);
        const auto route=O::Detail::ResolveRoute(c);
        if(route!=(c.list?O::Route::List:O::Route::Direct))return Reject(id);
        if(site==F::Q::Site::Position)
        {
            if(test.list||test.inside||c.list||c.request.ray.swept)return Reject(id);
        }
        else
        {
            // The direct helper has already decided against this list. A
            // nested fallback by the engine is a different observation.
            using Site=F::Q::Site;
            const bool fixedList=site==Site::BBoxList||site==Site::HullList;
            const bool fixedDirect=site==Site::BBoxDirect||site==Site::HullDirect;
            if((fixedList&&!c.list)||(fixedDirect&&c.list)||site>Site::Ground3||
                !test.inside||test.list!=prepared_.list||
                *test.inside!=bool(c.list)||(c.list&&(c.generation!=id||c.list!=test.list)))return Reject(id);
        }
        P::QueryRead read(gate_,command_.ticket,k,run,b);
        H::Receipt value;
        if(!read||!Copy(id,Phase::Moving,a,value)||!O::Detail::SameCall(c,r.call)||
            !SameStamp(stamp,r.begin)||r.prepared||!r.steps.empty()||
            test.list!=selection.list||test.inside!=selection.inside)return Reject(id);
        if(c.list&&std::memcmp(&c.bounds,&value.list.stored,sizeof(c.bounds)))return Reject(id);
        if(test.inside)
        {
            auto candidate=c;
            candidate.list=prepared_.list;candidate.generation=id;candidate.bounds=value.list.stored;
            if(O::Detail::ResolveRoute(candidate)!=(*test.inside?O::Route::List:O::Route::Fallback))return Reject(id);
        }
        if(!read.Finish()||!Current(id,Phase::Moving))return Reject(id);
        call_=c;stamp_=r.begin;
        if(c.list)r.prepared=std::move(value.list);
        phase_=Phase::Tracing;
        return true;
    }
    bool Owner::Finish(Generation id,const Access& a,const F::Recording& r,O::Observed& out) noexcept
    {
        if(!Current(id,Phase::Tracing)||reading_||!O::Detail::SameCall(call_,r.call)||
            !SameStamp(stamp_,r.begin)||bool(r.prepared)!=bool(call_.list))return Reject(id);
        P::QueryRead read(gate_,command_.ticket,command_.key,command_.run,command_.binding);
        H::Receipt value;
        if(!read||!Copy(id,Phase::Tracing,a,value)||!O::Detail::SameCall(call_,r.call)||
            !SameStamp(stamp_,r.begin)||bool(r.prepared)!=bool(call_.list))return Reject(id);
        if(r.prepared)
        {
            const auto& before=r.prepared->members;
            const auto& after=value.list.members;
            if(before.size()!=after.size())return Reject(id);
            for(std::size_t i=0;i<before.size();++i)
                if(!O::Detail::SameMember(before[i],after[i]))return Reject(id);
        }
        O::Observed result;
        if(!F::Assemble(r,result)||!read.Finish()||!Current(id,Phase::Tracing))return Reject(id);
        phase_=Phase::Moving;
        out=std::move(result);
        return true;
    }
}
