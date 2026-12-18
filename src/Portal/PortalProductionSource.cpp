#include "PortalProductionSource.h"
#include "PortalProductionJob.h"
#include "PortalStaticGeometryProbe.h"
#include "PortalProductionSnapshot.h"
#include "PortalProductionSnapshotLog.h"
#include "PortalStaticQueryOwner.h"
#include "PortalStaticGeometryCapture.h"
#include "PortalStaticNative.h"
#include "PortalMountedAssets.h"
#include "PortalMeasuredAssets.h"
#include "PortalGroupCapture.h"
#include "PortalGroupPreparation.h"
#include "PortalQueryConsumers.h"
#include "PortalTerrainOracle.h"
#include "PortalBspData.h"
#include "PortalBspCollisionCarver.h"
#include "PortalPhysicsProbe.h"
#include "PortalMovementProbe.h"
#include "PortalMovementProbeFingerprint.h"
#include "PortalPhysicsProbeFingerprint.h"
#include "L4D2_Portal.h"
#include "PortalPlacementFloorSnap.h"
#include "../Hooks/EngineTrace/EngineTrace.h"
#include "../Util/Logger/Logger.h"
#include <atomic>
#include <cmath>
#include <mutex>
#include <algorithm>
#include <io.h>

namespace PortalProductionSource
{
namespace
{
    namespace H=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;namespace N=PortalGroupNative;
    namespace S=PortalStaticQuery;namespace P=PortalProductionSnapshot;namespace C=PortalGroupCapture;
    namespace R=PortalStaticGeometryCapture;namespace E=PortalLocalEnvironment;
    std::atomic<int> command{0};std::recursive_mutex mutex;
    bool active=false,poisoned=false,placementEnabled=false,seen[2]{},watching=false,diagnostics=false;
    const char* drawState[2]={"idle","idle"};
    bool loggedIncomplete[2]{};
    std::uint64_t attemptedRevision=0;
    unsigned thread=0,attempt=0,collectionStarted=0,created=0,destroyed=0,queries=0,unavailable=0,terrainQueries=0,terrainUnavailable=0;
    std::uintptr_t engine=0;N::Adapter native;PortalStaticNative::Extractor extractor;PortalMountedAssets::Reader files;
    std::unique_ptr<PortalStaticQueryOwner::Owner> owner;
    PortalSharedCalibration::Input calibration;
    std::shared_ptr<const PortalSharedCalibration::Pair> shared;
    PortalProductionJob::Job inputs;
    std::uint64_t inputRevision=1,observedInputRevision=0;
    FILE* log=nullptr;char path[MAX_PATH]{};
    const char* lastOutcome="not-started";
    const char* collectionStage="not-started";
    unsigned collectionSide=UINT32_MAX,collectionSource=UINT32_MAX;
    const char* MissingDraw()
    {
        if(!seen[0]&&!seen[1])return "both";
        return !seen[0]?"blue":!seen[1]?"orange":"none";
    }
    class Memory final:public PortalBsp::IMemoryReader
    {
        bool IsReadableRange(std::uintptr_t address,std::size_t bytes)const override
        {
            if(!address||!bytes||bytes>UINT32_MAX||address>UINT32_MAX-bytes)return false;const auto end=address+bytes;
            while(address<end){MEMORY_BASIC_INFORMATION r{};if(VirtualQuery(reinterpret_cast<void*>(address),&r,sizeof(r))!=sizeof(r)
                ||r.State!=MEM_COMMIT||(r.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
                const auto next=reinterpret_cast<std::uintptr_t>(r.BaseAddress)+r.RegionSize;if(next<=address)return false;address=next;}return true;
        }
        bool Read(std::uintptr_t address,void* out,std::size_t bytes)const override
        {return IsReadableRange(address,bytes)&&N::Copy(reinterpret_cast<void*>(address),out,unsigned(bytes));}
    } memory;
    bool Flush(){return log&&fflush(log)==0&&!ferror(log);}
    void Surface(const S::Surface& s)
    {
        fprintf(log,"{\"complete\":%s,\"name\":",s.complete?"true":"false");C::String(log,s.name.c_str());
        fprintf(log,",\"props\":%u,\"signedProps\":%d,\"flags\":%u,\"disp\":%u}",s.props,s.props<=INT16_MAX?int(s.props):int(s.props)-65536,s.flags,s.displacement);
    }
    void Triangle(const PortalStaticGeometry::Triangle& t)
    {
        fprintf(log,"{\"source\":%llu,\"primitive\":%u,\"contents\":%u,\"flags\":%u,\"triangleFlags\":%u,\"surface\":%d,\"surfaceBack\":%d,\"points\":[",t.source,t.primitive,t.contents,t.flags,t.triangleFlags,t.surface,t.surfaceBack);
        for(unsigned i=0;i<3;++i){if(i)fputc(',',log);C::Vector(log,t.points[i]);}fputs("]}",log);
    }
    bool Current();
    bool Checkpoint(unsigned side,const char* stage,unsigned source=UINT32_MAX)
    {
        collectionSide=side;collectionStage=stage;collectionSource=source;
        fprintf(log,"{\"type\":\"collection-checkpoint\",\"side\":%u,\"source\":%u,\"stage\":",side,source);C::String(log,stage);fputs("}\n",log);
        return Current()&&Flush();
    }
    bool CollectionFailure(const char* reason)
    {
        fprintf(log,"{\"type\":\"collection-failure\",\"side\":%u,\"source\":%u,\"stage\":",collectionSide,collectionSource);
        C::String(log,collectionStage);fputs(",\"reason\":",log);C::String(log,reason);fputs("}\n",log);Flush();
        U::LogWarning("[PortalProduction] collection failed side=%u source=%u stage=%s reason=%s.\n",collectionSide,collectionSource,collectionStage,reason);
        U::PortalFileLog::Flush();return false;
    }
    static_assert(sizeof(Ray_t)==80&&sizeof(trace_t)==84,"verified retail trace ABI");
    bool TraceOriginal(const Ray_t& ray,unsigned mask,ITraceFilter* filter,trace_t* result)
    {__try{I::EngineTrace->TraceRay(ray,mask,filter,result);return true;}__except(EXCEPTION_EXECUTE_HANDLER){poisoned=true;return false;}}
    bool Modified(){return G::PortalBspCollisionCarver.IsPhase1Enabled()||G::PortalBspCollisionCarver.IsCarvingActive();}
    bool ReadFrame(unsigned side,H::Frame& frame)
    {
        const auto& p=side?G::G_L4D2Portal.g_OrangePortal:G::G_L4D2Portal.g_BluePortal;
        if(!p.bIsActive||p.bIsClosing||p.animState!=PORTAL_ANIM_OPEN||std::fabs(p.currentScale-1)>1e-4)return false;
        frame={{p.origin.x,p.origin.y,p.origin.z},{p.angles.x,p.angles.y,p.angles.z}};
        for(unsigned i=0;i<3;++i)if(!std::isfinite(frame.center[i])||!std::isfinite(frame.angles[i]))return false;return true;
    }
    bool Current()
    {
        if(inputRevision!=observedInputRevision||Modified()||thread!=GetCurrentThreadId()||!G::PortalBspData.IsQueryReady()||calibration.version.map!=G::PortalBspData.GetMapGeneration())return false;
        for(unsigned side=0;side<2;++side){H::Frame f;if(!ReadFrame(side,f))return false;for(unsigned a=0;a<3;++a)
            if(f.center[a]!=calibration.observed[side].context.renderFrame.center[a]||f.angles[a]!=calibration.observed[side].context.renderFrame.angles[a])return false;}return true;
    }
    bool ReadInputContext(const PortalProductionInput::Lease& lease,PortalProductionInput::Context& observed)
    {
        if(!lease||Modified()||!G::PortalBspData.IsQueryReady())return false;
        observed.version={G::PortalBspData.GetMapGeneration(),lease->version.pair};
        observed.mapName=G::PortalBspData.GetSnapshot().mapName;observed.thread=GetCurrentThreadId();
        // Portal operations always Revoke, even if the resulting pose is equal.
        // These live frames are an additional check, not the pair ABA identity.
        return ReadFrame(0,observed.render[0])&&ReadFrame(1,observed.render[1]);
    }
    bool ModuleHash(const char* name,const char* expected)
    {char file[MAX_PATH],digest[65];const auto module=GetModuleHandleA(name);return module&&GetModuleFileNameA(module,file,MAX_PATH)
        &&PortalGroupPreparation::HashFile(file,digest)&&!std::strcmp(digest,expected);}
    bool ModelApi()
    {
        std::uintptr_t table=0;if(!N::Copy(I::ModelInfo,&table,4)||table!=engine+0x3902e4)return false;
        for(const auto& slot:std::array<std::array<unsigned,2>,2>{{{5,0x1b0190},{30,0x1b0360}}})
        {std::uintptr_t fn=0;if(!N::Copy(reinterpret_cast<void*>(table+slot[0]*4),&fn,4)||fn!=engine+slot[1])return false;}return true;
    }
    bool ModelData(std::uint32_t model,unsigned rva,void*& data)
    {
        __try{using F=void*(__thiscall*)(void*,const void*);data=reinterpret_cast<F>(engine+rva)(I::ModelInfo,reinterpret_cast<void*>(model));return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){poisoned=true;return false;}
    }
    void Finish(const char* reason)
    {
        active=false;
        if(owner)
        {
            const auto status=owner->Retire();const auto& report=owner->LastReport();created+=report.created;destroyed+=report.destroyed;
            if(status!=E::Status::Ok)poisoned=true;
            if(log)fprintf(log,"{\"type\":\"owner-cleanup\",\"status\":%u,\"created\":%u,\"destroyed\":%u,\"failedModel\":%u,\"stage\":\"%s\",\"soupRetained\":%u}\n",unsigned(status),report.created,report.destroyed,report.failedGroup,N::Name(report.firstFailure.stage),unsigned(report.firstFailure.soup));
            if(!poisoned)owner.reset();
        }
        poisoned=poisoned||extractor.poisoned||files.poisoned;
        if(poisoned){inputs.Poison();watching=false;}
        else if(std::strcmp(reason,"bounded-production-complete")&&std::strcmp(reason,"continuous-source-complete"))inputs.Revoke();
        if(log)
        {
            lastOutcome=reason;
            if(!seen[0]||!seen[1])
                fprintf(log,"{\"type\":\"draw-wait\",\"missing\":\"%s\",\"blue\":\"%s\",\"orange\":\"%s\"}\n",
                    MissingDraw(),drawState[0],drawState[1]);
            fprintf(log,"{\"type\":\"end\",\"reason\":");C::String(log,reason);
            fprintf(log,",\"queries\":%u,\"unavailable\":%u,\"created\":%u,\"destroyed\":%u,\"extracted\":%u,\"extractionReleased\":%u,\"restartRequired\":%s,\"movementReplacement\":false,\"sharedPrepared\":%s,\"collectionSide\":%u,\"collectionSource\":%u,\"collectionStage\":",queries,unavailable,created,destroyed,extractor.created,extractor.released,poisoned?"true":"false",shared&&shared->version.pair==calibration.version.pair?"true":"false",collectionSide,collectionSource);
            C::String(log,collectionStage);fprintf(log,",\"terrainQueries\":%u,\"terrainUnavailable\":%u}\n",terrainQueries,terrainUnavailable);
            const bool saved=Flush()&&_commit(_fileno(log))==0;const bool closed=fclose(log)==0;log=nullptr;
            if(!saved||!closed){inputs.Revoke();watching=false;lastOutcome=reason="source-save-failed";}
            char hash[65]{};PortalGroupPreparation::HashFile(path,hash);
            U::LogInfo("[PortalProduction] %s queries=%u unavailable=%u models=%u/%u poly=%u/%u restartRequired=%u file=%s sha256=%s.\n",reason,queries,unavailable,created,destroyed,extractor.created,extractor.released,poisoned,path,hash);
            U::PortalFileLog::Flush();
        }
    }
    bool Collect(unsigned side,P::Side& out)
    {
        const auto center=out.calibration.collision.center;
        out.coverage.bounds={H::Add(center,{-256,-256,-256}),H::Add(center,{256,256,256})};
        if(!Checkpoint(side,"brush-inventory"))return CollectionFailure("save-failed");
        const auto view=G::PortalBspData.GetQueryStorage().View();
        const auto list=Q::Collect(view,{{float(center.x),float(center.y),float(center.z)},{256,256,256}},2048);
        fprintf(log,"{\"type\":\"brush-inventory\",\"side\":%u,\"complete\":%s,\"reason\":",side,list.ok?"true":"false");C::String(log,list.reason);
        fprintf(log,",\"available\":%zu,\"selected\":[",view.geometry.brushCount);
        for(unsigned i=0;i<list.brushes.size();++i)fprintf(log,"%s%u",i?",":"",list.brushes[i]);fputs("]}\n",log);
        if(!list.ok)return CollectionFailure(list.reason);
        for(unsigned index:list.brushes)
        {
            if(!Checkpoint(side,"brush-geometry",index))return CollectionFailure("save-failed");
            Q::GeometrySnapshot raw;if(!Q::CaptureGeometry(view.geometry,index,{},raw))return CollectionFailure("capture-geometry-unavailable");
            P::Brush b;b.shape.brush=int(index);b.shape.contents=raw.contents;
            for(unsigned i=0;i<raw.planes.size();++i){const auto& p=raw.planes[i];b.shape.planes.push_back({{p.normal.x,p.normal.y,p.normal.z},p.distance,{int(index),raw.planeIndices[i],raw.sideIndices[i],raw.box?int(i):-1,H::Cut::Original}});}
            fprintf(log,"{\"type\":\"brush-source\",\"side\":%u,\"firstSide\":%u,\"box\":%s,\"piece\":",side,raw.firstSide,raw.box?"true":"false");C::Piece(log,b.shape);fputs("}\n",log);
            if(!Checkpoint(side,"brush-metadata",index))return CollectionFailure("save-failed");
            PortalBrushMetadata::ReadDiagnostics diagnostic;
            b.metadata=PortalBrushMetadata::Read(memory,{G::PortalBspData.GetSnapshot().base,calibration.version.map,true},raw,Current,&diagnostic);
            fprintf(log,"{\"type\":\"brush-metadata\",\"side\":%u,\"index\":%u,\"complete\":%s,\"reason\":",side,index,b.metadata.complete?"true":"false");C::String(log,b.metadata.reason);fputs(",\"faces\":[",log);
            for(unsigned i=0;i<b.metadata.faces.size();++i){const auto& face=b.metadata.faces[i];fprintf(log,"%s{\"index\":%u,\"bevel\":%s,\"surface\":",i?",":"",face.index,face.bevel?"true":"false");Surface(face.surface);fputc('}',log);}
            fprintf(log,"],\"readDiagnostic\":{\"face\":%u,\"index\":%u,\"address\":%llu,\"surfaceRead\":%s,\"nameRead\":%s,\"nameAddress\":%u,\"props\":%u,\"signedProps\":%d,\"flags\":%u,\"name\":",diagnostic.face,diagnostic.index,diagnostic.address,diagnostic.surfaceRead?"true":"false",diagnostic.nameRead?"true":"false",diagnostic.nameAddress,diagnostic.props,diagnostic.props<=INT16_MAX?int(diagnostic.props):int(diagnostic.props)-65536,diagnostic.flags);
            C::String(log,diagnostic.name.c_str());fputs("}}\n",log);
            if(!b.metadata.complete)return CollectionFailure(b.metadata.reason);
            if(!Checkpoint(side,"brush-make",index))return CollectionFailure("save-failed");
            const auto made=raw.contents?H::Make(b.shape):H::Result::Ok;
            fprintf(log,"{\"type\":\"brush-build\",\"side\":%u,\"index\":%u,\"result\":%u,\"vertices\":%zu}\n",side,index,unsigned(made),b.shape.vertices.size());
            if(made!=H::Result::Ok)return CollectionFailure("convex-value-build-failed");out.brushes.push_back(std::move(b));
        }
        // Carrying surface is selected from the verified brush faces at the
        // collision plane; ambiguous distinct surfaces refuse generated cuts.
        if(!Checkpoint(side,"carrying-surface"))return CollectionFailure("save-failed");
        const auto forward=H::Apply(H::Rotation(out.calibration.collision.angles),{1,0,0});bool surfaceFound=false;
        for(const auto& b:out.brushes)for(const auto& face:b.metadata.faces)
        {
            if(face.bevel||H::Dot(face.plane.normal,forward)<.9999||std::fabs(H::Dot(face.plane.normal,center)-face.plane.distance)>.125)continue;
            bool inside=true;for(const auto& plane:b.shape.planes)if(H::Dot(plane.normal,center)-plane.distance>.125)inside=false;
            fprintf(log,"{\"type\":\"carrying-candidate\",\"side\":%u,\"brush\":%u,\"face\":%u,\"inside\":%s,\"distance\":%.17g,\"surface\":",side,b.metadata.index,face.index,inside?"true":"false",H::Dot(face.plane.normal,center)-face.plane.distance);Surface(face.surface);fputs("}\n",log);
            if(!inside)continue;
            if(surfaceFound&&(out.generated.name!=face.surface.name||out.generated.props!=face.surface.props||out.generated.flags!=face.surface.flags))return CollectionFailure("ambiguous-carrying-surface");
            out.generated=face.surface;surfaceFound=true;
        }
        if(!surfaceFound)return CollectionFailure("carrying-surface-not-found");
        if(!Checkpoint(side,"prop-inventory"))return CollectionFailure("save-failed");
        const auto props=R::CaptureProps(memory,engine,out.coverage.bounds,256);
        fprintf(log,"{\"type\":\"prop-inventory\",\"side\":%u,\"complete\":%s,\"available\":%u,\"selected\":%zu,\"reason\":",side,props.complete?"true":"false",props.available,props.values.size());C::String(log,props.reason);fputs("}\n",log);
        if(!props.complete)return CollectionFailure(props.reason);
        for(const auto& source:props.values)
        {
            P::Prop prop;prop.index=source.index;void* studio=nullptr;
            fprintf(log,"{\"type\":\"prop-source\",\"side\":%u,\"index\":%u,\"solid\":%u,\"model\":%u,\"origin\":",side,source.index,source.solid,source.model);C::Vector(log,source.origin);fputs(",\"bounds\":[",log);C::Vector(log,source.bounds.mins);fputc(',',log);C::Vector(log,source.bounds.maxs);fputs("]}\n",log);
            if(!Checkpoint(side,"prop-studio",source.index))return CollectionFailure("save-failed");
            if(!ModelData(source.model,0x1b0360,studio))return CollectionFailure("studio-native-failed");
            prop.metadata=PortalStaticMetadata::ReadStudio(memory,reinterpret_cast<std::uintptr_t>(studio));
            fprintf(log,"{\"type\":\"prop-metadata\",\"side\":%u,\"index\":%u,\"complete\":%s,\"contents\":%u,\"surfaceProps\":%u,\"reason\":",side,source.index,prop.metadata.complete?"true":"false",prop.metadata.contents,prop.metadata.surfaceProps);C::String(log,prop.metadata.reason);fputs("}\n",log);
            if(!prop.metadata.complete)return CollectionFailure(prop.metadata.reason);
            if(source.solid==2)prop.world={H::Box(source.bounds.mins,source.bounds.maxs)};
            else if(source.solid==6)
            {
                void* collision=nullptr;std::uint16_t count=0;std::uint32_t solids=0;
                if(!Checkpoint(side,"prop-collision",source.index))return CollectionFailure("save-failed");
                if(!ModelData(source.model,0x1b0190,collision)||!N::Copy(collision,&count,2)||!(count&0x7fff)||(count&0x7fff)>64
                    ||!N::Copy(static_cast<char*>(collision)+4,&solids,4)||!solids)return CollectionFailure("collision-solids-unavailable");
                for(unsigned i=0;i<unsigned(count&0x7fff);++i)
                {
                    void* model=nullptr;std::vector<H::Piece> pieces;
                    if(!N::Copy(reinterpret_cast<void*>(solids+4*i),&model,4))return CollectionFailure("collision-solid-unreadable");
                    fprintf(log,"{\"type\":\"extraction-input\",\"side\":%u,\"prop\":%u,\"solid\":%u,\"borrowedCollide\":%u,\"origin\":",side,source.index,i,unsigned(reinterpret_cast<std::uintptr_t>(model)));
                    C::Vector(log,source.origin);fputs(",\"rotation\":[",log);for(unsigned row=0;row<3;++row){if(row)fputc(',',log);C::Vector(log,source.rotation.row[row]);}fputs("]}\n",log);
                    if(!Checkpoint(side,"prop-extraction",source.index))return CollectionFailure("save-failed");
                    if(!extractor.Copy(model,pieces))return CollectionFailure(extractor.reason);
                    fprintf(log,"{\"type\":\"extraction-result\",\"side\":%u,\"prop\":%u,\"solid\":%u,\"pieces\":",side,source.index,i);C::Pieces(log,pieces);fputs("}\n",log);
                    for(auto& piece:pieces){if(!PortalStaticGeometry::TransformConvex(piece,source.rotation,source.origin,piece))return CollectionFailure("prop-transform-failed");prop.world.push_back(std::move(piece));}
                }
            }
            else return CollectionFailure("prop-solid-unsupported");
            out.props.push_back(std::move(prop));
        }
        if(!Checkpoint(side,"displacement-inventory"))return CollectionFailure("save-failed");
        const auto terrain=R::CaptureDisplacements(memory,engine,out.coverage.bounds,65535);
        fprintf(log,"{\"type\":\"displacement-inventory\",\"side\":%u,\"complete\":%s,\"available\":%u,\"visited\":%u,\"triangles\":%zu,\"reason\":",side,terrain.complete?"true":"false",terrain.available,terrain.visited,terrain.triangles.size());C::String(log,terrain.reason);fputs("}\n",log);
        for(const auto& t:terrain.triangles){fprintf(log,"{\"type\":\"displacement-source\",\"side\":%u,\"triangle\":",side);Triangle(t);fputs("}\n",log);}
        if(!terrain.complete)return CollectionFailure(terrain.reason);
        out.triangles=terrain.triangles;out.coverage.completeKinds=S::All;
        fprintf(log,"{\"type\":\"inventory\",\"side\":%u,\"brushes\":%zu,\"props\":%zu,\"displacementAvailable\":%u,\"triangles\":%zu,\"completeKinds\":7}\n",side,out.brushes.size(),out.props.size(),terrain.available,out.triangles.size());
        if(!Current())return CollectionFailure("context-changed");
        return Checkpoint(side,"complete")||CollectionFailure("save-failed");
    }
    bool Persist(const E::Snapshot& models,const S::Scene& scene,unsigned direction)
    {return PortalProductionSnapshotLog::Write(log,models,scene,direction)&&Current()&&Flush()&&_commit(_fileno(log))==0;}
    bool BeginCollection()
    {
        collectionStage="shared-calibration";
        const auto pair=PortalSharedCalibration::Build(calibration);if(!pair){Finish("calibration-unavailable");return false;}shared=pair;
        for(unsigned side=0;side<2;++side)
        {
            const auto& value=pair->sides[side];
            fprintf(log,"{\"type\":\"shared-calibration\",\"side\":%u,\"render\":",side);C::Frame(log,value.render);fputs(",\"collision\":",log);C::Frame(log,value.collision);
            fputs(",\"outline\":[",log);for(unsigned i=0;i<value.observation.outline.count;++i){const auto p=value.observation.outline.vertices[i];fprintf(log,"%s[%.17g,%.17g]",i?",":"",p.left,p.up);}fputs("]}\n",log);
        }
        if(!Flush()){Finish("shared-calibration-save-failed");return false;}
        PortalProductionInput::Context context;context.version=calibration.version;context.mapName=calibration.mapName;context.thread=thread;
        for(unsigned side=0;side<2;++side)context.render[side]=calibration.observed[side].context.renderFrame;
        if(!inputs.Begin(context,*pair)){Finish(inputs.Reason());return false;}
        return true;
    }
    // Explicit finite diagnostic only. Watch mode never executes this oracle batch.
    void RunDiagnostics(const P::Input& input)
    {
        for(unsigned entry=0;entry<2;++entry)
        {
            auto values=P::Build(input,entry);if(!values.ready){Finish(values.reason);return;}
            owner=std::make_unique<PortalStaticQueryOwner::Owner>(native);
            const auto prepared=owner->Prepare(values.models,values.scene,[&](const E::Snapshot& m,const S::Scene& s){return Persist(m,s,entry);});
            if(prepared!=E::Status::Ok){poisoned|=prepared==E::Status::NativeFailed;Finish("preparation-failed");return;}
            if(owner->Publish(values.models.version)!=E::Status::Ok){Finish("publication-failed");return;}
            S::Request request;request.version=input.version;request.domain=PortalStaticMetadata::Domain::Client;
            request.world={request.domain,input.version.map,reinterpret_cast<Q::Word>(I::ClientEntityList->GetClientEntity(0))};request.mask=MASK_PLAYERSOLID;
            const auto frame=values.scene.collision[0];
            for(float x:{24.f,72.f})for(float y:{-40.f,0.f,40.f})for(unsigned kind=0;kind<4;++kind)
            {
                if(!Current()){Finish("context-changed");return;}
                const auto start=frame.Point({x,y,0});PortalQueryConsumers::Sweep sweep;
                sweep.start={float(start.x),float(start.y),float(start.z)};sweep.end=sweep.start;sweep.end.z-=128;
                if(kind){sweep.mins={-8,-8,-8};sweep.maxs={8,8,8};}if(kind==2){sweep.start.z-=64;sweep.end=sweep.start;}
                if(kind==3){const auto exit=frame.Point({-64,y,0});sweep.end={float(exit.x),float(exit.y),float(exit.z)};}
                if(!PortalQueryConsumers::MakeRay(sweep,request.ray)){Finish("query-input-invalid");return;}
                fprintf(log,"{\"type\":\"query-input\",\"direction\":%u,\"sequence\":%u,\"kind\":%u,\"mask\":%u,\"ray\":",entry,queries,kind,request.mask);C::Words(log,&request.ray,20);fputs("}\n",log);if(!Flush()){Finish("query-save-failed");return;}
                const auto result=owner->Query(request);++queries;unavailable+=result.status!=S::Status::CompleteStatic;
                // Read-only original world/props oracle. Portal-cut differences
                // are observations; this is not an equality/pass declaration.
                Ray_t ray;std::memcpy(&ray,&request.ray,sizeof(ray));N::Guarded original;original.Reset();CTraceFilterWorldAndPropsOnly filter;
                if(!TraceOriginal(ray,request.mask,&filter,reinterpret_cast<trace_t*>(&original.trace))||!original.Good()
                    ||std::memcmp(&ray,&request.ray,80)){poisoned=true;Finish("original-trace-failed");return;}
                fprintf(log,"{\"type\":\"query-result\",\"sequence\":%u,\"status\":%u,\"selected\":%u,\"remoteRelevant\":%s,\"reason\":",queries-1,unsigned(result.status),result.selected,result.remoteRelevant?"true":"false");C::String(log,result.reason);
                fputs(",\"candidate\":",log);C::Words(log,&result.trace,21);fputs(",\"original\":",log);C::Words(log,&original.trace,21);fputs(",\"surface\":",log);C::String(log,result.surfaceName.c_str());fputs("}\n",log);
            }
            const auto terrainCases=PortalTerrainOracle::Plan(input.sides[entry].triangles,values.scene.coverage[0].bounds,request.mask);
            fprintf(log,"{\"type\":\"terrain-oracle-plan\",\"direction\":%u,\"sourceTriangles\":%zu,\"cases\":%zu}\n",entry,input.sides[entry].triangles.size(),terrainCases.size());
            for(const auto& test:terrainCases)
            {
                if(!Current()||owner->CurrentPhase()!=E::Phase::Ready){Finish("terrain-context-changed");return;}
                request.ray=test.ray;
                fprintf(log,"{\"type\":\"terrain-oracle-input\",\"direction\":%u,\"sequence\":%u,\"source\":%llu,\"primitive\":%u,\"kind\":%u,\"mask\":%u,\"ray\":",entry,terrainQueries,test.source,test.primitive,test.kind,request.mask);
                C::Words(log,&request.ray,20);fputs("}\n",log);if(!Flush()){Finish("terrain-input-save-failed");return;}
                const auto result=owner->Query(request);++terrainQueries;terrainUnavailable+=result.status!=S::Status::CompleteStatic;
                Ray_t ray;std::memcpy(&ray,&request.ray,sizeof(ray));N::Guarded original;original.Reset();CTraceFilterWorldAndPropsOnly filter;
                if(!TraceOriginal(ray,request.mask,&filter,reinterpret_cast<trace_t*>(&original.trace))||!original.Good()||std::memcmp(&ray,&request.ray,80))
                {poisoned=true;Finish("terrain-original-trace-failed");return;}
                fprintf(log,"{\"type\":\"terrain-oracle-result\",\"sequence\":%u,\"status\":%u,\"selected\":%u,\"remoteRelevant\":%s,\"reason\":",terrainQueries-1,unsigned(result.status),result.selected,result.remoteRelevant?"true":"false");
                C::String(log,result.reason);fputs(",\"candidate\":",log);C::Words(log,&result.trace,21);fputs(",\"original\":",log);C::Words(log,&original.trace,21);
                fputs(",\"surface\":",log);C::String(log,result.surfaceName.c_str());fputs("}\n",log);
                if(!Flush()){Finish("terrain-result-save-failed");return;}
            }
            if(owner->Retire()!=E::Status::Ok){Finish("release-failed");return;}
            created+=owner->LastReport().created;destroyed+=owner->LastReport().destroyed;owner.reset();
        }
        Finish("bounded-production-complete");
    }
    void Start(bool finiteDiagnostic)
    {
        InvalidateInput();observedInputRevision=inputRevision;attemptedRevision=inputRevision;diagnostics=finiteDiagnostic;
        if(active||poisoned||extractor.poisoned||files.poisoned||Modified()||PortalMovementProbe::Busy()||PortalPhysicsProbe::Busy()||PortalStaticGeometryProbe::Busy())
        {U::LogWarning("[PortalProduction] refused: active/poisoned/modified or another probe.\n");return;}
        const auto& e=PortalMovementProbeFingerprint::modules[0];const auto& v=PortalPhysicsProbeFingerprint::modules[1];
        if(!PortalPhysicsProbe::ValidateModule(e.name,e.sha,e.timestamp,e.size)||!PortalPhysicsProbe::ValidateModule(v.name,v.sha,v.timestamp,v.size)
            ||!ModuleHash("filesystem_stdio.dll","0f8b9982b423f6aa447f7bfe66bb0b50abfe0eff497d40538af0beb5c0929638")
            ||!ModuleHash("datacache.dll","adca3059d214ddddaaf575a38c9035898400a7e28c80718d4b2bbcd5700b8044"))
        {U::LogWarning("[PortalProduction] frozen module mismatch.\n");return;}
        engine=reinterpret_cast<std::uintptr_t>(GetModuleHandleA("engine.dll"));
        using Factory=void*(__cdecl*)(const char*,int*);const auto physics=GetModuleHandleA("vphysics.dll"),filesystem=GetModuleHandleA("filesystem_stdio.dll");
        const auto pf=reinterpret_cast<Factory>(GetProcAddress(physics,"CreateInterface")),ff=reinterpret_cast<Factory>(GetProcAddress(filesystem,"CreateInterface"));
        if(!pf||!ff){U::LogWarning("[PortalProduction] interface factory unavailable.\n");return;}
        const bool modelApi=ModelApi(),physicsApi=native.Bind(pf("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(physics));
        const bool soupApi=physicsApi&&native.BindTriangles(reinterpret_cast<std::uintptr_t>(physics));
        const bool extractionApi=physicsApi&&extractor.Bind(native.api,reinterpret_cast<std::uintptr_t>(physics));
        const bool filesApi=files.Bind(ff("VBaseFileSystem012",nullptr),reinterpret_cast<std::uintptr_t>(filesystem));
        const bool map=Hooks::EngineTrace::EnsurePortalBspDataReady("source-production")&&G::PortalBspData.IsQueryReady();
        U::LogInfo("[PortalProduction] bindings model=%u convex=%u soup=%u extractor=%u filesystem=%u map=%u.\n",modelApi,physicsApi,soupApi,extractionApi,filesApi,map);
        if(!modelApi||!physicsApi||!soupApi||!extractionApi||!filesApi||!map)return;
        if(attempt==UINT32_MAX){ReportNativeFailure();return;}
        calibration={};calibration.version={G::PortalBspData.GetMapGeneration(),++attempt};calibration.mapName=G::PortalBspData.GetSnapshot().mapName;
        for(unsigned side=0;side<2;++side)
        {
            H::Frame frame;if(!ReadFrame(side,frame)){U::LogWarning("[PortalProduction] open both portals fully first.\n");return;}
            calibration.measured[side]=PortalMeasuredAssets::Measurement(side);
            calibration.observed[side].context={calibration.version.map,calibration.version.pair,side,frame};
            seen[side]=loggedIncomplete[side]=false;drawState[side]="no-main-draw";
        }
        thread=GetCurrentThreadId();collectionStarted=GetTickCount();created=destroyed=queries=unavailable=terrainQueries=terrainUnavailable=0;extractor.created=extractor.released=0;extractor.creationLimit=2048;
        collectionStage="waiting-for-draw";collectionSide=collectionSource=UINT32_MAX;lastOutcome="running";
        const char* module=U::PortalFileLog::GetLoadedModulePath();const char* slash=std::strrchr(module,'\\');if(!slash)return;
        SYSTEMTIME now{};GetSystemTime(&now);if(sprintf_s(path,"%.*s\\PortalProduction_%04u%02u%02u_%02u%02u%02u_%u_%u.jsonl",int(slash-module),module,now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,GetCurrentProcessId(),attempt)<0||fopen_s(&log,path,"wb")||!log)return;
        active=true;fputs(diagnostics?"{\"schema\":\"portal-production-2\",\"build\":" : "{\"schema\":\"portal-production-source-1\",\"build\":",log);C::String(log,U::PortalFileLog::GetBuildId());
        fprintf(log,",\"movementReplacement\":false,\"bspWrites\":0,\"mapGeneration\":%llu,\"pair\":%llu,\"mapName\":",calibration.version.map,calibration.version.pair);C::String(log,calibration.mapName.c_str());
        fputs(",\"frames\":[",log);C::Frame(log,calibration.observed[0].context.renderFrame);fputc(',',log);C::Frame(log,calibration.observed[1].context.renderFrame);fputs("]}\n",log);
        for(unsigned side=0;side<2;++side)
        {
            const auto& expected=calibration.measured[side].asset;std::string mdl,vvd;const auto vertexName=expected.modelName.substr(0,expected.modelName.size()-3)+"vvd";
            const bool ok=files.Hash(expected.modelName.c_str(),mdl)&&files.Hash(vertexName.c_str(),vvd);
            fprintf(log,"{\"type\":\"mounted-asset\",\"side\":%u,\"mdlSha256\":",side);C::String(log,mdl.c_str());fputs(",\"vvdSha256\":",log);C::String(log,vvd.c_str());fputs("}\n",log);
            if(!ok||mdl!=expected.mdlSha256||vvd!=expected.vvdSha256){Finish("mounted-asset-mismatch");return;}
            calibration.observed[side].asset={expected.modelName,mdl,vvd,expected.revision};
        }
        if(!Flush()){Finish("save-failed");return;}U::LogInfo("[PortalProductionSource] waiting for both model observations; mode=%s.\n",diagnostics?"finite-diagnostic":"continuous-values");
    }
}
void Request(Action action)
{
    if(action!=Action::Status){command=int(action);return;}
    std::lock_guard<std::recursive_mutex> lock(mutex);
    U::LogInfo("[PortalProductionSource] outcome=%s watching=%u active=%u seen=%u/%u input=%u shared=%u placement=%u queries=%u models=%u/%u restartRequired=%u stage=%s side=%u source=%u file=%s.\n",
        lastOutcome,watching,active,seen[0],seen[1],bool(inputs.Acquire()),bool(shared),placementEnabled,queries,created,destroyed,poisoned,collectionStage,collectionSide,collectionSource,path);
    if(active&&(!seen[0]||!seen[1]))
        U::LogInfo("[PortalProductionSource] waitingFor=%s blue=%s orange=%s. View the missing portal directly after both open.\n",
            MissingDraw(),drawState[0],drawState[1]);
    U::PortalFileLog::Flush();
}
void Frame()
{
    std::lock_guard<std::recursive_mutex> lock(mutex);const auto requested=Action(command.exchange(0));
    if(requested==Action::Stop){watching=false;InvalidateInput();placementEnabled=false;Finish("console-stop");return;}
    if(requested==Action::Calibrate){placementEnabled=!poisoned&&!extractor.poisoned&&!files.poisoned&&shared&&shared->version.map==G::PortalBspData.GetMapGeneration();U::LogInfo("[PortalProduction] shared measured placement enabled=%u.\n",placementEnabled);U::PortalFileLog::Flush();}
    try
    {
        if(requested==Action::Watch){if(active)Finish("switch-to-continuous");InvalidateInput();watching=!poisoned;}
        if(requested==Action::ObserveOnce){watching=false;if(active)Finish("restart-collection");Start(true);}
        if(watching&&!active&&inputs.Phase()==PortalProductionJob::State::Ready&&!Current())InvalidateInput();
        if(watching&&!active&&attemptedRevision!=inputRevision&&!poisoned
            &&!PortalMovementProbe::Busy()&&!PortalPhysicsProbe::Busy()&&!PortalStaticGeometryProbe::Busy())
        {
            H::Frame a,b;
            // A closed/animating pair waits without repeated failed collection.
            if(ReadFrame(0,a)&&ReadFrame(1,b))Start(false);
        }
        if(!active)return;
        if(!Current()){Finish("context-invalidated");return;}
        // A continuous watch may see one portal much later than the other.
        // Only charge actual collection against its deadline. The one-shot
        // diagnostic still has its original total time limit.
        const bool waiting=inputs.Phase()==PortalProductionJob::State::Idle;
        const auto now=GetTickCount();
        if((diagnostics||!waiting)&&now-collectionStarted>=30000){Finish("collection-time-limit");return;}
        if(!seen[0]||!seen[1])return;
        if(waiting)
        {
            if(!diagnostics)collectionStarted=now;
            if(!BeginCollection())return;
        }
        // One entire side per frame in continuous mode. A native call itself is
        // synchronous and bounded by existing reader/allocation limits, not a
        // hard time limit. Finite diagnostics retain their old batch semantics.
        for(unsigned step=0;step<(diagnostics?2u:1u)&&inputs.Phase()==PortalProductionJob::State::Collecting;++step)
            inputs.Step(Collect,Current);
        if(inputs.Phase()==PortalProductionJob::State::Ready)
        {
            const auto input=inputs.Acquire();
            if(!input||!InputCurrent(input)){Finish("publication-context-changed");return;}
            if(diagnostics)RunDiagnostics(*input);else Finish("continuous-source-complete");
        }
        else if(inputs.Phase()!=PortalProductionJob::State::Collecting)Finish(inputs.Reason());
    }
    catch(...){Finish("cpp-exception");}
}
void LevelShutdown()
{std::lock_guard<std::recursive_mutex> lock(mutex);watching=false;InvalidateInput();command=0;placementEnabled=false;shared.reset();Finish("level-shutdown");}
PortalProductionInput::Lease AcquireInput(N::Adapter& adapter)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const auto lease=inputs.Acquire();PortalProductionInput::Context observed;
    if(poisoned||extractor.poisoned||files.poisoned||!ReadInputContext(lease,observed)||!inputs.Current(lease,observed))return {};
    adapter=native;return lease;
}
bool InputCurrent(const PortalProductionInput::Lease& input)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    PortalProductionInput::Context observed;
    return !poisoned&&!extractor.poisoned&&!files.poisoned&&ReadInputContext(input,observed)&&inputs.Current(input,observed);
}
void InvalidateInput()
{
    std::lock_guard<std::recursive_mutex> lock(mutex);inputs.Revoke();
    if(inputRevision==UINT64_MAX){poisoned=true;inputs.Poison();}else ++inputRevision;
}
void ReportNativeFailure()
{
    std::lock_guard<std::recursive_mutex> lock(mutex);poisoned=true;watching=false;placementEnabled=false;inputs.Poison();
}
void ObserveModel(const char* name,const Vector& origin,const QAngle& angles,const void* header,const void* modelToWorld,const void* bones)
{
    if(!name)return;
    const int side=!std::strcmp(name,"models/blackops/portal.mdl")?0:!std::strcmp(name,"models/blackops/portal_og.mdl")?1:-1;
    if(side<0)return;std::lock_guard<std::recursive_mutex> lock(mutex);if(!active||seen[side])return;
    if(!Current()){drawState[side]=thread!=GetCurrentThreadId()?"wrong-thread":"context-mismatch";return;}
    const auto frame=calibration.observed[side].context.renderFrame;
    for(unsigned i=0;i<3;++i)if(!(std::fabs(origin[i]-frame.center[i])<=1e-4&&std::fabs(angles[i]-frame.angles[i])<=1e-4))
    {drawState[side]="frame-mismatch";return;}
    std::int32_t checksum=0;const bool matched=header&&N::Copy(static_cast<const char*>(header)+8,&checksum,4)&&checksum==PortalMeasuredAssets::Checksum(side);
    const auto pose=PortalModelPoseCapture::Read(memory,reinterpret_cast<std::uintptr_t>(header),reinterpret_cast<std::uintptr_t>(modelToWorld),reinterpret_cast<std::uintptr_t>(bones));
    drawState[side]=matched?pose.reason:"checksum-mismatch";
    // Keep retrying incomplete draws without writing a record every frame.
    if(matched&&!pose.complete&&loggedIncomplete[side])return;
    fprintf(log,"{\"type\":\"draw-pose\",\"side\":%d,\"elapsedMs\":%u,\"checksum\":%d,\"checksumMatched\":%s,\"complete\":%s,\"modelToWorld\":",side,unsigned(GetTickCount()-collectionStarted),checksum,matched?"true":"false",pose.complete?"true":"false");C::Words(log,pose.modelToWorld.data(),12);fputs(",\"boneToWorld\":",log);C::Words(log,pose.boneToWorld.data(),12);fputs("}\n",log);
    if(!matched){Finish("loaded-model-checksum-mismatch");return;}
    if(!Flush()){drawState[side]="save-failed";Finish("save-failed");return;}
    if(!pose.complete){loggedIncomplete[side]=true;return;}
    calibration.observed[side].pose=pose;calibration.mountedIdentity[side]=true;
    seen[side]=true;drawState[side]="ready";
}
bool RenderOutline(unsigned side,const void* header,PortalApertureQuery::Aperture& outline)
{
    outline={};std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!placementEnabled||poisoned||extractor.poisoned||files.poisoned||GetCurrentThreadId()!=thread
        ||!shared||side>1||shared->version.map!=G::PortalBspData.GetMapGeneration()||Modified())return false;
    std::int32_t checksum=0;
    if(!header||!N::Copy(static_cast<const char*>(header)+8,&checksum,4)
        ||checksum!=PortalMeasuredAssets::Checksum(side))return false;
    outline=shared->sides[side].observation.outline;return outline.count>=3;
}
bool Placement(unsigned side,const Vector& surface,const QAngle& angles,Vector& render)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!placementEnabled||poisoned||extractor.poisoned||files.poisoned||GetCurrentThreadId()!=thread
        ||!shared||side>1||shared->version.map!=G::PortalBspData.GetMapGeneration()||Modified()||!I::EngineTrace)return false;
    const auto observation=shared->sides[side].observation;H::Frame frame{{surface.x,surface.y,surface.z},{angles.x,angles.y,angles.z}};
    H::V bottom=frame.center;bottom.z=1e6;for(unsigned i=0;i<observation.outline.count;++i){const auto p=observation.outline.vertices[i];const auto world=frame.Point({0,p.left,p.up});if(world.z<bottom.z)bottom=world;}
    const auto forward=H::Apply(H::Rotation(frame.angles),{1,0,0});bottom=H::Add(bottom,H::Scale(forward,PortalPlacementFloorSnap::kFloorProbeSurfaceOffset));
    const double distance=PortalPlacementFloorSnap::kMaximumSnapDistance;
    Vector a(float(bottom.x),float(bottom.y),float(bottom.z+distance)),b(float(bottom.x),float(bottom.y),float(bottom.z-distance));
    Ray_t ray;ray.Init(a,b);trace_t trace{};CTraceFilterWorldAndPropsOnly filter;
    if(!TraceOriginal(ray,MASK_SOLID_BRUSHONLY,&filter,&trace))return false;
    PortalGeometryCalibration::Floor floor{trace.DidHit()&&!trace.startsolid,{trace.endpos.x,trace.endpos.y,trace.endpos.z},{trace.plane.normal.x,trace.plane.normal.y,trace.plane.normal.z},distance};
    const auto result=PortalSharedCalibration::Place(observation,frame,floor,.5);if(result.status!=PortalGeometryCalibration::Status::Ready)return false;
    render={float(result.render.center.x),float(result.render.center.y),float(result.render.center.z)};
    U::LogInfo("[PortalSharedCalibration] placement side=%u outline=%u snapped=%u gapBefore=%.6f gapAfter=%.6f render=(%.6f,%.6f,%.6f) angles=(%.3f,%.3f,%.3f).\n",side,observation.outline.count,result.snapped,result.gapBefore,result.gapAfter,render.x,render.y,render.z,angles.x,angles.y,angles.z);U::PortalFileLog::Flush();return true;
}
}
