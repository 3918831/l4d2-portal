#include "PortalQueryComparison.h"
#include "PortalQueryComparisonCapture.h"
#include "PortalBspData.h"
#include "PortalBspCollisionCarver.h"
#include "PortalPhysicsProbe.h"
#include "PortalPhysicsProbeFingerprint.h"
#include "PortalMovementProbeFingerprint.h"
#include "../Hooks/EngineTrace/EngineTrace.h"
#include "../Util/Logger/Logger.h"
#include <Windows.h>
#include <atomic>
#include <mutex>
#include <memory>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstddef>

namespace PortalQueryComparison
{
namespace
{
namespace Q=PortalQueryComparisonPolicy;
using Word=Q::Word;
namespace C=PortalQueryComparisonCapture;
using C::kModels; using C::kRecords; using C::Record;
struct Model { void* ptr=nullptr; Q::GeometrySnapshot geometry; };
struct Guarded
{
    Word before[4]; Q::Trace trace; Word after[4];
    void Reset() { std::memset(this,0xa5,sizeof(*this)); trace={}; }
    bool Good() const
    { for(unsigned i=0;i<4;i++) if(before[i]!=0xa5a5a5a5 || after[i]!=0xa5a5a5a5) return false; return true; }
};
static_assert(offsetof(Guarded,after)==100,"guard immediately follows trace84");
// Same ABI as the researched Source ITraceFilter. Never invoke the game's borrowed filter again.
struct WorldFilter
{
    virtual bool ShouldHitEntity(void*,int) { return false; }
    virtual int GetTraceType() const { return 1; } // TRACE_WORLD_ONLY
};
struct ContentsInfo
{
    Word contents=0;
    virtual Word GetContents(int) { return contents; }
};
using NativeTrace=void(__thiscall*)(void*,const Q::Ray&,Word,void*,void*,const Q::Vec&,const Q::Vec&,void*);
using WorldTrace=void(__thiscall*)(void*,const Q::Ray&,Word,void*,void*);
using Create=void*(__thiscall*)(void*,float*,int,float);
using Compile=void*(__thiscall*)(void*,void**,int);
using Destroy=void(__thiscall*)(void*,void*);
void* g_api=nullptr;
void* g_native=nullptr; void* g_create=nullptr; void* g_compile=nullptr; void* g_destroy=nullptr; void* g_world=nullptr;
std::mutex g_mutex;
std::atomic<bool> g_active{false},g_pending{false},g_fault{false};
bool g_poisoned=false;
Q::Region g_region{};
Model g_models[kModels];
std::unique_ptr<Record[]> g_records;
unsigned g_modelCount=0,g_count=0,g_created=0,g_destroyed=0,g_errors=0,g_epoch=0,g_generation=0,g_thread=0;
unsigned g_outside=0,g_stride=0,g_limit=0,g_wrongThread=0;
std::atomic<unsigned> g_contention{0};
Q::Sampler g_sampler;
Q::RegionCheck g_lastRegion;
Word g_lastDomain=0,g_lastSite=0;
std::string g_map;
char g_path[MAX_PATH]{},g_movement[MAX_PATH]{};
const char* g_reason="none";
LONGLONG g_frequency=0;
Word Address(const void* p) { return reinterpret_cast<Word>(p); }
bool Copy(const void* p,void* out,unsigned n)
{
    if(!p || !out) return false;
    __try { std::memcpy(out,p,n); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
LONGLONG Now() { LARGE_INTEGER value{}; QueryPerformanceCounter(&value); return value.QuadPart; }
bool Make(float* planes,int count,void** result)
{
    // A fault leaves native ownership uncertain; refuse further captures until restart.
    __try
    {
        void* convex=reinterpret_cast<Create>(g_create)(g_api,planes,count,0.01f);
        if(!convex) return false;
        *result=reinterpret_cast<Compile>(g_compile)(g_api,&convex,1); // consumes convex
        return *result!=nullptr;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Free(void* model)
{
    __try { reinterpret_cast<Destroy>(g_destroy)(g_api,model); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Native(const Q::Ray& ray,Word mask,ContentsInfo* info,void* model,void* trace)
{
    const Q::Vec angles{};
    __try { reinterpret_cast<NativeTrace>(g_native)(g_api,ray,mask,info,model,g_region.center,angles,trace); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool World(void* engine,const Q::Ray& ray,Word mask,WorldFilter* filter,void* trace)
{
    __try { reinterpret_cast<WorldTrace>(g_world)(engine,ray,mask,filter,trace); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void Release()
{
    for(unsigned i=0;i<g_modelCount;i++)
    {
        if(g_models[i].ptr)
        {
            if(!g_poisoned && Free(g_models[i].ptr)) { ++g_destroyed; g_models[i].ptr=nullptr; }
            else { g_poisoned=true; ++g_errors; }
        }
    }
}
void Save()
{
    if(!g_pending) return;
    FILE* file=nullptr;
    if(fopen_s(&file,g_path,"wb") || !file) { U::LogError("[PortalQueryProbe] write failed; buffer retained, retry stop.\n"); return; }
    const char* name=std::strrchr(g_movement,'\\'); name=name?name+1:g_movement;
    C::Header header;
    header.build=U::PortalFileLog::GetBuildId(); header.map=g_map.c_str(); header.movement=name; header.reason=g_reason;
    header.epoch=g_epoch; header.generation=g_generation; header.models=g_modelCount; header.thread=g_thread;
    header.frequency=g_frequency; header.center=g_region.center;
    for(unsigned i=0;i<3;i++) header.sha[i]=PortalMovementProbeFingerprint::modules[i].sha;
    header.sha[3]=PortalPhysicsProbeFingerprint::modules[1].sha;
    C::WriteHeader(file,header);
    for(unsigned i=0;i<g_modelCount;i++) C::WriteGeometry(file,g_models[i].geometry,i);
    for(unsigned i=0;i<g_count;i++) C::WriteRecord(file,g_records[i]);
    C::Footer footer;
    footer.records=g_count; footer.created=g_created; footer.destroyed=g_destroyed; footer.errors=g_errors;
    footer.outside=g_outside; footer.stride=g_stride; footer.limit=g_limit;
    footer.wrongThread=g_wrongThread; footer.contention=g_contention.load(); footer.restartRequired=g_poisoned;
    footer.lastRegion=g_lastRegion; footer.lastDomain=g_lastDomain; footer.lastSite=g_lastSite;
    C::WriteFooter(file,footer,g_sampler);
    const bool written=fflush(file)==0 && !ferror(file),closed=fclose(file)==0;
    if(written && closed) { g_pending=false; U::LogInfo("[PortalQueryProbe] saved=%s samples=%u created=%u destroyed=%u errors=%u reason=%s readonly=true.\n",g_path,g_count,g_created,g_destroyed,g_errors,g_reason); }
    else U::LogError("[PortalQueryProbe] incomplete file; buffer retained, retry stop.\n");
}
}
bool Prepare(const Q::Vec& center,void* originalTraceRay)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if(g_active || g_pending || g_poisoned) { U::LogError("[PortalQueryProbe] refused: active/pending/native-fault; save or restart first.\n"); return false; }
    const auto preparation=Q::PrepareSnapshot(
        G::PortalBspCollisionCarver.IsPhase1Enabled() || G::PortalBspCollisionCarver.IsCarvingActive(),
        std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(center.z),
        [] { return Hooks::EngineTrace::EnsurePortalBspDataReady("c02-live-query-start"); },
        [] { return G::PortalBspData.IsReady() && G::PortalBspData.IsQueryReady(); });
    if(preparation!=Q::Preparation::Ready)
    {
        const char* reasons[]={"ready","bsp-modification-active","invalid-player-position","snapshot-initialization-failed","snapshot-incomplete"};
        U::LogError("[PortalQueryProbe] refused: reason=%s snapshotReady=%u queryReady=%u generation=%u detail=%s destructiveWrites=false.\n",
            reasons[static_cast<unsigned>(preparation)],G::PortalBspData.IsReady(),G::PortalBspData.IsQueryReady(),
            G::PortalBspData.GetMapGeneration(),G::PortalBspData.GetQueryStorage().failureReason.c_str());
        return false;
    }
    const auto& module=PortalPhysicsProbeFingerprint::modules[1];
    if(!PortalPhysicsProbe::ValidateModule(module.name,module.sha,module.timestamp,module.size)) return false;
    const auto base=GetModuleHandleA("vphysics.dll");
    const auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(base,"CreateInterface"));
    g_api=factory?factory("VPhysicsCollision007",nullptr):nullptr;
    void** table=nullptr;
    if(!Copy(g_api,&table,4)) return false;
    const unsigned slots[]={2,14,16,36},rvas[]={0x81af0,0x82780,0x83df0,0x81430};
    void* entries[4]{};
    for(unsigned i=0;i<4;i++)
        if(!Copy(table+slots[i],entries+i,4) || Address(entries[i])!=Address(base)+rvas[i])
        { U::LogError("[PortalQueryProbe] refused: native slot %u mismatch.\n",slots[i]); return false; }
    g_create=entries[0]; g_compile=entries[1]; g_destroy=entries[2]; g_native=entries[3]; g_world=originalTraceRay;
    g_region={center,{192,192,192}};
    // A padded collection region avoids epsilon/contact misses at the tested region boundary.
    const Q::Region collection{center,{200,200,200}};
    const auto view=G::PortalBspData.GetQueryStorage().View();
    const auto candidates=Q::Collect(view,collection,kModels);
    if(!candidates.ok || candidates.brushes.empty())
    { U::LogError("[PortalQueryProbe] refused: local candidates=%zu reason=%s (move to simpler world-brush area).\n",candidates.brushes.size(),candidates.reason); return false; }
    g_records.reset(new(std::nothrow) Record[kRecords]);
    if(!g_records) { U::LogError("[PortalQueryProbe] refused: sample buffer allocation.\n"); return false; }
    g_modelCount=g_created=g_destroyed=g_errors=g_count=0; g_fault=false;
    g_outside=g_stride=g_limit=g_wrongThread=g_contention=0; g_sampler={};
    g_lastRegion={}; g_lastDomain=g_lastSite=0;
    g_map=G::PortalBspData.GetSnapshot().mapName;
    for(const unsigned brush:candidates.brushes)
    {
        auto& model=g_models[g_modelCount]; model={};
        if(!Q::CaptureGeometry(view.geometry,brush,center,model.geometry))
        { ++g_errors; Release(); U::LogError("[PortalQueryProbe] refused: invalid brush=%u.\n",brush); return false; }
        auto& nativePlanes=model.geometry.nativePlanes;
        // Retain the exact original compile input even if the native function writes its buffer.
        auto compilePlanes=nativePlanes;
        if(!Make(compilePlanes.data(),static_cast<int>(model.geometry.planes.size()),&model.ptr))
        { g_poisoned=true; ++g_errors; U::LogError("[PortalQueryProbe] refused: compile brush=%u failed; native ownership uncertain, restart game.\n",brush); return false; }
        ++g_modelCount; ++g_created;
    }
    g_generation=G::PortalBspData.GetMapGeneration(); g_thread=GetCurrentThreadId();
    LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); g_frequency=f.QuadPart;
    U::LogInfo("[PortalQueryProbe] prepared generation=%u ownedModels=%u halfExtent=192 center=(%.3f %.3f %.3f) scope=world-brush-only readonly=true.\n",g_generation,g_modelCount,center.x,center.y,center.z);
    return true;
}
void Begin(const char* movementFile,unsigned epoch)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    strcpy_s(g_movement,movementFile); strcpy_s(g_path,movementFile);
    char* extension=std::strrchr(g_path,'.');
    if(extension) strcpy_s(extension,MAX_PATH-(extension-g_path),".c02.jsonl");
    g_epoch=epoch; g_reason="active"; g_active=true;
    U::LogInfo("[PortalQueryProbe] started epoch=%u pairedMovement=%s path=%s schema=2 sampling=per-site-inside-stride8 positionStride=1 geometrySnapshot=true; stop/start at each target area.\n",epoch,g_movement,g_path);
}
void Observe(const PortalMovementProbePolicy::Event& source,const void* originalRay,const void* originalTrace,void* engine)
{
    if(!g_active || g_fault) return;
    std::unique_lock<std::mutex> lock(g_mutex,std::try_to_lock);
    if(!lock.owns_lock()) { ++g_contention; return; } // never wait in the hook
    if(!g_active || g_fault || source.epoch!=g_epoch) return;
    if(GetCurrentThreadId()!=g_thread) { ++g_wrongThread; return; }
    if(g_generation!=G::PortalBspData.GetMapGeneration() || !G::PortalBspData.IsQueryReady()
        || G::PortalBspCollisionCarver.IsPhase1Enabled() || G::PortalBspCollisionCarver.IsCarvingActive())
    { ++g_errors; g_fault=true; return; }
    const auto base=GetModuleHandleA(source.domain==1?"server.dll":"client.dll");
    const auto callerRva=source.caller-Address(base);
    const auto site=Q::ClassifySite(source.domain,callerRva);
    const auto role=Q::RoleForSite(site);
    Q::Ray input{}; std::memcpy(&input,source.data,80);
    g_lastRegion=(source.valid&41)==41?Q::InspectRegion(input,g_region):Q::RegionCheck{};
    g_lastDomain=source.domain; g_lastSite=static_cast<Word>(site);
    const auto select=g_sampler.Take(source.domain,site,g_lastRegion.eligibility);
    if(select==Q::Selection::Outside || select==Q::Selection::Unsupported || select==Q::Selection::Invalid) { ++g_outside; return; }
    if(select!=Q::Selection::Sample) { if(select==Q::Selection::Stride) ++g_stride; else ++g_limit; return; }
    if(g_count==kRecords) { ++g_errors; g_fault=true; return; } // impossible under the bounded site quotas
    Record& e=g_records[g_count++]; e={};
    e.seq=source.seq; e.cmd=source.command; e.tick=source.tick; e.domain=source.domain; e.role=static_cast<Word>(role);
    e.site=static_cast<Word>(site); e.callerRva=callerRva;
    e.kind=source.kind; e.caller=source.caller; e.mask=source.data[20]; e.thread=source.thread; e.ray=input;
    std::memcpy(&e.original,source.data+29,84);
    const auto begin=Now();
    Guarded result; result.Reset(); WorldFilter filter;
    Q::Ray query=input;
    bool ok=World(engine,query,e.mask,&filter,&result.trace);
    e.world=result.trace; e.guards=result.Good(); e.rayUnchanged=std::memcmp(&query,&input,80)==0;
    // Initialize diagnostic no-hit endpoints from the original Ray, not from the reference answer.
    for(unsigned i=0;i<3;i++)
    { e.reduced.nearest.start[i]=input.start[i]+input.offset[i]; e.reduced.nearest.end[i]=input.start[i]+input.offset[i]+input.delta[i]; }
    for(unsigned i=0;ok && e.guards && e.rayUnchanged && i<g_modelCount;i++)
    {
        const auto& model=g_models[i]; if(!(model.geometry.contents&e.mask)) continue;
        ContentsInfo info; info.contents=model.geometry.contents;
        result.Reset(); query=input;
        ok=Native(query,e.mask,&info,model.ptr,&result.trace);
        e.guards=e.guards && result.Good(); e.rayUnchanged=e.rayUnchanged && !std::memcmp(&query,&input,80);
        e.models[e.count++]={model.geometry.brush,result.trace}; e.reduced.Add(result.trace,model.geometry.brush);
    }
    Q::Ray actualRay; Q::Trace actualTrace;
    e.originalUnchanged=Copy(originalRay,&actualRay,80) && Copy(originalTrace,&actualTrace,84)
        && !std::memcmp(&actualRay,&input,80) && !std::memcmp(&actualTrace,&e.original,84);
    e.elapsed=Now()-begin; e.ok=ok && e.guards && e.rayUnchanged && e.originalUnchanged;
    if(!e.ok) { ++g_errors; g_fault=true; if(!ok || !e.guards) g_poisoned=true; }
}
void Finish(const char* reason)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if(g_active.exchange(false)) { g_reason=reason; Release(); g_pending=true; }
    Save();
}
bool Busy() { return g_active || g_pending; }
bool Faulted() { return Q::ActiveFault(g_active.load(),g_fault.load()); }
void Report()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    U::LogInfo("[PortalQueryProbe] active=%u pending=%u samples=%u models=%u errors=%u restartRequired=%u usage=portal_query_probe <start|stop|status>.\n",g_active.load(),g_pending.load(),g_count,g_modelCount,g_errors,g_poisoned);
    U::LogInfo("[PortalQueryProbe] region center=(%.3f %.3f %.3f) half=192 latestSweepDomain=%u site=%s marginValid=%u margin=(%.3f %.3f %.3f); negative=outside, stop/start at target.\n",
        g_region.center.x,g_region.center.y,g_region.center.z,g_lastDomain,Q::SiteName(static_cast<Q::Site>(g_lastSite)),g_lastRegion.validMargin,
        g_lastRegion.margin.x,g_lastRegion.margin.y,g_lastRegion.margin.z);
    for(unsigned d=0;d<2;d++) for(unsigned s=0;s<Q::kSites;s++)
    {
        if(d==1 && s==static_cast<unsigned>(Q::Site::ServerLoop)) continue;
        const auto& c=g_sampler.sites[d][s];
        U::LogInfo("[PortalQueryProbe] coverage domain=%s site=%s seen=%u inside=%u sampled=%u outside=%u unsupported=%u invalid=%u stride=%u limit=%u.\n",
            d?"client":"server",Q::SiteName(static_cast<Q::Site>(s)),c.seen,c.inside,c.sampled,c.outside,c.unsupported,c.invalid,c.stride,c.limit);
    }

}
}
