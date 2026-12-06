#pragma once
#include "PortalQueryComparisonPolicy.h"
#include <cstdio>
#include <cstring>
#include <cstdint>

// Value-only capture format. Saving after native model release never dereferences game pointers.
namespace PortalQueryComparisonCapture
{
namespace Q=PortalQueryComparisonPolicy;
using Word=Q::Word;
constexpr unsigned kModels=256,kRecords=2*Q::kRoles*Q::kPerRoleLimit;
struct ModelTrace { Word brush=0; Q::Trace trace; };
struct Record
{
    Word seq=0,cmd=0,tick=0,domain=0,role=0,site=0,kind=0,caller=0,callerRva=0,mask=0,thread=0,count=0;
    Q::Ray ray;
    Q::Trace original,world;
    Q::Reduction reduced;
    ModelTrace models[kModels];
    bool ok=false,guards=false,rayUnchanged=false,originalUnchanged=false;
    std::int64_t elapsed=0;
};
struct Header
{
    const char* build=""; const char* map=""; const char* movement=""; const char* reason="";
    Word epoch=0,generation=0,models=0,thread=0;
    std::int64_t frequency=0;
    Q::Vec center{};
    const char* sha[4]{};
};
struct Footer
{
    Word records=0,created=0,destroyed=0,errors=0,outside=0,stride=0,limit=0,wrongThread=0,contention=0;
    bool restartRequired=false;
    Q::RegionCheck lastRegion{};
    Word lastDomain=0,lastSite=0;
};
inline void Words(FILE* f,const void* p,unsigned n)
{
    const auto* bytes=static_cast<const unsigned char*>(p); fputc('[',f);
    for(unsigned i=0;i<n;i++) { Word value; std::memcpy(&value,bytes+i*4,4); fprintf(f,"%s%u",i?",":"",value); }
    fputc(']',f);
}
inline void String(FILE* f,const char* s)
{
    fputc('"',f);
    if(s) for(const auto* p=reinterpret_cast<const unsigned char*>(s);*p;p++)
    {
        if(*p=='"' || *p=='\\') fprintf(f,"\\%c",*p);
        else if(*p<32 || *p>=128) fprintf(f,"\\u%04x",*p); // preserve byte values even for non-UTF8 map names
        else fputc(*p,f);
    }
    fputc('"',f);
}
inline void WriteHeader(FILE* f,const Header& h)
{
    fputs("{\"schema\":\"c02-live-query-2\",\"build\":",f); String(f,h.build);
    fputs(",\"map\":",f); String(f,h.map); fputs(",\"movementFile\":",f); String(f,h.movement);
    fputs(",\"reason\":",f); String(f,h.reason);
    fprintf(f,",\"epoch\":%u,\"generation\":%u,\"models\":%u,\"geometryCount\":%u,\"readonly\":true,\"frequency\":%lld,\"thread\":%u,\"center\":[%.9g,%.9g,%.9g],\"half\":[192,192,192],\"collectionHalf\":[200,200,200],\"compileMerge\":0.01,\"modelAngles\":[0,0,0],\"scope\":\"world-brush-only\",\"faceMetadata\":\"unavailable\",\"moduleSha\":[",
        h.epoch,h.generation,h.models,h.models,h.frequency,h.thread,h.center.x,h.center.y,h.center.z);
    for(unsigned i=0;i<4;i++) { if(i) fputc(',',f); String(f,h.sha[i]); }
    fputs("]}\n",f);
}
inline void WriteGeometry(FILE* f,const Q::GeometrySnapshot& g,unsigned order)
{
    static_assert(sizeof(PortalBspQuery::Plane)==16,"four float plane words");
    fprintf(f,"{\"type\":\"geometry\",\"order\":%u,\"brush\":%u,\"contents\":%u,\"source\":\"%s\",\"firstSide\":%u,\"faceMetadata\":\"unavailable\",\"planes\":",
        order,g.brush,g.contents,g.box?"boxbrush":"brush",g.firstSide);
    Words(f,g.planes.data(),static_cast<unsigned>(g.planes.size()*4));
    fputs(",\"nativePlanes\":",f); Words(f,g.nativePlanes.data(),static_cast<unsigned>(g.nativePlanes.size()));
    fputs(",\"planeIndices\":[",f);
    for(unsigned i=0;i<g.planeIndices.size();i++) fprintf(f,"%s%d",i?",":"",g.planeIndices[i]);
    fputs("],\"sideIndices\":[",f);
    for(unsigned i=0;i<g.sideIndices.size();i++) fprintf(f,"%s%d",i?",":"",g.sideIndices[i]);
    fputs("]}\n",f);
}
inline void WriteRecord(FILE* f,const Record& e)
{
    fprintf(f,"{\"type\":\"query\",\"seq\":%u,\"cmd\":%u,\"tick\":%u,\"domain\":%u,\"role\":%u,\"site\":%u,\"kind\":%u,\"caller\":%u,\"callerRva\":%u,\"mask\":%u,\"thread\":%u,\"status\":\"%s\",\"guards\":%s,\"rayUnchanged\":%s,\"originalUnchanged\":%s,\"elapsed\":%lld,\"selected\":%d,\"anyStart\":%s,\"anyAll\":%s,\"ray\":",
        e.seq,e.cmd,e.tick,e.domain,e.role,e.site,e.kind,e.caller,e.callerRva,e.mask,e.thread,e.ok?"ok":"error",e.guards?"true":"false",e.rayUnchanged?"true":"false",e.originalUnchanged?"true":"false",e.elapsed,e.reduced.selected,e.reduced.anyStart?"true":"false",e.reduced.anyAll?"true":"false");
    Words(f,&e.ray,20); fputs(",\"original\":",f); Words(f,&e.original,21);
    fputs(",\"world\":",f); Words(f,&e.world,21); fputs(",\"nearest\":",f); Words(f,&e.reduced.nearest,21);
    fputs(",\"models\":[",f);
    for(unsigned i=0;i<e.count;i++) { fprintf(f,"%s{\"brush\":%u,\"trace\":",i?",":"",e.models[i].brush); Words(f,&e.models[i].trace,21); fputc('}',f); }
    fputs("]}\n",f);
}
inline void WriteFooter(FILE* f,const Footer& e,const Q::Sampler& sampler)
{
    fprintf(f,"{\"complete\":true,\"records\":%u,\"created\":%u,\"destroyed\":%u,\"errors\":%u,\"outsideOrUnsupported\":%u,\"stride\":%u,\"limit\":%u,\"wrongThread\":%u,\"contention\":%u,\"restartRequired\":%s,\"eligibleByRole\":",
        e.records,e.created,e.destroyed,e.errors,e.outside,e.stride,e.limit,e.wrongThread,e.contention,e.restartRequired?"true":"false");
    Words(f,sampler.seen,2*Q::kRoles); fputs(",\"selectedByRole\":",f); Words(f,sampler.sampled,2*Q::kRoles);
    fprintf(f,",\"lastRegion\":{\"domain\":%u,\"site\":%u,\"eligibility\":%u,\"validMargin\":%s,\"margin\":[%.9g,%.9g,%.9g]},\"sites\":[",
        e.lastDomain,e.lastSite,static_cast<unsigned>(e.lastRegion.eligibility),e.lastRegion.validMargin?"true":"false",e.lastRegion.margin.x,e.lastRegion.margin.y,e.lastRegion.margin.z);
    for(unsigned d=0;d<2;d++) for(unsigned s=0;s<Q::kSites;s++)
    {
        const auto& c=sampler.sites[d][s];
        fprintf(f,"%s{\"domain\":%u,\"site\":%u,\"seen\":%u,\"inside\":%u,\"sampled\":%u,\"outside\":%u,\"unsupported\":%u,\"invalid\":%u,\"stride\":%u,\"limit\":%u}",
            d||s?",":"",d+1,s,c.seen,c.inside,c.sampled,c.outside,c.unsupported,c.invalid,c.stride,c.limit);
    }
    fputs("]}\n",f);
}
}
