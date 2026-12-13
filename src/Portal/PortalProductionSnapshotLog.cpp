#include "PortalProductionSnapshotLog.h"
#include "PortalGroupCapture.h"
namespace PortalProductionSnapshotLog
{
    namespace E=PortalLocalEnvironment;namespace S=PortalStaticQuery;namespace C=PortalGroupCapture;
    bool Write(FILE* log,const E::Snapshot& models,const S::Scene& scene,unsigned direction)
    {
        if(!log)return false;
        fprintf(log,"{\"type\":\"snapshot\",\"direction\":%u,\"mapGeneration\":%llu,\"pair\":%llu,\"models\":%zu,\"mapName\":",direction,scene.version.map,scene.version.pair,models.models.size());C::String(log,models.mapName.c_str());fputs("}\n",log);
        for(unsigned side=0;side<2;++side)
        {
            fprintf(log,"{\"type\":\"calibration\",\"side\":%u,\"render\":",side);C::Frame(log,models.render[side]);fputs(",\"collision\":",log);C::Frame(log,models.collision[side]);
            fputs(",\"bounds\":[",log);C::Vector(log,scene.coverage[side].bounds.mins);fputc(',',log);C::Vector(log,scene.coverage[side].bounds.maxs);
            fprintf(log,"],\"completeKinds\":%u,\"outline\":[",scene.coverage[side].completeKinds);
            for(unsigned p=0;p<models.aperture[side].count;++p){const auto v=models.aperture[side].vertices[p];fprintf(log,"%s[%.17g,%.17g]",p?",":"",v.left,v.up);}fputs("]}\n",log);
        }
        for(unsigned side=0;side<2;++side)for(const auto& p:scene.props[side])
        {
            fprintf(log,"{\"type\":\"prop-front\",\"side\":%u,\"index\":%u,\"item\":%u,\"before\":%u,\"after\":%u,\"bounds\":[",
                side,p.sourceIndex,p.item,p.inputPieces,p.outputPieces);
            C::Vector(log,p.bounds.mins);fputc(',',log);C::Vector(log,p.bounds.maxs);fputs("]}\n",log);
        }
        for(const auto& item:scene.items)
        {
            const auto& model=models.models[item.model];
            fprintf(log,"{\"type\":\"model-input\",\"model\":%u,\"group\":%u,\"kind\":%u,\"source\":%u,\"contentsKnown\":%s,\"contents\":%u,\"querySpace\":%s,\"rayEnabled\":%s,\"hullEnabled\":%s,\"surfaceMap\":%llu,\"origin\":",item.model,unsigned(item.group),unsigned(item.kind),item.sourceIndex,item.contentsKnown?"true":"false",item.contents,item.querySpace?"true":"false",item.rayEnabled?"true":"false",item.hullEnabled?"true":"false",item.surfaceMap);
            C::Words(log,&model.origin,3);fputs(",\"angles\":",log);C::Words(log,&model.angles,3);fputs(",\"pieces\":",log);C::Pieces(log,model.pieces);fputs(",\"triangles\":[",log);
            for(unsigned i=0;i<model.triangles.size();++i){const auto& t=model.triangles[i];fprintf(log,"%s{\"source\":%llu,\"primitive\":%u,\"contents\":%u,\"flags\":%u,\"triangleFlags\":%u,\"surface\":%d,\"surfaceBack\":%d,\"points\":[",i?",":"",t.source,t.primitive,t.contents,t.flags,t.triangleFlags,t.surface,t.surfaceBack);for(unsigned p=0;p<3;++p){if(p)fputc(',',log);C::Vector(log,t.points[p]);}fputs("]}",log);}
            fputs("],\"surfaces\":[",log);for(unsigned i=0;i<item.surfaces.size();++i){const auto& s=item.surfaces[i];fprintf(log,"%s{\"complete\":%s,\"name\":",i?",":"",s.complete?"true":"false");C::String(log,s.name.c_str());fprintf(log,",\"props\":%u,\"flags\":%u,\"disp\":%u}",s.props,s.flags,s.displacement);}
            fputs("],\"faces\":[",log);for(unsigned p=0;p<item.faces.size();++p){if(p)fputc(',',log);fputc('[',log);for(unsigned f=0;f<item.faces[p].size();++f)fprintf(log,"%s[%u,%u]",f?",":"",item.faces[p][f].surface,item.faces[p][f].bevel);fputc(']',log);}fputs("]}\n",log);
        }
        return log&&!ferror(log);
    }
}
