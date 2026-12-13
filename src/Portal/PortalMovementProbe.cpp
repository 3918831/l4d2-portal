#include "PortalMovementProbe.h"
#include "PortalMovementProbeFingerprint.h"
#include "PortalQueryComparison.h"
#include "PortalGroupProbe.h"
#include "PortalConsumerProbe.h"
#include "PortalPhysicsProbe.h"
#include "PortalPhysicsProbePolicy.h"
#include "PortalPlayerTeleport.h"
#include "PortalNativeFallProbe.h"
#include "PortalBspCollisionCarver.h"
#include "../SDK/SDK.h"
#include "../SDK/L4D2/Entities/C_TerrorPlayer.h"
#include "../Util/Logger/Logger.h"
#include <Windows.h>
#include <intrin.h>
#include <atomic>
#include <mutex>
#include <cstring>
#include <cstdio>
#include <cstddef>

namespace PortalMovementProbe
{
namespace
{
namespace P=PortalMovementProbePolicy;
namespace F=PortalMovementProbeFingerprint;
constexpr unsigned kCapacity=65536;
P::Recorder<kCapacity> g_capture;
std::mutex g_mutex;
std::atomic<Word> g_epoch{0},g_frame{0},g_contention{0},g_unscoped{0};
std::atomic<bool> g_pending{false};
std::atomic<bool> g_consumers{false};
thread_local P::Context g_context;
thread_local PortalQueryComparisonPolicy::QueryState g_queryState;
Word g_base[3]{},g_started=0;
constexpr unsigned kTargetCount=sizeof(F::targets)/sizeof(F::targets[0]);
static_assert(kTargetCount==3,"C03 detour/fingerprint table must stay aligned");
void* g_original[kTargetCount]{};
Word g_traceServer=0;
Word g_ground[3]{}; // Capture-local offsets; zero means unbound, never an entity-base read.
bool g_installed=false,g_installFailed=false;
char g_path[MAX_PATH]{};
const char* g_reason="none";
LONGLONG g_frequency=0;
Word Address(const void* p) { return reinterpret_cast<Word>(p); }
bool ReadMemory(const void* p,void* output,unsigned bytes)
{
    if(!p || !output || Address(p)>UINT32_MAX-bytes) return false;
    __try { std::memcpy(output,p,bytes); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
LONGLONG Now() { LARGE_INTEGER value{}; QueryPerformanceCounter(&value); return value.QuadPart; }
bool Movement(Kind kind) { return kind>=Kind::ProcessMovement && kind<=Kind::Categorize; }
bool Resolve(Word& client,Word& server)
{
    client=server=0;
    if(!I::EngineClient || !I::ClientEntityList || !I::EngineClient->IsInGame()) return false;
    auto* entity=I::ClientEntityList->GetClientEntity(I::EngineClient->GetLocalPlayer());
    client=Address(entity);
    server=Address(PortalPlayerTeleport::ResolveServerLocalPlayer(reinterpret_cast<C_TerrorPlayer*>(entity)));
    return client && server;
}
bool BspActive() { return G::PortalBspCollisionCarver.IsPhase1Enabled() || G::PortalBspCollisionCarver.IsCarvingActive(); }
void __fastcall EngineRay(void* self,void*,const void* ray,Word mask,void* filter,void* trace)
{
    PortalQueryComparisonPolicy::QueryGuard depth(g_queryState);
    Scope scope(Domain::None,Kind::EngineRay,self,_ReturnAddress());
    scope.Ray(ray,mask,filter);
    reinterpret_cast<void(__thiscall*)(void*,const void*,Word,void*,void*)>(g_original[0])(self,ray,mask,filter,trace);
    scope.Trace(trace,ray);
    if(g_queryState.ShouldCompare()) scope.Compare(ray,trace,self);
    scope.EntryResult(trace);
}
void __fastcall ServerProcess(void* self,void*,void* player,CMoveData* move)
{
    Scope scope(Domain::Server,Kind::ProcessMovement,self,_ReturnAddress(),nullptr,player,move);
    reinterpret_cast<void(__thiscall*)(void*,void*,CMoveData*)>(g_original[1])(self,player,move);
}
void __fastcall EngineListRay(void* self,void*,const void* ray,void* list,Word mask,void* filter,void* trace)
{
    PortalQueryComparisonPolicy::QueryGuard depth(g_queryState);
    Scope scope(Domain::None,Kind::ListRay,self,_ReturnAddress());
    scope.Ray(ray,mask,filter);
    scope.Value(22,Address(list)); // Actual argument only; never inspect or change the candidate list.
    reinterpret_cast<void(__thiscall*)(void*,const void*,void*,Word,void*,void*)>(g_original[2])(self,ray,list,mask,filter,trace);
    scope.Trace(trace,ray);
    if(g_queryState.ShouldCompare()) scope.Compare(ray,trace,self);
    scope.EntryResult(trace);
}
bool Install()
{
    if(g_installed) return true;
    if(g_installFailed) { U::LogError("[PortalMovementProbe] refused: prior installation failure; restart game.\n"); return false; }
    for(unsigned i=0;i<3;++i)
    {
        const auto& m=F::modules[i];
        if(!PortalPhysicsProbe::ValidateModule(m.name,m.sha,m.timestamp,m.size))
        { U::LogError("[PortalMovementProbe] refused: module identity mismatch: %s.\n",m.name); return false; }
        g_base[i]=Address(GetModuleHandleA(m.name));
    }
    // Validate both the code and the interface slot that selects it. Never guess a slot.
    const auto factory=reinterpret_cast<void* (__cdecl*)(const char*,int*)>(GetProcAddress(GetModuleHandleA("engine.dll"),"CreateInterface"));
    g_traceServer=factory?Address(factory("EngineTraceServer003",nullptr)):0;
    const Word objects[]={Address(I::EngineTrace),Address(I::ServerGameMovement),Address(I::EngineTrace)};
    const unsigned slots[]={5,1,8};
    for(unsigned i=0;i<kTargetCount;++i)
    {
        const auto& t=F::targets[i]; unsigned char bytes[16]{}; Word table=0,entry=0;
        if(!ReadMemory(reinterpret_cast<void*>(objects[i]),&table,4)
            || !ReadMemory(reinterpret_cast<void*>(table+slots[i]*4),&entry,4)
            || entry!=g_base[t.module]+t.rva || !ReadMemory(reinterpret_cast<void*>(entry),bytes,16)
            || !PortalPhysicsProbePolicy::MatchesEntry(bytes,t.bytes,t.mask))
        { U::LogError("[PortalMovementProbe] refused: interface/entry mismatch target=%u.\n",i); return false; }
    }
    // Both actual trace interfaces must select the shared native functions.
    for(unsigned i: {0u,2u})
    {
        Word table=0,entry=0;
        if(!ReadMemory(reinterpret_cast<void*>(g_traceServer),&table,4)
            || table!=g_base[0]+0x3873fc
            || !ReadMemory(reinterpret_cast<void*>(table+slots[i]*4),&entry,4)
            || entry!=g_base[0]+F::targets[i].rva)
        { U::LogError("[PortalMovementProbe] refused: server trace interface mismatch target=%u.\n",i); return false; }
    }
    // This pins our DLL and owns the single shared slot36 trampoline, even while C04 capture is off.
    if(!PortalPhysicsProbe::PrepareReadOnlyHooks()) return false;
    void* detours[]={reinterpret_cast<void*>(&EngineRay),reinterpret_cast<void*>(&ServerProcess),reinterpret_cast<void*>(&EngineListRay)};
    unsigned made=0;
    for(;made<kTargetCount;++made)
    {
        const auto& t=F::targets[made];
        if(MH_CreateHook(reinterpret_cast<void*>(g_base[t.module]+t.rva),detours[made],&g_original[made])!=MH_OK) break;
    }
    if(made!=kTargetCount)
    {
        for(unsigned i=0;i<made;++i) MH_RemoveHook(reinterpret_cast<void*>(g_base[F::targets[i].module]+F::targets[i].rva));
        U::LogError("[PortalMovementProbe] refused: own hook creation failed.\n"); return false;
    }
    for(unsigned i=0;i<kTargetCount;++i)
    {
        const auto& t=F::targets[i];
        if(MH_EnableHook(reinterpret_cast<void*>(g_base[t.module]+t.rva))!=MH_OK)
        {
            for(const auto& own:F::targets) MH_DisableHook(reinterpret_cast<void*>(g_base[own.module]+own.rva));
            g_installFailed=true;
            U::LogError("[PortalMovementProbe] refused: activation failed; trampolines retained, restart game.\n"); return false;
        }
    }
    g_installed=true; return true;
}
void Save()
{
    if(!g_pending) return;
    FILE* file=nullptr;
    if(fopen_s(&file,g_path,"wb") || !file) { U::LogError("[PortalMovementProbe] write failed; buffer retained, retry stop.\n"); return; }
    fprintf(file,"{\"schema\":\"c03-movement-%u\",\"consumers\":%s,\"epoch\":%u,\"build\":\"%s\",\"frequency\":%lld,\"reason\":\"%s\",\"serverPlayer\":%u,\"clientPlayer\":%u,\"serverMovement\":%u,\"clientMovement\":%u,\"engine\":%u,\"server\":%u,\"client\":%u,\"capacity\":%u,\"moduleSha\":[\"%s\",\"%s\",\"%s\"],\"groundOffsets\":[%u,%u],\"unverifiedStages\":[\"client-categorize\",\"client-try\",\"client-step\",\"check-stuck-label\"]}\n",
        g_capture.consumers?3u:2u,g_capture.consumers?"true":"false",g_capture.epoch,U::PortalFileLog::GetBuildId(),g_frequency,g_reason,g_capture.players[1],g_capture.players[2],g_capture.movements[1],g_capture.movements[2],
        g_base[0],g_base[1],g_base[2],kCapacity,F::modules[0].sha,F::modules[1].sha,F::modules[2].sha,g_ground[1],g_ground[2]);
    for(Word i=0;i<g_capture.count;++i)
    {
        const auto& e=g_capture.events[i];
        fprintf(file,"{\"seq\":%u,\"root\":%u,\"parent\":%u,\"kind\":%u,\"domain\":%u,\"player\":%u,\"cmd\":%u,\"tick\":%u,\"actor\":%u,\"thread\":%u,\"frame\":%u,\"caller\":%u,\"valid\":%u,\"result\":%u,\"begin\":%lld,\"end\":%lld,\"complete\":%s,\"d\":[",
            e.seq,e.root,e.parent,e.kind,e.domain,e.player,e.command,e.tick,e.actor,e.thread,e.frame,e.caller,e.valid,e.result,e.begin,e.end,e.complete?"true":"false");
        for(unsigned j=0;j<80;++j) fprintf(file,"%s%u",j?",":"",e.data[j]);
        fputs("]}\n",file);
    }
    fprintf(file,"{\"complete\":true,\"events\":%u,\"dropped\":%u,\"contention\":%u,\"incomplete\":%u,\"unscopedQueries\":%u}\n",
        g_capture.count,g_capture.dropped,g_contention.load(),g_capture.Incomplete(),g_unscoped.load());
    const bool written=fflush(file)==0 && !ferror(file); const bool closed=fclose(file)==0;
    if(written && closed) { g_pending=false; U::LogInfo("[PortalMovementProbe] saved=%s events=%u reason=%s incomplete=%u dropped=%u.\n",g_path,g_capture.count,g_reason,g_capture.Incomplete(),g_capture.dropped); }
    else U::LogError("[PortalMovementProbe] incomplete file; buffer retained, retry stop.\n");
}
void Stop(const char* reason)
{
    g_epoch.store(0,std::memory_order_release);
    std::lock_guard<std::mutex> lock(g_mutex);
    if(!g_capture.active && !g_pending)
    { PortalQueryComparison::Finish(reason); PortalGroupProbe::Finish(reason); if(!std::strcmp(reason,"console")) U::LogInfo("[PortalMovementProbe] idle: no active capture or pending data.\n"); return; }
    if(g_capture.active) { g_capture.Stop(); g_reason=reason; g_pending=true; }
    PortalGroupProbe::Finish(reason);
    Save();
    PortalQueryComparison::Finish(reason);
}
}

Scope::Scope(Domain domain,Kind kind,void* actor,void* caller,const CUserCmd* command,void* participant,CMoveData* move):participant_(domain,kind,actor,caller,command,participant,move),guard_(g_context)
{
    if(g_queryState.shadow) return;
    const Word token=g_epoch.load(std::memory_order_acquire);
    if(!token) return;
    Word number=0,tick=0;
    if(kind==Kind::Command && (!command || !ReadMemory(&command->command_number,&number,4)
        || !ReadMemory(&command->tick_count,&tick,4) || static_cast<int>(number)<=0)) return;
    {
        std::unique_lock<std::mutex> lock(g_mutex,std::try_to_lock);
        if(!lock.owns_lock()) { ++g_contention; return; }
        if(token!=g_capture.epoch || !g_capture.active) return;
        context_=g_capture.Begin(kind,domain,Address(actor),Address(participant),number,tick,guard_.Parent(),Address(move));
        if(!context_.id)
        { if(kind==Kind::EngineRay || kind==Kind::NativeRay || kind==Kind::ListRay) ++g_unscoped; return; }
        auto& stored=g_capture.events[context_.id-1];
        stored.begin=Now(); stored.thread=GetCurrentThreadId(); stored.frame=g_frame; stored.caller=Address(caller);
        event_=stored;
    }
    guard_.Bind(context_);
    if(kind==Kind::Command)
    {
        Read(0,&command->buttons,4,0);
        Read(1,&command->viewangles,24,1);
        Read(7,&command->hasbeenpredicted,1,2);
    }
    if(Movement(kind) || kind==Kind::SetupMove || kind==Kind::FinishMove) MoveSnapshot(0,0);
}
Scope::~Scope()
{
    if(!context_.id || context_.epoch!=g_epoch.load(std::memory_order_acquire)) return;
    const Kind kind=static_cast<Kind>(event_.kind);
    if(Movement(kind) || kind==Kind::SetupMove || kind==Kind::FinishMove) MoveSnapshot(16,4);
    event_.end=Now();
    std::unique_lock<std::mutex> lock(g_mutex,std::try_to_lock);
    if(!lock.owns_lock()) { ++g_contention; return; }
    g_capture.Finish(context_,event_);
}
void Scope::Read(unsigned index,const void* source,unsigned bytes,unsigned bit)
{
    participant_.Read(index,source,bytes,bit);
    if(context_.id && bit<32 && index<80 && bytes<=sizeof(event_.data)-index*4
        && ReadMemory(source,event_.data+index,bytes)) event_.valid|=1u<<bit;
}
void Scope::Value(unsigned index,Word value) { participant_.Value(index,value);if(context_.id && index<80) event_.data[index]=value; }
void Scope::Result(Word value) { participant_.Result(value);if(context_.id) event_.result=value; }
void Scope::GroundHandle(unsigned index,unsigned bit)
{
    if(!context_.id) return;
    const Word ground=g_ground[static_cast<Word>(context_.domain)];
    if(ground && context_.player<=UINT32_MAX-ground-3)
        Read(index,reinterpret_cast<void*>(context_.player+ground),4,bit);
}
void Scope::MoveSnapshot(unsigned offset,unsigned bit)
{
    auto* move=reinterpret_cast<CMoveData*>(context_.move); if(!move) return;
    Value(offset,context_.move);
    Read(offset+1,&move->m_vecAbsOrigin,12,bit);
    Read(offset+4,&move->m_vecVelocity,12,bit+1);
    Read(offset+7,&move->m_nButtons,4,bit+2);
    Read(offset+8,&move->m_outStepHeight,4,bit+3);
    // Both frozen FullWalkMove bodies test mv+0x24 bit2 and clear mv+0x28 bit2 on release.
    static_assert(offsetof(CMoveData,m_nOldButtons)==0x28,"native old-buttons layout changed");
    Read(offset+9,&move->m_nOldButtons,4,offset?9:8);
    const Word ground=g_ground[static_cast<Word>(context_.domain)];
    if(ground && context_.player<=UINT32_MAX-ground-3)
        Read(offset+10,reinterpret_cast<void*>(context_.player+ground),4,offset?11:10);
}
void Scope::Ray(const void* ray,Word mask,const void* filter)
{
    participant_.Ray(ray,mask,filter);
    Read(0,ray,80,0); Value(20,mask); Value(21,Address(filter));
    if(context_.id && event_.data[16]) Read(52,reinterpret_cast<void*>(event_.data[16]),48,4);
}
void Scope::Trace(const void* trace,const void* originalRay)
{
    participant_.Trace(trace,originalRay);
    Read(29,trace,84,3);
    if(context_.id && originalRay)
    {
        Word after[20]{};
        if(ReadMemory(originalRay,after,80)) { event_.valid|=1u<<5; event_.data[50]=std::memcmp(after,event_.data,80)==0; }
    }
}
void Scope::Compare(const void* ray,const void* trace,void* engine)
{
    if(g_queryState.shadow || !context_.id || !context_.move || context_.epoch!=g_epoch.load()) return;
    PortalQueryComparisonPolicy::ShadowGuard suppress(g_queryState);
    PortalQueryComparison::Observe(event_,ray,trace,engine);
    PortalGroupProbe::Observe(event_,ray,trace,engine);
}
bool Busy() { return g_epoch.load()!=0 || g_pending.load() || PortalQueryComparison::Busy() || PortalGroupProbe::Busy(); }
bool ConsumersActive() { return PortalParticipantProbe::Active() || (g_epoch.load(std::memory_order_acquire)!=0 && g_consumers.load(std::memory_order_acquire)); }
bool PrepareParticipant(void*& original,void*& serverEngine,void*& clientEngine)
{
    if(Busy()||PortalPhysicsProbe::Busy()||BspActive()||!Install()||!PortalConsumerProbe::Prepare())return false;
    original=g_original[0];serverEngine=reinterpret_cast<void*>(g_traceServer);clientEngine=I::EngineTrace;return true;
}
void Command(const char* action,bool compare,int groupSide,bool consumers)
{
    if(!std::strcmp(action,"stop")) { Stop("console"); return; }
    if(std::strcmp(action,"start"))
    {
        if(compare) PortalQueryComparison::Report();
        if(groupSide>=0) PortalGroupProbe::Report();
        std::lock_guard<std::mutex> lock(g_mutex);
        U::LogInfo("[PortalMovementProbe] schema=%u consumers=%u active=%u installed=%u pending=%u events=%u dropped=%u contention=%u usage=portal_movement_probe <start|stop|status>.\n",
            g_capture.consumers?3u:2u,g_capture.consumers,g_epoch.load()!=0,g_installed,g_pending.load(),g_capture.count,g_capture.dropped,g_contention.load()); return;
    }
    if(Busy() || PortalPhysicsProbe::Busy() || PortalParticipantProbe::Busy()) { U::LogWarning("[PortalMovementProbe] refused: stop/save the active probe first.\n"); return; }
    if(BspActive()) { U::LogWarning("[PortalMovementProbe] refused: run portal_bsp_phase1 0 before capture.\n"); return; }
    Word client=0,server=0;
    if(!Resolve(client,server) || !I::GameMovement || !I::ServerGameMovement)
    { U::LogWarning("[PortalMovementProbe] refused: local client/server player or movement interface unavailable.\n"); return; }
    U::LogInfo("[PortalMovementProbe] starting: validating read-only query hooks.\n");
    if(!Install()) return;
    if(consumers && !PortalConsumerProbe::Prepare()) return;
    // Resolve metadata once before capture. Hooks only copy values from the bound local player.
    const auto layout=PortalNativeFallProbe::InspectServer(reinterpret_cast<void*>(server));
    g_ground[1]=layout.valid && layout.identity.entity==server && layout.ground<65536?layout.ground:0;
    const int clientGround=U::NetVar.Get("CBasePlayer","m_hGroundEntity");
    g_ground[2]=clientGround>0 && clientGround<65536?static_cast<Word>(clientGround):0;
    const char* module=U::PortalFileLog::GetLoadedModulePath(); const char* slash=std::strrchr(module,'\\');
    if(!slash || slash-module>MAX_PATH-95) { U::LogError("[PortalMovementProbe] refused: output directory unavailable.\n"); return; }
    if(compare)
    {
        const Vector center=reinterpret_cast<C_TerrorPlayer*>(client)->m_vecOrigin();
        if(!PortalQueryComparison::Prepare({center.x,center.y,center.z},g_original[0])) return;
    }
    if(groupSide>=0 && !PortalGroupProbe::Prepare(static_cast<unsigned>(groupSide),g_original[0],reinterpret_cast<void*>(g_traceServer),I::EngineTrace)) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_capture.Start(server,client,Address(I::ServerGameMovement),Address(I::GameMovement),consumers);
    g_consumers.store(consumers,std::memory_order_release);
    SYSTEMTIME time{}; GetSystemTime(&time);
    sprintf_s(g_path,"%.*s\\portal_movement_probe_%04u%02u%02u_%02u%02u%02u_%u_%u.jsonl",int(slash-module),module,
        time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId(),g_capture.epoch);
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency); g_frequency=frequency.QuadPart;
    if(compare) PortalQueryComparison::Begin(g_path,g_capture.epoch);
    if(groupSide>=0) PortalGroupProbe::Begin(g_path,g_capture.epoch);
    g_started=GetTickCount(); g_contention=0; g_unscoped=0; g_epoch.store(g_capture.epoch,std::memory_order_release);
    U::LogInfo("[PortalMovementProbe] started schema=%u consumers=%u epoch=%u duration=30s capacity=%u readonly=true listQuery=installed oldButtons=enabled groundOffsets=%X/%X traceServer=%08X traceClient=%08X serverPlayer=%08X clientPlayer=%08X path=%s.\n",consumers?3u:2u,consumers,g_capture.epoch,kCapacity,g_ground[1],g_ground[2],g_traceServer,Address(I::EngineTrace),server,client,g_path);
}
void Frame()
{
    ++g_frame; if(!g_epoch.load()) return;
    Word client=0,server=0; Resolve(client,server);
    bool identity=false,full=false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        identity=client==g_capture.players[2] && server==g_capture.players[1]
            && Address(I::GameMovement)==g_capture.movements[2] && Address(I::ServerGameMovement)==g_capture.movements[1];
        full=g_capture.count==kCapacity;
    }
    if(!identity) Stop("local-player-changed");
    else if(PortalQueryComparison::Faulted()) Stop("comparison-fault");
    else if(const char* reason=PortalGroupProbe::InvalidationReason()) Stop(reason);
    else if(BspActive()) Stop("bsp-state-changed");
    else if(full) Stop("capacity");
    else if(GetTickCount()-g_started>=30000) Stop("timeout");
}
void LevelShutdown() { Stop("level-shutdown"); }
}
