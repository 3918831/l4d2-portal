#include "PortalParticipantProbe.h"
#include "PortalParticipantProbePolicy.h"
#include "PortalExitProbe.h"
#include "PortalEntryTrial.h"
#include "PortalApertureQuery.h"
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
#include "../Hooks/GameMovement/CCSGameMovement.h"
#include "../SDK/L4D2/Entities/C_TerrorPlayer.h"
#include "../SDK/L4D2/Includes/iserverunknown.h"
#include "../SDK/L4D2/Includes/convar.h"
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
    B::StopGate stopGate;
    bool poisoned=false,fault=false,began=false;const char* reason="idle";
    PortalProductionInput::Lease input;
    N::Adapter native;void* original=nullptr;void* engines[3]{};
    namespace EProbe=PortalExitProbe;
    namespace T=PortalEntryTrial;
    namespace PB=PortalPhysicsProbeBindings;
    bool exitMode=false;
    enum class Trial {None,Shallow,Once,Repeat,Contact,Floor,Posture,Auto,Drop,Cap,FloorToWall};
    bool floorMode=false,postureMode=false,autoMode=false,dropMode=false;
    unsigned dropLimit=0;
    DWORD dropClearTime=0;
    bool entryMode=false,crossMode=false,repeatMode=false,contactMode=false;
    unsigned trialEpoch=0x80000000u;
    PortalTrialCrossing::Session crossing;
    struct Passage
    {
        T::Lane lane,exit;
        // Only the opt-in posture drill uses this copy. Keep the real
        // through lane open for standing, occupancy and entity queries.
        T::Lane crouchStop;
        std::uint64_t firstStop=0;
        unsigned stopRays=0,inputChanges=0,lastButtons=UINT32_MAX;
        bool checked=false,ready=false,entered=false,held=false,returned=false;
        bool edgeReported[2]{};
        unsigned rimSamples[2]{},descentSamples=0,riseSamples=0,airContacts=0;
        int lastAirContact=0;
        // Only a complete static result for this approach can be reused.
        bool refine=false,routeClear=false;
        float routeCenter=0,routeRadius=0;
        unsigned routeChecks=0,routeBlocks=0;
        bool exitSeen=false,departed=false;
        unsigned changed=0,moves=0,blocked=0,unresolved=0,visits=0,sites[Q::kSites]{};
        std::uint64_t advance=0;
        float advanceHalfHeight=0;
        double minimum=1e6;
        int firstTick=-1,exitCmd=0;
        T::ContactRecord lastContact[2][3]{};
        unsigned nearPasses=0,roomBlocks=0,unknownRooms=0;
        int lastBlockedCmd=0;
        unsigned blockedSamples=0;
        // Independent budgets for each entrance, phase and stance across repeat visits.
        // Only the scheduling bits survive, never an earlier trace.
        T::FloorWindow floorWindows[2][2][2]{};
        float lastWalkHalfHeight=0; // Diagnostics only, never used to approve a sweep.
        unsigned stanceChanges=0;
        unsigned floorCalls[2]{},floorUses[2]{};
        std::uint64_t floorInvocation=0;
        void Rearm()
        {
            // Each new approach must select and validate its actual wall hit.
            checked=entered=held=returned=exitSeen=departed=false;
            refine=false;routeRadius=0;
            firstTick=-1;advance=0;advanceHalfHeight=0;exitCmd=0;
            for(auto& room:lastContact)for(auto& seen:room)seen={};
            lastBlockedCmd=0;blockedSamples=0;
        }
        bool InLinkedRoom(const float* before)const
        {
            return crossMode&&(crossing.reversed||crossing.committed||crossing.command.client)
                &&T::NearExit(exit,before);
        }
    } passage[3];
    bool CanReturn(int cmd)
    {
        return autoMode&&trialEpoch<UINT32_MAX&&crossing.CanReturn(cmd)
            &&!passage[1].departed&&!passage[2].departed&&PortalTrialCrossing::Ready();
    }
    struct ExitItem { H::Group group;S::Kind kind;unsigned source; };
    // The two oriented scenes share a source pair, but each owns a different
    // query generation. Never rebind a gate or rebuild models inside movement.
    struct Direction
    {
        std::unique_ptr<PE::Environment> owner;
        std::unique_ptr<P::Gate> gate;
        P::Binding queryBinding{};
        std::vector<ExitItem> exitItems;
        // Known clear static corridor per domain, scoped to this scene only.
        // No native surface, entity or movement result survives a visit.
        std::array<std::optional<Q::Ray>,3> clearCorridors;
        double trialWidth=0,trialHeight=0,exitHeight=0;
        float sideLimit=float(T::kSide);

        bool Bound(const P::Ticket& ticket,const P::Key& key,const P::Execution& execution)const
        {
            return owner&&gate&&gate->Current(ticket,key,execution,queryBinding);
        }
    } directions[2];
    const char* FilterPolicy(){return (floorMode||dropMode)?"both-player-rooms":contactMode?"exit-standing-room":entryMode?"occupied-lane-veto":exitMode?"independent-entities-only":"canonical-world-and-props";}
    Word players[3]{},handles[3]{},worlds[3]{},worldHandles[3]{},bases[3]{};
    unsigned entry=0,started=0,attempt=0,records=0,complete=0,unavailable=0,created=0,destroyed=0;
    Direction& Selected(){return directions[entry];}
    void RevokeDirections()
    {
        for(auto& dir:directions)if(dir.gate)dir.gate->Revoke();
    }
    unsigned commands[3]{},rejected=0,unchanged=0;std::uint64_t invocation=0;
    B::Budget budget;H::Frame frame;Q::Region region;
    std::optional<DWORD> setupSince;
    Trial setupTrial=Trial::None;
    // VScript reads this through Convars.GetFloat. Neither the script nor
    // the convar can arm movement. Only a successful local Start does that.
    ConVar floorWallReady("portal_5g_ready","0",FCVAR_CLIENTDLL|FCVAR_CHEAT,
        "5G floor to wall trial is prepared for one drop.");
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
        // Subsets of each domain's movement time. Completion includes logging.
        std::uint64_t queryUs[3]{},completeUs[3]{},clientCrossLogUs=0;
        int opened=0,crossed=0,egress=0;
        unsigned tail=0,exitSteps=0;
        unsigned nearSample=0;
        void Next()
        {
            const auto now=Clock::now();
            const auto interval=Micros(start,now);
            if(opened||crossed||egress||tail)
            {
                const int hostFrame=I::GlobalVars?I::GlobalVars->framecount:-1;
                fprintf(log,"{\"type\":\"trial-frame\",\"epoch\":%u,\"nextFrame\":%d,\"openCmd\":%d,\"crossCmd\":%d,"
                    "\"exitCmd\":%d,\"serverMoveUs\":%llu,\"clientMoveUs\":%llu,"
                    "\"serverQueryUs\":%llu,\"serverCompleteUs\":%llu,"
                    "\"clientQueryUs\":%llu,\"clientCompleteUs\":%llu,\"clientCrossLogUs\":%llu,"
                    "\"previousUs\":%llu,\"intervalUs\":%llu}\n",
                    trialEpoch,hostFrame,opened,crossed,egress,moveUs[1],moveUs[2],
                    queryUs[1],completeUs[1],queryUs[2],completeUs[2],clientCrossLogUs,previous,interval);
                tail=opened||crossed||egress?2:tail-1;
            }
            previous=interval;start=now;opened=crossed=egress=0;moveUs[1]=moveUs[2]=0;
            queryUs[1]=queryUs[2]=completeUs[1]=completeUs[2]=clientCrossLogUs=0;
        }
    } frameTiming;
    struct MovementTimer
    {
        std::uint64_t* total;
        Clock::time_point start;
        MovementTimer(bool enabled,std::uint64_t& sum) : total(enabled?&sum:nullptr)
        {
            if(total)start=Clock::now();
        }
        ~MovementTimer(){if(total)*total+=Micros(start,Clock::now());}
    };
    thread_local Scope* current=nullptr;thread_local bool shadow=false;
    struct ShadowGuard
    {
        // A single synchronous query can check the same handle words hundreds
        // of times. Reuse only the range check, always copy the live value.
        static inline thread_local ShadowGuard* activeGuard=nullptr;
        std::uintptr_t checked[32];
        unsigned count=0;
        ShadowGuard(){shadow=true;activeGuard=this;}
        ~ShadowGuard(){activeGuard=nullptr;shadow=false;}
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
        {
            auto* guard=ShadowGuard::activeGuard;
            if(!guard||n!=sizeof(Word))
                return IsReadableRange(p,n)&&N::Copy(reinterpret_cast<void*>(p),out,unsigned(n));
            unsigned i=0;
            while(i<guard->count&&guard->checked[i]!=p)++i;
            if(i==guard->count)
            {
                if(!IsReadableRange(p,n))return false;
                if(i<std::size(guard->checked))guard->checked[guard->count++]=p;
            }
            return N::Copy(reinterpret_cast<void*>(p),out,sizeof(Word));
        }
    } memory;
    bool WriteBuffer(){return log&&fflush(log)==0&&!ferror(log);}
    // Auto trials flush at passage-complete, decline, retreat or stop.
    // Avoid forcing a separate write per movement command in both domains.
    bool MovementLogGood(bool save=false){return (autoMode||dropMode)&&!save?log&&!ferror(log):WriteBuffer();}
    bool Flush(){return WriteBuffer()&&_commit(_fileno(log))==0;}
    bool OnThread(){return ownerThread.load()==GetCurrentThreadId();}
    bool Identity(unsigned d,Word entity,Word expected)
    {const auto r=PortalNativeEntityIdentity::Read(memory,entity,bases[d],NativeDomain(d));return r.complete&&r.handle==expected;}
    bool LocalStandingHost(const char* sample=nullptr)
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
        if(sample&&log&&floorMode)
            fprintf(log,"{\"type\":\"host-physics\",\"epoch\":%u,\"phase\":\"%s\",\"serverFrame\":%d,\"tick\":%d,"
                "\"controller\":%u,\"stand\":%u,\"crouch\":%u,\"activeObject\":%u,\"turbo\":%d,\"shadow\":%d}\n",
                trialEpoch,sample,globals->framecount,globals->tickcount,state.words[PB::Controller],
                state.words[PB::Stand],state.words[PB::Crouch],state.words[PB::ActiveObject],
                state.Has(PB::TurboValue)?int(state.words[PB::TurboValue]):-1,
                state.Has(PB::ShadowValue)?int(state.words[PB::ShadowValue]):-1);
        return true;
    }
    bool Current()
    {
        return OnThread()&&!fault&&!poisoned&&input&&PortalProductionSource::InputCurrent(input)
            &&Identity(1,players[1],handles[1])&&Identity(2,players[2],handles[2]);
    }
    void Fault(const char* why){fault=true;reason=why;if(OnThread())RevokeDirections();}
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
    Word Subject(unsigned d,const Q::Trace& hit);

    // A separate host movement query owns its own LockTraceFilter/Unlock.
    // Use the same original functions as the installed BBox adapters. Never
    // call the borrowed filter of the completed list or direct trace.
    // The original movement object selects its own current standing/duck hull.
    bool PlayerBox(unsigned d,const T::RoomPath& path,N::Guarded& result)
    {
        using namespace Hooks::CCSGameMovement;
        using BBox=TracePlayerBBox::FN;
        constexpr int movementGroup=8; // Both domains, standing movement archive.
        __try
        {
            auto* movement=d==1?I::ServerGameMovement:I::GameMovement;
            auto bbox=d==1?TracePlayerBBox::Func.Original<BBox>():
                ClientTable.Original<BBox>(ClientTracePlayerBBox::Index);
            if(!movement||!bbox)return false;
            const Vector start(path.start[0],path.start[1],path.start[2]);
            const Vector end(path.end[0],path.end[1],path.end[2]);
            result.Reset();
            bbox(movement,nullptr,start,end,T::kMask,movementGroup,reinterpret_cast<trace_t*>(&result.trace));
            return result.Good();
        }
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }

    template<typename Bound>
    bool RoomClear(unsigned d,int cmd,Passage& run,Bound bound,T::Room room,bool linked,bool commit,
                   const float* before,const float* after,const Q::Trace& broad,bool occupied)
    {
        using C=T::Contact;
        const bool leaving=linked!=crossing.reversed;
        const unsigned phase=commit?1u:leaving?2u:0u;
        C state=C::Unknown;
        // Resolve the broad hit before the next host query. Never follow an
        // entity from a previous query to identify the next obstacle.
        const Word broadId=Subject(d,broad);
        Word boxId=UINT32_MAX;
        T::RoomPath path{};
        N::Guarded box{};
        const bool entrance=room==T::Room::Entrance;
        const bool traced=(dropMode||!entrance||broadId!=UINT32_MAX)
            &&T::PlayerRoomPath(run.lane,run.exit,linked,room,before,after,path);
        if(traced)
        {
            if(!bound()||!shadow){Fault("player-box-context");return false;}
            if(!PlayerBox(d,path,box))
            {
                poisoned=true;PortalProductionSource::ReportNativeFailure();
                Fault("player-box-query");return false;
            }
            if(!bound()){Fault("player-box-invalidated");return false;}
            boxId=Subject(d,box.trace);
            state=T::ClassifyRoomTrace(path,box.trace,worlds[d],players[d]);
            if(state==C::Blocked&&boxId==UINT32_MAX)state=C::Unknown;
            if(!occupied&&state==C::Near)state=C::Empty;
        }
        if(!bound()){Fault("room-contact-invalidated");return false;}
        // While an actor moves, a blocked verdict may stay unchanged. Keep
        // one witness per command for a short window, separate from changes.
        auto& last=run.lastContact[unsigned(room)][phase];
        const T::ContactRecord observation{state,broadId,boxId};
        const bool changed=last.state!=state;
        const bool newOwner=last.ChangedOwner(observation);
        const bool sample=phase==0&&state==C::Blocked&&cmd!=run.lastBlockedCmd&&run.blockedSamples<48;
        if(changed||newOwner||sample)
        {
            const auto* label=state==C::Empty?"empty":state==C::Near?"near-clear":
                state==C::Blocked?"blocked":"unknown";
            last=observation;
            if(sample){run.lastBlockedCmd=cmd;++run.blockedSamples;}
            if(changed)
            {
                if(state==C::Near)++run.nearPasses;
                if(state==C::Blocked)++run.roomBlocks;
                if(state==C::Unknown)++run.unknownRooms;
            }
            // GetFrameCount() in the optional test script uses the same server clock.
            const auto* globals=I::PlayerInfoManager?I::PlayerInfoManager->GetGlobalVars():nullptr;
            fprintf(log,"{\"type\":\"%s\",\"domain\":%u,\"epoch\":%u,\"cmd\":%d,\"serverFrame\":%d,\"tick\":%d,"
                "\"phase\":\"%s\",\"result\":\"%s\",\"hostQuery\":%u,\"laneHandle\":%u,\"boxHandle\":%u,"
                "\"laneFraction\":%.6g,\"fraction\":%.6g,\"overlap\":%u,\"allSolid\":%u,"
                "\"from\":[%.4f,%.4f,%.4f],\"to\":[%.4f,%.4f,%.4f]}\n",
                entrance?(changed?"entry-contact":newOwner?"entry-identity":"entry-block-sample"):
                    (changed?"exit-contact":newOwner?"exit-identity":"exit-block-sample"),d,trialEpoch,cmd,
                globals?globals->framecount:-1,globals?globals->tickcount:-1,
                commit?"commit":leaving?"egress":"approach",label,unsigned(traced),broadId,boxId,
                broad.fraction,box.trace.fraction,unsigned(box.trace.startsolid),unsigned(box.trace.allsolid),
                path.start[0],path.start[1],path.start[2],path.end[0],path.end[1],path.end[2]);
        }
        return state==C::Empty||state==C::Near;
    }

    template<typename Bound>
    bool ClearOfEntities(unsigned d,int cmd,Passage& run,Bound bound,bool linked,bool commit,
                         const float* before,const float* after)
    {
        for(const auto* region:{&run.lane.clearance,&run.lane.exitCheck})
        {
            Q::Trace hit;unsigned visits=0;
            if(!Oracle(d,*region,T::kMask,hit,S::TraceType::EntitiesOnly,&visits,players[d])||!bound())
            {Fault("entry-entity-query");return false;}
            const bool occupied=hit.fraction!=1||hit.startsolid||hit.allsolid||hit.entity;
            const bool exit=region==&run.lane.exitCheck;
            // A neighbouring object in the wide approach corridor need not
            // touch the player's actual path. Check it using the same host
            // movement filter as the exit, in this room's coordinates.
            if(dropMode||(contactMode&&exit)||(floorMode&&!exit&&occupied))
            {
                if(visits>=1024||!(hit.fraction>=0&&hit.fraction<=1))
                {Fault("room-scan-invalid");return false;}
                const auto room=exit?T::Room::Exit:T::Room::Entrance;
                if(RoomClear(d,cmd,run,bound,room,linked,commit,before,after,hit,occupied))continue;
                ++run.blocked;return false;
            }
            if(occupied||visits>=1024)
            {
                if(!run.blocked++)fprintf(log,"{\"type\":\"entry-veto\",\"domain\":%u,\"cmd\":%d,\"epoch\":%u,\"exit\":%u,\"self\":%u,\"visits\":%u,\"fraction\":%.9g}\n",
                    d,cmd,trialEpoch,unsigned(region==&run.lane.exitCheck),unsigned(hit.entity==players[d]),visits,hit.fraction);
                return false;
            }
        }
        return true;
    }
    // Print only. The first two positions remain compatible with the crate.
    // The stock crate's half-width is about 20. Offset 45 intersects the
    // 28-wide half lane, but clears a centred player's 16-wide half hull.
    void PrintContactPositions()
    {
        if(!contactMode||floorMode||dropMode||!Active()||!Current())return;
        const auto& exit=input->sides[1].calibration.collision;
        const auto normal=H::Apply(H::Rotation(exit.angles),{1,0,0});
        auto block=H::Add(exit.center,H::Scale(normal,35));
        block.z=exit.center.z-Selected().trialHeight+21;
        const auto side=H::Add(block,H::Scale(H::Cross({0,0,1},normal),45));
        const auto& blue=frame.center;
        U::LogInfo("[PortalContact] Copy the next line once for this pair (side, centre, blue feet, process, trial).\n"
            "script ::p5e1 <- [Vector(%.3f,%.3f,%.3f),Vector(%.3f,%.3f,%.3f),Vector(%.3f,%.3f,%.3f),%lu,%u];\n",
            side.x,side.y,side.z,block.x,block.y,block.z,blue.x,blue.y,blue.z-Selected().trialHeight,
            GetCurrentProcessId(),attempt);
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
        const unsigned lastEntry=entry^unsigned(crossing.reversed);
        if(trialEpoch==UINT32_MAX||!crossing.Rearm(passage[1].exitCmd,passage[2].exitCmd,dropMode))return false;
        fprintf(log,"{\"type\":\"passage-complete\",\"entry\":%u,\"number\":%u,\"epoch\":%u,\"serverCmd\":%d,\"clientCmd\":%d,"
            "\"serverExit\":%d,\"clientExit\":%d,\"replaysTotal\":%u}\n",
            lastEntry,crossing.completed,trialEpoch,server,client,passage[1].exitCmd,passage[2].exitCmd,crossing.replays);
        ++trialEpoch;frameTiming.tail=frameTiming.exitSteps=frameTiming.nearSample=0;
        passage[1].Rearm();passage[2].Rearm();
        reason="repeat-ready";
        if(dropMode&&crossing.completed>=dropLimit)
        {
            // Stop opening the floor immediately. Retire the scene and
            // commit the log after the landing, outside the eye handoff.
            if(floorWallReady.GetInt())floorWallReady.SetValue(0);
            dropClearTime=GetTickCount();
            reason="drop-limit";
        }
        return dropMode?MovementLogGood():WriteBuffer();
    }
    void Finish(const char* why)
    {
        const auto stop=stopGate.Request(current!=nullptr);
        if(stop==B::Stop::Ignore)return;
        active=false;RevokeDirections();reason=why;
        if(floorWallReady.GetInt())floorWallReady.SetValue(0);
        if(stop==B::Stop::Defer){Fault("stop-inside-command-deferred");return;}
        for(unsigned side=0;side<2;++side)
        {
            auto& owner=directions[side].owner;
            if(!owner)continue;
            const auto status=owner->Retire();const auto& report=owner->LastReport();
            created+=report.created;destroyed+=report.destroyed;
            if(log)
            {
                const auto& failure=report.firstFailure;
                fprintf(log,"{\"type\":\"owner-cleanup\",\"entry\":%u,\"status\":%u,\"failedModel\":%u,\"stage\":\"%s\",\"reason\":\"%s\",\"piece\":%u,\"exception\":%u,\"ownershipKnown\":%s,\"nativeResult\":%u,\"soup\":%u,\"trianglesAccepted\":%u,\"created\":%u,\"destroyed\":%u}\n",side,unsigned(status),report.failedGroup,N::Name(failure.stage),N::Name(failure.reason),failure.piece,failure.exceptionCode,failure.ownershipKnown?"true":"false",unsigned(failure.result),unsigned(failure.soup),failure.trianglesAccepted,report.created,report.destroyed);
            }
            if(status!=E::Status::Ok)
            {
                poisoned=true;PortalProductionSource::ReportNativeFailure();
                U::LogWarning("[PortalParticipant] entry=%u failedModel=%u piece=%u stage=%s cause=%s. Restart the game before retrying.\n",
                    side,report.failedGroup,report.firstFailure.piece,N::Name(report.firstFailure.stage),N::Name(report.firstFailure.reason));
            }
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
                if(floorMode)fprintf(log,"{\"type\":\"floor-summary\",\"domain\":%u,\"entryCalls\":%u,\"entryUses\":%u,\"exitCalls\":%u,\"exitUses\":%u}\n",
                    d,p.floorCalls[0],p.floorUses[0],p.floorCalls[1],p.floorUses[1]);
                fprintf(log,"{\"type\":\"entry-summary\",\"domain\":%u,\"staticClear\":%u,\"changed\":%u,\"moves\":%u,\"dynamicVetoes\":%u,\"unresolved\":%u,\"inside\":%u,\"laterTickInside\":%u,\"returned\":%u,\"minDepth\":%.9g}\n",
                    d,unsigned(p.ready&&(!p.refine||p.routeClear)),p.changed,p.moves,p.blocked,p.unresolved,unsigned(p.entered),unsigned(p.held),unsigned(p.returned),p.minimum);
                if(p.routeChecks)fprintf(log,"{\"type\":\"route-summary\",\"domain\":%u,\"checks\":%u,\"blocked\":%u}\n",
                    d,p.routeChecks,p.routeBlocks);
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
            const bool repeatsDone=crossing.completed&&(!dropMode||crossing.completed==dropLimit)
                &&!crossing.declined&&!crossing.command.server&&!crossing.command.client
                &&!passage[1].checked&&!passage[2].checked;
            const bool savedRun=began&&!fault&&!poisoned&&(!exitMode||(records==2&&unchanged==2))
                &&(!entryMode||(repeatMode?repeatsDone:crossMode?through:(passage[1].returned&&passage[2].returned)));
            fprintf(log,"{\"type\":\"summary\",\"complete\":%s,\"reason\":",savedRun?"true":"false");C::String(log,why);
            fprintf(log,",\"records\":%u,\"completeStaticOrValue\":%u,\"unavailable\":%u,\"originalUnchanged\":%u,\"commandsServer\":%u,\"commandsClient\":%u,\"rejected\":%u,\"created\":%u,\"destroyed\":%u,\"restartRequired\":%s,\"movementReplacement\":%s,\"filterPolicy\":\"%s\"}\n",records,complete,unavailable,unchanged,commands[1],commands[2],rejected,created,destroyed,poisoned?"true":"false",entryMode?"true":"false",FilterPolicy());
            const bool saved=Flush();const bool closed=fclose(log)==0;log=nullptr;
            if(!saved||!closed){poisoned=true;reason="save-failed-restart-required";}
        }
        for(auto& dir:directions)
        {
            dir.gate.reset();dir.queryBinding={};dir.exitItems.clear();
            dir.trialWidth=dir.trialHeight=dir.exitHeight=0;
            dir.sideLimit=float(T::kSide);
        }
        input={};busy=poisoned;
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
        const auto& version=Selected().queryBinding.version;
        call.request.version={version.map,version.pair};call.request.domain=key.domain;
        const unsigned d=key.domain==P::Domain::Server?1:2;
        call.request.world={key.domain,key.map,worlds[d]};call.request.type=S::TraceType::Everything;
        call.request.ray=ray;call.request.mask=mask;return call;
    }
    O::Callbacks Callbacks(){O::Callbacks cb;cb.current=[]{return Current();};return cb;}
    const char* ApplyFloor(unsigned d,const Q::Ray& host,const Q::Ray& scene,
                           const S::Result& floor,Q::Trace& answer)
    {
        if(floor.status!=S::Status::CompleteStatic)return floor.reason;
        if(floor.selected==UINT32_MAX)return "scene-miss";
        const auto& exitItems=Selected().exitItems;
        if(floor.selected>=exitItems.size()||exitItems[floor.selected].kind!=S::Kind::Brush
            ||floor.value.generatedSurface)return "not-source-brush";
        // The native witness was obtained AFTER the scene query. Its surface
        // belongs to the loaded map, never to a temporary Result or fixture.
        const auto length=floor.surfaceName.size();
        char material[129]{};
        if(!length||length>=sizeof(material)||!answer.surface
            ||!memory.Read(answer.surface,material,length+1)
            ||std::memcmp(material,floor.surfaceName.c_str(),length+1))return "surface-name";
        return T::BindFloor(host,scene,floor.trace,answer,worlds[d],answer);
    }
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
        auto bound=[&]{return Current()&&Selected().Bound(ticket,call.player,call.execution);};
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
        const auto& dir=Selected();
        auto geometry=dir.owner->Static(*dir.gate,ticket,call,Callbacks(),PortalProductionSource::InputCurrent);
        const auto staticMicros=Micros(beforeStatic,Clock::now());
        if(dir.owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");}
        if(!fault&&!bound())Fault("exit-binding-changed");
        const bool ready=!fault&&valid&&visits<1024&&geometry.status==S::Status::CompleteStatic&&geometry.remoteRelevant;
        const auto result=EProbe::Compare(ready,geometry.trace,contact,match);
        fprintf(log,"{\"type\":\"exit-comparison\",\"domain\":%u,\"invocation\":%llu,\"scope\":\"%s\",\"observed\":\"%s\",\"visits\":%u,\"handle\":%u,\"sameControl\":%s,\"originalExitDecision\":null,\"staticReason\":",
            d,call.execution.invocation,label,EProbe::Name(result),visits,id,match?"true":"false");
        C::String(log,geometry.reason);
        fprintf(log,",\"staticQueries\":%u,\"staticMicros\":%llu,\"staticSelected\":%u,\"staticStartSolid\":%u,\"staticAllSolid\":%u",
            geometry.queries,staticMicros,geometry.selected,unsigned(geometry.trace.startsolid),unsigned(geometry.trace.allsolid));
        if(geometry.selected<dir.exitItems.size())
        {
            const auto& hit=dir.exitItems[geometry.selected];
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
        if(trial.sampled||!Current()||!Selected().Bound(ticket,key,execution))return;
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
    bool PrepareDirection(unsigned side)
    {
        auto& dir=directions[side];
        dir.clearCorridors={};
        using Opening=PE::Environment::Opening;
        dir.owner=std::make_unique<PE::Environment>(native,(exitMode||entryMode)&&!dropMode?Opening::StandingProbe:Opening::Measured);
        const auto prepared=dir.owner->Select(input,side,PortalProductionSource::InputCurrent,
            [&](const PE::Binding& binding,const E::Snapshot& m,const S::Scene& s){
                fprintf(log,"{\"type\":\"entry-binding\",\"entry\":%u,\"sourceMap\":%llu,\"sourcePair\":%llu,\"queryMap\":%llu,\"queryPair\":%llu}\n",
                    binding.query.entrySide,binding.source.map,binding.source.pair,binding.query.version.map,binding.query.version.pair);
                if(exitMode||entryMode)
                {
                    dir.exitItems.clear();
                    if(exitMode||floorMode)for(const auto& item:s.items)dir.exitItems.push_back({item.group,item.kind,item.sourceIndex});
                    for(unsigned i=0;i<2;++i)
                    {
                        const auto& a=input->sides[i].calibration.collision;
                        const auto& opening=s.aperture[i^side];
                        if(dropMode)
                        {
                            // A centred drop fits the actual outline. No standing-wall enlargement.
                            namespace A=PortalApertureQuery;
                            constexpr double radius=T::kRadius+T::kDropMargin;
                            const bool turn=T::FloorToWall(input->sides[0].calibration.collision,
                                input->sides[1].calibration.collision);
                            const double half=T::kStandingHalf+T::kDropMargin;
                            const H::V extent{turn&&i==0?half:radius,radius,turn&&i==1?half:T::kStandingHalf};
                            if(A::Evaluate(a,opening,{a.center,a.center,H::Scale(extent,-1),extent}).state!=A::State::Fits)
                                return false;
                            fprintf(log,"{\"type\":\"drop-plane\",\"side\":%u,\"center\":[%.9g,%.9g,%.9g],"
                                "\"pitch\":%.9g,\"vertices\":%u}\n",i,a.center.x,a.center.y,a.center.z,a.angles.x,opening.count);
                            continue;
                        }
                        if(opening.count!=4)return false;
                        const auto extent=opening.vertices[2];
                        if(entryMode&&i==side){dir.trialWidth=extent.left;dir.trialHeight=extent.up;}
                        if(entryMode&&i!=side)dir.exitHeight=extent.up;
                        if(side!=entry)continue; // Both wall poses were logged with the first scene.
                        fprintf(log,"{\"type\":\"wall\",\"side\":%u,\"center\":[%.9g,%.9g,%.9g],\"angles\":[%.9g,%.9g,%.9g],\"opening\":\"standing-probe\",\"halfWidth\":%.9g,\"halfHeight\":%.9g}\n",
                            i,a.center.x,a.center.y,a.center.z,a.angles.x,a.angles.y,a.angles.z,extent.left,extent.up);
                    }
                    if(autoMode)
                    {
                        dir.sideLimit=T::PairedSideLimit(s.aperture[0].vertices[2].left,s.aperture[1].vertices[2].left);
                        if(!(dir.sideLimit>0))return false;
                    }
                    return Current()&&Flush();
                }
                return PortalProductionSnapshotLog::Write(log,m,s,side)&&Current()&&Flush();});
        if(prepared!=E::Status::Ok){Fault("owner-prepare-failed");return false;}
        dir.queryBinding=dir.owner->Bound().query;
        dir.gate=std::make_unique<P::Gate>();
        if(!dir.gate->Bind(dir.queryBinding)){Fault("gate-bind-failed");return false;}
        return true;
    }
    bool DirectionLocked()
    {
        return passage[1].checked||passage[2].checked||crossing.declined
            ||crossing.committed||crossing.command.server||crossing.command.client;
    }
    void Start(unsigned side,bool observeExit,Trial trial)
    {
        if(Active()&&!fault&&!poisoned&&floorMode&&Current()
            &&trial==(autoMode?Trial::Auto:postureMode?Trial::Posture:Trial::Floor))
        {
            if(autoMode||entry==side)
            {
                U::LogInfo("[PortalEntry] Already active. Keeping the current trial and its log.\n");
                mailbox.Request(4);
                return;
            }
            // Save the old direction and release its owner only between
            // commands, once both sides have walked clear or retreated.
            if(current||DirectionLocked())
            {
                U::LogWarning("[PortalEntry] Walk clear on both sides before changing direction.\n");
                return;
            }
            Finish("direction-change");
        }
        if(busy||side>1||PortalMovementProbe::Busy()||PortalPhysicsProbe::Busy()||PortalStaticGeometryProbe::Busy())
        {U::LogWarning("[PortalParticipant] refused: another probe or restartRequired.\n");return;}
        ownerThread=GetCurrentThreadId();input=PortalProductionSource::AcquireInput(native);
        if(!input){U::LogWarning("[PortalParticipant] refused: no current production input; source start/watch must complete first.\n");return;}
        postureMode=trial==Trial::Posture;
        autoMode=trial==Trial::Auto;
        dropMode=trial==Trial::Drop||trial==Trial::Cap||trial==Trial::FloorToWall;
        floorMode=autoMode||postureMode||trial==Trial::Floor;
        contactMode=dropMode||floorMode||trial==Trial::Contact;
        exitMode=observeExit;entryMode=trial!=Trial::None;repeatMode=contactMode||trial==Trial::Repeat;
        crossMode=repeatMode||trial==Trial::Once;crossing={};trials[1]={};trials[2]={};
        passage[1]={};passage[2]={};
        fault=false;began=false;reason="preparing";entry=side;records=complete=unavailable=unchanged=created=destroyed=rejected=0;
        commands[1]=commands[2]=0;budget={};stopGate.open=true;busy=true;
        if(entryMode&&((side&&trial!=Trial::Floor)||input->mapName!="maps/ssv1.bsp")){Finish("unsupported-map-or-side");return;}
        if(crossMode&&!PortalTrialCrossing::Ready()){Finish("cross-eye-or-mode-unavailable");return;}
        if(crossMode&&trialEpoch==UINT32_MAX){Finish("cross-epoch-limit");return;}
        if(crossMode)++trialEpoch;
        dropClearTime=0;
        dropLimit=dropMode?T::DropPasses(input->sides[0].calibration.collision,input->sides[1].calibration.collision):0;
        if(trial==Trial::FloorToWall)
        {
            if(!T::FloorToWall(input->sides[0].calibration.collision,input->sides[1].calibration.collision))
            {Finish("need-ssv1-floor-wall-pair");return;}
            dropLimit=1;
        }
        if(dropMode&&(!dropLimit||(trial==Trial::Cap&&dropLimit!=2)))
        {Finish("need-ssv1-platform-pair");return;}
        if(trial==Trial::Cap)dropLimit=T::kCapPasses;
        if(!dropMode&&(exitMode||entryMode)&&!EProbe::Supported(input->sides[side].calibration.collision,input->sides[1-side].calibration.collision))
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
        static char movementBuffer[256*1024];
        if(autoMode||dropMode)setvbuf(log,movementBuffer,_IOFBF,sizeof(movementBuffer));
        fprintf(log,"{\"type\":\"header\",\"schema\":\"%s\",\"build\":\"%s\",\"entry\":%u,\"thread\":%u,\"map\":%llu,\"pair\":%llu,\"server\":%u,\"client\":%u,\"serverHandle\":%u,\"clientHandle\":%u,\"movementReplacement\":%s,\"filterPolicy\":\"%s\",\"nativeDynamicComparison\":%s}\n",trial==Trial::FloorToWall?"portal-floor-wall-1":dropMode?"portal-drop-1":autoMode?"portal-auto-1":postureMode?"portal-posture-1":floorMode?"portal-floor-4":contactMode?"portal-contact-1":repeatMode?"portal-repeat-1":crossMode?"portal-cross-2":entryMode?"portal-entry-2":exitMode?"portal-exit-1":"portal-participant-2",U::PortalFileLog::GetBuildId(),side,GetCurrentThreadId(),input->version.map,input->version.pair,players[1],players[2],handles[1],handles[2],entryMode?"true":"false",FilterPolicy(),contactMode?"true":"false");
        for(const auto& module:PortalMovementProbeFingerprint::modules)
            fprintf(log,"{\"type\":\"module\",\"name\":\"%s\",\"base\":%u,\"sha256\":\"%s\"}\n",module.name,Address(GetModuleHandleA(module.name)),module.sha);
        frame=input->sides[side].calibration.collision;
        const auto& box=input->sides[side].coverage.bounds;
        region={{float((box.mins.x+box.maxs.x)*.5),float((box.mins.y+box.maxs.y)*.5),float((box.mins.z+box.maxs.z)*.5)},
            {float((box.maxs.x-box.mins.x)*.5),float((box.maxs.y-box.mins.y)*.5),float((box.maxs.z-box.mins.z)*.5)}};
        if(!Current()||!ResolveWorld(1)||!ResolveWorld(2)){Finish("world-or-context-unavailable");return;}
        if(!PrepareDirection(side)||(autoMode&&!PrepareDirection(1-side))){Finish(reason);return;}
        started=GetTickCount();began=true;active=true;
        if(trial==Trial::FloorToWall)floorWallReady.SetValue(1);
        if(entryMode)
        {
            reason="ready";
            frameTiming={};frameTiming.start=Clock::now();
            U::LogInfo("[PortalEntry] ready build=%s map=ssv1 entry=%s cross=%u repeat=%u contact=%u floor=%u proxy=absent. %s\n",
                U::PortalFileLog::GetBuildId(),autoMode?"auto":side?"orange":"blue",unsigned(crossMode),unsigned(repeatMode),unsigned(contactMode),unsigned(floorMode),
                trial==Trial::FloorToWall?"Floor to wall ready. Run script P5FDrop(); and keep still.":
                dropLimit==T::kCapPasses?"Capped fall ready. Run script P5FDrop(); and keep still.":
                dropLimit==2?"Double fall ready. Run script P5FDrop(); and keep still.":
                dropMode?"Single fall ready. Run script P5FDrop(); and keep still.":postureMode?
                "Crouch and walk to the test stop at depth 8. Release movement, stand, then walk through and clear orange.":
                autoMode?"Walk through either entrance. You may turn back while overlapping.":floorMode?
                "Walk through the selected entrance and clear the exit or retreat fully before stopping.":repeatMode?
                "Walk through blue, clear orange, walk back around to blue. Stop manually.":crossMode?
                "Walk straight through until clear of orange. One crossing.":"Stop depth 4. Re-entry enabled until stop.");
            PrintContactPositions();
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
        if(!Selected().gate||(checkContext&&!Current())){Fault("command-context-changed");return;}
        if(kind==Kind::Command)
        {
            const unsigned d=unsigned(domain);Word number=0;unsigned char predicted=0;
            if(d>=1&&d<=2&&actor_==players[d]&&Address(participant)==players[d]&&cmd
                &&N::Copy(&cmd->command_number,&number,4)&&N::Copy(&cmd->hasbeenpredicted,&predicted,1)&&invocation<UINT64_MAX)
            {
                key_={input->version.map,handles[d],NativeDomain(d)};
                execution_={++invocation,static_cast<std::int32_t>(number),predicted};++commands[d];
            }
            // Direction is chosen later, at the player's real wall trace.
            // Both tickets describe this same command, never an earlier visit.
            valid_=true;
            for(unsigned side=0;side<2;++side)
            {
                if(!autoMode&&side!=entry)continue;
                const auto& dir=directions[side];
                if(!dir.gate){valid_=false;Fault("command-gate-unavailable");return;}
                command_[side].emplace(*dir.gate,key_,execution_);
                tickets_[side]=command_[side]->Get();
                if(!dir.gate->Current(tickets_[side],key_,execution_,dir.queryBinding))valid_=false;
            }
            if(!valid_)++rejected;
            return;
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
        key_=previous_->key_;execution_=previous_->execution_;tickets_=previous_->tickets_;valid_=true;
        if(entryMode&&kind==Kind::ProcessMovement&&move&&N::Copy(&move->m_vecAbsOrigin,before_,12))
        {
            move_=move;
            if(crossMode)moveStart_=Clock::now();
            auto& run=passage[d];
            if(postureMode&&run.checked&&!run.departed&&run.inputChanges<12)
            {
                const unsigned buttons=move->m_nButtons&(IN_DUCK|IN_FORWARD|IN_BACK);
                if(buttons!=run.lastButtons)
                {
                    run.lastButtons=buttons;++run.inputChanges;
                    fprintf(log,"{\"type\":\"posture-input\",\"domain\":%u,\"cmd\":%d,\"epoch\":%u,"
                        "\"buttons\":%u,\"forward\":%.6g,\"depth\":%.9g}\n",
                        d,execution_.commandNumber,trialEpoch,buttons,move->m_flForwardMove,run.lane.Depth(before_));
                }
            }
        }
    }
    catch(...){Fault("scope-setup-exception");}
}
Scope::~Scope()
{
    if(!entered_)return;
    try{if(valid_&&Active()&&!shadow)Complete();}catch(...){Fault("scope-observation-exception");}
    if(move_&&crossMode)frameTiming.moveUs[unsigned(domain_)]+=Micros(moveStart_,Clock::now());
    for(auto& command:command_)command.reset();
    current=previous_;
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
bool Scope::RouteClear(bool linked,const float* before,const float* after)
{
    const unsigned d=unsigned(domain_);
    auto& run=passage[d];
    if(!run.refine)return true;
    Q::Ray sweep{};
    if(!T::RouteSweep(run.lane,run.exit,linked,before,after,sweep))
    {
        if(!run.unresolved++)fprintf(log,"{\"type\":\"route-unavailable\",\"domain\":%u,\"cmd\":%d,\"reason\":\"outside-lane\"}\n",
            d,execution_.commandNumber);
        return false;
    }
    const unsigned lateral=1-run.lane.axis;
    const float center=sweep.start[lateral],radius=sweep.extents[lateral];
    // Called under a current command ticket. The depth, height, mask and
    // static owner are fixed until the next opening. No dynamic result lives here.
    if(center==run.routeCenter&&radius==run.routeRadius)return run.routeClear;
    const auto begin=Clock::now();
    const auto call=Call(key_,execution_,R::Kind::AuxiliaryHull,sweep,T::kMask);
    const auto& dir=Selected();
    const auto g=dir.owner->Static(*dir.gate,tickets_[entry],call,Callbacks(),PortalProductionSource::InputCurrent);
    const auto elapsed=Micros(begin,Clock::now());
    if(dir.owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");return false;}
    auto bound=[&]{return Current()&&Selected().Bound(tickets_[entry],key_,execution_);};
    if(!bound()||g.status!=S::Status::CompleteStatic||!g.remoteRelevant)
    {
        ++unavailable;
        fprintf(log,"{\"type\":\"route-unavailable\",\"domain\":%u,\"cmd\":%d,\"remote\":%u,\"reason\":",
            d,execution_.commandNumber,unsigned(g.remoteRelevant));
        C::String(log,g.reason);fputs("}\n",log);
        Fault("route-query-unavailable");return false;
    }
    const bool clear=g.selected==UINT32_MAX&&g.trace.fraction==1&&!g.trace.startsolid&&!g.trace.allsolid&&!g.trace.entity;
    const auto* item=g.selected<dir.exitItems.size()?&dir.exitItems[g.selected]:nullptr;
    // On the first veto compare with one independent native full player
    // hull at the exit. This observation never grants passage.
    int worldContact=-1;
    if(!clear&&!run.routeBlocks)
    {
        T::RoomPath path{};
        if(T::PlayerRoomPath(run.lane,run.exit,linked,T::Room::Exit,before,after,path))
        {
            N::Guarded box{};
            if(!PlayerBox(d,path,box))
            {
                poisoned=true;PortalProductionSource::ReportNativeFailure();
                Fault("route-room-query");return false;
            }
            if(!bound()||!Identity(d,worlds[d],worldHandles[d])){Fault("route-room-invalidated");return false;}
            worldContact=box.trace.entity==worlds[d]&&(box.trace.startsolid||box.trace.allsolid||box.trace.fraction<1);
        }
    }
    ++run.routeChecks;
    if(!clear)++run.routeBlocks;
    if(run.routeChecks<=16||run.routeClear!=clear||worldContact>=0)
        fprintf(log,"{\"type\":\"static-route\",\"domain\":%u,\"cmd\":%d,\"epoch\":%u,\"leaving\":%u,"
            "\"offset\":%.6g,\"radius\":%.6g,\"clear\":%u,\"group\":%u,\"kind\":%u,\"source\":%u,"
            "\"fraction\":%.8g,\"overlap\":%u,\"worldContact\":%d,\"queryUs\":%llu}\n",
            d,execution_.commandNumber,trialEpoch,unsigned(linked!=crossing.reversed),center-run.lane.entry.center[lateral],radius,
            unsigned(clear),item?unsigned(item->group):UINT32_MAX,item?unsigned(item->kind):UINT32_MAX,
            item?item->source:UINT32_MAX,g.trace.fraction,unsigned(g.trace.startsolid||g.trace.allsolid),worldContact,elapsed);
    run.routeCenter=center;run.routeRadius=radius;run.routeClear=clear;
    run.floorInvocation=execution_.invocation;
    return clear;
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
    if((dropMode&&crossing.completed>=dropLimit)||run.departed
        ||(repeatMode&&execution_.commandNumber<=crossing.command.finishedThrough))return;
    ShadowGuard guard;
    try
    {
        auto bound=[&]{return Current()&&Selected().Bound(tickets_[entry],key_,execution_);};
        if(!bound())return;
        // AirMove calls TryPlayerMove, which sweeps the current BBox. A
        // downward ground helper or step retry must not grant a crossing.
        const bool dropSweep=dropMode&&T::DropMove(site,ray_,data_[20]);
        const bool approaching=!run.checked&&(dropSweep||(autoMode&&T::AirApproach(site,ray_,data_[20])));
        const bool inAirLane=autoMode&&run.checked&&T::AirHull(run.lane,site,ray_,data_[20]);
        bool airMove=false;
        if((dropSweep||approaching||inAirLane)&&previous_&&previous_->kind_==Kind::PlayerBBox
            &&previous_->data_[6]==T::kMask&&previous_->data_[7]==8
            &&((site==Q::Site::BBoxList&&data_[22])||site==Q::Site::BBoxDirect))
        {
            const auto& origin=movement->move_->GetAbsOrigin();
            const float vz=movement->move_->m_vecVelocity.z;
            // After a head contact the host can retry horizontally. Require
            // the current feet and velocity, never a raised step probe.
            airMove=(vz*ray_.delta[2]>0||(!vz&&!ray_.delta[2]&&(approaching||origin.z>run.lane.floor+.125f)))
                &&std::fabs(ray_.start[0]-origin.x)<.01f&&std::fabs(ray_.start[1]-origin.y)<.01f
                &&std::fabs(ray_.start[2]+ray_.offset[2]-origin.z)<.01f;
        }
        if(dropMode&&!run.checked&&std::fabs(ray_.start[0]-frame.center.x)<4
            &&std::fabs(ray_.start[1]-frame.center.y)<4&&run.airContacts<6)
        {
            ++run.airContacts;
            fprintf(log,"{\"type\":\"drop-contact\",\"domain\":%u,\"cmd\":%d,\"site\":\"%s\","
                "\"feet\":%.9g,\"dz\":%.9g,\"vz\":%.9g,\"mask\":%u,\"airMove\":%u,"
                "\"fraction\":%.9g,\"normalZ\":%.9g,\"solid\":%u}\n",
                d,execution_.commandNumber,Q::SiteName(site),ray_.start[2]+ray_.offset[2],ray_.delta[2],
                movement->move_->m_vecVelocity.z,data_[20],unsigned(airMove),trace_.fraction,trace_.normal[2],unsigned(trace_.startsolid));
        }
        if(!run.checked)
        {
            if((crossMode&&crossing.declined)||(postureMode&&ray_.extents[2]!=27.5f)
                ||!previous_)return;
            if(dropMode?!airMove:approaching?(!airMove||trace_.startsolid||trace_.allsolid||trace_.normal[2])
                          :(previous_->kind_!=Kind::WalkMove||!data_[22]))return;
            auto open=[&](unsigned side){
                const auto& dir=directions[side];
                const auto& a=input->sides[side].calibration.collision;
                const auto& b=input->sides[1-side].calibration.collision;
                if(dropMode)return T::OpenDrop(a,b,site,ray_,trace_,data_[20],run.lane,run.exit);
                Q::Trace landing{};
                if(approaching)
                {
                    // Only query below a real approach to this opening. A
                    // native jump uses a 55-high box and can rise 57 units.
                    EProbe::Sample sample;
                    if(EProbe::Select(a,b,ray_,sample,floorMode,dir.trialWidth,true,T::kWallApproach)!=EProbe::Site::Entrance)
                        return false;
                    auto down=ray_;
                    down.delta[0]=down.delta[1]=0;down.delta[2]=-64;
                    if(!Oracle(d,down,T::kMask,landing,S::TraceType::WorldOnly)||!bound())
                    {Fault("air-support-query");return false;}
                }
                double blockedOffset=0;
                const double height=autoMode?(std::min)(dir.trialHeight,dir.exitHeight):dir.trialHeight;
                const bool fits=T::Open(a,b,dir.trialWidth,height,site,ray_,trace_,data_[20],
                    run.lane,floorMode,dir.sideLimit,&blockedOffset,approaching?&landing:nullptr,autoMode);
                if(approaching&&run.airContacts<24&&run.lastAirContact!=execution_.commandNumber)
                {
                    ++run.airContacts;run.lastAirContact=execution_.commandNumber;
                    fprintf(log,"{\"type\":\"air-wall\",\"domain\":%u,\"cmd\":%d,\"entry\":%u,\"site\":\"%s\","
                        "\"halfHeight\":%.1f,\"dz\":%.8g,\"contactFeet\":%.9g,\"support\":%.9g,"
                        "\"supportFraction\":%.8g,\"fits\":%u}\n",
                        d,execution_.commandNumber,side,Q::SiteName(site),ray_.extents[2],ray_.delta[2],
                        ray_.start[2]+ray_.offset[2]+ray_.delta[2]*trace_.fraction,
                        landing.end[2],landing.fraction,unsigned(fits));
                }
                if(autoMode&&blockedOffset!=0&&!run.edgeReported[side])
                {
                    run.edgeReported[side]=true;
                    fprintf(log,"{\"type\":\"entry-edge\",\"entry\":%u,\"domain\":%u,\"cmd\":%d,"
                        "\"offset\":%.6g,\"limit\":%.6g,\"wallFraction\":%.8g}\n",
                        side,d,execution_.commandNumber,blockedOffset,dir.sideLimit,trace_.fraction);
                }
                return fits;
            };
            // Only a fresh inward player sweep can select a different entrance.
            // The other domain may still be approaching or clearing this pair.
            if(!open(entry))
            {
                if(fault||!autoMode||DirectionLocked())return;
                const unsigned other=1-entry;
                if(!directions[other].Bound(tickets_[other],key_,execution_)||!open(other))return;
                entry=other;
            }
            auto& dir=Selected();
            // Reuse only static clearance in this immutable owner generation.
            // All dynamic contacts and reference traces below are fresh.
            if(crossMode&&!dropMode)T::Through(run.lane,input->sides[1-entry].calibration.collision,run.exit);
            if(postureMode)
            {
                run.crouchStop=run.lane;
                run.crouchStop.stop=T::kPostureStop;
            }
            run.lastWalkHalfHeight=ray_.extents[2];
            run.checked=true;run.entered=run.held=run.returned=false;
            const auto queryBegin=Clock::now();
            if(crossMode)frameTiming.opened=execution_.commandNumber;
            auto& cached=dir.clearCorridors[d];
            const auto& corridor=run.lane.clearance;
            const bool reuse=(autoMode||dropMode)&&cached&&!std::memcmp(&*cached,&corridor,sizeof(corridor))
                &&dir.owner->Current(dir.queryBinding,PortalProductionSource::InputCurrent);
            S::Result g;
            if(!reuse)
            {
                const auto call=Call(key_,execution_,R::Kind::AuxiliaryHull,corridor,T::kMask);
                g=dir.owner->Static(*dir.gate,tickets_[entry],call,Callbacks(),PortalProductionSource::InputCurrent);
            }
            const auto queryUs=Micros(queryBegin,Clock::now());
            if(dir.owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");return;}
            if(!bound()){Fault("corridor-binding-lost");return;}
            const bool valid=g.status==S::Status::CompleteStatic&&g.remoteRelevant;
            const bool clear=reuse||(valid&&g.selected==UINT32_MAX&&g.trace.fraction==1&&!g.trace.startsolid&&!g.trace.allsolid&&!g.trace.entity);
            if((autoMode||dropMode)&&!reuse&&clear)cached=corridor;
            const auto* hit=g.selected<dir.exitItems.size()?&dir.exitItems[g.selected]:nullptr;
            // The full aperture corridor can touch a side wall even though
            // the actual 32-unit player fits. Only refine a known exit brush.
            run.refine=floorMode&&valid&&hit&&hit->group==H::Remote&&hit->kind==S::Kind::Brush
                &&g.trace.entity==worlds[d]&&(g.trace.fraction<1||g.trace.startsolid||g.trace.allsolid);
            run.routeRadius=0;run.routeClear=false;
            run.ready=clear||run.refine;
            fprintf(log,"{\"type\":\"entry-open\",\"entry\":%u,\"domain\":%u,\"cmd\":%d,\"epoch\":%u,"
                "\"depth\":%.9g,\"normalStep\":%.9g,"
                "\"offset\":%.6g,\"lateralDelta\":%.6g,\"limit\":%.6g,\"playerHalfHeight\":%.1f,\"queryUs\":%llu,"
                "\"clear\":%u,\"queries\":%u,\"fraction\":%.9g,\"selected\":%u,\"refine\":%u,\"source\":%u,\"reason\":",
                entry,d,execution_.commandNumber,trialEpoch,run.lane.Depth(ray_.start)-(dropMode?T::kStandingHalf:0),-run.lane.sign*ray_.delta[run.lane.axis],
                run.lane.Side(ray_.start),dropMode?0.f:ray_.delta[1-run.lane.axis],dropMode?T::kDropMargin:dir.sideLimit,
                run.lastWalkHalfHeight,queryUs,unsigned(clear),g.queries,g.trace.fraction,g.selected,
                unsigned(run.refine),hit?hit->source:UINT32_MAX);
            C::String(log,reuse?"same-static-corridor":g.reason);fputs("}\n",log);
            if(!run.ready){Fault("standing-corridor-not-clear");return;}
            if(!reuse)++complete;
        }
        // Keep the original scene coordinates for both room checks. On a
        // return, the linked room becomes the source of the next movement.
        const bool linked=run.InLinkedRoom(movement->before_);
        const bool leaving=linked!=crossing.reversed;
        const auto& room=linked?run.exit:run.lane;
        const bool inward=ray_.delta[room.axis]*room.sign<0;
        const bool returning=leaving&&(inward||run.advance==execution_.invocation)
            &&CanReturn(execution_.commandNumber);
        const float stop=crossing.declined||(leaving&&!returning)?0.f:run.lane.stop;
        std::optional<T::Lane> adjusted;
        if(crossMode&&room.stop!=stop)
        {
            adjusted=room;
            adjusted->stop=stop;
        }
        const bool staged=postureMode&&!leaving&&!crossing.declined&&previous_->kind_==Kind::WalkMove
            &&T::CrouchApproach(run.lane,site,ray_,data_[20]);
        const auto& lane=adjusted?*adjusted:staged?run.crouchStop:room;
        if(!run.ready)return;
        T::RimHit rim;
        const bool sliding=autoMode&&(airMove||(previous_->kind_==Kind::WalkMove&&data_[22]))
            &&T::ClipRim(lane,site,ray_,data_[20],rim);
        const auto& path=sliding?rim.prefix:ray_;
        Q::Ray support;
        const float firstContact=approaching&&ray_.delta[2]<0?trace_.fraction:0.f;
        if(dropMode&&path.delta[2]<-T::kShortStep&&!airMove)return;
        if(!T::Reference(lane,site,path,data_[20],support,firstContact))return;
        MovementTimer queryTimer(crossMode,frameTiming.queryUs[d]);
        if(!LocalStandingHost()){Fault("local-host-or-proxy-changed");return;}
        float from[3]{},to[3]{};
        for(unsigned i=0;i<3;++i)
        {
            from[i]=ray_.start[i]+ray_.offset[i];
            to[i]=from[i]+path.delta[i];
            // The room-side prefix is already clear in the native trace.
            // Only the part overlapping the wall needs both room queries.
            from[i]+=path.delta[i]*firstContact;
        }
        // CategorizePosition removes four units from the bottom. PlayerBox
        // uses the full current hull, so restore its feet for the room check.
        if(lane.FullMotion()&&(ray_.extents[2]==25.5f||ray_.extents[2]==33.5f))
        {
            from[2]-=4;
            to[2]-=4;
        }
        if(!RouteClear(linked,from,to)||!ClearOfEntities(d,execution_.commandNumber,run,bound,linked,false,from,to))return;
        // At most one extra scene sweep per execution. All other movement
        // still uses fresh entity checks and the live support trace below.
        const unsigned side=linked?1u:0u;
        Q::Ray sceneRay{};
        const bool floorCheck=floorMode&&data_[20]==T::kMask&&run.floorInvocation!=execution_.invocation
            &&T::FloorRay(run.lane,run.exit,linked,site,ray_,sceneRay)
            &&run.floorWindows[entry][side][ray_.extents[2]==25.5f||ray_.extents[2]==27.5f].Take(site);
        S::Result floor;
        std::uint64_t floorUs=0;
        if(floorCheck)
        {
            run.floorInvocation=execution_.invocation;
            ++run.floorCalls[side];
            const auto begin=Clock::now();
            const auto kind=(site==Q::Site::BBoxList||site==Q::Site::BBoxDirect)
                ?R::Kind::PlayerBBox:R::Kind::AuxiliaryHull;
            const auto call=Call(key_,execution_,kind,sceneRay,data_[20]);
            const auto& dir=Selected();
            floor=dir.owner->Static(*dir.gate,tickets_[entry],call,Callbacks(),PortalProductionSource::InputCurrent);
            floorUs=Micros(begin,Clock::now());
            if(dir.owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");return;}
            if(!bound()||!Identity(d,worlds[d],worldHandles[d])){Fault("floor-binding-lost");return;}
        }
        Q::Trace contact,answer;
        if(!Oracle(d,support,data_[20],contact,S::TraceType::WorldOnly)||!bound())
        {Fault("entry-reference-query");return;}
        if(!T::Resolve(lane,path,contact,worlds[d],answer))
        {
            // Retain the native answer. Distinguish a look-ahead outside the
            // lane from a mismatched room-side support trace (ssv1 2326).
            if(++run.unresolved<=2)
            {
                const float shift=lane.Shift(path);
                fprintf(log,"{\"type\":\"entry-declined\",\"domain\":%u,\"cmd\":%d,\"site\":\"%s\","
                    "\"fraction\":%.9g,\"solid\":%u,\"depth\":%.9g,\"step\":%.9g,\"stop\":%.9g,\"shift\":%.9g,"
                    "\"feet\":%.9g,\"dz\":%.9g,\"floor\":%.9g,\"endDepth\":%.9g,\"endZ\":%.9g}\n",
                    d,execution_.commandNumber,Q::SiteName(site),contact.fraction,unsigned(contact.startsolid),
                    lane.Depth(path.start),lane.sign*path.delta[lane.axis],lane.stop,shift,
                    path.start[2]+path.offset[2],path.delta[2],lane.floor,lane.Depth(contact.end)-shift,contact.end[2]);
            }
            return;
        }
        if(sliding)
        {
            Q::Trace face;
            if(!Oracle(d,rim.wall,data_[20],face,S::TraceType::WorldOnly)||!bound()
                ||!Identity(d,worlds[d],worldHandles[d])){Fault("rim-wall-query");return;}
            const bool used=T::BindRim(lane,rim,face,worlds[d],answer);
            if(run.rimSamples[side]<12)
            {
                ++run.rimSamples[side];
                fprintf(log,"{\"type\":\"rim-contact\",\"domain\":%u,\"cmd\":%d,\"entry\":%u,\"epoch\":%u,"
                    "\"leaving\":%u,\"used\":%u,\"top\":%u,\"rise\":%.6g,\"depth\":%.9g,\"from\":%.9g,\"wish\":%.9g,"
                    "\"side\":%.9g,\"fraction\":%.8g,\"faceDepth\":%.9g,\"wallNormal\":%.6g}\n",
                    d,execution_.commandNumber,entry^unsigned(crossing.reversed),trialEpoch,unsigned(leaving),unsigned(used),unsigned(rim.top),from[2]-lane.floor,
                    lane.Depth(from),lane.Side(from),lane.Side(from)+ray_.delta[1-lane.axis],
                    lane.Side(answer.end),rim.fraction,lane.Depth(face.end),face.normal[lane.axis]);
            }
            if(!used){++run.unresolved;return;}
        }
        const char* kept=floorCheck?ApplyFloor(d,ray_,sceneRay,floor,answer):nullptr;
        if(floorCheck&&(!bound()||!Identity(d,worlds[d],worldHandles[d]))){Fault("floor-world-changed");return;}
        // This callback only supplies the current result. The movement owner
        // decides whether the final origin actually crossed the plane.
        if(std::memcmp(result,&trace_,sizeof(trace_))||std::memcmp(raySource_,&ray_,sizeof(ray_)))
        {Fault("entry-original-changed");return;}
        std::memcpy(result,&answer,sizeof(answer));++records;++run.sites[unsigned(site)];
        if(postureMode&&!leaving)
        {
            if(staged&&answer.fraction<1&&!run.firstStop)run.firstStop=execution_.invocation;
            // One movement, including the host's optional step up, retry
            // and step down. Do not infer an accepted step from a retry.
            if(run.firstStop==execution_.invocation&&run.stopRays<12)
            {
                ++run.stopRays;
                fprintf(log,"{\"type\":\"posture-ray\",\"domain\":%u,\"cmd\":%d,\"invocation\":%llu,"
                    "\"site\":\"%s\",\"staged\":%u,\"halfHeight\":%.1f,\"rise\":%.7g,\"dz\":%.7g,"
                    "\"before\":%.9g,\"after\":%.9g,\"fraction\":%.9g}\n",
                    d,execution_.commandNumber,execution_.invocation,Q::SiteName(site),unsigned(staged),
                    ray_.extents[2],answer.start[2]-lane.floor,ray_.delta[2],
                    lane.Depth(answer.start),lane.Depth(answer.end),answer.fraction);
            }
        }
        if(floorMode&&!ray_.swept&&(site==Q::Site::Position||site==Q::Site::UtilityHull)
            &&run.sites[unsigned(site)]<=4)
            fprintf(log,"{\"type\":\"stationary-hull\",\"domain\":%u,\"cmd\":%d,\"epoch\":%u,"
                "\"site\":\"%s\",\"side\":%u,\"halfHeight\":%.1f,\"depth\":%.9g,\"feet\":%.9g}\n",
                d,execution_.commandNumber,trialEpoch,Q::SiteName(site),side,ray_.extents[2],
                lane.Depth(answer.start),answer.start[2]);
        if(floorCheck)
        {
            if(!kept)++run.floorUses[side];
            const auto& exitItems=Selected().exitItems;
            const auto* item=floor.selected<exitItems.size()?&exitItems[floor.selected]:nullptr;
            fprintf(log,"{\"type\":\"floor-result\",\"domain\":%u,\"epoch\":%u,\"cmd\":%d,\"side\":%u,"
                "\"site\":\"%s\",\"used\":%u,\"reason\":",d,trialEpoch,execution_.commandNumber,
                side,Q::SiteName(site),unsigned(!kept));
            C::String(log,kept?kept:"static-brush");
            fprintf(log,",\"queryUs\":%llu,\"queries\":%u,\"remoteRelevant\":%u,\"group\":%u,\"source\":%u,"
                "\"mask\":%u,\"halfHeight\":%.4f,\"deltaZ\":%.5f,\"faceZ\":%.6g,\"nativeZ\":%.6g,"
                "\"faceFraction\":%.8g,\"nativeFraction\":%.8g,\"writtenFraction\":%.8g,\"writtenZ\":%.8g,"
                "\"nativeProps\":%u,\"faceProps\":%u,\"worldHandle\":%u,\"surface\":",
                floorUs,floor.queries,unsigned(floor.remoteRelevant),item?unsigned(item->group):UINT32_MAX,
                item?item->source:UINT32_MAX,data_[20],ray_.extents[2],ray_.delta[2],floor.trace.distance,contact.distance,
                floor.trace.fraction,contact.fraction,answer.fraction,answer.end[2],
                unsigned(contact.surfaceProps),unsigned(floor.trace.surfaceProps),worldHandles[d]);
            C::String(log,floor.surfaceName.c_str());fputs("}\n",log);
        }
        const bool walk=!dropMode&&site==Q::Site::HullList&&previous_->kind_==Kind::WalkMove
            &&data_[22]&&data_[20]==T::kMask&&T::WalkHull(lane,ray_);
        if(crossMode&&(walk||(airMove&&lane.FullMotion())))
        {
            if(airMove&&ray_.delta[2]>0&&run.riseSamples<8)
            {
                ++run.riseSamples;
                fprintf(log,"{\"type\":\"rise-step\",\"domain\":%u,\"cmd\":%d,\"side\":%u,"
                    "\"depth\":%.9g,\"endDepth\":%.9g,\"feet\":%.9g,\"endFeet\":%.9g,\"halfHeight\":%.1f}\n",
                    d,execution_.commandNumber,side,lane.Depth(answer.start),lane.Depth(answer.end),
                    answer.start[2],answer.end[2],ray_.extents[2]);
            }
            if(airMove&&ray_.delta[2]<0&&run.descentSamples<8)
            {
                ++run.descentSamples;
                fprintf(log,"{\"type\":\"descent-step\",\"domain\":%u,\"cmd\":%d,\"side\":%u,"
                    "\"depth\":%.9g,\"endDepth\":%.9g,\"feet\":%.9g,\"endFeet\":%.9g,\"floor\":%.9g,\"fraction\":%.9g}\n",
                    d,execution_.commandNumber,side,lane.Depth(answer.start),lane.Depth(answer.end),
                    answer.start[2],answer.end[2],lane.floor,answer.fraction);
            }
            if(run.lastWalkHalfHeight!=ray_.extents[2])
            {
                if(++run.stanceChanges<=8)
                    fprintf(log,"{\"type\":\"stance-change\",\"domain\":%u,\"cmd\":%d,\"epoch\":%u,"
                        "\"side\":%u,\"fromHalf\":%.1f,\"toHalf\":%.1f,\"depth\":%.9g,\"feet\":%.9g}\n",
                        d,execution_.commandNumber,trialEpoch,side,run.lastWalkHalfHeight,ray_.extents[2],
                        lane.Depth(answer.start),answer.start[2]);
                run.lastWalkHalfHeight=ray_.extents[2];
            }
            if(lane.stop<0&&!staged&&!crossing.declined&&lane.Depth(answer.end)<0&&lane.Depth(answer.start)>=0)
            {
                run.advance=execution_.invocation;
                run.advanceHalfHeight=ray_.extents[2];
            }
        }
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
        MovementTimer completeTimer(crossMode,frameTiming.completeUs[d]);
        if(!run.checked||!run.ready||run.departed||(repeatMode&&execution_.commandNumber<=crossing.command.finishedThrough))return;
        float after[3]{};
        const auto* globals=I::PlayerInfoManager?I::PlayerInfoManager->GetGlobalVars():nullptr;
        if(!globals||!N::Copy(&move_->m_vecAbsOrigin,after,12)){Fault("movement-read-failed");return;}
        const bool linked=run.InLinkedRoom(before_);
        const bool leaving=linked!=crossing.reversed;
        const bool returning=leaving&&run.advance==execution_.invocation;
        const auto& lane=linked?run.exit:run.lane;
        const auto start=lane.Depth(before_),end=lane.Depth(after);
        const int tick=globals->tickcount;
        const float stop=leaving&&!returning?0.f:run.lane.stop;
        if(!std::isfinite(end)||end<stop-.25){Fault("entry-depth-invalid");return;}
        ++run.moves;
        if(crossMode&&(!leaving||returning)&&end<0)
        {
            ShadowGuard guard;
            auto bound=[&]{return Current()&&Selected().Bound(tickets_[entry],key_,execution_);};
            const int cmd=execution_.commandNumber;
            frameTiming.crossed=cmd;
            const auto crossBegin=Clock::now();
            const auto initialVelocity=move_->m_vecVelocity;
            const auto initialAngles=move_->m_vecViewAngles;
            auto source=lane;
            source.stop=run.lane.stop;
            const auto& destination=linked?run.lane:run.exit;
            const bool approved=run.advance==execution_.invocation&&(!returning||CanReturn(cmd))
                &&T::Crosses(source,before_,after,run.advanceHalfHeight)
                &&bound()&&LocalStandingHost()&&RouteClear(linked,before_,after)
                &&ClearOfEntities(d,cmd,run,bound,linked,true,before_,after);
            // Both walking and airborne wall crossings have a rendered entry.
            const unsigned actualEntry=entry^unsigned(linked);
            const auto standingEntry=!repeatMode&&!dropMode?PortalTransitionSide::None:
                actualEntry==0?PortalTransitionSide::Blue:PortalTransitionSide::Orange;
            const int prior=crossing.command.server;
            const auto action=approved?crossing.Apply(d==1,cmd,trialEpoch+unsigned(returning),
                reinterpret_cast<C_TerrorPlayer*>(players[2]),source,destination,*move_,standingEntry,returning):T::Action::Decline;
            const auto crossUs=Micros(crossBegin,Clock::now());
            if(returning&&action!=T::Action::Decline)
            {
                // One domain starts the return. Its peer and replays use
                // the same epoch and direction without a second handoff.
                fprintf(log,"{\"type\":\"passage-return\",\"epoch\":%u,\"number\":%u,\"previousCmd\":%d,"
                    "\"cmd\":%d,\"entry\":%u,\"depth\":%.9g}\n",
                    trialEpoch,crossing.completed,prior,cmd,actualEntry,start);
                ++trialEpoch;
                frameTiming.tail=frameTiming.exitSteps=frameTiming.nearSample=0;
                passage[1].exitSeen=passage[2].exitSeen=false;
            }
            // A fast sweep can open and cross in one command. There may be
            // no earlier inside step to arm near clipping and count the visit.
            if(action!=T::Action::Decline&&!run.entered)
            {run.entered=true;run.firstTick=tick;++run.visits;}
            bool heldAfterCommit=false;
            if(action==T::Action::Decline&&bound()&&start>=0&&start<=lane.StepLimit()+.001&&LocalStandingHost())
            {
                crossing.CancelStep(lane,before_,*move_);
                heldAfterCommit=crossing.committed;
                if(!heldAfterCommit)
                {
                    reason="cross-declined-back-out";
                    U::LogWarning("[PortalEntry] Crossing declined. Back out of the entrance and stop the trial.\n");
                }
            }
            const auto& mapped=move_->GetAbsOrigin();
            const auto& velocity=move_->m_vecVelocity;
            const float dest[]={mapped.x,mapped.y,mapped.z};
            // A fast drop can already have its entire hull clear of the exit.
            // The frame boundary still waits for clearance in both domains.
            if(dropMode&&(action==T::Action::Commit||action==T::Action::Predict)
                &&destination.Depth(dest)>=destination.ClearanceDepth())
            {
                run.exitSeen=run.departed=true;
                run.exitCmd=cmd;
            }
            MovementTimer logTimer(d==2,frameTiming.clientCrossLogUs);
            fprintf(log,"{\"type\":\"cross\",\"epoch\":%u,\"crossUs\":%llu,\"commitUs\":%llu,"
                "\"entry\":%u,\"domain\":%u,\"cmd\":%d,\"tick\":%d,\"invocation\":%llu,\"pass\":%u,"
                "\"approvedSweep\":%u,\"action\":\"%s\",\"from\":%.9g,\"to\":%.9g,\"origin\":[%.9g,%.9g,%.9g],"
                "\"result\":[%.9g,%.9g,%.9g],\"velocityIn\":[%.9g,%.9g,%.9g],\"velocityOut\":[%.9g,%.9g,%.9g],"
                "\"yawIn\":%.9g,\"yawOut\":%.9g,\"pitchIn\":%.9g,\"pitchOut\":%.9g,\"rollOut\":%.9g,\"eyePublished\":%u}\n",
                trialEpoch,crossUs,action==T::Action::Commit?crossing.commitMicros:0ull,
                actualEntry,d,cmd,tick,execution_.invocation,execution_.predictionPass,unsigned(run.advance==execution_.invocation),
                action==T::Action::Commit?"commit":action==T::Action::Predict?"predict":action==T::Action::Replay?"replay":
                    heldAfterCommit?"held-after-commit":"decline",
                start,end,after[0],after[1],after[2],dest[0],dest[1],dest[2],initialVelocity.x,initialVelocity.y,initialVelocity.z,
                velocity.x,velocity.y,velocity.z,initialAngles.y,move_->m_vecViewAngles.y,
                initialAngles.x,move_->m_vecViewAngles.x,move_->m_vecViewAngles.z,unsigned(crossing.eye));
            if(!MovementLogGood(action==T::Action::Decline))Fault("entry-log-failed");
            if(action==T::Action::Decline&&!heldAfterCommit&&!crossing.declined&&!fault)Fault("cross-declined");
            return;
        }
        if(leaving)
        {
            if(d==1&&frameTiming.exitSteps<4){frameTiming.egress=execution_.commandNumber;++frameTiming.exitSteps;}
            const bool first=!run.exitSeen;
            // After the trailing face clears the wall the player can reverse
            // or jump again. Still wait for both domains before rearming.
            run.exitSeen=true;
            run.departed=dropMode?end>=lane.ClearanceDepth():end>24||(autoMode&&(end>=T::kRadius+.125
                ||(end>=T::kRadius&&std::fabs(lane.Side(after))>lane.sideLimit)));
            if(run.departed)run.exitCmd=execution_.commandNumber;
            if(d==1&&floorMode&&(first||run.departed)&&!LocalStandingHost(first?"next-move":"clear"))
            {Fault("local-host-or-proxy-changed");return;}
            if(first||run.departed||run.moves<=20)
            {
                fprintf(log,"{\"type\":\"egress\",\"domain\":%u,\"cmd\":%d,\"tick\":%d,\"before\":%.9g,\"after\":%.9g,"
                    "\"side\":%.9g,\"feet\":%.9g,\"yaw\":%.9g,\"clear\":%u,\"serverFrame\":%d,\"outSpeed\":%.9g}\n",
                    d,execution_.commandNumber,tick,start,end,lane.Side(after),after[2],move_->m_vecViewAngles.y,
                    unsigned(run.departed),globals->framecount,lane.sign*move_->m_vecVelocity[lane.axis]);
                if(!MovementLogGood())Fault("entry-log-failed");
            }
            return;
        }
        const bool inside=end<15.75;
        const bool first=inside&&!run.entered;
        if(first){run.entered=true;run.firstTick=tick;++run.visits;}
        const bool held=inside&&start<15.75&&tick>run.firstTick&&!run.held;
        if(held)run.held=true;
        if(!dropMode&&end>24){run.returned=run.entered;run.checked=false;}
        if(end<run.minimum)run.minimum=end;
        if(first||held||run.returned||run.moves<=12||(run.moves%15==0&&run.moves<=450))
        {
            fprintf(log,"{\"type\":\"movement\",\"domain\":%u,\"cmd\":%d,\"tick\":%d,\"invocation\":%llu,\"before\":%.9g,\"after\":%.9g,\"side\":%.9g,\"feet\":%.9g,\"changed\":%u,\"event\":\"%s\"}\n",
                d,execution_.commandNumber,tick,execution_.invocation,start,end,run.lane.Side(after),after[2],run.changed,
                first?"inside":held?"later-tick-inside":run.returned?"outside":"sample");
            if(!MovementLogGood(run.returned))Fault("entry-log-failed");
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
        try{ObserveExit(side,key_,execution_,tickets_[entry],ray_,data_[20],trace_,raySource_,traceSource_);}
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
    const auto& dir=Selected();
    const auto call=Call(key_,execution_,routed,queryRay,mask);const auto callbacks=Callbacks();
    shadow=true;
    try
    {
        if(engineRay)
        {
            const auto result=dir.owner->Static(*dir.gate,tickets_[entry],call,callbacks,PortalProductionSource::InputCurrent);Output(result,"static");
            if(result.status==S::Status::CompleteStatic)++complete;else ++unavailable;
            if(dir.owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");}
            Q::Trace oracle;const bool ok=!poisoned&&Current()&&Oracle(d,queryRay,mask,oracle);
            fprintf(log,"{\"type\":\"canonical-original\",\"sequence\":%u,\"ok\":%s,\"trace\":",records,ok?"true":"false");C::Words(log,&oracle,21);fputs("}\n",log);
            if(!ok&&!fault){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("original-oracle-failed");}
        }
        else
        {
            V::Result result;
            if(kind_==Kind::Ground)result=dir.owner->Ground(*dir.gate,tickets_[entry],call,callbacks,ground,PortalProductionSource::InputCurrent);
            else
            {
                unsigned seen=0;
                result=dir.owner->Position(*dir.gate,tickets_[entry],call,callbacks,position,[&](Word& out){if(seen>=2)return false;out=masks_[seen++];return true;},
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
    if(dir.owner->RestartRequired()){poisoned=true;PortalProductionSource::ReportNativeFailure();Fault("owner-poisoned");}
    if(!Flush())Fault("result-save-failed");
    const auto sampleFinished=Clock::now();const auto sampleMicros=Micros(sampleBegin,sampleFinished);
    budget.CompleteSample(GetTickCount()-started,sampleMicros);
    // The next request's durable seal or Finish saves this timing row. Avoid a
    // third synchronous commit merely to measure the preceding two commits.
    fprintf(log,"{\"type\":\"timing\",\"sequence\":%u,\"frame\":%llu,\"sampleAtMs\":%u,\"sampleFinishedAtMs\":%u,\"inputSaveMicros\":%llu,\"queryAndOutputMicros\":%llu,\"preserveAndSaveMicros\":%llu,\"totalMicros\":%llu,\"slowSample\":%s}\n",records-1,budget.frame,sampleAtMs,budget.lastCompleted,Micros(sampleBegin,inputSaved),Micros(inputSaved,queryFinished),Micros(queryFinished,sampleFinished),sampleMicros,budget.slowSample?"true":"false");
}

bool Active(){return active.load(std::memory_order_acquire)&&OnThread();}
bool Busy(){return busy.load(std::memory_order_acquire);}
float MainViewNearClip(const CViewSetup& view)
{
    if(!Active()||(!floorMode&&!dropMode)||view.m_bOrtho||!input)return view.zNear;
    // Movement may have committed while the rendered eye is still in the
    // entrance room. On a backwards crossing the exit faces the eye next.
    const auto entered=[](const Passage& p){return p.checked&&p.ready&&p.entered;};
    const auto& run=entered(passage[2])?passage[2]:passage[1];
    // The hull may have cleared the ceiling and rearmed before the
    // rendered eye crosses the floor. Keep only its near-plane adjustment.
    const bool previousDrop=dropMode&&crossing.completed&&!run.checked&&run.ready&&run.lane.Drop();
    if(!entered(run)&&!previousDrop)return view.zNear;
    Vector forward;
    U::Math.AngleVectors(view.angles,&forward,nullptr,nullptr);
    const auto& eye=view.origin;
    float depth=0;
    const auto clipAt=[&](unsigned side,const T::Lane& wall,double height){
        return T::WallNearClip(wall,input->sides[side].calibration.render,
            {eye.x,eye.y,eye.z},{forward.x,forward.y,forward.z},height,view.zNear,depth);
    };
    float clip=clipAt(entry,run.lane,Selected().trialHeight);
    const bool atExit=!(clip<view.zNear)&&(crossing.committed||crossing.command.client);
    if(atExit)clip=clipAt(1-entry,run.exit,Selected().exitHeight);
    if(!(clip<view.zNear)||!Current())return view.zNear;
    // One record per depth range, also when moving away from the face.
    const unsigned sample=1u<<((atExit?3:0)+(depth<=1?2:depth<=6?1:0));
    if(log&&!(sample&frameTiming.nearSample))
    {
        frameTiming.nearSample|=sample;
        fprintf(log,"{\"type\":\"view-near\",\"epoch\":%u,\"frame\":%d,\"eye\":[%.9g,%.9g,%.9g],"
            "\"depth\":%.9g,\"original\":%.9g,\"applied\":%.9g,\"committed\":%u,\"wall\":%u,\"exit\":%u}\n",
            trialEpoch-unsigned(previousDrop),I::GlobalVars?I::GlobalVars->framecount:-1,eye.x,eye.y,eye.z,
            depth,view.zNear,clip,unsigned(previousDrop||crossing.committed),atExit?1-entry:entry,unsigned(atExit));
    }
    return clip;
}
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
void EntryCommand(const char* action,const char* side)
{
    if(!std::strcmp(action,"start"))mailbox.Request(7);
    else if(!std::strcmp(action,"cross"))mailbox.Request(9);
    else if(!std::strcmp(action,"repeat"))mailbox.Request(10);
    else if(!std::strcmp(action,"contact"))mailbox.Request(11);
    else if(!std::strcmp(action,"floor"))mailbox.Request(!std::strcmp(side,"auto")?15:!std::strcmp(side,"orange")?14:12);
    else if(!std::strcmp(action,"posture"))mailbox.Request(13);
    else if(!std::strcmp(action,"setup"))mailbox.Request(!std::strcmp(side,"turn")?20:
        !std::strcmp(side,"cap")?19:!std::strcmp(side,"drop")?17:16);
    else if(!std::strcmp(action,"stop"))mailbox.Request(8);
    else if(!std::strcmp(action,"status"))mailbox.Request(4);
    else U::LogInfo("[PortalEntry] usage: portal_entry_trial <start|cross|repeat|contact|posture> blue; / floor <blue|orange|auto>; / status / stop\n");
}
void Frame()
{
    if(Active()&&crossMode&&log)frameTiming.Next();
    budget.NextFrame();
    auto action=mailbox.TakeAction();
    if(action)setupSince.reset();
    if((action==16||action==17||action==19||action==20)&&!busy)
    {
        setupSince=GetTickCount();
        if(floorWallReady.GetInt())floorWallReady.SetValue(0);
        setupTrial=action==20?Trial::FloorToWall:action==19?Trial::Cap:action==17?Trial::Drop:Trial::Auto;
        U::LogInfo("[PortalEntry] Waiting for both visible models and the source snapshot.\n");
    }
    if(setupSince)
    {
        if(busy||GetTickCount()-*setupSince>=15000)
        {
            setupSince.reset();
            U::LogWarning("[PortalEntry] Setup stopped (%s). Check portal_source_probe status; before starting manually.\n",busy?"busy":"15s timeout");
        }
        else if(const auto ready=PortalProductionSource::AcquireInput(native))
        {
            setupSince.reset();
            const auto& a=ready->sides[0].calibration.collision.center;
            const auto& b=ready->sides[1].calibration.collision.center;
            if(setupTrial!=Trial::Auto)action=18; // Start checks both calibrated planes and the actual map.
            else if(ready->mapName=="maps/ssv1.bsp"&&std::fabs(a.x+534)<.125&&std::fabs(a.y+1520.96875)<.125
                &&std::fabs(b.x+780.96875)<.125&&std::fabs(b.y+1400)<.125
                &&std::fabs(a.z+65.96875)<.125&&std::fabs(b.z+65.96875)<.125)action=15;
            else U::LogWarning("[P5E] Calibrated wall pair changed. Trial not started.\n");
        }
    }
    if(action==3||(action==8&&entryMode)){if(busy)Finish("console");}
    else if(action==1||action==2||action==5||action==6||action==7||action==18||(action>=9&&action<=15))
    {
        const auto trial=action==7?Trial::Shallow:action==9?Trial::Once:action==10?Trial::Repeat:
            action==11?Trial::Contact:(action==12||action==14)?Trial::Floor:action==13?Trial::Posture:
            action==15?Trial::Auto:action==18?setupTrial:Trial::None;
        const unsigned side=action==2||action==6||action==14;
        try{Start(side,action==5||action==6,trial);}
        catch(...){Fault("preparation-exception");Finish(reason);}
    }
    if(active&&entryMode&&Current()&&!LocalStandingHost())Fault("local-host-or-proxy-changed");
    if(active&&crossMode&&Current()&&crossing.committed&&passage[1].departed&&passage[2].departed)
    {
        if(!repeatMode||crossing.declined)Finish(crossing.declined?"exited-with-decline":"both-exited");
        else if(!current&&!RearmPassage()){Fault("repeat-rearm-failed");Finish(reason);}
    }
    else if(active&&dropMode&&Current()&&crossing.completed>=dropLimit&&GetTickCount()-dropClearTime>=1200)
        Finish("drop-limit");
    else if(active&&crossMode&&Current()&&crossing.declined&&passage[1].returned&&passage[2].returned)
        Finish("cross-declined");
    // Contact trials also have a manual coordinate copy and optional script setup.
    else if(active&&entryMode&&Current()&&!passage[1].visits&&!passage[2].visits
        &&GetTickCount()-started>=(contactMode?90000u:30000u))
        Finish("no-entry-timeout");
    else if(active&&exitMode&&trials[1].sampled&&trials[2].sampled&&Current()&&!budget.slowSample)
        Finish("both-domains-observed");
    else if(active&&(!Current()||(!entryMode&&GetTickCount()-started>=30000)||budget.total>=B::kCapacity||budget.slowSample))
        Finish(fault?reason:!Current()?"input-or-identity-invalidated":budget.slowSample?"slow-sample":budget.total>=B::kCapacity?"capacity":"timeout");
    else if(stopGate.open&&fault&&!active&&!current)Finish(reason);
    if(active&&!exitMode&&!entryMode&&!current&&Selected().owner&&Current())
    {
        const auto begin=Clock::now();const auto preparationAt=GetTickCount()-started;
        const auto values=Selected().owner->PrepareValues(Selected().queryBinding,PortalProductionSource::InputCurrent,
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
        PrintContactPositions();
        if(floorMode)for(unsigned d=1;d<=2;++d)
        {
            const auto& p=passage[d];
            if(p.routeChecks)U::LogInfo("[PortalRoute] %s checked=%u blocked=%u clear=%u\n",
                d==1?"server":"client",p.routeChecks,p.routeBlocks,p.routeChecks-p.routeBlocks);
            U::LogInfo("[PortalFloor] %s entry=%u/%u exit=%u/%u (used/checked)\n",
                d==1?"server":"client",p.floorUses[0],p.floorCalls[0],p.floorUses[1],p.floorCalls[1]);
        }
        if(contactMode)U::LogInfo("[PortalContact] near=%u/%u blocked=%u/%u unknown=%u/%u (server/client)\n",
            passage[1].nearPasses,passage[2].nearPasses,passage[1].roomBlocks,passage[2].roomBlocks,
            passage[1].unknownRooms,passage[2].unknownRooms);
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
void LevelShutdown(){setupSince.reset();mailbox.Clear();if(busy&&OnThread())Finish("level-shutdown");}
}
