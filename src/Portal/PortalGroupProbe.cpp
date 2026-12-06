#include "PortalGroupProbe.h"
#include "PortalGroupCapture.h"
#include "PortalGroupPreparation.h"
#include "PortalGroupNative.h"
#include "PortalBspData.h"
#include "PortalBspCollisionCarver.h"
#include "PortalPhysicsProbe.h"
#include "PortalPhysicsProbeFingerprint.h"
#include "PortalMovementProbeFingerprint.h"
#include "L4D2_Portal.h"
#include "../Hooks/EngineTrace/EngineTrace.h"
#include "../Util/Logger/Logger.h"
#include <atomic>
#include <mutex>
#include <memory>
#include <cmath>

namespace PortalGroupProbe
{
namespace
{
namespace Q=PortalQueryComparisonPolicy;namespace P=PortalGroupPolicy;
namespace H=PortalGroupGeometry;namespace C=PortalGroupCapture;namespace N=PortalGroupNative;
namespace D=PortalGroupPreparation;
std::mutex g_mutex;std::atomic<bool> g_active{false},g_pending{false},g_fault{false};
std::atomic<unsigned> g_contention{0};P::Lifecycle g_life;N::Adapter g_native;
void* g_world=nullptr;void* g_engines[2]{};
H::Frame g_render[2],g_frames[2];std::vector<H::Piece> g_inputs[2];C::Back g_back[2][2];
std::array<C::Model,H::Count> g_models;std::unique_ptr<C::Record[]> g_records;
Q::Sampler g_sampler;Q::Region g_region;
unsigned g_side=0,g_count=0,g_created=0,g_destroyed=0,g_errors=0,g_wrongThread=0,g_generation=0;
unsigned g_attempt=0;
std::int64_t g_frequency=0;std::string g_map;
char g_path[MAX_PATH]{},g_movement[MAX_PATH]{};const char* g_reason="none";
Q::Word Address(const void* p){return reinterpret_cast<Q::Word>(p);}
Q::Vec Float(H::V p){return {float(p.x),float(p.y),float(p.z)};}
std::int64_t Now(){LARGE_INTEGER v{};QueryPerformanceCounter(&v);return v.QuadPart;}
bool Modified(){return G::PortalBspCollisionCarver.IsPhase1Enabled() || G::PortalBspCollisionCarver.IsCarvingActive();}
bool ReadFrame(unsigned side,H::Frame& out)
{
    const auto& p=side?G::G_L4D2Portal.g_OrangePortal:G::G_L4D2Portal.g_BluePortal;
    if(!p.bIsActive || p.bIsClosing || p.animState!=PORTAL_ANIM_OPEN)return false;
    out={{p.origin.x,p.origin.y,p.origin.z},{p.angles.x,p.angles.y,p.angles.z}};
    for(unsigned i=0;i<3;i++)if(!std::isfinite(out.center[i]) || !std::isfinite(out.angles[i]))return false;return true;
}
bool PairMatches()
{
    for(unsigned i=0;i<2;i++){H::Frame now;if(!ReadFrame(i,now))return false;for(unsigned k=0;k<3;k++)if(now.center[k]!=g_render[i].center[k] || now.angles[k]!=g_render[i].angles[k])return false;}return true;
}
const char* Invalid()
{
    if(Modified())return "bsp-state-changed";
    if(g_generation!=G::PortalBspData.GetMapGeneration() || !G::PortalBspData.IsQueryReady())return "map-generation-changed";
    if(!PairMatches())return "portal-pair-changed";
    return nullptr;
}
struct WorldFilter{virtual bool ShouldHitEntity(void*,int){return false;}virtual int GetTraceType()const{return 1;}};
using WorldTrace=void(__thiscall*)(void*,const Q::Ray&,Q::Word,void*,void*);
bool CallWorld(void* engine,const Q::Ray& ray,Q::Word mask,WorldFilter* filter,void* result)
{__try{reinterpret_cast<WorldTrace>(g_world)(engine,ray,mask,filter,result);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
bool World(void* engine,const Q::Ray& ray,Q::Word mask,Q::Trace& out)
{
    Q::Ray copy=ray;N::Guarded result;result.Reset();WorldFilter filter;
    const bool ok=CallWorld(engine,copy,mask,&filter,&result.trace) && result.Good() && !std::memcmp(&copy,&ray,80);out=result.trace;return ok;
}
bool CopyName(Q::Word pointer,char* out,unsigned capacity)
{
    if(!pointer)return false;
    __try{const char* p=reinterpret_cast<const char*>(pointer);for(unsigned i=0;i<capacity;i++){out[i]=p[i];if(!p[i])return true;}out[capacity-1]=0;return false;}
    __except(EXCEPTION_EXECUTE_HANDLER){out[0]=0;return false;}
}
Q::Ray Ray(H::V start,H::V end,bool point)
{
    Q::Ray ray;for(unsigned i=0;i<3;i++){ray.start[i]=float(start[i]);ray.delta[i]=float(end[i]-start[i]);}
    if(!point){ray.extents[0]=ray.extents[1]=16;ray.extents[2]=36;ray.offset[2]=-36;}
    ray.isRay=point;ray.swept=ray.delta[0]!=0 || ray.delta[1]!=0 || ray.delta[2]!=0;return ray;
}
bool Collect(unsigned side)
{
    H::V lo,hi;H::CandidateBounds(g_render[side],lo,hi);
    const Q::Region region{Float(H::Scale(H::Add(lo,hi),.5)),Float(H::Add(H::Scale(H::Add(hi,H::Scale(lo,-1)),.5),{4,4,4}))};
    const auto view=G::PortalBspData.GetQueryStorage().View();auto candidates=Q::Collect(view,region,256);
    if(!candidates.ok){U::LogError("[PortalGroupProbe] candidates side=%u reason=%s count=%zu.\n",side,candidates.reason,candidates.brushes.size());return false;}
    for(unsigned brush:candidates.brushes)
    {
        Q::GeometrySnapshot source;if(!Q::CaptureGeometry(view.geometry,brush,{},source))return false;
        if(!(source.contents&0x3400b))continue;
        H::Piece p;p.brush=brush;p.contents=source.contents;
        for(unsigned i=0;i<source.planes.size();i++)
        {
            const auto& a=source.planes[i];p.planes.push_back({{a.normal.x,a.normal.y,a.normal.z},a.distance,
                {int(brush),source.planeIndices[i],source.sideIndices[i],source.box?int(i):-1,H::Cut::Original}});
        }
        if(H::Make(p)!=H::Result::Ok){U::LogError("[PortalGroupProbe] unsupported brush=%u side=%u planes=%zu; refusing incomplete groups.\n",brush,side,source.planes.size());return false;}
        g_inputs[side].push_back(std::move(p));
    }
    return true;
}
bool BackSurface(unsigned side,unsigned domain)
{
    auto& b=g_back[side][domain];const auto& f=g_render[side];
    b.ray=Ray(f.Point({8,0,0}),f.Point({-32,0,0}),true);
    b.queryOk=World(g_engines[domain],b.ray,0x400b,b.metadata.trace);if(!b.queryOk)return false;
    auto& m=b.metadata;const auto& t=m.trace;H::V normal{t.normal[0],t.normal[1],t.normal[2]},end{t.end[0],t.end[1],t.end[2]};
    const auto forward=H::Apply(H::Rotation(f.angles),{1,0,0});
    m.valid=P::Hit(t) && !t.startsolid && !t.allsolid && H::Dot(normal,forward)>.999 && std::fabs(H::Dot(H::Add(end,H::Scale(f.center,-1)),forward))<=4;
    m.nameValid=CopyName(t.surface,m.name,sizeof(m.name));b.sources=P::Locate(g_inputs[side],b.ray,t);
    if(b.sources.count==1)m.brush=g_inputs[side][b.sources.pieces[0]].brush;
    // Ambiguous brushes remain candidates; raw engine surface metadata is still an observed value.
    return m.valid && m.nameValid && b.sources.count && !b.sources.overflow;
}
void Release(D::Receipt* receipt=nullptr)
{
    for(unsigned i=0;i<H::Count;++i)if(g_models[i].native)
    {
        auto& model=g_models[i];const auto before=Address(model.native);
        const bool ok=g_native.Release(model.native);if(ok)++g_destroyed;else ++g_errors;
        if(receipt)receipt->cleanup[receipt->cleanupCount++]={i,before,Address(model.native),ok,g_native.LastFailure()};
    }
    g_life.poisoned=g_native.poisoned;
}
bool PreparationPaths(char (&input)[MAX_PATH],char (&receipt)[MAX_PATH])
{
    const char* module=U::PortalFileLog::GetLoadedModulePath();const char* slash=std::strrchr(module,'\\');
    if(!slash)return false;SYSTEMTIME t{};GetSystemTime(&t);
    char stem[MAX_PATH]{};
    const int n=std::snprintf(stem,sizeof(stem),"%.*s\\portal_group_preparation_%04u%02u%02u_%02u%02u%02u_%03u_%lu_%llu_%u",
        int(slash-module),module,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId(),GetTickCount64(),g_attempt);
    if(n<0 || size_t(n)+sizeof(".receipt.json")>MAX_PATH)return false;
    std::snprintf(input,sizeof(input),"%s.input.jsonl",stem);std::snprintf(receipt,sizeof(receipt),"%s.receipt.json",stem);
    return GetFileAttributesA(input)==INVALID_FILE_ATTRIBUTES && GetFileAttributesA(receipt)==INVALID_FILE_ATTRIBUTES;
}
bool PrepareModels(D::Input& input,D::Receipt& receipt,bool& saved,const char* path,char (&digest)[65])
{
    receipt.reason="geometry-preparation";
    for(unsigned side=0;side<2;side++)
    {
        if(!Collect(side))return false;
        for(unsigned domain=0;domain<2;domain++)if(!BackSurface(side,domain))
        {U::LogError("[PortalGroupProbe] back surface unavailable side=%u domain=%u; choose a planar world-brush wall.\n",side,domain+1);return false;}
        const auto& s=g_back[side][0].metadata.trace;const auto& c=g_back[side][1].metadata.trace;
        for(unsigned k=0;k<3;k++)if(!std::isfinite(s.end[k]) || !std::isfinite(c.end[k]) || std::fabs(s.end[k]-c.end[k])>.125f)return false;
        // Placement adds 0.5 along the normal for rendering. Use the observed surface for physics.
        g_frames[side]=g_render[side];g_frames[side].center={s.end[0],s.end[1],s.end[2]};
    }
    auto local=H::BuildGroups(g_inputs[g_side],g_frames[g_side]);
    auto remote=H::BuildGroups(g_inputs[1-g_side],g_frames[1-g_side],false);
    if(!local.ready || !remote.ready)return false;
    for(unsigned i=0;i<4;i++)g_models[i].pieces=std::move(local.values[i]);
    auto& exit=g_models[H::Remote];exit.pieces=std::move(remote.values[H::World]);
    const auto link=H::Link(g_frames[g_side],g_frames[1-g_side]);exit.origin=Float(link.origin);exit.angles=Float(link.angles);
    for(unsigned i=0;i<H::Count;i++)
    {
        auto& m=g_models[i];m.located=m.pieces;
        if(i==H::Remote)for(auto& p:m.located)if(H::Transform(p,link.rotation,link.origin)!=H::Result::Ok)return false;
    }
    for(unsigned i=0;i<2;++i){input.render[i]=g_render[i];input.collision[i]=g_frames[i];}
    // Close and hash the complete owned input before the first native transfer.
    const bool ready=D::BuildAfterSnapshot(g_native,g_models,g_created,receipt.failedGroup,receipt.firstFailure,[&](){
        saved=D::SaveInput(path,input,g_models,digest);return saved;
    });
    receipt.reason=ready?"ready":saved?"native-build":"input-write";
    return ready;
}
bool Query(C::Record& e,void* engine)
{
    const auto start=Now();bool ok=World(engine,e.ray,e.mask,e.world);
    for(unsigned i=0;ok && i<H::Count;i++)
    {
        const auto& m=g_models[i];e.present[i]=m.native!=nullptr;if(!m.native)continue;
        ok=g_native.Query(e.ray,m.native,m.origin,m.angles,e.traces[i]);
        if(ok)e.sources[i]=P::Locate(m.located,e.ray,e.traces[i]);
    }
    e.selected=P::Select(e.ray,e.traces,e.present,g_back[g_side][e.domain-1].metadata);
    e.coverageGaps=P::CoverageGaps(e.ray,g_frames[g_side],g_frames[1-g_side],e.selected.inHole);
    e.elapsed=Now()-start;return ok;
}
void Diagnostics()
{
    // These are clearly tagged constructed Rays in the real map, never movement coverage.
    const H::V starts[]={{60,0,0},{0,0,0},{0,0,0},{60,40,0},{60,-40,0},{60,0,64},{60,0,-64},{2,32.15,0},{2,-32.15,0},{2,0,54.15},{2,0,-54.15}};
    const H::V ends[]={{-60,0,0},{0,0,0},{60,0,0},{-60,40,0},{-60,-40,0},{-60,0,64},{-60,0,-64},{-2,32.15,0},{-2,-32.15,0},{-2,0,54.15},{-2,0,-54.15}};
    for(unsigned d=0;d<2;d++)for(unsigned i=0;i<11;i++)
    {
        auto& e=g_records[g_count++];e={};e.synthetic=true;e.diagnostic=i;e.domain=d+1;e.thread=GetCurrentThreadId();e.mask=0x200400b;
        e.ray=Ray(g_frames[g_side].Point(starts[i]),g_frames[g_side].Point(ends[i]),i>=7);e.ok=Query(e,g_engines[d]);
        if(!e.ok){++g_errors;g_fault=true;return;}
    }
}
void Save()
{
    if(!g_pending)return;FILE* f=nullptr;
    if(fopen_s(&f,g_path,"wb") || !f){U::LogError("[PortalGroupProbe] write failed; retained, retry stop.\n");return;}
    fputs("{\"schema\":\"c02-group-shadow-1\",\"build\":",f);C::String(f,U::PortalFileLog::GetBuildId());fputs(",\"map\":",f);C::String(f,g_map.c_str());
    const char* name=std::strrchr(g_movement,'\\');fputs(",\"movementFile\":",f);C::String(f,name?name+1:g_movement);fputs(",\"reason\":",f);C::String(f,g_reason);
    fprintf(f,",\"epoch\":%u,\"generation\":%u,\"thread\":%u,\"entrySide\":%u,\"frequency\":%lld,\"readonly\":true,\"replacementApproved\":false,\"constructor\":\"polyhedron8\",\"traceSlot\":37,\"scope\":\"world-brush-only\",\"unsupported\":[\"displacement\",\"static-prop\",\"dynamic-entity\",\"C04-proxy-lifecycle\"],\"metadataOrigin\":\"entry-back-surface-engine-trace\",\"attribution\":\"geometric-candidates-tolerance-0.125\",\"half\":[96,96,96],\"moduleSha\":[",g_life.epoch,g_generation,g_life.thread,g_side,g_frequency);
    for(unsigned i=0;i<3;i++){if(i)fputc(',',f);C::String(f,PortalMovementProbeFingerprint::modules[i].sha);}fputc(',',f);C::String(f,PortalPhysicsProbeFingerprint::modules[1].sha);fputs("],\"renderFrames\":[",f);
    for(unsigned i=0;i<2;i++){if(i)fputc(',',f);C::Frame(f,g_render[i]);}fputs("],\"collisionFrames\":[",f);
    for(unsigned i=0;i<2;i++){if(i)fputc(',',f);C::Frame(f,g_frames[i]);}fputs("]}\n",f);
    for(unsigned side=0;side<2;side++)
    {
        fprintf(f,"{\"type\":\"input\",\"side\":%u,\"pieces\":",side);C::Pieces(f,g_inputs[side]);fputs("}\n",f);
        for(unsigned domain=0;domain<2;domain++)
        {
            const auto& b=g_back[side][domain];const auto& m=b.metadata;
            fprintf(f,"{\"type\":\"back\",\"side\":%u,\"domain\":%u,\"valid\":%s,\"nameValid\":%s,\"queryOk\":%s,\"brush\":%d,\"name\":",side,domain+1,m.valid?"true":"false",m.nameValid?"true":"false",b.queryOk?"true":"false",m.brush);
            C::String(f,m.name);fputs(",\"ray\":",f);C::Words(f,&b.ray,20);fputs(",\"trace\":",f);C::Words(f,&m.trace,21);fputs(",\"sources\":",f);C::Attribution(f,b.sources);fputs("}\n",f);
        }
    }
    for(unsigned i=0;i<H::Count;i++)
    {
        const auto& m=g_models[i];fprintf(f,"{\"type\":\"model\",\"group\":%u,\"sourceSide\":%u,\"empty\":%s,\"origin\":",i,i==H::Remote?1-g_side:g_side,m.pieces.empty()?"true":"false");C::Words(f,&m.origin,3);fputs(",\"angles\":",f);C::Words(f,&m.angles,3);fputs(",\"pieces\":",f);C::Pieces(f,m.pieces);fputs("}\n",f);
    }
    for(unsigned i=0;i<g_count;i++)C::WriteRecord(f,g_records[i]);
    fprintf(f,"{\"complete\":true,\"records\":%u,\"created\":%u,\"destroyed\":%u,\"errors\":%u,\"restartRequired\":%s,\"wrongThread\":%u,\"contention\":%u,\"sites\":[",g_count,g_created,g_destroyed,g_errors,g_native.poisoned?"true":"false",g_wrongThread,g_contention.load());
    for(unsigned d=0;d<2;d++)for(unsigned s=0;s<Q::kSites;s++)
    {const auto& c=g_sampler.sites[d][s];fprintf(f,"%s{\"domain\":%u,\"site\":%u,\"seen\":%u,\"inside\":%u,\"sampled\":%u,\"outside\":%u,\"unsupported\":%u,\"invalid\":%u,\"stride\":%u,\"limit\":%u}",d||s?",":"",d+1,s,c.seen,c.inside,c.sampled,c.outside,c.unsupported,c.invalid,c.stride,c.limit);}fputs("]}\n",f);
    const bool written=fflush(f)==0 && !ferror(f),closed=fclose(f)==0;
    if(written && closed){g_pending=false;g_life.Saved(true);U::LogInfo("[PortalGroupProbe] saved=%s records=%u created=%u destroyed=%u errors=%u reason=%s restartRequired=%u readonly=true.\n",g_path,g_count,g_created,g_destroyed,g_errors,g_reason,g_native.poisoned);}
    else U::LogError("[PortalGroupProbe] incomplete write; retained, retry stop.\n");
}
}
bool Prepare(unsigned side,void* originalTraceRay,void* serverEngine,void* clientEngine)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto blocked=P::CheckPreparation(g_active,g_pending,g_native.poisoned,g_life.stage,side);
    if(blocked!=P::PreparationBlock::None)
    {U::LogWarning("[PortalGroupProbe] refused: %s; active=%u pending=%u restartRequired=%u captureStarted=false.\n",P::PreparationReason(blocked),g_active.load(),g_pending.load(),g_native.poisoned);return false;}
    if(!ReadFrame(0,g_render[0]) || !ReadFrame(1,g_render[1])){U::LogWarning("[PortalGroupProbe] refused: both portals must be fully open.\n");return false;}
    auto snapshot=Q::PrepareSnapshot(Modified(),true,[]{return Hooks::EngineTrace::EnsurePortalBspDataReady("c02-group-start");},[]{return G::PortalBspData.IsReady() && G::PortalBspData.IsQueryReady();});
    if(snapshot!=Q::Preparation::Ready){U::LogError("[PortalGroupProbe] refused: unchanged snapshot unavailable reason=%u.\n",unsigned(snapshot));return false;}
    const auto& m=PortalPhysicsProbeFingerprint::modules[1];if(!PortalPhysicsProbe::ValidateModule(m.name,m.sha,m.timestamp,m.size))
    {U::LogError("[PortalGroupProbe] refused: native module identity mismatch; captureStarted=false.\n");return false;}
    auto base=GetModuleHandleA(m.name);auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(base,"CreateInterface"));
    if(!factory || !g_native.Bind(factory("VPhysicsCollision007",nullptr),Address(base)) || !originalTraceRay || !serverEngine || !clientEngine){U::LogError("[PortalGroupProbe] refused: frozen native binding mismatch.\n");return false;}
    g_world=originalTraceRay;g_engines[0]=serverEngine;g_engines[1]=clientEngine;g_side=side;g_generation=G::PortalBspData.GetMapGeneration();
    g_count=g_created=g_destroyed=g_errors=g_wrongThread=0;g_contention=0;g_sampler={};g_fault=false;g_models={};for(auto& v:g_inputs)v.clear();for(auto& sideBack:g_back)for(auto& b:sideBack)b={};
    ++g_attempt;char inputPath[MAX_PATH]{},receiptPath[MAX_PATH]{},digest[65]{};
    if(!PreparationPaths(inputPath,receiptPath)){U::LogError("[PortalGroupProbe] refused: preparation path unavailable; nativeCalls=0 captureStarted=false.\n");return false;}
    g_map=G::PortalBspData.GetSnapshot().mapName;D::Input input{};D::Receipt receipt{};
    input.build=U::PortalFileLog::GetBuildId();input.map=g_map.c_str();input.attempt=g_attempt;input.generation=g_generation;input.side=side;input.thread=GetCurrentThreadId();
    for(unsigned i=0;i<3;++i)input.moduleSha[i]=PortalMovementProbeFingerprint::modules[i].sha;input.moduleSha[3]=m.sha;
    bool ready=false,saved=false;
    try{g_records.reset(new C::Record[C::kRecords]);ready=PrepareModels(input,receipt,saved,inputPath,digest);}
    catch(const std::exception&){receipt.reason="cpp-exception";ready=false;}
    if(ready)if(const char* invalid=Invalid()){receipt.reason=invalid;ready=false;}
    receipt.created=g_created;receipt.ready=ready;
    if(ready && !D::SaveReceipt(receiptPath,inputPath,digest,input,receipt,g_models))
    {receipt.reason="receipt-write";receipt.ready=ready=false;}
    if(!ready)
    {
        Release(&receipt);receipt.created=g_created;receipt.destroyed=g_destroyed;receipt.errors=g_errors;receipt.restartRequired=g_native.poisoned;
        const bool written=saved && D::SaveReceipt(receiptPath,inputPath,digest,input,receipt,g_models);
        const auto& first=receipt.firstFailure;
        U::LogError("[PortalGroupProbe] refused: preparation reason=%s attempt=%u group=%u stage=%s failure=%s piece=%u exception=0x%08x created=%u destroyed=%u errors=%u restartRequired=%u captureStarted=false.\n",
            receipt.reason,g_attempt,receipt.failedGroup,N::Name(first.stage),N::Name(first.reason),first.piece,first.exceptionCode,g_created,g_destroyed,g_errors,g_native.poisoned);
        U::LogError("[PortalGroupProbe] preparation inputSaved=%u receiptSaved=%u input=%s receipt=%s; no query replacement.\n",saved,written,inputPath,receiptPath);return false;
    }
    U::LogInfo("[PortalGroupProbe] preparation attempt=%u input=%s sha256=%s receipt=%s ready=true captureStarted=false.\n",g_attempt,inputPath,digest,receiptPath);
    g_region={Float(g_frames[side].center),{96,96,96}};
    LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);g_frequency=frequency.QuadPart;g_life.Prepare();
    U::LogInfo("[PortalGroupProbe] prepared entry=%s generation=%u ownedModels=%u geometry=polyhedron8 surfaces=engine-values readonly=true.\n",side?"orange":"blue",g_generation,g_created);return true;
}
void Begin(const char* path,unsigned epoch)
{
    std::lock_guard<std::mutex> lock(g_mutex);strcpy_s(g_movement,path);strcpy_s(g_path,path);char* extension=std::strrchr(g_path,'.');if(extension)strcpy_s(extension,MAX_PATH-(extension-g_path),".groups.jsonl");
    if(!g_life.Begin(epoch,g_generation,GetCurrentThreadId())){g_fault=true;return;}
    g_reason="active";g_active=true;Diagnostics();
    U::LogInfo("[PortalGroupProbe] started epoch=%u path=%s diagnostics=%u; real movement is still blocked by original map collision.\n",epoch,g_path,g_count);
}
void Observe(const PortalMovementProbePolicy::Event& source,const void* originalRay,const void* originalTrace,void* engine)
{
    if(!g_active || g_fault)return;std::unique_lock<std::mutex> lock(g_mutex,std::try_to_lock);if(!lock.owns_lock()){++g_contention;return;}
    if(!g_active || g_fault)return;
    const auto gate=g_life.Query(source.epoch,G::PortalBspData.GetMapGeneration(),GetCurrentThreadId(),true);
    if(gate==P::Gate::WrongThread){++g_wrongThread;return;}if(gate==P::Gate::WrongEpoch || gate==P::Gate::Inactive)return;
    if(gate!=P::Gate::Allowed || Invalid()){g_fault=true;return;}
    if(source.domain<1 || source.domain>2 || engine!=g_engines[source.domain-1]){++g_errors;g_fault=true;return;}
    const auto rva=source.caller-Address(GetModuleHandleA(source.domain==1?"server.dll":"client.dll"));const auto site=Q::ClassifySite(source.domain,rva);
    Q::Ray ray;std::memcpy(&ray,source.data,80);const auto eligible=(source.valid&41)==41?Q::InspectRegion(ray,g_region).eligibility:Q::Eligibility::Invalid;
    if(g_sampler.Take(source.domain,site,eligible)!=Q::Selection::Sample)return;
    if(g_count==C::kRecords){++g_errors;g_fault=true;return;}auto& e=g_records[g_count++];e={};
    e.seq=source.seq;e.cmd=source.command;e.tick=source.tick;e.domain=source.domain;e.site=unsigned(site);e.kind=source.kind;e.callerRva=rva;e.mask=source.data[20];e.thread=source.thread;e.ray=ray;
    std::memcpy(&e.original,source.data+29,84);const bool ok=Query(e,engine);Q::Ray actualRay;Q::Trace actualTrace;
    e.originalUnchanged=N::Copy(originalRay,&actualRay,80) && N::Copy(originalTrace,&actualTrace,84) && !std::memcmp(&actualRay,&ray,80) && !std::memcmp(&actualTrace,&e.original,84);
    e.ok=ok && e.originalUnchanged;if(!e.ok){++g_errors;g_fault=true;}
}
void Finish(const char* reason)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if(g_active.exchange(false)){g_reason=reason;g_life.Stop();Release();g_pending=true;}Save();
}
const char* InvalidationReason()
{
    if(!g_active)return nullptr;std::lock_guard<std::mutex> lock(g_mutex);
    if(!g_active)return nullptr;if(auto reason=Invalid())return reason;return g_fault?"group-query-fault":nullptr;
}
bool Busy(){return g_active || g_pending;}
void Report()
{
    std::lock_guard<std::mutex> lock(g_mutex);unsigned real[2]{};for(unsigned i=0;i<g_count;i++)if(!g_records[i].synthetic)++real[g_records[i].domain-1];
    U::LogInfo("[PortalGroupProbe] active=%u pending=%u entry=%s generation=%u samples=%u realServer=%u realClient=%u created=%u destroyed=%u errors=%u restartRequired=%u usage=portal_group_probe start <blue|orange>; / stop; / status;.\n",g_active.load(),g_pending.load(),g_side?"orange":"blue",g_generation,g_count,real[0],real[1],g_created,g_destroyed,g_errors,g_native.poisoned);
}
}
