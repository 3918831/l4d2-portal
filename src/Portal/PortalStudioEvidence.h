#pragma once
#include "PortalDynamicQuery.h"
#include "PortalStudioGeometry.h"
#include "PortalStaticNative.h"
#include "PortalQueryComparisonCapture.h"

namespace PortalStudioEvidence
{
    namespace C=PortalQueryComparisonCapture;
    inline void Selection(FILE* log,const PortalDynamicQuery::StudioEvidence& s)
    {
        fprintf(log,",\"studioValue\":%s,\"studioPiece\":%u,\"studioRawContents\":%u",
            s.adapted?"true":"false",s.piece,s.rawContents);
        if(s.adapted)
        {
            const auto& pose=s.pose;
            fprintf(log,",\"studioResource\":%llu,\"studioHandle\":%u,\"studioOrigin\":[%.17g,%.17g,%.17g],\"studioRotation\":[",
                s.resource,unsigned(s.handle),pose.origin.x,pose.origin.y,pose.origin.z);
            for(unsigned i=0;i<3;++i)
            {
                const auto& v=pose.rotation.row[i];
                fprintf(log,"%s%.17g,%.17g,%.17g",i?",":"",v.x,v.y,v.z);
            }
            fputc(']',log);
        }
    }
    inline void Prepared(FILE* log,const PortalParticipant::Binding& queryBinding,const PortalStudioGeometry::Report& job,
        const PortalStaticNative::Extractor& studioExtractor,unsigned before,std::uint64_t micros,
        std::uint64_t frame,unsigned preparationAt,unsigned finishedAt)
    {
        fprintf(log,"{\"type\":\"studio-preparation\",\"map\":%llu,\"pair\":%llu,\"entry\":%u,\"domain\":%u,\"entity\":%u,\"studio\":%u,\"status\":%u,\"reason\":",
            queryBinding.version.map,queryBinding.version.pair,queryBinding.entrySide,unsigned(job.key.entity.domain),job.key.entity.entityHandle,
            unsigned(job.key.studio),unsigned(job.status));C::String(log,job.reason);
        fprintf(log,",\"resource\":%llu,\"pieces\":%u,\"created\":%u,\"totalCreated\":%u,\"totalReleased\":%u,\"prepareMicros\":%llu,\"outsideCommand\":true,\"frame\":%llu,\"startedAtMs\":%u,\"preparedAtMs\":%u}\n",
            job.resource,job.pieces,studioExtractor.created-before,studioExtractor.created,studioExtractor.released,
            micros,frame,preparationAt,finishedAt);
    }
}
