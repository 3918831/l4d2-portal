#include "PortalStaticGeometryProbe.h"
#include "PortalProductionSource.h"
#include "PortalStaticGeometryCapture.h"
#include "PortalStaticNative.h"
#include "PortalStaticMetadata.h"
#include "PortalModelPoseCapture.h"
#include "PortalGroupCapture.h"
#include "PortalGroupPreparation.h"
#include "PortalBspData.h"
#include "PortalBspCollisionCarver.h"
#include "PortalPhysicsProbe.h"
#include "PortalMovementProbe.h"
#include "PortalMovementProbeFingerprint.h"
#include "PortalPhysicsProbeFingerprint.h"
#include "L4D2_Portal.h"
#include "../Hooks/EngineTrace/EngineTrace.h"
#include "../Util/Logger/Logger.h"
#include <atomic>
#include <cmath>
#include <mutex>

namespace PortalStaticGeometryProbe
{
namespace
{
    namespace H=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;namespace N=PortalGroupNative;
    namespace S=PortalStaticGeometry;namespace C=PortalGroupCapture;namespace R=PortalStaticGeometryCapture;
    std::atomic<bool> pending{false},active{false};std::mutex mutex;
    PortalStaticNative::Extractor extractor;std::uintptr_t engine=0;
    FILE* file=nullptr;char path[MAX_PATH]{};unsigned thread=0,generation=0,attempt=0,wrongThread=0;
    bool geometryComplete=false,propMetadataComplete=false,models[2]{},poses[2]{};H::Frame frames[2];
    class Memory final:public PortalBsp::IMemoryReader
    {
        bool Read(std::uintptr_t address,void* out,std::size_t bytes)const override
        {return bytes<=UINT32_MAX && IsReadableRange(address,bytes) && N::Copy(reinterpret_cast<void*>(address),out,unsigned(bytes));}
        bool IsReadableRange(std::uintptr_t address,std::size_t bytes)const override
        {
            if(!address || !bytes || bytes>UINT32_MAX || address>UINT32_MAX-bytes)return false;
            const auto end=address+bytes;
            while(address<end)
            {
                MEMORY_BASIC_INFORMATION region{};
                if(VirtualQuery(reinterpret_cast<void*>(address),&region,sizeof(region))!=sizeof(region)
                    || region.State!=MEM_COMMIT || (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
                const auto next=reinterpret_cast<std::uintptr_t>(region.BaseAddress)+region.RegionSize;
                if(next<=address)return false;address=next;
            }
            return true;
        }
    } memory;
    bool Modified(){return G::PortalBspCollisionCarver.IsPhase1Enabled() || G::PortalBspCollisionCarver.IsCarvingActive();}
    bool ReadFrame(unsigned side,H::Frame& frame)
    {
        const auto& p=side?G::G_L4D2Portal.g_OrangePortal:G::G_L4D2Portal.g_BluePortal;
        if(!p.bIsActive || p.bIsClosing || p.animState!=PORTAL_ANIM_OPEN)return false;
        frame={{p.origin.x,p.origin.y,p.origin.z},{p.angles.x,p.angles.y,p.angles.z}};
        for(unsigned i=0;i<3;++i)if(!std::isfinite(frame.center[i]) || !std::isfinite(frame.angles[i]))return false;return true;
    }
    bool Valid()
    {
        if(Modified() || !G::PortalBspData.IsQueryReady() || G::PortalBspData.GetMapGeneration()!=generation)return false;
        for(unsigned side=0;side<2;++side){H::Frame now;if(!ReadFrame(side,now))return false;for(unsigned i=0;i<3;++i)if(now.center[i]!=frames[side].center[i] || now.angles[i]!=frames[side].angles[i])return false;}return true;
    }
    bool Flush(){return file && fflush(file)==0 && !ferror(file);}
    void Finish(const char* reason)
    {
        active=false;pending=false;if(!file)return;
        fprintf(file,"{\"type\":\"end\",\"geometryComplete\":%s,\"modelBoundsObserved\":[%s,%s],\"calibrationReady\":false,\"queryComplete\":false,\"created\":%u,\"released\":%u,\"creationLimit\":%u,\"retained\":%u,\"restartRequired\":%s,\"wrongThread\":%u,\"reason\":",
            geometryComplete?"true":"false",models[0]?"true":"false",models[1]?"true":"false",extractor.created,extractor.released,extractor.creationLimit,unsigned(reinterpret_cast<std::uintptr_t>(extractor.retained)),extractor.poisoned?"true":"false",wrongThread);
        C::String(file,reason);
        fprintf(file,",\"propMetadataComplete\":%s,\"modelPoseObserved\":[%s,%s]}",propMetadataComplete?"true":"false",poses[0]?"true":"false",poses[1]?"true":"false");
        fputc('\n',file);const bool saved=Flush();const bool closed=fclose(file)==0;file=nullptr;
        char digest[65]{};const bool hashed=saved && closed && PortalGroupPreparation::HashFile(path,digest);
        U::LogInfo("[PortalStaticGeometry] stopped reason=%s geometryComplete=%u bounds=%u/%u created=%u released=%u restartRequired=%u saved=%u file=%s sha256=%s calibrationReady=false queryComplete=false movementMutation=false.\n",
            reason,geometryComplete,models[0],models[1],extractor.created,extractor.released,extractor.poisoned,hashed,path,digest);
    }
    bool ModelApi()
    {
        std::uintptr_t table=0;if(!N::Copy(I::ModelInfo,&table,4) || table!=engine+0x3902e4)return false;
        for(const auto& entry:std::array<std::array<unsigned,2>,5>{{{5,0x1b0190},{7,0x1afbd0},{8,0x1afc20},{10,0x1afdd0},{30,0x1b0360}}})
        {std::uintptr_t function=0;if(!N::Copy(reinterpret_cast<void*>(table+entry[0]*4),&function,4) || function!=engine+entry[1])return false;}
        std::uintptr_t renderTable=0,draw=0;
        // Existing CTable hooks function bodies; the interface vtable stays put.
        return N::Copy(I::ModelRender,&renderTable,4) && renderTable==engine+0x373864
            && N::Copy(reinterpret_cast<void*>(renderTable+19*4),&draw,4) && draw==engine+0xe0600;
    }
    bool ModelBounds(const void* model,Q::Vec (&bounds)[4],int& type)
    {
        using Bounds=void(__thiscall*)(void*,const void*,Q::Vec&,Q::Vec&);using Type=int(__thiscall*)(void*,const void*);
        __try
        {
            type=reinterpret_cast<Type>(engine+0x1afdd0)(I::ModelInfo,model);
            reinterpret_cast<Bounds>(engine+0x1afbd0)(I::ModelInfo,model,bounds[0],bounds[1]);
            reinterpret_cast<Bounds>(engine+0x1afc20)(I::ModelInfo,model,bounds[2],bounds[3]);return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool VCollide(const void* model,void*& collide)
    {
        using Call=void*(__thiscall*)(void*,const void*);
        __try{collide=reinterpret_cast<Call>(engine+0x1b0190)(I::ModelInfo,model);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool Studio(const void* model,void*& header)
    {
        using Call=void*(__thiscall*)(void*,const void*);
        __try{header=reinterpret_cast<Call>(engine+0x1b0360)(I::ModelInfo,model);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool Props(unsigned side,const S::Box& box)
    {
        auto list=R::CaptureProps(memory,engine,box,256);
        fprintf(file,"{\"type\":\"prop-inventory\",\"side\":%u,\"complete\":%s,\"available\":%u,\"selected\":%zu,\"reason\":",side,list.complete?"true":"false",list.available,list.values.size());C::String(file,list.reason);fputs("}\n",file);
        if(!list.complete)return false;bool complete=true;
        for(const auto& p:list.values)
        {
            fprintf(file,"{\"type\":\"prop-begin\",\"side\":%u,\"index\":%u,\"solid\":%u,\"sourceHandleObject\":%u,\"model\":%u,\"origin\":",side,p.index,p.solid,p.handleObject,p.model);
            C::Vector(file,p.origin);fputs(",\"rotation\":[",file);for(unsigned i=0;i<3;++i){if(i)fputc(',',file);C::Vector(file,p.rotation.row[i]);}fputs("]}\n",file);
            if(!Flush())return false;
            void* studio=nullptr;
            if(!Studio(reinterpret_cast<void*>(p.model),studio))
            {propMetadataComplete=false;extractor.poisoned=true;extractor.reason="modelinfo-studio-exception";return false;}
            const auto properties=PortalStaticMetadata::ReadStudio(memory,reinterpret_cast<std::uintptr_t>(studio));
            propMetadataComplete=propMetadataComplete && properties.complete;
            fprintf(file,"{\"type\":\"prop-studio\",\"side\":%u,\"index\":%u,\"complete\":%s,\"contents\":%u,\"surfaceProps\":%u,\"reason\":",side,p.index,properties.complete?"true":"false",properties.contents,unsigned(properties.surfaceProps));
            C::String(file,properties.reason);fputs("}\n",file);if(!Flush())return false;
            if(p.solid==2)
            {
                auto piece=H::Box(p.bounds.mins,p.bounds.maxs);piece.contents=0;fprintf(file,"{\"type\":\"prop-box\",\"side\":%u,\"index\":%u,\"metadataComplete\":false,\"piece\":",side,p.index);C::Piece(file,piece);fputs("}\n",file);continue;
            }
            if(p.solid!=6){fputs("{\"type\":\"prop-failure\",\"reason\":\"unsupported-solid\"}\n",file);complete=false;continue;}
            void* borrowed=nullptr;std::uint16_t rawCount=0;std::uint32_t solids=0;
            if(!VCollide(reinterpret_cast<void*>(p.model),borrowed))
            {extractor.poisoned=true;extractor.reason="modelinfo-vcollide-exception";return false;}
            if(!borrowed || !N::Copy(borrowed,&rawCount,2)
                || !(rawCount&0x7fff) || (rawCount&0x7fff)>64 || !N::Copy(static_cast<char*>(borrowed)+4,&solids,4) || !solids)
            {fputs("{\"type\":\"prop-failure\",\"reason\":\"vcollide-unavailable\"}\n",file);complete=false;continue;}
            fprintf(file,"{\"type\":\"prop-solids\",\"side\":%u,\"index\":%u,\"count\":%u}\n",side,p.index,unsigned(rawCount&0x7fff));
            for(unsigned solid=0;solid<unsigned(rawCount&0x7fff);++solid)
            {
                void* model=nullptr;std::vector<H::Piece> pieces;
                fprintf(file,"{\"type\":\"prop-solid-begin\",\"side\":%u,\"index\":%u,\"solidIndex\":%u}\n",side,p.index,solid);if(!Flush())return false;
                if(!N::Copy(reinterpret_cast<void*>(solids+solid*4),&model,4))
                {fputs("{\"type\":\"prop-failure\",\"reason\":\"solid-pointer-read\"}\n",file);complete=false;continue;}
                if(!extractor.Copy(model,pieces))
                {
                    fputs("{\"type\":\"prop-failure\",\"reason\":",file);C::String(file,extractor.reason);fputs("}\n",file);complete=false;
                    if(extractor.poisoned)return false;continue;
                }
                // Local-space values plus the exact matrix: no reconstruction,
                // guessed per-prop contents, or changed host collide object.
                fprintf(file,"{\"type\":\"prop-solid\",\"side\":%u,\"index\":%u,\"solidIndex\":%u,\"metadataComplete\":false,\"localPieces\":",side,p.index,solid);C::Pieces(file,pieces);fputs("}\n",file);
            }
        }
        return complete && Flush();
    }
    bool Brushes(unsigned side,const S::Box& box)
    {
        const auto midpoint=H::Scale(H::Add(box.mins,box.maxs),.5),extent=H::Scale(H::Add(box.maxs,H::Scale(box.mins,-1)),.5);
        const Q::Region region{{float(midpoint.x),float(midpoint.y),float(midpoint.z)},{float(extent.x),float(extent.y),float(extent.z)}};
        const auto view=G::PortalBspData.GetQueryStorage().View();const auto candidates=Q::Collect(view,region,2048);
        fprintf(file,"{\"type\":\"brush-inventory\",\"side\":%u,\"complete\":%s,\"selected\":%zu,\"reason\":",side,candidates.ok?"true":"false",candidates.brushes.size());C::String(file,candidates.reason);fputs("}\n",file);
        if(!candidates.ok)return false;
        for(unsigned brush:candidates.brushes)
        {
            Q::GeometrySnapshot source;if(!Q::CaptureGeometry(view.geometry,brush,{},source))return false;
            H::Piece piece;piece.brush=int(brush);piece.contents=source.contents;
            for(unsigned i=0;i<source.planes.size();++i){const auto& a=source.planes[i];piece.planes.push_back({{a.normal.x,a.normal.y,a.normal.z},a.distance,{int(brush),source.planeIndices[i],source.sideIndices[i],source.box?int(i):-1,H::Cut::Original}});}
            fprintf(file,"{\"type\":\"brush-planes\",\"side\":%u,\"piece\":",side);C::Piece(file,piece);fputs("}\n",file);
        }
        return Flush();
    }
    bool Displacements(unsigned side,const S::Box& box)
    {
        auto captured=R::CaptureDisplacements(memory,engine,box,65536);
        fprintf(file,"{\"type\":\"displacement-inventory\",\"side\":%u,\"complete\":%s,\"available\":%u,\"visited\":%u,\"selectedTriangles\":%zu,\"reason\":",side,captured.complete?"true":"false",captured.available,captured.visited,captured.triangles.size());C::String(file,captured.reason);fputs("}\n",file);
        for(const auto& t:captured.triangles)
        {
            fprintf(file,"{\"type\":\"displacement-triangle\",\"side\":%u,\"source\":%llu,\"primitive\":%u,\"contents\":%u,\"flags\":%u,\"triangleFlags\":%u,\"surface\":%d,\"surfaceBack\":%d,\"points\":[",side,t.source,t.primitive,t.contents,t.flags,t.triangleFlags,t.surface,t.surfaceBack);
            for(unsigned i=0;i<3;++i){if(i)fputc(',',file);C::Vector(file,t.points[i]);}fputs("]}\n",file);
        }
        return captured.complete && Flush();
    }
    void Start()
    {
        if(extractor.poisoned || extractor.retained || Modified() || PortalMovementProbe::Busy() || PortalPhysicsProbe::Busy()
            || !ReadFrame(0,frames[0]) || !ReadFrame(1,frames[1]))
        {U::LogWarning("[PortalStaticGeometry] refused: restart if poisoned; close other probes, disable BSP carving and fully open both portals.\n");return;}
        const auto& e=PortalMovementProbeFingerprint::modules[0];const auto& v=PortalPhysicsProbeFingerprint::modules[1];
        if(!PortalPhysicsProbe::ValidateModule(e.name,e.sha,e.timestamp,e.size) || !PortalPhysicsProbe::ValidateModule(v.name,v.sha,v.timestamp,v.size))
        {U::LogError("[PortalStaticGeometry] refused: frozen module mismatch.\n");return;}
        engine=reinterpret_cast<std::uintptr_t>(GetModuleHandleA(e.name));auto physics=GetModuleHandleA(v.name);
        auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(physics,"CreateInterface"));
        if(!ModelApi() || !factory || !extractor.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(physics))
            || !Hooks::EngineTrace::EnsurePortalBspDataReady("task4-static-capture") || !G::PortalBspData.IsQueryReady())
        {U::LogError("[PortalStaticGeometry] refused: model/native binding or map snapshot unavailable.\n");return;}
        thread=GetCurrentThreadId();generation=G::PortalBspData.GetMapGeneration();models[0]=models[1]=false;poses[0]=poses[1]=false;wrongThread=0;propMetadataComplete=true;
        extractor.created=extractor.released=0;extractor.creationLimit=2048;geometryComplete=false;
        const char* module=U::PortalFileLog::GetLoadedModulePath();const char* slash=std::strrchr(module,'\\');if(!slash)return;
        SYSTEMTIME now{};GetSystemTime(&now);++attempt;
        if(sprintf_s(path,"%.*s\\PortalStaticGeometry_%04u%02u%02u_%02u%02u%02u_%u_%u.jsonl",int(slash-module),module,now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,GetCurrentProcessId(),attempt)<0 || fopen_s(&file,path,"wb") || !file)return;
        fputs("{\"schema\":\"portal-static-geometry-2\",\"build\":",file);C::String(file,U::PortalFileLog::GetBuildId());fputs(",\"map\":",file);C::String(file,G::PortalBspData.GetSnapshot().mapName.c_str());
        fprintf(file,",\"generation\":%u,\"thread\":%u,\"readonly\":true,\"bspMutation\":false,\"movementReplacement\":false,\"features\":[\"prop-studio\",\"model-pose\"],\"moduleSha\":[",generation,thread);C::String(file,e.sha);fputc(',',file);C::String(file,v.sha);fputs("],\"renderFrames\":[",file);C::Frame(file,frames[0]);fputc(',',file);C::Frame(file,frames[1]);fputs("]}\n",file);
        if(!Flush()){Finish("file-write");return;}
        geometryComplete=true;
        for(unsigned side=0;side<2;++side)
        {
            S::Box box;H::CandidateBounds(frames[side],box.mins,box.maxs);
            fprintf(file,"{\"type\":\"region\",\"side\":%u,\"mins\":",side);C::Vector(file,box.mins);fputs(",\"maxs\":",file);C::Vector(file,box.maxs);fputs("}\n",file);
            const bool brushes=Brushes(side,box),displacements=Displacements(side,box),props=Props(side,box);
            geometryComplete=geometryComplete && brushes && displacements && props;
            if(extractor.poisoned){Finish(extractor.reason);return;}
        }
        if(!Valid()){geometryComplete=false;Finish("map-or-pair-changed");return;}
        active=true;U::LogInfo("[PortalStaticGeometry] captured geometryComplete=%u; look at both portals, then portal_static_probe stop; file=%s. No movement replacement.\n",geometryComplete,path);
    }
}
void Command(const char* action)
{
    std::lock_guard<std::mutex> lock(mutex);
    if(!std::strcmp(action,"start"))
    {
        if(active || pending){U::LogWarning("[PortalStaticGeometry] already active or queued.\n");return;}
        pending=true;U::LogInfo("[PortalStaticGeometry] queued for next main frame.\n");return;
    }
    if(!std::strcmp(action,"stop")){Finish("console-stop");return;}
    U::LogInfo("[PortalStaticGeometry] active=%u pending=%u geometryComplete=%u modelBounds=%u/%u propMetadata=%u modelPose=%u/%u restartRequired=%u file=%s.\n",
        active.load(),pending.load(),geometryComplete,models[0],models[1],propMetadataComplete,poses[0],poses[1],extractor.poisoned,path);
}
void Frame()
{
    if(!pending && !active)return;std::lock_guard<std::mutex> lock(mutex);
    if(pending.exchange(false))try{Start();}catch(...){geometryComplete=false;Finish("cpp-exception");}
    if(active && (!Valid() || thread!=GetCurrentThreadId())){geometryComplete=false;Finish("context-invalidated");}
}
void LevelShutdown(){std::lock_guard<std::mutex> lock(mutex);geometryComplete=false;Finish("level-shutdown");}
bool Busy(){return active.load()||pending.load();}
void ObserveModel(const void* model,const char* name,const Vector& origin,const QAngle& angles,
    const void* studioHeader,const void* modelToWorld,const void* boneToWorld)
{
    PortalProductionSource::ObserveModel(name,origin,angles,studioHeader,modelToWorld,boneToWorld);
    if(!active || !name || !model)return;
    const int side=!std::strcmp(name,"models/blackops/portal.mdl")?0:!std::strcmp(name,"models/blackops/portal_og.mdl")?1:-1;
    if(side<0)return;std::lock_guard<std::mutex> lock(mutex);if(!active || models[side])return;
    if(GetCurrentThreadId()!=thread){++wrongThread;return;}
    if(!Valid()){geometryComplete=false;Finish("observation-context-changed");return;}
    Q::Vec bounds[4]{};int type=-1;const bool ok=ModelBounds(model,bounds,type);
    fprintf(file,"{\"type\":\"model-bounds\",\"side\":%d,\"ok\":%s,\"modelType\":%d,\"name\":",side,ok?"true":"false",type);C::String(file,name);
    fputs(",\"drawFrame\":",file);C::Frame(file,{{origin.x,origin.y,origin.z},{angles.x,angles.y,angles.z}});
    fputs(",\"boundsWords\":",file);C::Words(file,bounds,12);fputs(",\"evidence\":\"bounds-only-not-aperture\"}\n",file);
    const auto pose=PortalModelPoseCapture::Read(memory,reinterpret_cast<std::uintptr_t>(studioHeader),
        reinterpret_cast<std::uintptr_t>(modelToWorld),reinterpret_cast<std::uintptr_t>(boneToWorld));
    fprintf(file,"{\"type\":\"model-pose\",\"side\":%d,\"complete\":%s,\"boneCount\":%d,\"modelToWorldWords\":",side,pose.complete?"true":"false",pose.boneCount);
    C::Words(file,pose.modelToWorld.data(),12);fputs(",\"boneToWorldWords\":",file);C::Words(file,pose.boneToWorld.data(),12);
    fputs(",\"reason\":",file);C::String(file,pose.reason);fputs(",\"apertureCertified\":false}\n",file);poses[side]=pose.complete;
    models[side]=ok && Flush();
}
}
