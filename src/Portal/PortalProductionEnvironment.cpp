#include "PortalProductionEnvironment.h"
#include <atomic>
namespace PortalProductionEnvironment
{
    namespace
    {
        // Unique even across a destroyed/recreated Environment at the same
        // address. A source pair number is never reused as a model generation.
        std::atomic<std::uint64_t> nextPublication{0};
        std::uint64_t Publication()
        {
            auto previous=nextPublication.load();
            while(previous!=UINT64_MAX)
                if(nextPublication.compare_exchange_weak(previous,previous+1))return previous+1;
            return 0;
        }
        bool Same(P::Binding a,P::Binding b)
        {return a.version.map==b.version.map&&a.version.pair==b.version.pair&&a.entrySide==b.entrySide;}
        struct CallScope {unsigned& calls;explicit CallScope(unsigned& c):calls(c){++calls;}~CallScope(){--calls;}};
    }
    Environment::Environment(PortalGroupNative::Adapter native,Opening opening)
        :thread_(std::this_thread::get_id()),opening_(opening),owner_(native),restart_(native.poisoned){}
    bool Environment::OnThread()const{return thread_==std::this_thread::get_id();}
    Binding Environment::Bound()const{return OnThread()&&active_&&!restart_?binding_:Binding{};}
    E::Status Environment::Retire()
    {
        if(!OnThread())return E::Status::WrongThread;
        active_=false;input_={};binding_={};brushes_.Clear();studio_.Revoke();studioGeometry_.reset();
        if(revision_==UINT64_MAX)restart_=true;else ++revision_;
        const auto status=owner_.Retire();if(status==E::Status::NativeFailed)restart_=true;
        return restart_?E::Status::NativeFailed:status;
    }
    bool Environment::Current(const P::Binding& expected,const CurrentSource& source)const
    {
        auto ready=[&]{return OnThread()&&!restart_&&active_&&input_&&Same(binding_.query,expected)
            &&owner_.Current({expected.version.map,expected.version.pair});};
        if(!ready()||!source)return false;
        const auto input=input_;const auto revision=revision_;
        try{return source(input)&&revision_==revision&&ready();}catch(...){return false;}
    }
    E::Status Environment::Select(const L::Lease& input,unsigned entry,const CurrentSource& source,const Persist& persist)
    {
        if(!OnThread())return E::Status::WrongThread;
        if(restart_)return E::Status::NativeFailed;
        if(selecting_||calls_)return E::Status::Busy;
        selecting_=true;struct End {bool& b;~End(){b=false;}} end{selecting_};
        auto abort=[&](E::Status status){if(status==E::Status::NativeFailed)restart_=true;Retire();return restart_?E::Status::NativeFailed:status;};
        try
        {
            if(!input||entry>1||!source||!persist)return abort(E::Status::InvalidInput);
            const auto first=revision_;const bool live=source(input);
            if(first!=revision_)return E::Status::Inactive; // caller cancelled this selection
            if(!live)return abort(E::Status::Inactive);
            if(active_&&input_&&(&*input_==&*input)&&binding_.query.entrySide==entry
                &&owner_.Current({binding_.query.version.map,binding_.query.version.pair}))return E::Status::Ok;
            const auto retired=Retire();if(retired!=E::Status::Ok)return retired;
            const auto revision=revision_;const auto publication=Publication();
            if(!publication){restart_=true;return E::Status::NativeFailed;}
            auto values=PortalProductionSnapshot::Build(*input,entry,opening_);
            if(!values.ready)return abort(E::Status::InvalidInput);
            const Binding next{input->version,{{input->version.map,publication},entry}};
            values.models.version=next.query.version;values.scene.version={next.query.version.map,next.query.version.pair};
            auto liveNow=[&]{return revision_==revision&&!restart_&&source(input)&&revision_==revision&&!restart_;};
            if(!liveNow())return abort(E::Status::Inactive);
            const auto prepared=owner_.Prepare(values.models,values.scene,[&](const E::Snapshot& models,const S::Scene& scene){
                return liveNow()&&persist(next,models,scene)&&liveNow();});
            if(prepared!=E::Status::Ok)return abort(prepared);
            if(!liveNow())return abort(E::Status::Inactive);
            const auto published=owner_.Publish(next.query.version);if(published!=E::Status::Ok)return abort(published);
            input_=input;binding_=next;active_=true;return E::Status::Ok;
        }
        catch(...){return abort(E::Status::SnapshotFailed);}
    }
    bool Environment::CollisionFrames(const P::Binding& expected,const CurrentSource& source,std::array<S::G::Frame,2>& output)const
    {
        if(!Current(expected,source)||expected.entrySide>1)return false;
        const auto input=input_;
        const std::array<S::G::Frame,2> frames{{input->sides[expected.entrySide].calibration.collision,
            input->sides[1-expected.entrySide].calibration.collision}};
        if(!Current(expected,source))return false;
        output=frames;return true;
    }
    StudioTicket Environment::AcquireStudioResources(const P::Binding& expected,const CurrentSource& source)
    {
        if(!OnThread()||selecting_||calls_)return {};
        if(studio_.Faulted()){ReportNativeFailure();return {};}
        if(!Current(expected,source))return {};
        const auto stamp=studio_.Observe();if(!stamp)return {};
        const StudioTicket ticket{expected,stamp};
        return StudioResourcesCurrent(ticket,source)?ticket:StudioTicket{};
    }
    StudioTicket Environment::AcquireStudioRead(const P::Binding& expected,const CurrentSource& source)
    {
        if(!OnThread()||selecting_||calls_)return {};
        if(studio_.Faulted()){ReportNativeFailure();return {};}
        const StudioTicket ticket{expected,studio_.ObserveRead()};
        return ticket.resource&&StudioResourcesCurrent(ticket,source)?ticket:StudioTicket{};
    }
    bool Environment::StudioResourcesCurrent(const StudioTicket& ticket,const CurrentSource& source)
    {
        if(!OnThread())return false;
        // An asynchronous reporter never retires native ownership itself.
        // Consume its sticky failure on the existing Owner's thread.
        if(studio_.Faulted()){ReportNativeFailure();return false;}
        return studio_.Current(ticket.resource)&&Current(ticket.query,source)&&studio_.Current(ticket.resource);
    }
    E::Status Environment::ReportNativeFailure()
    {
        if(!OnThread())return E::Status::WrongThread;
        studio_.Fault();restart_=true;return Retire();
    }
    PortalBrushModelCache::Report Environment::PrepareBrush(const P::Binding& expected,const CurrentSource& source,
        const PortalBsp::IMemoryReader& memory)
    {
        namespace B=PortalBrushModelCache;
        if(!OnThread())return {B::Status::WrongThread,"wrong-thread"};
        if(selecting_||calls_)return {B::Status::Busy,"owner-busy"};
        CallScope scope(calls_);
        return brushes_.PrepareNext(memory,[&]{return Current(expected,source);});
    }
    E::ValuePreparation Environment::PrepareValues(const P::Binding& expected,const CurrentSource& source,const E::PersistValues& persist)
    {
        if(!OnThread())return {E::ValueStatus::WrongThread,"wrong-thread"};
        if(selecting_||calls_)return {E::ValueStatus::Busy,"owner-busy"};
        CallScope scope(calls_);
        return owner_.PrepareValueNext(expected.version,[&]{return Current(expected,source);},persist);
    }
    PortalBrushModelCache::Status Environment::Brush(const P::Binding& expected,const CurrentSource& source,
        const PortalBsp::IMemoryReader& memory,std::uintptr_t engine,unsigned index,const S::G::Pose& pose,
        const S::Q::Ray& ray,S::Q::Word mask,PortalBrushModelQuery::Result& result)
    {
        namespace B=PortalBrushModelCache;
        if(!OnThread())return B::Status::WrongThread;
        if(selecting_||calls_)return B::Status::Busy;
        CallScope scope(calls_);
        return brushes_.Query(memory,engine,index,expected.version.map,pose,ray,mask,[&]{return Current(expected,source);},result);
    }
    O::Callbacks Environment::Guard(const R::Call& call,const O::Callbacks& callbacks,const CurrentSource& source)
    {
        auto guarded=callbacks;
        guarded.current=[&,expected=P::Binding{{call.request.version.map,call.request.version.pair},call.entrySide}]{
            return Current(expected,source)&&(!callbacks.current||callbacks.current())&&Current(expected,source);};
        return guarded; // consumed synchronously by the wrappers below
    }
    void Environment::CheckFailure()
    {
        if(owner_.CurrentPhase()==E::Phase::Poisoned||owner_.LastReport().queryFailed)
        {restart_=true;Retire();}
    }
    S::Result Environment::Static(P::Gate& gate,const P::Ticket& ticket,const R::Call& call,const O::Callbacks& callbacks,const CurrentSource& source)
    {
        if(!OnThread()){S::Result r;r.reason="wrong-thread";return r;}
        CallScope scope(calls_);auto result=R::Static(gate,ticket,call,owner_,Guard(call,callbacks,source));CheckFailure();return result;
    }
    C::Result Environment::Ground(P::Gate& gate,const P::Ticket& ticket,const R::Call& call,const O::Callbacks& callbacks,const C::GroundInput& input,const CurrentSource& source)
    {
        if(!OnThread()){C::Result r;r.reason="wrong-thread";return r;}
        CallScope scope(calls_);auto result=R::Ground(gate,ticket,call,owner_,Guard(call,callbacks,source),input);CheckFailure();return result;
    }
    C::Result Environment::Position(P::Gate& gate,const P::Ticket& ticket,const R::Call& call,const O::Callbacks& callbacks,const C::Sweep& input,
        const std::function<bool(S::Q::Word&)>& mask,const std::function<bool(S::Q::Word,S::Q::Word&)>& handle,const CurrentSource& source)
    {
        if(!OnThread()){C::Result r;r.reason="wrong-thread";return r;}
        CallScope scope(calls_);auto result=R::Position(gate,ticket,call,owner_,Guard(call,callbacks,source),input,mask,handle);CheckFailure();return result;
    }
}
