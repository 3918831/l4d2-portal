#include "PortalParticipantProbe.h"
#include "PortalParticipantProbePolicy.h"
#include "PortalExitProbe.h"
#include "PortalEntryTrial.h"
#include "PortalTrialCrossing.h"
#include "PortalPhysicsProbeBindings.h"
#include "PortalParticipantQuery.h"
#include "PortalProductionEnvironment.h"
#include "PortalNativeEntityIdentity.h"
#include "PortalProductionSource.h"
#include "PortalProductionSnapshotLog.h"
#include "PortalMovementProbe.h"
#include "PortalMovementProbeFingerprint.h"
#include "PortalPhysicsProbe.h"
#include "PortalStaticGeometryProbe.h"
#include "PortalPlayerTeleport.h"
#include "PortalGroupCapture.h"
#include "PortalBspData.h"
#include "../SDK/SDK.h"
#include "../SDK/L4D2/Entities/C_TerrorPlayer.h"
#include "../SDK/L4D2/Includes/iserverunknown.h"
#include "../SDK/L4D2/Interfaces/IPlayerInfoManager.h"
#include "../Util/Logger/Logger.h"
#include <Windows.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <io.h>
#include <vector>

namespace PortalParticipantProbe
{
namespace
{
    namespace P=PortalParticipant;namespace R=PortalParticipantQuery;namespace Q=PortalQueryComparisonPolicy;
    namespace S=PortalStaticQuery;namespace O=PortalStaticQueryOwner;namespace E=PortalLocalEnvironment;namespace PE=PortalProductionEnvironment;
    namespace N=PortalGroupNative;namespace C=PortalGroupCapture;namespace V=PortalQueryConsumers;
    namespace H=PortalGroupGeometry;namespace B=PortalParticipantProbePolicy;
    std::atomic<bool> active{false},busy{false};std::atomic<unsigned> ownerThread{0};B::Mailbox mailbox;
    bool poisoned=false,fault=false,began=false;const char* reason="idle";
    PortalProductionInput::Lease input;
    std::unique_ptr<PE::Environment> owner;std::unique_ptr<P::Gate> gate;P::Binding queryBinding;
    N::Adapter native;void* original=nullptr;void* engines[3]{};
    namespace EProbe=PortalExitProbe;
    namespace T=PortalEntryTrial;
    namespace PB=PortalPhysicsProbeBindings;
    bool exitMode=false;
    enum class Trial {None,Shallow,Once,Repeat};
    bool entryMode=false,crossMode=false,repeatMode=false;
    unsigned trialEpoch=0x80000000u;
    PortalTrialCrossing::Session crossing;
    struct Passage
    {
        T::Lane lane,exit;
        bool checked=false,ready=false,entered=false,held=false,returned=false;
        bool exitSeen=false,departed=false;
        unsigned changed=0,moves=0,blocked=0,unresolved=0,visits=0,sites[Q::kSites]{};
        std::uint64_t advance=0;
        double minimum=1e6;
        int firstTick=-1,exitCmd=0;
        void Rearm()
        {
            // Keep the last clearance verdict for the summary only. Clearing
            // checked forces a fresh static sweep before the next visit.
            checked=entered=held=returned=exitSeen=departed=false;
            firstTick=-1;advance=0;exitCmd=0;
        }
        bool AtExit(const float* before)const
        {
            return crossMode&&(crossing.committed||crossing.command.client)&&T::NearExit(exit,before);
        }
    } passage[3];
    double trialWidth=0,trialHeight=0;
    struct ExitItem { H::Group group;S::Kind kind;unsigned source; };
    std::vector<ExitItem> exitItems;
    const char* FilterPolicy(){return entryMode?"occupied-lane-veto":exitMode?"independent-entities-only":"canonical-world-and-props";}
    Word players[3]{},handles[3]{},worlds[3]{},worldHandles[3]{},bases[3]{};
    unsigned entry=0,started=0,attempt=0,records=0,complete=0,unavailable=0,created=0,destroyed=0;
    unsigned commands[3]{},rejected=0,unchanged=0;std::uint64_t invocation=0;
    B::Budget budget;H::Frame frame;Q::Region region;
    using Clock=std::chrono::steady_clock;
    std::uint64_t Micros(Clock::time_point begin,Clock::time_point end)
    {const auto n=std::chrono::duration_cast<std::chrono::microseconds>(end-begin).count();return n>0?std::uint64_t(n):0;}
    FILE* log=nullptr;char path[MAX_PATH]{};
    // A short window around opening, crossing and the first exit steps.
    // Movement includes the scoped trial and host work on that domain.
    struct FrameTiming
    {
        Clock::time_point start{};
        std::uint64_t previous=0;
        std::uint64_t moveUs[3]{};
        // Lane queries and movement completion are separate parts of clientMoveUs.
        // Completion includes the cross record and its buffer flush.
        std::uint64_t clientQueryUs=0,clientCompleteUs=0,clientCrossLogUs=0;
        int opened=0,crossed=0,egress=0;
        unsigned tail=0,exitSteps=0;
        void Next()
        {
            const auto now=Clock::now();
            const auto interval=Micros(start,now);
            if(opened||crossed||egress||tail)
            {
                const int hostFrame=I::GlobalVars?I::GlobalVars->framecount:-1;
                fprintf(log,"{\"type\":\"trial-frame\",\"epoch\":%u,\"nextFrame\":%d,\"openCmd\":%d,\"crossCmd\":%d,"
                    "\"exitCmd\":%d,\"serverMoveUs\":%llu,\"clientMoveUs\":%llu,"
                    "\"clientQueryUs\":%llu,\"clientCompleteUs\":%llu,\"clientCrossLogUs\":%llu,"
                    "\"previousUs\":%llu,\"intervalUs\":%llu}\n",
                    trialEpoch,hostFrame,opened,crossed,egress,moveUs[1],moveUs[2],
                    clientQueryUs,clientCompleteUs,clientCrossLogUs,previous,interval);
                tail=opened||crossed||egress?2:tail-1;
            }
            previous=interval;start=now;opened=crossed=egress=0;moveUs[1]=moveUs[2]=0;
            clientQueryUs=clientCompleteUs=clientCrossLogUs=0;
        }
    } frameTiming;
    struct ClientTimer
    {
        std::uint64_t* total;
        Clock::time_point start;
        ClientTimer(bool enabled,std::uint64_t& sum) : total(enabled?&sum:nullptr)
        {
            if(total)start=Clock::now();
        }
        ~ClientTimer(){if(total)*total+=Micros(start,Clock::now());}
    };
    thread_local Scope* current=nullptr;thread_local bool shadow=false;
    struct ShadowGuard
    {
        ShadowGuard(){shadow=true;}
        ~ShadowGuard(){shadow=false;}
    };
    Word Address(const void* value){return reinterpret_cast<Word>(value);}
    P::Domain NativeDomain(unsigned d){return d==1?P::Domain::Server:P::Domain::Client;}
    class Memory final:public PortalBsp::IMemoryReader
    {
    public:
        bool IsReadableRange(std::uintptr_t p,std::size_t n)const override
        {
            if(!p||!n||n>UINT32_MAX||p>UINT32_MAX-n)return false;const auto end=p+n;
            while(p<end){MEMORY_BASIC_INFORMATION r{};if(VirtualQuery(reinterpret_cast<void*>(p),&r,sizeof(r))!=sizeof(r)
                ||r.State!=MEM_COMMIT||(r.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
                const auto next=reinterpret_cast<std::uintptr_t>(r.BaseAddress)+r.RegionSize;if(next<=p)return false;p=next;}return true;
        }
        bool Read(std::uintptr_t p,void* out,std::size_t n)const override
        {return IsReadableRange(p,n)&&N::Copy(reinterpret_cast<void*>(p),out,unsigned(n));}
    } memory;
    bool WriteBuffer(){return log&&fflush(log)==0&&!ferror(log);}
    bool Flush(){return WriteBuffer()&&_commit(_fileno(log))==0;}
    bool OnThread(){return ownerThread.load()==GetCurrentThreadId();}
    bool Identity(unsigned d,Word entity,Word expected)
    {const auto r=PortalNativeEntityIdentity::Read(memory,entity,bases[d],NativeDomain(d));return r.complete&&r.handle==expected;}
    bool LocalStandingHost()
    {
        if(!I::EngineClient||!I::EngineClient->IsInGame()||I::EngineClient->GetLocalPlayer()!=1
            ||!I::PlayerInfoManager||!I::ClientEntityList)return false;
        auto* globals=I::PlayerInfoManager->GetGlobalVars();
        if(!globals||!globals->pEdicts||globals->maxClients<1)return false;
        auto* host=globals->pEdicts[1].GetUnknown();
        if(!host||Address(host->GetBaseEntity())!=players[1])return false;
        auto* local=reinterpret_cast<C_TerrorPlayer*>(players[2]);
        if(Address(I::ClientEntityList->GetClientEntity(1))!=players[2]||local->m_iTeamNum()!=2
            ||Address(PortalPlayerTeleport::ResolveServerLocalPlayer(local))!=players[1])return false;
        const auto state=PB::Observe(players[1],bases[1],[](Word at,Word& v){return memory.Read(at,&v,4);});
        if(!state.Admissible(bases[1],Address(GetModuleHandleA("vphysics.dll"))))return false;
        for(unsigned field:{PB::Controller,PB::Stand,PB::Crouch,PB::ActiveObject})
            if(!state.Has(field)||state.words[field])return false;
        return true;
    }
    bool Current()
    {
        return OnThread()&&!fault&&!poisoned&&input&&PortalProductionSource::InputCurrent(input)
            &&Identity(1,players[1],handles[1])&&Identity(2,players[2],handles[2]);
    }
    void Fault(const char* why){fault=true;reason=why;if(gate&&OnThread())gate->Revoke();}
    struct Filter
    {
        S::TraceType type=S::TraceType::Everything;
        unsigned visits=0;Word ignore=0;
        virtual bool ShouldHitEntity(void* entity,int)
        {++visits;return type==S::TraceType::EntitiesOnly&&(!ignore||Address(entity)!=ignore);}
        virtual int GetTraceType()const{return int(type);}
    };
    using TraceFn=void(__thiscall*)(void*,const Q::Ray&,Word,void*,void*);
    bool NativeCall(void* engine,const Q::Ray& ray,Word mask,Filter* filter,void* out)
    {__try{reinterpret_cast<TraceFn>(original)(engine,ray,mask,filter,out);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
    bool Oracle(unsigned d,const Q::Ray& ray,Word mask,Q::Trace& out,S::TraceType type=S::TraceType::Everything,unsigned* visits=nullptr,Word ignore=0)
    {
        Filter filter;filter.type=type;filter.ignore=ignore;Q::Ray copy=ray;N::Guarded result;result.Reset();
        const bool before=shadow;shadow=true;
        const bool ok=NativeCall(engines[d],copy,mask,&filter,&result.trace)&&result.Good()&&!std::memcmp(&copy,&ray,80);
        shadow=before;if(visits)*visits=filter.visits;out=result.trace;return ok;
    }
    template<typename Bound>
    bool ClearOfEntities(unsigned d,int cmd,Passage& run,Bound bound)
    {
        for(const auto* region:{&run.lane.clearance,&run.lane.exitCheck})
        {
            Q::Trace hit;unsigned visits=0;
            if(!Oracle(d,*region,T::kMask,hit,S::TraceType::EntitiesOnly,&visits,players[d])||!bound())
            {Fault("entry-entity-query");return false;}
            if(hit.fraction!=1||hit.startsolid||hit.allsolid||hit.entity||visits>=1024)
            {
                if(!run.blocked++)fprintf(log,"{\"type\":\"entry-veto\",\"domain\":%u,\"cmd\":%d,\"epoch\":%u,\"exit\":%u,\"self\":%u,\"visits\":%u,\"fraction\":%.9g}\n",
                    d,cmd,trialEpoch,unsigned(region==&run.lane.exitCheck),unsigned(hit.entity==players[d]),visits,hit.fraction);
                return false;
            }
        }
        return true;
    }
    bool ResolveWorld(unsigned d)
    {
        V::Sweep sweep;const auto a=frame.Point({8,0,0}),b=frame.Point({-32,0,0});
        sweep.start={float(a.x),float(a.y),float(a.z)};sweep.end={float(b.x),float(b.y),float(b.z)};
        Q::Ray ray;Q::Trace trace;if(!V::MakeRay(sweep,ray)||!Oracle(d,ray,0x400b,trace,S::TraceType::WorldOnly))return false;
        const auto identity=PortalNativeEntityIdentity::Read(memory,trace.entity,bases[d],NativeDomain(d));
        fprintf(log,"{\"type\":\"world-binding\",\"domain\":%u,\"complete\":%s,\"handle\":%u,\"ray\":",d,identity.complete?"true":"false",identity.handle);
        C::Words(log,&ray,20);fputs(",\"trace\":",log);C::Words(log,&trace,21);fputs("}\n",log);
        if(!identity.complete||trace.fraction>=1||trace.startsolid||trace.allsolid||!trace.entity)return false;
        if(d==2&&trace.entity!=Address(I::ClientEntityList->GetClientEntity(0)))return false;
        worlds[d]=trace.entity;worldHandles[d]=identity.handle;return Flush();
    }
    struct ExitTest
    {
        EProbe::Control control;
        bool sampled=false;
        unsigned walks=0,approaches=0;
    } trials[3];
    bool RearmPassage()
    {
        const int server=crossing.command.server,client=crossing.command.client;
        if(trialEpoch==UINT32_MAX||!crossing.Rearm(passage[1].exitCmd,passage[2].exitCmd))return false;
        fprintf(log,"{\"type\":\"passage-complete\",\"number\":%u,\"epoch\":%u,\"serverCmd\":%d,\"clientCmd\":%d,"
            "\"serverExit\":%d,\"clientExit\":%d,\"replaysTotal\":%u}\n",
            crossing.completed,trialEpoch,server,client,passage[1].exitCmd,passage[2].exitCmd,crossing.replays);
        ++trialEpoch;frameTiming.tail=frameTiming.exitSteps=0;
        passage[1].Rearm();passage[2].Rearm();
        reason="repeat-ready";
        return WriteBuffer();
    }
    void Finish(const char* why)
    {
        active=false;if(gate)gate->Revoke();reason=why;
        if(current){Fault("stop-inside-command-deferred");return;}
        if(owner)
        {
            const auto status=owner->Retire();const auto& report=owner->LastReport();
            created=report.created;destroyed=report.destroyed;
            if(log)
            {
                const auto& failure=report.firstFailure;
                fprintf(log,"{\"type\":\"owner-cleanup\",\"status\":%u,\"failedModel\":%u,\"stage\":\"%s\",\"reason\":\"%s\",\"piece\":%u,\"exception\":%u,\"ownershipKnown\":%s,\"nativeResult\":%u,\"soup\":%u,\"trianglesAccepted\":%u,\"created\":%u,\"destroyed\":%u}\n",unsigned(status),report.failedGroup,N::Name(failure.stage),N::Name(failure.reason),failure.piece,failure.exceptionCode,failure.ownershipKnown?"true":"false",unsigned(failure.result),unsigned(failure.soup),failure.trianglesAccepted,created,destroyed);
            }
            if(status!=E::Status::Ok){poisoned=true;PortalProductionSource::ReportNativeFailure();}
            else owner.reset();
        }
        if(log)
        {
            if(exitMode)
                fprintf(log,"{\"type\":\"exit-counts\",\"walks\":[%u,%u],\"approaches\":[%u,%u],\"sampled\":[%u,%u]}\n",
                    trials[1].walks,trials[2].walks,trials[1].approaches,trials[2].approaches,
                    unsigned(trials[1].sampled),unsigned(trials[2].sampled));
            fprintf(log,"{\"type\":\"pacing-summary\",\"sampleGapMs\":%u,\"perFrameLimit\":1,\"completed\":%u,\"maxSampleMicros\":%llu,\"totalSampleMicros\":%llu,\"slowSample\":%s,\"stopThresholdMicros\":%llu}\n",B::kGapMs,budget.completed,budget.maxSampleMicros,budget.totalSampleMicros,budget.slowSample?"true":"false",B::kSlowSampleMicros);
            if(entryMode)for(unsigned d=1;d<=2;++d)
            {
                const auto& p=passage[d];
                fprintf(log,"{\"type\":\"entry-summary\",\"domain\":%u,\"staticClear\":%u,\"changed\":%u,\"moves\":%u,\"dynamicVetoes\":%u,\"unresolved\":%u,\"inside\":%u,\"laterTickInside\":%u,\"returned\":%u,\"minDepth\":%.9g}\n",
                    d,unsigned(p.ready),p.changed,p.moves,p.blocked,p.unresolved,unsigned(p.entered),unsigned(p.held),unsigned(p.returned),p.minimum);
                fprintf(log,"{\"type\":\"entry-sites\",\"domain\":%u,\"visits\":%u,\"changedBySite\":{",d,p.visits);
                bool comma=false;
                for(unsigned i=0;i<Q::kSites;++i)if(p.sites[i])
                {
                    fprintf(log,"%s\"%s\":%u",comma?",":"",Q::SiteName(Q::Site(i)),p.sites[i]);comma=true;
                }
                fputs("}}\n",log);
            }
            if(repeatMode)fprintf(log,"{\"type\":\"repeat-summary\",\"completed\":%u,\"commits\":%u,\"eyes\":%u,\"replays\":%u,"
                "\"declined\":%u,\"lastFinishedCmd\":%d,\"pendingServerCmd\":%d,\"pendingClientCmd\":%d}\n",
                crossing.completed,crossing.completed+unsigned(crossing.committed),crossing.completed+unsigned(crossing.eye),
                crossing.replays,unsigned(crossing.declined),crossing.command.finishedThrough,crossing.command.server,crossing.command.client);
            else if(crossMode)fprintf(log,"{\"type\":\"cross-summary\",\"commits\":%u,\"eyePublished\":%u,\"declined\":%u,\"serverCmd\":%d,\"clientCmd\":%d,\"replays\":%u,\"exitSeen\":[%u,%u],\"clear\":[%u,%u]}\n",
                unsigned(crossing.committed),unsigned(crossing.eye),unsigned(crossing.declined),crossing.command.server,crossing.command.client,crossing.replays,
                unsigned(passage[1].exitSeen),unsigned(passage[2].exitSeen),unsigned(passage[1].departed),unsigned(passage[2].departed));
            const bool through=crossing.committed&&crossing.eye&&!crossing.declined&&passage[1].departed&&passage[2].departed;
            const bool repeatsDone=crossing.completed&&!crossing.declined&&!crossing.command.server&&!crossing.command.client
                &&!passage[1].checked&&!passage[2].checked;
            const bool savedRun=began&&!fault&&!poisoned&&(!exitMode||(records==2&&unchanged==2))
                &&(!entryMode||(repeatMode?repeatsDone:crossMode?through:(passage[1].returned&&passage[2].returned)));
            fprintf(log,"{\"type\":\"summary\",\"complete\":%s,\"reason\":",savedRun?"true":"false");C::String(log,why);
            fprintf(log,",\"records\":%u,\"completeStaticOrValue\":%u,\"unavailable\":%u,\"originalUnchanged\":%u,\"commandsServer\":%u,\"commandsClient\":%u,\"rejected\":%u,\"created\":%u,\"destroyed\":%u,\"restartRequired\":%s,\"movementReplacement\":%s,\"filterPolicy\":\"%s\"}\n",records,complete,unavailable,unchanged,commands[1],commands[2],rejected,created,destroyed,poisoned?"true":"false",entryMode?"true":"false",FilterPolicy());
            const bool saved=Flush();const bool closed=fclose(log)==0;log=nullptr;
            if(!saved||!closed){poisoned=true;reason="save-failed-restart-required";}
        }
        exitItems.clear();gate.reset();queryBinding={};input={};busy=poisoned;
        U::LogInfo("[PortalParticipant] stopped reason=%s records=%u complete=%u unavailable=%u unchanged=%u models=%u/%u restartRequired=%u path=%s movementReplacement=%u.\n",reason,records,complete,unavailable,unchanged,created,destroyed,poisoned,path,unsigned(entryMode));
        U::PortalFileLog::Flush();
    }
    bool Sample(unsigned d,unsigned kind,const Q::Ray& ray)
    {
        if(!budget.Ready(GetTickCount()-started)||!Current()||Q::InspectRegion(ray,region).eligibility!=Q::Eligibility::Inside)return false;
        const H::V center{ray.start[0],ray.start[1],ray.start[2]};
        const auto forward=H::Apply(H::Rotation(frame.angles),{1,0,0});
        const double depth=std::abs(H::Dot(H::Add(center,H::Scale(frame.center,-1)),forward));
        if(depth>128)return false;
        return budget.Take(d,kind,B::Bucket(depth,ray.extents[2]),GetTickCount()-started);
    }
    R::Call Call(const P::Key& key,const P::Execution& execution,R::Kind kind,const Q::Ray& ray,Word mask)
    {
        R::Call call;call.player=key;call.execution=execution;call.kind=kind;call.entrySide=entry;
        call.request.version={queryBinding.version.map,queryBinding.version.pair};call.request.domain=key.domain;
        const unsigned d=key.domain==P::Domain::Server?1:2;
        call.request.world={key.domain,key.map,worlds[d]};call.request.type=S::TraceType::Everything;
        call.request.ray=ray;call.request.mask=mask;return call;
    }
    O::Callbacks Callbacks(){O::Callbacks cb;cb.current=[]{return Current();};return cb;}
    void ValueEvidence(const S::ValueEvidence& value)
    {
        fprintf(log,",\"physicalValue\":%s,\"physicalGeneratedSurface\":%s,\"physicalModel\":%u,\"physicalPiece\":%u,\"physicalFeature\":%u,\"physicalTriangles\":%s",
            value.adapted?"true":"false",value.generatedSurface?"true":"false",value.model,value.piece,value.featureKind,value.triangles?"true":"false");
    }
    void Output(const S::Result& result,const char* consumer,unsigned calls=0,Word handle=UINT32_MAX)
    {
        fprintf(log,"{\"type\":\"result\",\"sequence\":%u,\"consumer\":",records);C::String(log,consumer);
        fprintf(log,",\"status\":%u,\"reason\":",unsigned(result.status));C::String(log,result.reason);
        fprintf(log,",\"queries\":%u,\"consumerCalls\":%u,\"handle\":%u,\"remoteRelevant\":%s,\"selected\":%u,\"candidate\":",result.queries,calls,handle,result.remoteRelevant?"true":"false",result.selected);
        C::Words(log,&result.trace,21);fputs(",\"surface\":",log);C::String(log,result.surfaceName.c_str());
        ValueEvidence(result.value);fprintf(log,",\"physicalValueQueries\":%u}\n",result.valueQueries);
    }
    // The subject belongs to this particular trace. Keep only a copied full
    // handle in the comparison, never the native entity or a borrowed filter.
    Word Subject(unsigned d,const Q::Trace& hit)
    {
        if(!hit.entity||hit.entity==worlds[d]||hit.entity==players[d])return UINT32_MAX;
        auto id=PortalNativeEntityIdentity::Read(memory,hit.entity,bases[d],NativeDomain(d));
        return id.complete?id.handle:UINT32_MAX;
    }
    void ExitControl(unsigned d,const Q::Trace& originalHit,const Q::Ray& ray,Word mask,
                     const P::Execution& execution)
    {
        auto& control=trials[d].control;
        if(control.handle!=UINT32_MAX||originalHit.startsolid||originalHit.allsolid
            ||!(originalHit.fraction>=0&&originalHit.fraction<1))return;
        const Word id=Subject(d,originalHit);
        if(id==UINT32_MAX)return;
        control={id,mask,ray.extents[2]};
        fprintf(log,"{\"type\":\"ordinary-contact\",\"domain\":%u,\"invocation\":%llu,\"cmd\":%d,\"handle\":%u,\"mask\":%u,\"fraction\":%.9g,\"ray\":",
            d,execution.invocation,execution.commandNumber,id,mask,originalHit.fraction);
        C::Words(log,&ray,20);fputs("}\n",log);
        U::LogInfo("[PortalExit] ordinary contact domain=%u handle=%u.\n",d,id);
    }
    EProbe::Observation ExitSample(const char* label,const R::Call& call,const P::Ticket& ticket,
                                  const Q::Ray& linked,unsigned d)
    {
        using O=EProbe::Observation;
        auto bound=[&]{return Current()&&gate&&gate->Current(ticket,call.player,call.execution,queryBinding);};
        if(!bound()){Fault("exit-input-invalidated");return O::Unavailable;}
        // Independent entities-only geometry scan. Its filter accepts every
        // dynamic candidate. No original callback or decision is reused.
        Q::Trace contact;unsigned visits=0;
        if(!Oracle(d,linked,call.request.mask,contact,S::TraceType::EntitiesOnly,&visits))
        {
            poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("exit-scan-fault");
            return O::Unavailable;
        }
        if(!bound()){Fault("exit-binding-changed");return O::Unavailable;}
        const Word id=Subject(d,contact);
        const bool hasContact=contact.fraction<1||contact.startsolid||contact.allsolid;
        const bool valid=hasContact?(visits!=0&&id!=UINT32_MAX):!contact.entity;
        const bool match=hasContact&&trials[d].control.Matches(id,call.request.mask,linked);
        contact.entity=contact.entity?1:0;contact.surface=0;
        const auto beforeStatic=Clock::now();
        auto geometry=owner->Static(*gate,ticket,call,Callbacks(),PortalProductionSource::InputCurrent);
        const auto staticMicros=Micros(beforeStatic,Clock::now());
        if(owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");}
        if(!fault&&!bound())Fault("exit-binding-changed");
        const bool ready=!fault&&valid&&visits<1024&&geometry.status==S::Status::CompleteStatic&&geometry.remoteRelevant;
        const auto result=EProbe::Compare(ready,geometry.trace,contact,match);
        fprintf(log,"{\"type\":\"exit-comparison\",\"domain\":%u,\"invocation\":%llu,\"scope\":\"%s\",\"observed\":\"%s\",\"visits\":%u,\"handle\":%u,\"sameControl\":%s,\"originalExitDecision\":null,\"staticReason\":",
            d,call.execution.invocation,label,EProbe::Name(result),visits,id,match?"true":"false");
        C::String(log,geometry.reason);
        fprintf(log,",\"staticQueries\":%u,\"staticMicros\":%llu,\"staticSelected\":%u,\"staticStartSolid\":%u,\"staticAllSolid\":%u",
            geometry.queries,staticMicros,geometry.selected,unsigned(geometry.trace.startsolid),unsigned(geometry.trace.allsolid));
        if(geometry.selected<exitItems.size())
        {
            const auto& hit=exitItems[geometry.selected];
            fprintf(log,",\"staticGroup\":\"%s\",\"staticKind\":%u,\"staticSource\":%u",H::GroupName(hit.group),unsigned(hit.kind),hit.source);
        }
        fprintf(log,",\"staticComplete\":%s,\"remoteRelevant\":%s,\"identityOK\":%s,\"staticFraction\":%.9g,\"entitiesFraction\":%.9g,\"startsolid\":%u,\"allsolid\":%u,\"entryRay\":",
            geometry.status==S::Status::CompleteStatic?"true":"false",geometry.remoteRelevant?"true":"false",valid?"true":"false",
            geometry.trace.fraction,contact.fraction,unsigned(contact.startsolid),unsigned(contact.allsolid));
        C::Words(log,&call.request.ray,20);fputs(",\"exitRay\":",log);C::Words(log,&linked,20);fputs("}\n",log);
        return result;
    }
    void ObserveExit(unsigned d,const P::Key& key,const P::Execution& execution,const P::Ticket& ticket,
                     const Q::Ray& ray,Word mask,const Q::Trace& hit,const void* rawRay,const void* rawTrace)
    {
        auto& trial=trials[d];
        if(trial.sampled||!Current()||!gate||!gate->Current(ticket,key,execution,queryBinding))return;
        ++trial.walks;
        EProbe::Sample sample;
        const auto site=EProbe::Select(frame,input->sides[1-entry].calibration.collision,ray,sample);
        if(site==EProbe::Site::Control){ExitControl(d,hit,ray,mask,execution);return;}
        if(site!=EProbe::Site::Entrance)return;
        ++trial.approaches;
        if(!budget.Take(d,unsigned(Q::Site::HullList),0,GetTickCount()-started))return;
        trial.sampled=true;
        const auto begin=Clock::now();
        fprintf(log,"{\"type\":\"walk\",\"domain\":%u,\"invocation\":%llu,\"cmd\":%d,\"playerHandle\":%u,\"mask\":%u,\"originalFraction\":%.9g,\"originalWorld\":%s,\"originalStartSolid\":%u,\"originalRay\":",
            d,execution.invocation,execution.commandNumber,key.entityHandle,mask,hit.fraction,
            hit.entity==worlds[d]?"true":"false",unsigned(hit.startsolid));
        C::Words(log,&ray,20);fputs("}\n",log);
        // Prioritize the reproducible A/B measurement if this frame is slow.
        const auto lane=ExitSample("lane",Call(key,execution,R::Kind::AuxiliaryHull,sample.localLane,mask),ticket,sample.exitLane,d);
        auto step=EProbe::Observation::Unavailable;
        // A second full scene query costs about as much as the first. Preserve
        // the other domain's opportunity when the first used half the budget.
        if(!fault&&Micros(begin,Clock::now())<B::kSlowSampleMicros/2)
            step=ExitSample("step",Call(key,execution,R::Kind::AuxiliaryHull,ray,mask),ticket,sample.exitStep,d);
        Q::Trace after;Q::Ray afterRay;
        const bool same=rawTrace&&rawRay&&N::Copy(rawTrace,&after,84)&&!std::memcmp(&after,&hit,84)
            &&N::Copy(rawRay,&afterRay,80)&&!std::memcmp(&afterRay,&ray,80);
        if(!same)Fault("native-output-changed");
        else ++unchanged;
        ++records;
        if(same&&!fault&&lane!=EProbe::Observation::Unavailable)++complete;else ++unavailable;
        const auto elapsed=Micros(begin,Clock::now());
        fprintf(log,"{\"type\":\"walk-end\",\"domain\":%u,\"invocation\":%llu,\"preserved\":%s,\"micros\":%llu}\n",
            d,execution.invocation,same?"true":"false",elapsed);
        // Make this row visible now. Finish commits the file after movement.
        if(!WriteBuffer())Fault("exit-log-failed");
        budget.CompleteSample(GetTickCount()-started,Micros(begin,Clock::now()));
        U::LogInfo("[PortalExit] domain=%u step=%s lane=%s preserved=%u.\n",d,EProbe::Name(step),EProbe::Name(lane),same?1u:0u);
    }
    void Start(unsigned side,bool observeExit,Trial trial)
    {
        if(busy||side>1||PortalMovementProbe::Busy()||PortalPhysicsProbe::Busy()||PortalStaticGeometryProbe::Busy())
        {U::LogWarning("[PortalParticipant] refused: another probe or restartRequired.\n");return;}
        ownerThread=GetCurrentThreadId();input=PortalProductionSource::AcquireInput(native);
        if(!input){U::LogWarning("[PortalParticipant] refused: no current production input; source start/watch must complete first.\n");return;}
        exitMode=observeExit;entryMode=trial!=Trial::None;repeatMode=trial==Trial::Repeat;
        crossMode=repeatMode||trial==Trial::Once;crossing={};trials[1]={};trials[2]={};
        passage[1]={};passage[2]={};trialWidth=trialHeight=0;
        fault=false;began=false;reason="preparing";entry=side;records=complete=unavailable=unchanged=created=destroyed=rejected=0;
        commands[1]=commands[2]=0;budget={};busy=true;
        if(entryMode&&(side||input->mapName!="maps/ssv1.bsp")){Finish("local-ssv1-blue-only");return;}
        if(crossMode&&!PortalTrialCrossing::Ready()){Finish("cross-eye-or-mode-unavailable");return;}
        if(crossMode&&trialEpoch==UINT32_MAX){Finish("cross-epoch-limit");return;}
        if(crossMode)++trialEpoch;
        if((exitMode||entryMode)&&!EProbe::Supported(input->sides[side].calibration.collision,input->sides[1-side].calibration.collision))
        {Finish("need-upright-axis-walls-128-apart");return;}
        if(!PortalMovementProbe::PrepareParticipant(original,engines[1],engines[2])){Finish("observation-hooks-unavailable");return;}
        players[2]=I::ClientEntityList&&I::EngineClient?Address(I::ClientEntityList->GetClientEntity(I::EngineClient->GetLocalPlayer())):0;
        players[1]=Address(PortalPlayerTeleport::ResolveServerLocalPlayer(reinterpret_cast<C_TerrorPlayer*>(players[2])));
        if(!players[1]||!players[2]){Finish("local-players-unavailable");return;}
        // Module identities were verified by the shared hook preparation; keep the
        // accessor slot check as a separate per-entity contract on every command.
        for(unsigned d=1;d<3;++d)
        {
            bases[d]=Address(GetModuleHandleA(d==1?"server.dll":"client.dll"));
            const auto id=PortalNativeEntityIdentity::Read(memory,players[d],bases[d],NativeDomain(d));
            if(!id.complete){Finish(id.reason);return;}handles[d]=id.handle;
        }
        if(reinterpret_cast<C_TerrorPlayer*>(players[2])->m_iTeamNum()!=2){Finish("local-survivor-required");return;}
        if(entryMode&&!LocalStandingHost()){Finish("local-host-or-no-proxy-check-failed");return;}
        const char* module=U::PortalFileLog::GetLoadedModulePath();const char* slash=std::strrchr(module,'\\');
        if(!slash||slash-module>MAX_PATH-100||attempt==UINT32_MAX){Finish("output-path-unavailable");return;}
        SYSTEMTIME time{};GetSystemTime(&time);++attempt;
        sprintf_s(path,"%.*s\\portal_%s_probe_%04u%02u%02u_%02u%02u%02u_%u_%u.jsonl",int(slash-module),module,entryMode?"entry":exitMode?"exit":"participant",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId(),attempt);
        if(fopen_s(&log,path,"wb")||!log){Finish("open-output-failed");return;}
        fprintf(log,"{\"type\":\"header\",\"schema\":\"%s\",\"build\":\"%s\",\"entry\":%u,\"thread\":%u,\"map\":%llu,\"pair\":%llu,\"server\":%u,\"client\":%u,\"serverHandle\":%u,\"clientHandle\":%u,\"movementReplacement\":%s,\"filterPolicy\":\"%s\",\"nativeDynamicComparison\":false}\n",repeatMode?"portal-repeat-1":crossMode?"portal-cross-2":entryMode?"portal-entry-2":exitMode?"portal-exit-1":"portal-participant-2",U::PortalFileLog::GetBuildId(),side,GetCurrentThreadId(),input->version.map,input->version.pair,players[1],players[2],handles[1],handles[2],entryMode?"true":"false",FilterPolicy());
        for(const auto& module:PortalMovementProbeFingerprint::modules)
            fprintf(log,"{\"type\":\"module\",\"name\":\"%s\",\"base\":%u,\"sha256\":\"%s\"}\n",module.name,Address(GetModuleHandleA(module.name)),module.sha);
        frame=input->sides[side].calibration.collision;
        const auto& box=input->sides[side].coverage.bounds;
        region={{float((box.mins.x+box.maxs.x)*.5),float((box.mins.y+box.maxs.y)*.5),float((box.mins.z+box.maxs.z)*.5)},
            {float((box.maxs.x-box.mins.x)*.5),float((box.maxs.y-box.mins.y)*.5),float((box.maxs.z-box.mins.z)*.5)}};
        if(!Current()||!ResolveWorld(1)||!ResolveWorld(2)){Finish("world-or-context-unavailable");return;}
        using Opening=PE::Environment::Opening;
        owner=std::make_unique<PE::Environment>(native,(exitMode||entryMode)?Opening::StandingProbe:Opening::Measured);
        const auto prepared=owner->Select(input,side,PortalProductionSource::InputCurrent,
            [&](const PE::Binding& binding,const E::Snapshot& m,const S::Scene& s){
                fprintf(log,"{\"type\":\"entry-binding\",\"entry\":%u,\"sourceMap\":%llu,\"sourcePair\":%llu,\"queryMap\":%llu,\"queryPair\":%llu}\n",
                    binding.query.entrySide,binding.source.map,binding.source.pair,binding.query.version.map,binding.query.version.pair);
                if(exitMode||entryMode)
                {
                    exitItems.clear();
                    if(exitMode)for(const auto& item:s.items)exitItems.push_back({item.group,item.kind,item.sourceIndex});
                    for(unsigned i=0;i<2;++i)
                    {
                        const auto& a=input->sides[i].calibration.collision;
                        const auto& opening=s.aperture[i^side];
                        if(opening.count!=4)return false;
                        const auto extent=opening.vertices[2];
                        if(entryMode&&!i){trialWidth=extent.left;trialHeight=extent.up;}
                        fprintf(log,"{\"type\":\"wall\",\"side\":%u,\"center\":[%.9g,%.9g,%.9g],\"angles\":[%.9g,%.9g,%.9g],\"opening\":\"standing-probe\",\"halfWidth\":%.9g,\"halfHeight\":%.9g}\n",
                            i,a.center.x,a.center.y,a.center.z,a.angles.x,a.angles.y,a.angles.z,extent.left,extent.up);
                    }
                    return Current()&&Flush();
                }
                return PortalProductionSnapshotLog::Write(log,m,s,side)&&Current()&&Flush();});
        if(prepared!=E::Status::Ok){Fault("owner-prepare-failed");Finish(reason);return;}
        queryBinding=owner->Bound().query;
        gate=std::make_unique<P::Gate>();if(!gate->Bind(queryBinding)){Finish("gate-bind-failed");return;}
        started=GetTickCount();began=true;active=true;
        if(entryMode)
        {
            reason="ready";
            frameTiming={};frameTiming.start=Clock::now();
            U::LogInfo("[PortalEntry] ready build=%s map=ssv1 blue cross=%u repeat=%u proxy=absent. %s\n",
                U::PortalFileLog::GetBuildId(),unsigned(crossMode),unsigned(repeatMode),repeatMode?
                "Walk through blue, clear orange, walk back around to blue. Stop manually.":crossMode?
                "Walk straight through until clear of orange. One crossing.":"Stop depth 4. Re-entry enabled until stop.");
            return;
        }
        if(exitMode)U::LogInfo("[PortalExit] ready build=%s. Walk into exit obstacle first if present, then approach entry. 30s, one sample per domain, read-only.\n",U::PortalFileLog::GetBuildId());
        else U::LogInfo("[PortalParticipant] started entry=%s duration=30s capacity=%u bothDomains=true readonly=true path=%s.\n",side?"orange":"blue",B::kCapacity,path);
    }
}

Scope::Scope(Domain domain,Kind kind,void* actor,void* caller,const CUserCmd* cmd,void* participant,CMoveData* move) noexcept
{
    if(!Active()||shadow)return;
    previous_=current;current=this;entered_=true;domain_=domain;kind_=kind;actor_=Address(actor);caller_=Address(caller);
    // Preserve the invalid nested scope while cooling down; it must not borrow
    // the root identity if the interval expires during its original call.
    if(kind!=Kind::Command&&!budget.Ready(GetTickCount()-started))return;
    if(exitMode&&kind!=Kind::Command&&kind!=Kind::ProcessMovement&&kind!=Kind::PlayerMove
        &&kind!=Kind::FullWalkMove&&kind!=Kind::WalkMove&&kind!=Kind::ListRay)return;
    try
    {
        // Nested trial scopes only carry the call path and copied values.
        // Recheck both identities at the command and movement boundaries,
        // before consuming a result and after each independent native query.
        const bool checkContext=!entryMode||kind==Kind::Command||kind==Kind::ProcessMovement;
        if(!gate||(checkContext&&!Current())){Fault("command-context-changed");return;}
        if(kind==Kind::Command)
        {
            const unsigned d=unsigned(domain);Word number=0;unsigned char predicted=0;
            if(d>=1&&d<=2&&actor_==players[d]&&Address(participant)==players[d]&&cmd
                &&N::Copy(&cmd->command_number,&number,4)&&N::Copy(&cmd->hasbeenpredicted,&predicted,1)&&invocation<UINT64_MAX)
            {
                key_={input->version.map,handles[d],NativeDomain(d)};
                execution_={++invocation,static_cast<std::int32_t>(number),predicted};++commands[d];
            }
            command_.emplace(*gate,key_,execution_);ticket_=command_->Get();
            valid_=gate->Current(ticket_,key_,execution_,queryBinding);if(!valid_)++rejected;return;
        }
        if(!previous_||!previous_->valid_)return;
        if(domain==Domain::None)domain_=previous_->domain_;
        if(domain_!=previous_->domain_)return;
        const auto d=unsigned(domain_);if(d<1||d>2)return;
        if(participant&&Address(participant)!=players[d])return;
        const Word movement=Address(d==1?I::ServerGameMovement:I::GameMovement);
        const bool moving=(kind>=Kind::ProcessMovement&&kind<=Kind::PlayerBBox)||kind>=Kind::Position;
        if(moving&&actor_!=movement)return;
        if((kind==Kind::SetupMove||kind==Kind::FinishMove)&&actor_!=players[d])return;
        if((kind==Kind::EngineRay||kind==Kind::ListRay)&&actor_!=Address(engines[d]))return;
        if(kind==Kind::NativeRay||kind>=Kind::Count)return;
        key_=previous_->key_;execution_=previous_->execution_;ticket_=previous_->ticket_;valid_=true;
        if(entryMode&&kind==Kind::ProcessMovement&&move&&N::Copy(&move->m_vecAbsOrigin,before_,12))
        {
            move_=move;
            if(crossMode)moveStart_=Clock::now();
        }
    }
    catch(...){Fault("scope-setup-exception");}
}
Scope::~Scope()
{
    if(!entered_)return;
    try{if(valid_&&Active()&&!shadow)Complete();}catch(...){Fault("scope-observation-exception");}
    if(move_&&crossMode)frameTiming.moveUs[unsigned(domain_)]+=Micros(moveStart_,Clock::now());
    command_.reset();current=previous_;
}
void Scope::Read(unsigned index,const void* source,unsigned bytes,unsigned bit) noexcept
{
    if(entryMode)return; // Detailed capture fields are unused by the movement trial.
    if(valid_&&bit<32&&index<80&&bytes<=sizeof(data_)-index*4&&N::Copy(source,data_+index,bytes))
    {read_|=1u<<bit;if(kind_==Kind::Ground&&index==41&&bytes==84){std::memcpy(&trace_,data_+41,84);traceValid_=true;traceSource_=source;}}
}
void Scope::Value(unsigned index,Word value) noexcept{if(valid_&&index<80)data_[index]=value;}
void Scope::Result(Word value) noexcept{if(valid_)result_=value;}
void Scope::Ray(const void* ray,Word mask,const void* filter) noexcept
{if(valid_){rayValid_=N::Copy(ray,&ray_,80);raySource_=ray;data_[20]=mask;data_[21]=Address(filter);}}
void Scope::Trace(const void* trace,const void* originalRay) noexcept
{
    if(!valid_)return;traceValid_=N::Copy(trace,&trace_,84);traceSource_=trace;
    if(originalRay&&rayValid_){Q::Ray after;if(!N::Copy(originalRay,&after,80)||std::memcmp(&after,&ray_,80))Fault("original-ray-mutated");}
}
void Scope::EntryResult(void* result) noexcept
{
    if(!valid_||!Active()||!entryMode||shadow||!rayValid_||!traceValid_||!result||result!=traceSource_
        ||(kind_!=Kind::ListRay&&kind_!=Kind::EngineRay)||fault)return;
    // Only the participant's movement subtree can consume a result. Nested
    // casts and other actors always retain the original host result.
    auto* movement=previous_;
    while(movement&&movement->kind_!=Kind::ProcessMovement)
    {
        if(movement->kind_==Kind::Command||movement->kind_==Kind::ListRay||movement->kind_==Kind::EngineRay)return;
        movement=movement->previous_;
    }
    if(!movement||!movement->move_||movement->execution_.invocation!=execution_.invocation)return;
    const unsigned d=unsigned(domain_);
    if(d<1||d>2||trace_.entity!=worlds[d]||(!trace_.startsolid&&!trace_.allsolid&&trace_.fraction>=1))return;
    const auto site=Q::ClassifySite(d,caller_-bases[d]);
    if(site==Q::Site::Other)return;
    auto& run=passage[d];
    if(run.departed||(repeatMode&&execution_.commandNumber<=crossing.command.finishedThrough))return;
    ShadowGuard guard;
    try
    {
        auto bound=[&]{return Current()&&gate&&owner&&gate->Current(ticket_,key_,execution_,queryBinding);};
        if(!bound())return;
        if(!run.checked)
        {
            if(crossMode&&crossing.declined)return;
            if(!previous_||previous_->kind_!=Kind::WalkMove||!data_[22]
                ||!T::Open(frame,input->sides[1].calibration.collision,trialWidth,trialHeight,
                    site,ray_,trace_,data_[20],run.lane))return;
            // Reuse only static clearance in this immutable owner generation.
            // All dynamic contacts and reference traces below are fresh.
            if(crossMode)T::Through(run.lane,input->sides[1].calibration.collision,run.exit);
            run.checked=true;run.entered=run.held=run.returned=false;
            const auto queryBegin=Clock::now();
            if(crossMode)frameTiming.opened=execution_.commandNumber;
            const auto call=Call(key_,execution_,R::Kind::AuxiliaryHull,run.lane.clearance,T::kMask);
            const auto g=owner->Static(*gate,ticket_,call,Callbacks(),PortalProductionSource::InputCurrent);
            const auto queryUs=Micros(queryBegin,Clock::now());
            if(owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");return;}
            run.ready=bound()&&g.status==S::Status::CompleteStatic&&g.remoteRelevant
                &&g.trace.fraction==1&&!g.trace.startsolid&&!g.trace.allsolid&&!g.trace.entity;
            fprintf(log,"{\"type\":\"entry-open\",\"domain\":%u,\"cmd\":%d,\"epoch\":%u,\"queryUs\":%llu,\"clear\":%u,\"queries\":%u,\"fraction\":%.9g,\"selected\":%u,\"reason\":",
                d,execution_.commandNumber,trialEpoch,queryUs,unsigned(run.ready),g.queries,g.trace.fraction,g.selected);
            C::String(log,g.reason);fputs("}\n",log);
            if(!run.ready){Fault("standing-corridor-not-clear");return;}
            ++complete;
        }
        const bool leaving=run.AtExit(movement->before_);
        if(crossMode&&crossing.declined&&!leaving)run.lane.stop=0;
        const auto& lane=leaving?run.exit:run.lane;
        Q::Ray support;
        if(!run.ready||!T::Reference(lane,site,ray_,data_[20],support))return;
        ClientTimer queryTimer(crossMode&&d==2,frameTiming.clientQueryUs);
        if(!LocalStandingHost()){Fault("local-host-or-proxy-changed");return;}
        if(!ClearOfEntities(d,execution_.commandNumber,run,bound))return;
        Q::Trace contact,answer;
        if(!Oracle(d,support,data_[20],contact,S::TraceType::WorldOnly)||!bound())
        {Fault("entry-reference-query");return;}
        if(!T::Resolve(lane,ray_,contact,worlds[d],answer))
        {
            if(!run.unresolved++)fprintf(log,"{\"type\":\"entry-declined\",\"domain\":%u,\"site\":\"%s\",\"fraction\":%.9g,\"solid\":%u,\"depth\":%.9g}\n",
                d,Q::SiteName(site),contact.fraction,unsigned(contact.startsolid),lane.Depth(ray_.start));
            return;
        }
        // This callback only supplies the current result. The movement owner
        // decides whether the final origin actually crossed the plane.
        if(std::memcmp(result,&trace_,sizeof(trace_))||std::memcmp(raySource_,&ray_,sizeof(ray_)))
        {Fault("entry-original-changed");return;}
        std::memcpy(result,&answer,sizeof(answer));++records;++run.sites[unsigned(site)];
        if(crossMode&&!leaving&&site==Q::Site::HullList&&previous_->kind_==Kind::WalkMove
            &&data_[22]&&data_[20]==T::kMask&&ray_.extents[2]==35.5f&&ray_.delta[2]==0
            &&lane.Depth(answer.end)<0&&lane.Depth(answer.start)>=0)
            run.advance=execution_.invocation;
        if(!run.changed++)fprintf(log,"{\"type\":\"entry-first\",\"domain\":%u,\"cmd\":%d,\"site\":\"%s\",\"was\":%.9g,\"now\":%.9g,\"depth\":%.9g}\n",
            d,execution_.commandNumber,Q::SiteName(site),trace_.fraction,answer.fraction,lane.Depth(answer.end));
    }
    catch(...){Fault("entry-consumer-exception");}
}
void Scope::Complete()
{
    if(entryMode)
    {
        if(kind_!=Kind::ProcessMovement||!move_||!Current())return;
        const unsigned d=unsigned(domain_);auto& run=passage[d];
        ClientTimer completeTimer(crossMode&&d==2,frameTiming.clientCompleteUs);
        if(!run.checked||!run.ready||run.departed||(repeatMode&&execution_.commandNumber<=crossing.command.finishedThrough))return;
        float after[3]{};
        const auto* globals=I::PlayerInfoManager?I::PlayerInfoManager->GetGlobalVars():nullptr;
        if(!globals||!N::Copy(&move_->m_vecAbsOrigin,after,12)){Fault("movement-read-failed");return;}
        const bool leaving=run.AtExit(before_);
        const auto& lane=leaving?run.exit:run.lane;
        const auto start=lane.Depth(before_),end=lane.Depth(after);
        const int tick=globals->tickcount;
        if(!std::isfinite(end)||end<lane.stop-.25){Fault("entry-depth-invalid");return;}
        ++run.moves;
        if(crossMode&&!leaving&&end<0)
        {
            ShadowGuard guard;
            auto bound=[&]{return Current()&&gate&&owner&&gate->Current(ticket_,key_,execution_,queryBinding);};
            const int cmd=execution_.commandNumber;
            frameTiming.crossed=cmd;
            const auto crossBegin=Clock::now();
            const auto initialVelocity=move_->m_vecVelocity;
            const float yaw=move_->m_vecViewAngles.y;
            const bool approved=run.advance==execution_.invocation&&T::Crosses(lane,before_,after)
                &&bound()&&LocalStandingHost()&&ClearOfEntities(d,cmd,run,bound);
            const auto action=approved?crossing.Apply(d==1,cmd,trialEpoch,
                reinterpret_cast<C_TerrorPlayer*>(players[2]),lane,run.exit,*move_,repeatMode):T::Action::Decline;
            const auto crossUs=Micros(crossBegin,Clock::now());
            if(action==T::Action::Decline&&bound()&&start>=0&&start<=12.001&&LocalStandingHost())
            {
                crossing.CancelStep(lane,before_,*move_);
                reason="cross-declined-back-out";
                U::LogWarning("[PortalEntry] Crossing declined. Back out of blue and stop the trial.\n");
            }
            const auto& mapped=move_->GetAbsOrigin();
            const auto& velocity=move_->m_vecVelocity;
            const float dest[]={mapped.x,mapped.y,mapped.z};
            ClientTimer logTimer(d==2,frameTiming.clientCrossLogUs);
            fprintf(log,"{\"type\":\"cross\",\"epoch\":%u,\"crossUs\":%llu,\"commitUs\":%llu,"
                "\"domain\":%u,\"cmd\":%d,\"tick\":%d,\"invocation\":%llu,\"pass\":%u,"
                "\"approvedSweep\":%u,\"action\":\"%s\",\"from\":%.9g,\"to\":%.9g,\"origin\":[%.9g,%.9g,%.9g],"
                "\"result\":[%.9g,%.9g,%.9g],\"velocityIn\":[%.9g,%.9g,%.9g],\"velocityOut\":[%.9g,%.9g,%.9g],"
                "\"yawIn\":%.9g,\"yawOut\":%.9g,\"eyePublished\":%u}\n",
                trialEpoch,crossUs,action==T::Action::Commit?crossing.commitMicros:0ull,
                d,cmd,tick,execution_.invocation,execution_.predictionPass,unsigned(run.advance==execution_.invocation),
                action==T::Action::Commit?"commit":action==T::Action::Predict?"predict":action==T::Action::Replay?"replay":"decline",
                start,end,after[0],after[1],after[2],dest[0],dest[1],dest[2],initialVelocity.x,initialVelocity.y,initialVelocity.z,
                velocity.x,velocity.y,velocity.z,yaw,move_->m_vecViewAngles.y,unsigned(crossing.eye));
            if(!WriteBuffer())Fault("entry-log-failed");
            if(action==T::Action::Decline&&!crossing.declined&&!fault)Fault("cross-declined");
            return;
        }
        if(leaving)
        {
            if(d==1&&frameTiming.exitSteps<4){frameTiming.egress=execution_.commandNumber;++frameTiming.exitSteps;}
            const bool first=!run.exitSeen;
            run.exitSeen=true;run.departed=end>24;
            if(run.departed)run.exitCmd=execution_.commandNumber;
            if(first||run.departed||run.moves<=20)
            {
                fprintf(log,"{\"type\":\"egress\",\"domain\":%u,\"cmd\":%d,\"tick\":%d,\"before\":%.9g,\"after\":%.9g,"
                    "\"side\":%.9g,\"feet\":%.9g,\"yaw\":%.9g,\"clear\":%u}\n",d,execution_.commandNumber,tick,
                    start,end,lane.Side(after),after[2],move_->m_vecViewAngles.y,unsigned(run.departed));
                if(!WriteBuffer())Fault("entry-log-failed");
            }
            return;
        }
        const bool inside=end<15.75;
        const bool first=inside&&!run.entered;
        if(first){run.entered=true;run.firstTick=tick;++run.visits;}
        const bool held=inside&&start<15.75&&tick>run.firstTick&&!run.held;
        if(held)run.held=true;
        if(end>24){run.returned=run.entered;run.checked=false;}
        if(end<run.minimum)run.minimum=end;
        if(first||held||run.returned||run.moves<=12||(run.moves%15==0&&run.moves<=450))
        {
            fprintf(log,"{\"type\":\"movement\",\"domain\":%u,\"cmd\":%d,\"tick\":%d,\"invocation\":%llu,\"before\":%.9g,\"after\":%.9g,\"side\":%.9g,\"feet\":%.9g,\"changed\":%u,\"event\":\"%s\"}\n",
                d,execution_.commandNumber,tick,execution_.invocation,start,end,run.lane.Side(after),after[2],run.changed,
                first?"inside":held?"later-tick-inside":run.returned?"outside":"sample");
            if(!WriteBuffer())Fault("entry-log-failed");
        }
        return;
    }
    if(exitMode)
    {
        if(kind_!=Kind::ListRay||!previous_||previous_->kind_!=Kind::WalkMove||!data_[22]
            ||!rayValid_||!traceValid_||!budget.Ready(GetTickCount()-started))return;
        const unsigned side=unsigned(domain_);
        if(Q::ClassifySite(side,caller_-bases[side])!=Q::Site::HullList)return;
        shadow=true;
        try{ObserveExit(side,key_,execution_,ticket_,ray_,data_[20],trace_,raySource_,traceSource_);}
        catch(...){shadow=false;throw;}
        shadow=false;return;
    }
    if(!budget.Ready(GetTickCount()-started)||!Current())return;const unsigned d=unsigned(domain_);
    if(kind_==Kind::SolidMask)
    {
        for(auto* p=previous_;p&&p->valid_&&p->execution_.invocation==execution_.invocation;p=p->previous_)
            if(p->kind_==Kind::Position){if(p->maskCount_<2)p->masks_[p->maskCount_]=result_;++p->maskCount_;break;}
        return;
    }
    const bool engineRay=kind_==Kind::EngineRay||kind_==Kind::ListRay;
    auto site=Q::Site::Other;unsigned sampleKind=0;Q::Ray queryRay=ray_;Word mask=data_[20];
    R::Kind routed=R::Kind::Unknown;V::GroundInput ground;V::Sweep position;
    if(engineRay)
    {
        site=Q::ClassifySite(d,caller_-bases[d]);if(site==Q::Site::Other||!rayValid_||!traceValid_)return;
        if(site==Q::Site::Position)
            for(auto* p=previous_;p&&p->valid_&&p->execution_.invocation==execution_.invocation;p=p->previous_)
                if(p->kind_==Kind::Position){p->ray_=ray_;p->rayValid_=true;break;}
        sampleKind=unsigned(site);
        const auto role=Q::RoleForSite(site);routed=role==Q::Role::BBox?R::Kind::PlayerBBox:role==Q::Role::Ground?R::Kind::Ground:role==Q::Role::Position?R::Kind::Position:R::Kind::AuxiliaryHull;
    }
    else if(kind_==Kind::Ground)
    {
        if((read_&207)!=207||!traceValid_)return;
        std::memcpy(&ground.sweep.start,data_,12);std::memcpy(&ground.sweep.end,data_+3,12);
        std::memcpy(&ground.sweep.mins,data_+6,12);std::memcpy(&ground.sweep.maxs,data_+9,12);
        ground.mask=data_[12];ground.restore=data_[64];std::memcpy(&ground.minNormalZ,data_+15,4);std::memcpy(&ground.initial,data_+20,84);
        if(!V::MakeRay(ground.sweep,queryRay))return;mask=ground.mask;sampleKind=12;routed=R::Kind::Ground;
    }
    else if(kind_==Kind::Position)
    {
        if(!rayValid_||!traceValid_||maskCount_!=2||(read_&3)!=3||queryRay.axis||queryRay.swept)return;
        std::memcpy(&position.start,data_,12);position.end=position.start;
        position.mins={-queryRay.offset[0]-queryRay.extents[0],-queryRay.offset[1]-queryRay.extents[1],-queryRay.offset[2]-queryRay.extents[2]};
        position.maxs={-queryRay.offset[0]+queryRay.extents[0],-queryRay.offset[1]+queryRay.extents[1],-queryRay.offset[2]+queryRay.extents[2]};
        Q::Ray reconstructed;if(!V::MakeRay(position,reconstructed))return;
        // Compare semantic ray fields, not unused padding from native stack storage.
        for(unsigned a=0;a<3;++a)
            if(reconstructed.start[a]!=queryRay.start[a]||reconstructed.delta[a]!=queryRay.delta[a]
                ||reconstructed.offset[a]!=queryRay.offset[a]||reconstructed.extents[a]!=queryRay.extents[a])return;
        if(reconstructed.isRay!=queryRay.isRay||reconstructed.swept!=queryRay.swept)return;
        mask=masks_[0];sampleKind=13;routed=R::Kind::Position;
    }
    else return;
    if(!Sample(d,sampleKind,queryRay))return;
    const auto sampleBegin=Clock::now();const auto sampleAtMs=GetTickCount()-started;
    const Word filter=engineRay?data_[21]:kind_==Kind::Ground?data_[13]:0;
    const Word list=kind_==Kind::ListRay?data_[22]:kind_==Kind::Ground?data_[14]:0;
    fprintf(log,"{\"type\":\"request\",\"sequence\":%u,\"domain\":%u,\"kind\":%u,\"site\":%u,\"callerRva\":%u,\"handle\":%u,\"invocation\":%llu,\"command\":%d,\"predictionFlag\":%u,\"mask\":%u,\"actualFilter\":%u,\"actualList\":%u,\"valid\":%u,\"maskObservations\":[%u,%u],\"ray\":",records,d,unsigned(kind_),unsigned(site),caller_-bases[d],key_.entityHandle,execution_.invocation,execution_.commandNumber,execution_.predictionPass,mask,filter,list,read_,masks_[0],masks_[1]);
    C::Words(log,&queryRay,20);fputs(",\"actual\":",log);C::Words(log,&trace_,21);fputs(",\"consumerData\":",log);C::Words(log,data_,80);fputs("}\n",log);
    if(!Flush()){Fault("request-save-failed");return;}
    const auto inputSaved=Clock::now();
    const auto call=Call(key_,execution_,routed,queryRay,mask);const auto callbacks=Callbacks();
    shadow=true;
    try
    {
        if(engineRay)
        {
            const auto result=owner->Static(*gate,ticket_,call,callbacks,PortalProductionSource::InputCurrent);Output(result,"static");
            if(result.status==S::Status::CompleteStatic)++complete;else ++unavailable;
            if(owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");}
            Q::Trace oracle;const bool ok=!poisoned&&Current()&&Oracle(d,queryRay,mask,oracle);
            fprintf(log,"{\"type\":\"canonical-original\",\"sequence\":%u,\"ok\":%s,\"trace\":",records,ok?"true":"false");C::Words(log,&oracle,21);fputs("}\n",log);
            if(!ok&&!fault){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("original-oracle-failed");}
        }
        else
        {
            V::Result result;
            if(kind_==Kind::Ground)result=owner->Ground(*gate,ticket_,call,callbacks,ground,PortalProductionSource::InputCurrent);
            else
            {
                unsigned seen=0;
                result=owner->Position(*gate,ticket_,call,callbacks,position,[&](Word& out){if(seen>=2)return false;out=masks_[seen++];return true;},
                    [&](Word entity,Word& handle){if(entity!=worlds[d]||!Identity(d,entity,worldHandles[d]))return false;handle=worldHandles[d];return true;},PortalProductionSource::InputCurrent);
            }
            Output(result.query,kind_==Kind::Ground?"ground-value":"position-value",result.calls,result.handle);
            fprintf(log,"{\"type\":\"consumer-result\",\"sequence\":%u,\"status\":%u,\"originalHandle\":%u,\"reason\":",records,unsigned(result.status),kind_==Kind::Position?data_[7]:UINT32_MAX);C::String(log,result.reason);fputs("}\n",log);
            if(result.status==V::Status::CompleteValue)++complete;else ++unavailable;
        }
    }
    catch(...){shadow=false;throw;}
    shadow=false;
    const auto queryFinished=Clock::now();
    Q::Trace actual;Q::Ray actualRay;
    const bool same=traceSource_&&N::Copy(traceSource_,&actual,84)&&!std::memcmp(&actual,&trace_,84)
        &&(!raySource_||(N::Copy(raySource_,&actualRay,80)&&!std::memcmp(&actualRay,&ray_,80)));
    fprintf(log,"{\"type\":\"preservation\",\"sequence\":%u,\"originalUnchanged\":%s}\n",records,same?"true":"false");
    ++records;if(same)++unchanged;else Fault("native-output-changed");
    if(owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");}
    if(!Flush())Fault("result-save-failed");
    const auto sampleFinished=Clock::now();const auto sampleMicros=Micros(sampleBegin,sampleFinished);
    budget.CompleteSample(GetTickCount()-started,sampleMicros);
    // The next request's durable seal or Finish saves this timing row. Avoid a
    // third synchronous commit merely to measure the preceding two commits.
    fprintf(log,"{\"type\":\"timing\",\"sequence\":%u,\"frame\":%llu,\"sampleAtMs\":%u,\"sampleFinishedAtMs\":%u,\"inputSaveMicros\":%llu,\"queryAndOutputMicros\":%llu,\"preserveAndSaveMicros\":%llu,\"totalMicros\":%llu,\"slowSample\":%s}\n",records-1,budget.frame,sampleAtMs,budget.lastCompleted,Micros(sampleBegin,inputSaved),Micros(inputSaved,queryFinished),Micros(queryFinished,sampleFinished),sampleMicros,budget.slowSample?"true":"false");
}

bool Active(){return active.load(std::memory_order_acquire)&&OnThread();}
bool Busy(){return busy.load(std::memory_order_acquire);}
void Command(const char* action,unsigned side)
{
    if(!std::strcmp(action,"dynamic"))
    {
        U::LogWarning("[PortalParticipant] dynamic retired. Original filter decisions are unavailable after return. No capture started.\n");
        return;
    }
    if(!std::strcmp(action,"start")&&side<2)mailbox.Request(side+1);
    else if(!std::strcmp(action,"exit")&&side<2)mailbox.Request(5+side);
    else if(!std::strcmp(action,"stop"))mailbox.Request(3);
    else if(!std::strcmp(action,"status"))mailbox.Request(4);
    else U::LogInfo("[PortalParticipant] usage: portal_participant_probe <start|exit> <blue|orange> / status / stop\n");
}
void EntryCommand(const char* action)
{
    if(!std::strcmp(action,"start"))mailbox.Request(7);
    else if(!std::strcmp(action,"cross"))mailbox.Request(9);
    else if(!std::strcmp(action,"repeat"))mailbox.Request(10);
    else if(!std::strcmp(action,"stop"))mailbox.Request(8);
    else if(!std::strcmp(action,"status"))mailbox.Request(4);
    else U::LogInfo("[PortalEntry] usage: portal_entry_trial <start|cross|repeat> blue; / status / stop\n");
}
void Frame()
{
    if(Active()&&crossMode&&log)frameTiming.Next();
    budget.NextFrame();
    const auto action=mailbox.TakeAction();
    if(action==3||(action==8&&entryMode)){if(busy)Finish("console");}
    else if(action==1||action==2||action==5||action==6||action==7||action==9||action==10)
    {
        const auto trial=action==7?Trial::Shallow:action==9?Trial::Once:action==10?Trial::Repeat:Trial::None;
        try{Start(trial!=Trial::None?0:action>=5?action-5:action-1,action==5||action==6,trial);}
        catch(...){Fault("preparation-exception");Finish(reason);}
    }
    if(active&&entryMode&&Current()&&!LocalStandingHost())Fault("local-host-or-proxy-changed");
    if(active&&crossMode&&Current()&&crossing.committed&&passage[1].departed&&passage[2].departed)
    {
        if(!repeatMode||crossing.declined)Finish(crossing.declined?"exited-with-decline":"both-exited");
        else if(!current&&!RearmPassage()){Fault("repeat-rearm-failed");Finish(reason);}
    }
    else if(active&&crossMode&&Current()&&crossing.declined&&passage[1].returned&&passage[2].returned)
        Finish("cross-declined");
    else if(active&&entryMode&&Current()&&!passage[1].visits&&!passage[2].visits&&GetTickCount()-started>=30000)
        Finish("no-entry-timeout");
    else if(active&&exitMode&&trials[1].sampled&&trials[2].sampled&&Current()&&!budget.slowSample)
        Finish("both-domains-observed");
    else if(active&&(!Current()||(!entryMode&&GetTickCount()-started>=30000)||budget.total>=B::kCapacity||budget.slowSample))
        Finish(fault?reason:!Current()?"input-or-identity-invalidated":budget.slowSample?"slow-sample":budget.total>=B::kCapacity?"capacity":"timeout");
    else if(busy&&fault&&!active&&!current&&owner)Finish(reason);
    if(active&&!exitMode&&!entryMode&&!current&&owner&&Current())
    {
        const auto begin=Clock::now();const auto preparationAt=GetTickCount()-started;
        const auto values=owner->PrepareValues(queryBinding,PortalProductionSource::InputCurrent,
            [&](const E::Snapshot& saved,const E::ValuePreparation& candidate){
                fprintf(log,"{\"type\":\"physical-value-prepared\",\"candidate\":true,\"map\":%llu,\"pair\":%llu,\"model\":%u,\"status\":%u,\"pieces\":%u,\"vertices\":%u,\"triangles\":%u,\"geometry\":\"%s\",\"reason\":",
                    saved.version.map,saved.version.pair,candidate.model,unsigned(candidate.status),candidate.pieces,candidate.vertices,candidate.triangles,candidate.triangles?"saved-triangles":"saved-vertices");
                C::String(log,candidate.reason);fputs("}\n",log);
                if(!Flush()){Fault("physical-value-save-failed");return false;}return Current();});
        if(values.status!=E::ValueStatus::Idle)
        {
            fprintf(log,"{\"type\":\"physical-value-preparation\",\"map\":%llu,\"pair\":%llu,\"model\":%u,\"status\":%u,\"reason\":",
                values.version.map,values.version.pair,values.model,unsigned(values.status));C::String(log,values.reason);
            fprintf(log,",\"pieces\":%u,\"vertices\":%u,\"triangles\":%u,\"prepareMicros\":%llu,\"outsideCommand\":true,\"frame\":%llu,\"startedAtMs\":%u,\"preparedAtMs\":%u}\n",
                values.pieces,values.vertices,values.triangles,Micros(begin,Clock::now()),budget.frame,preparationAt,GetTickCount()-started);
            if(!Flush())Fault("preparation-save-failed");
            budget.CompletePreparation(GetTickCount()-started);
            const auto totalMicros=Micros(begin,Clock::now());
            if(fault||totalMicros>=B::kSlowSampleMicros)
                Finish(fault?reason:"slow-physical-value-preparation");
        }
    }
    if(mailbox.TakeReport())
    {
        if(repeatMode)U::LogInfo("[PortalEntry] active=%u repeat=1 completed=%u commits=%u eye=%u replays=%u vetoes=%u/%u restartRequired=%u reason=%s.\n",
            unsigned(active.load()),crossing.completed,crossing.completed+unsigned(crossing.committed),
            crossing.completed+unsigned(crossing.eye),crossing.replays,passage[1].blocked,passage[2].blocked,unsigned(poisoned),reason);
        else if(entryMode)U::LogInfo("[PortalEntry] active=%u cross=%u visits=%u/%u changed=%u/%u returned=%u/%u commits=%u eye=%u clear=%u/%u restartRequired=%u reason=%s.\n",
            unsigned(active.load()),unsigned(crossMode),passage[1].visits,passage[2].visits,passage[1].changed,passage[2].changed,
            unsigned(passage[1].returned),unsigned(passage[2].returned),unsigned(crossing.committed),unsigned(crossing.eye),
            unsigned(passage[1].departed),unsigned(passage[2].departed),unsigned(poisoned),reason);
        else U::LogInfo("[PortalParticipant] active=%u entry=%u records=%u complete=%u unavailable=%u restartRequired=%u reason=%s.\n",active.load(),entry,records,complete,unavailable,poisoned,reason);
    }
}
void LevelShutdown(){mailbox.Clear();if(busy&&OnThread())Finish("level-shutdown");}
}
