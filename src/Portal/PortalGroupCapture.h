#pragma once
#include "PortalGroupPolicy.h"
#include "PortalQueryComparisonCapture.h"
namespace PortalGroupCapture
{
namespace Q=PortalQueryComparisonPolicy;namespace P=PortalGroupPolicy;namespace G=PortalGroupGeometry;
using PortalQueryComparisonCapture::Words;using PortalQueryComparisonCapture::String;
constexpr unsigned kRecords=2*Q::kRoles*Q::kPerRoleLimit+32;
struct Model
{
    void* native=nullptr;std::vector<G::Piece> pieces,located;Q::Vec origin{},angles{};
};
struct Back
{
    P::Metadata metadata;Q::Ray ray;P::Attribution sources;bool queryOk=false;
};
struct Record
{
    unsigned seq=0,cmd=0,tick=0,domain=0,site=0,kind=0,callerRva=0,mask=0,thread=0,diagnostic=0,coverageGaps=7;
    bool synthetic=false,ok=false,originalUnchanged=false;
    Q::Ray ray;Q::Trace original,world;
    std::array<Q::Trace,G::Count> traces;std::array<bool,G::Count> present{};
    std::array<P::Attribution,G::Count> sources;
    P::Selected selected;std::int64_t elapsed=0;
};
inline void Vector(FILE* f,G::V v){fprintf(f,"[%.17g,%.17g,%.17g]",v.x,v.y,v.z);}
inline void Frame(FILE* f,const G::Frame& p){fputs("{\"center\":",f);Vector(f,p.center);fputs(",\"angles\":",f);Vector(f,p.angles);fputc('}',f);}
inline void Attribution(FILE* f,const P::Attribution& a)
{
    fprintf(f,"{\"overflow\":%s,\"candidates\":[",a.overflow?"true":"false");
    for(unsigned i=0;i<a.count;i++)fprintf(f,"%s[%u,%u]",i?",":"",a.pieces[i],a.planes[i]);fputs("]}",f);
}
inline void Piece(FILE* f,const G::Piece& p)
{
    fprintf(f,"{\"brush\":%d,\"contents\":%u,\"planes\":[",p.brush,p.contents);
    for(unsigned i=0;i<p.planes.size();i++)
    {
        const auto& v=p.planes[i];const auto& s=v.source;
        fprintf(f,"%s{\"normal\":",i?",":"");Vector(f,v.normal);
        fprintf(f,",\"distance\":%.17g,\"source\":[%d,%d,%d,%d,%d]}",v.distance,s.brush,s.plane,s.side,s.boxFace,static_cast<int>(s.cut));
    }
    fputs("],\"vertices\":",f);Words(f,p.vertices.data(),unsigned(p.vertices.size()*3));
    fputs(",\"lines\":",f);Words(f,p.lines.data(),unsigned(p.lines.size()));
    fputs(",\"refs\":",f);Words(f,p.refs.data(),unsigned(p.refs.size()));
    fputs(",\"polygons\":",f);Words(f,p.polygons.data(),unsigned(p.polygons.size()*4));fputc('}',f);
}
inline void Pieces(FILE* f,const std::vector<G::Piece>& pieces)
{fputc('[',f);for(unsigned i=0;i<pieces.size();i++){if(i)fputc(',',f);Piece(f,pieces[i]);}fputc(']',f);}
inline void WriteRecord(FILE* f,const Record& e)
{
    fprintf(f,"{\"type\":\"query\",\"seq\":%u,\"cmd\":%u,\"tick\":%u,\"domain\":%u,\"site\":%u,\"kind\":%u,\"callerRva\":%u,\"mask\":%u,\"thread\":%u,\"synthetic\":%s,\"diagnostic\":%u,\"ok\":%s,\"originalUnchanged\":",
        e.seq,e.cmd,e.tick,e.domain,e.site,e.kind,e.callerRva,e.mask,e.thread,e.synthetic?"true":"false",e.diagnostic,e.ok?"true":"false");
    fputs(e.synthetic?"null":e.originalUnchanged?"true":"false",f);
    fprintf(f,",\"elapsed\":%lld,\"coverageGaps\":%u,\"spatialCoverage\":\"%s\",\"ray\":",e.elapsed,e.coverageGaps,e.coverageGaps?"unproven":"bounded");Words(f,&e.ray,20);
    fputs(",\"original\":",f);if(e.synthetic)fputs("null",f);else Words(f,&e.original,21);
    fputs(",\"world\":",f);Words(f,&e.world,21);fputs(",\"groups\":[",f);
    for(unsigned i=0;i<G::Count;i++)
    {
        fprintf(f,"%s{\"group\":%u,\"trace\":",i?",":"",i);if(e.present[i])Words(f,&e.traces[i],21);else fputs("null",f);
        fputs(",\"sources\":",f);Attribution(f,e.sources[i]);fputc('}',f);
    }
    fprintf(f,"],\"selected\":%d,\"inHole\":%s,\"metadataAvailable\":%s,\"candidate\":",e.selected.group,e.selected.inHole?"true":"false",e.selected.metadataAvailable?"true":"false");Words(f,&e.selected.trace,21);fputs("}\n",f);
}
}
