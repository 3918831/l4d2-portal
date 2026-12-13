#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <io.h>
#include "../src/Portal/PortalStaticQueryOwner.h"
#include "../src/Portal/PortalQueryConsumers.h"
#include "../src/Portal/PortalProfileGeometry.h"
#include "../src/Portal/PortalBrushMetadata.h"
#include "fixtures/PortalModelOutline.h"
namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;namespace N=PortalGroupNative;
namespace E=PortalLocalEnvironment;namespace S=PortalStaticQuery;namespace O=PortalStaticQueryOwner;namespace C=PortalQueryConsumers;
template<class T,std::size_t Count> void CopyWords(std::vector<T>& out,const unsigned (&words)[Count])
{static_assert(sizeof(words)%sizeof(T)==0,"whole native elements");out.resize(sizeof(words)/sizeof(T));std::memcpy(out.data(),words,sizeof(words));}
#include "static_prop_fixture.h"
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
template<class T> void Words(FILE* file,const std::vector<T>& values)
{
    static_assert(sizeof(T)%4==0,"word payload");std::vector<unsigned> words(values.size()*sizeof(T)/4);
    if(!words.empty())std::memcpy(words.data(),values.data(),words.size()*4);
    fprintf(file,"[");for(unsigned i=0;i<words.size();++i)fprintf(file,"%s%u",i?",":"",words[i]);fprintf(file,"]");
}
static void V(FILE* file,G::V v){fprintf(file,"[%.17g,%.17g,%.17g]",v.x,v.y,v.z);}
static void Frame(FILE* file,G::Frame frame){fprintf(file,"[");V(file,frame.center);fprintf(file,",");V(file,frame.angles);fprintf(file,"]");}
static bool Persist(FILE* file,const E::Snapshot& copy,const S::Scene& scene)
{
    // Full value input, including generated geometry, BEFORE the first native
    // allocation. Binary payload words are preserved; no native pointer is saved.
    fprintf(file,"{\"type\":\"snapshot\",\"inputSha\":\"%s\",\"map\":%llu,\"pair\":%llu,\"mapName\":\"%s\",\"calibratedFixture\":%s,\"models\":%zu,\"sides\":[",kInputSha,copy.version.map,copy.version.pair,copy.mapName.c_str(),copy.calibrated?"true":"false",copy.models.size());
    for(unsigned side=0;side<2;++side)
    {
        fprintf(file,"%s{\"render\":",side?",":"");Frame(file,copy.render[side]);fprintf(file,",\"collision\":");Frame(file,copy.collision[side]);
        fprintf(file,",\"completeFixtureKinds\":%u,\"bounds\":[",copy.completeKinds[side]);V(file,scene.coverage[side].bounds.mins);fprintf(file,",");V(file,scene.coverage[side].bounds.maxs);
        fprintf(file,"],\"aperture\":[");for(unsigned i=0;i<copy.aperture[side].count;++i)fprintf(file,"%s[%.17g,%.17g]",i?",":"",copy.aperture[side].vertices[i].left,copy.aperture[side].vertices[i].up);
        fprintf(file,"]}");
    }
    fprintf(file,"],\"items\":[");
    for(unsigned i=0;i<scene.items.size();++i)
    {
        const auto& item=scene.items[i];fprintf(file,"%s{\"model\":%u,\"group\":%u,\"kind\":%d,\"index\":%u,\"known\":%s,\"contents\":%u,\"surfaces\":[",i?",":"",item.model,item.group,int(item.kind),item.sourceIndex,item.contentsKnown?"true":"false",item.contents);
        for(unsigned j=0;j<item.surfaces.size();++j){const auto& surface=item.surfaces[j];fprintf(file,"%s[%s,\"%s\",%u,%u,%u]",j?",":"",surface.complete?"true":"false",surface.name.c_str(),surface.props,surface.flags,surface.displacement);}
        fprintf(file,"],\"surfaceMap\":%llu,\"querySpace\":%s,\"faces\":[",item.surfaceMap,item.querySpace?"true":"false");
        for(unsigned j=0;j<item.faces.size();++j){fprintf(file,"%s[",j?",":"");
            for(unsigned k=0;k<item.faces[j].size();++k)fprintf(file,"%s[%u,%s]",k?",":"",item.faces[j][k].surface,item.faces[j][k].bevel?"true":"false");fprintf(file,"]");}fprintf(file,"]}");
    }
    fprintf(file,"]}\n");
    for(unsigned index=0;index<copy.models.size();++index)
    {
        const auto& model=copy.models[index];fprintf(file,"{\"type\":\"model\",\"pair\":%llu,\"index\":%u,\"origin\":[%.9g,%.9g,%.9g],\"angles\":[%.9g,%.9g,%.9g],\"pieces\":[",copy.version.pair,index,model.origin.x,model.origin.y,model.origin.z,model.angles.x,model.angles.y,model.angles.z);
        for(unsigned j=0;j<model.pieces.size();++j)
        {
            const auto& p=model.pieces[j];fprintf(file,"%s{\"brush\":%d,\"contents\":%u,\"pointsWords\":",j?",":"",p.brush,p.contents);Words(file,p.points);
            fprintf(file,",\"verticesWords\":");Words(file,p.vertices);fprintf(file,",\"linesWords\":");Words(file,p.lines);fprintf(file,",\"refsWords\":");Words(file,p.refs);fprintf(file,",\"polygonsWords\":");Words(file,p.polygons);
            fprintf(file,",\"planes\":[");for(unsigned k=0;k<p.planes.size();++k){const auto& plane=p.planes[k];fprintf(file,"%s[",k?",":"");V(file,plane.normal);fprintf(file,",%.17g,%d,%d,%d,%d,%d]",plane.distance,plane.source.brush,plane.source.plane,plane.source.side,plane.source.boxFace,int(plane.source.cut));}fprintf(file,"]}");
        }
        fprintf(file,"]}\n");
    }
    return !ferror(file)&&fflush(file)==0&&_commit(_fileno(file))==0;
}
static S::Item Item(unsigned model,G::Group group,S::Kind kind,unsigned source,unsigned contents,unsigned props)
{S::Item item;item.model=model;item.group=group;item.kind=kind;item.sourceIndex=source;item.contentsKnown=true;item.contents=contents;item.surfaces={{true,"fixture-surface",static_cast<std::uint16_t>(props),0,0}};return item;}
static void Bounds(const std::vector<G::Piece>& pieces,const G::Pose& pose,G::V& low,G::V& high)
{low={1e30,1e30,1e30};high=G::Scale(low,-1);for(const auto& p:pieces)for(auto v:p.points){v=G::Add(G::Apply(pose.rotation,v),pose.origin);for(unsigned i=0;i<3;++i){low[i]=std::min(low[i],v[i]);high[i]=std::max(high[i],v[i]);}}}
int wmain(int argc,wchar_t** argv)
{
    if(argc!=4)return 1;SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    assert(Loaded(module,argv[1],L"vphysics.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")&&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    assert(!GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));
    N::Adapter native;assert(factory&&native.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(module)));
    assert(kMetadataKnown&&kPropContents==1&&kPropSurface==17&&kPropIndex==15);
    FILE* log=nullptr;FILE* receipts=nullptr;assert(!_wfopen_s(&log,argv[2],L"wb")&&!_wfopen_s(&receipts,argv[3],L"wb"));
    auto prop=LoadProp();for(auto& p:prop)assert(PortalStaticGeometry::TransformConvex(p,kPropRotation,kPropOrigin,p));
    const auto profile=PortalModelOutlineFixture();
    auto geometry=PortalProfileGeometry::Build({G::Box({-20,-80,-80},{0,80,80},8)}, {},profile,{.1,-.01,-.5,500,-.01,1.01,.1});assert(geometry.ready);
    E::Snapshot input;input.version={1,1};input.mapName="synthetic-composition-with-captured-prop";
    input.calibrated=true;input.completeKinds={E::AllStatic,E::AllStatic};input.aperture={profile,profile};input.models.resize(4);
    input.models[0].pieces={geometry.hole};input.models[1].pieces=prop;input.models[3].pieces=geometry.tube;
    for(const auto& f:geometry.brushes)if(f.group==G::Wall)input.models[2].pieces.push_back(f.piece);
    S::Scene scene;scene.version={1,1};scene.calibrated=true;scene.aperture=input.aperture;
    for(auto& c:scene.coverage)c={S::All,{{-100000,-100000,-100000},{100000,100000,100000}}};
    scene.items={Item(0,G::Hole,S::Kind::Guide,0,1,4),Item(1,G::World,S::Kind::Prop,kPropIndex,kPropContents,kPropSurface),
        Item(2,G::Wall,S::Kind::Brush,8,1,4),Item(3,G::Tube,S::Kind::Guide,0,1,4)};
    O::Owner owner(native);auto persist=[&](const E::Snapshot& copy,const S::Scene& saved){return Persist(receipts,copy,saved);};
    assert(owner.Prepare(input,scene,persist)==E::Status::Ok&&owner.Publish(input.version)==E::Status::Ok);
    S::Request request;request.version={1,1};request.mask=1;request.world={S::P::Domain::Client,1,0x12345000};
    unsigned logical=0,nativeQueries=0,groundHits=0,positionHits=0,remoteHits=0,remoteMisses=0;
    auto query=[&](const Q::Ray& ray,Q::Word mask){auto r=request;r.ray=ray;r.mask=mask;auto result=owner.Query(r);++logical;nativeQueries+=result.queries;
        if(result.status!=S::Status::CompleteStatic)fprintf(stderr,"query failed: %s\n",result.reason);assert(result.status==S::Status::CompleteStatic);return result;};
    C::Context context{query,[&]{return owner.CurrentPhase()==E::Phase::Ready;}};
    G::V low,high;Bounds(prop,{},low,high);
    for(unsigned u=0;u<=10;++u)for(unsigned v=0;v<=10;++v)
    {
        C::GroundInput ground;ground.mask=1;
        ground.sweep.start={float(low.x-40+(high.x-low.x+80)*u/10),float(low.y-40+(high.y-low.y+80)*v/10),float(high.z+80)};
        ground.sweep.end=ground.sweep.start;ground.sweep.end.z=float(low.z-80);ground.sweep.mins={-16,-16,0};ground.sweep.maxs={16,16,72};
        auto r=C::Ground(ground,context);assert(r.status==C::Status::CompleteValue);
        if(r.query.trace.entity&&r.query.trace.normal[2]>.7f){++groundHits;assert(r.query.trace.surfaceProps==17&&r.query.trace.hitbox==16&&r.query.trace.contents==1);}
    }
    for(const auto& p:prop)
    {
        G::V center{};for(auto v:p.points)center=G::Add(center,v);center=G::Scale(center,1.0/p.points.size());
        C::Sweep sweep;sweep.start=sweep.end={float(center.x),float(center.y),float(center.z)-36};sweep.mins={-16,-16,0};sweep.maxs={16,16,72};
        unsigned masks=0;auto r=C::Position(sweep,context,[&](Q::Word& mask){++masks;mask=1;return true;},[&](Q::Word entity,Q::Word& handle){assert(entity==request.world.entity);handle=0;return true;});
        assert(r.status==C::Status::CompleteValue&&masks==2);
        if(r.query.trace.startsolid||r.query.trace.allsolid){++positionHits;assert(r.handle==0&&r.query.trace.surfaceProps==17&&r.query.trace.hitbox==16);}
    }
    // Measured-contour corner blocked; center passage remains open. These are
    // synthetic carrier-wall checks, not observations of the user's map wall.
    for(bool corner:{false,true})
    {C::Sweep sweep{{10,corner?28.f:0.f,corner?45.f:0.f},{-30,corner?28.f:0.f,corner?45.f:0.f},{-.1f,-.1f,-.1f},{.1f,.1f,.1f}};
        Q::Ray ray;assert(C::MakeRay(sweep,ray));auto r=query(ray,1);assert((r.trace.fraction<1)==corner);if(corner)assert(r.trace.surfaceProps==4&&!r.trace.hitbox);}
    assert(groundHits&&positionHits&&owner.Retire()==E::Status::Ok);unsigned created=owner.LastReport().created,destroyed=owner.LastReport().destroyed;

    // Reprepare the SAME owner for a synthetic rolled linked frame. Captured
    // prop geometry remains in exit-world coordinates; the input hull is not rotated.
    input.version.pair=scene.version.pair=request.version.pair=2;input.models.resize(2);scene.items.resize(2);scene.items[1].group=G::Remote;
    const G::V center=G::Scale(G::Add(low,high),.5);G::Frame exit;exit.angles={37,63,51};exit.center=G::Add(center,G::Apply(G::Rotation(exit.angles),{-40,0,0}));
    input.collision[1]=input.render[1]=scene.collision[1]=exit;
    assert(owner.Prepare(input,scene,persist)==E::Status::Ok&&owner.Publish(input.version)==E::Status::Ok);
    auto pose=G::Link({},exit);Bounds(prop,pose,low,high);
    for(unsigned u=0;u<=10;++u)for(unsigned v=0;v<=10;++v)
    {Q::Ray ray;ray.start[0]=float(low.x-30+(high.x-low.x+60)*u/10);ray.start[1]=float(low.y-30+(high.y-low.y+60)*v/10);ray.start[2]=float(high.z+60);
        ray.delta[2]=float(low.z-high.z-120);ray.extents[0]=16;ray.extents[1]=16;ray.extents[2]=36;ray.swept=1;
        auto r=query(ray,1);if(r.trace.fraction<1||r.trace.startsolid||r.trace.allsolid){++remoteHits;assert(r.remoteRelevant&&r.trace.surfaceProps==17&&r.trace.hitbox==16&&r.trace.entity==request.world.entity);}else ++remoteMisses;}
    assert(remoteHits&&remoteMisses&&owner.Retire()==E::Status::Ok);created+=owner.LastReport().created;destroyed+=owner.LastReport().destroyed;
    fprintf(log,"{\"inputSha\":\"%s\",\"logicalQueries\":%u,\"nativeModelQueries\":%u,\"groundCases\":121,\"groundUpwardHits\":%u,\"positionCases\":12,\"positionOverlaps\":%u,\"remoteCases\":121,\"remoteHits\":%u,\"remoteMisses\":%u,\"modelsCreated\":%u,\"modelsReleased\":%u,\"outlineVertices\":24,\"fixtureCoverageOnly\":true,\"worldBinding\":\"synthetic-offline-token\",\"gameConsumerExecuted\":false,\"originalGameTraceOracle\":false,\"runtimeCalibrationCertified\":false,\"movementPublished\":false}\n",kInputSha,logical,nativeQueries,groundHits,positionHits,remoteHits,remoteMisses,created,destroyed);
    unsigned brushQueries=0,brushHits=0,brushModels=0,brushReleased=0,rayRefusals=0,hullRefusals=0,hullHits=0;
    for(unsigned generation=3;generation<=4;++generation)
    {
        input.version.pair=scene.version.pair=request.version.pair=generation;
        input.models[0].pieces={G::Box({-4000,-4000,-4000},{4000,4000,4000},-1,G::Cut::Hole)};
        input.models[1].pieces={G::Box({-10,-10,-10},{10,10,10},0)};
        input.collision[1]=input.render[1]=scene.collision[1]=generation==3?G::Frame{}:G::Frame{{23,31,17},{37,63,51}};
        scene.items[1]={};scene.items[1].model=1;scene.items[1].group=generation==3?G::World:G::Remote;
        PortalBrushMetadata::Brush brush;brush.complete=true;brush.map=1;brush.index=0;brush.contents=1;
        const auto& piece=input.models[1].pieces[0];
        for(unsigned face=0;face<6;++face)brush.faces.push_back({piece.planes[face],std::uint16_t(face),false,
            {true,"synthetic-brush-face",std::uint16_t(10+face),std::uint16_t(0x100+face),0}});
        assert(PortalBrushMetadata::Bind(brush,input.models[1].pieces,nullptr,scene.items[1]));
        assert(owner.Prepare(input,scene,persist)==E::Status::Ok&&owner.Publish(input.version)==E::Status::Ok);
        const auto transform=generation==3?G::Pose{}:G::Link({},scene.collision[1]);
        for(unsigned face=0;face<6;++face)for(unsigned hull=0;hull<2;++hull)for(int u=-1;u<=1;++u)for(int v=-1;v<=1;++v)
        {
            const auto n=G::Apply(transform.rotation,piece.planes[face].normal);
            G::V p=G::Scale(piece.planes[face].normal,50);p[(face/2+1)%3]=u*2;p[(face/2+2)%3]=v*2;
            p=G::Add(G::Apply(transform.rotation,p),transform.origin);
            Q::Ray ray;for(unsigned a=0;a<3;++a){ray.start[a]=float(p[a]);ray.delta[a]=float(-n[a]*100);
                ray.extents[a]=hull?float(a+1):0;ray.offset[a]=hull?float(int(a)-1):0;}ray.isRay=!hull;ray.swept=1;
            fprintf(log,"{\"type\":\"brush-query\",\"pair\":%u,\"face\":%u,\"hull\":%u,\"u\":%d,\"v\":%d,\"rayWords\":",generation,face,hull,u,v);
            Words(log,std::vector<Q::Ray>{ray});fprintf(log,"}\n");assert(!fflush(log)&&!_commit(_fileno(log)));
            auto r=request;r.ray=ray;const auto result=owner.Query(r);brushQueries+=result.queries;
            fprintf(log,"{\"type\":\"brush-result\",\"status\":%d,\"reason\":\"%s\",\"traceWords\":",int(result.status),result.reason);
            Words(log,std::vector<Q::Trace>{result.trace});fprintf(log,"}\n");assert(!fflush(log)&&!_commit(_fileno(log)));
            if(result.status!=S::Status::CompleteStatic||result.trace.fraction>=1||result.trace.startsolid)
                fprintf(stderr,"brush %u face %u hull %u (%d,%d): %s fraction %.9g start %u all %u selected %u queries %u\n",generation,face,hull,u,v,result.reason,result.trace.fraction,result.trace.startsolid,result.trace.allsolid,result.selected,result.queries);
            assert(result.status==S::Status::CompleteStatic&&result.trace.fraction<1&&!result.trace.startsolid);
            assert(result.trace.surfaceProps==10+face&&result.trace.surfaceFlags==0x100+face&&result.trace.entity==request.world.entity);
            assert(G::Dot(n,{result.trace.normal[0],result.trace.normal[1],result.trace.normal[2]})>.9999);++brushHits;if(hull)++hullHits;
        }
        assert(owner.Retire()==E::Status::Ok);brushModels+=owner.LastReport().created;brushReleased+=owner.LastReport().destroyed;
    }
    fprintf(log,"{\"type\":\"brush-surface-replay\",\"hits\":%u,\"hullHits\":%u,\"rayDiscrepancyRefusals\":%u,\"hullDiscrepancyRefusals\":%u,\"nativeQueries\":%u,\"created\":%u,\"released\":%u,\"surfaceMetadata\":\"synthetic\",\"originalGameOracle\":false,\"gameExecuted\":false}\n",brushHits,hullHits,rayRefusals,hullRefusals,brushQueries,brushModels,brushReleased);
    assert(brushHits==216&&hullHits==108&&!rayRefusals&&!hullRefusals&&brushModels==brushReleased);
    assert(!fclose(log)&&!fclose(receipts)&&created==destroyed);
    printf("Static query composition: %u native queries; Ground %u, Position %u, remote %u hits; models %u/%u.\n",nativeQueries,groundHits,positionHits,remoteHits,created,destroyed);
    printf("Brush surface replay: %u attributed hits (%u hull), refusals ray=%u hull=%u / %u native queries; models %u/%u.\n",brushHits,hullHits,rayRefusals,hullRefusals,brushQueries,brushModels,brushReleased);
}
